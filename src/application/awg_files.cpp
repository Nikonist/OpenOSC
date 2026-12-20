#include "openosc/application/awg_files.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/storage/directories.hpp"
#include "openosc/storage/layout.hpp"
#include "openosc/generator/waveform.hpp"
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <strings.h>

namespace openosc {
using Layout = storage::Layout;
uint32_t AwgFiles::suggestedRate(const char *name) {
    if (!supportedName(name)) return 0;
    const char *end = name + std::strlen(name) - 4; // The stem: before ".CSV".
    if (end - name < 4 || strncasecmp(end - 3, "SPS", 3)) return 0; // A number before "Sps" at least.
    end -= 3;
    uint64_t scale = 1;
    if (end[-1] == 'k' || end[-1] == 'K') scale = 1000;
    else if (end[-1] == 'M' || end[-1] == 'm') scale = 1000000;
    if (scale != 1) --end;
    const char *start = end;
    const auto numeric = [](char c) { return (c >= '0' && c <= '9') || c == '.'; };
    while (start > name && numeric(start[-1])) --start;
    // Reject a number glued to a letter, including an exponent such as "1e3".
    if (start == end || (start > name && std::isalnum(static_cast<unsigned char>(start[-1])))) return 0;
    constexpr unsigned MaximumDigits = 12; // 10^12 x 10^6 stays far below 2^64.
    uint64_t mantissa = 0, divisor = 1;
    unsigned digits = 0, decimals = 0;
    bool point = false;
    for (const char *c = start; c < end; ++c) {
        if (*c == '.') {
            if (point || !digits) return 0; // A second point, or none before it (".5kSps").
            point = true;
            continue;
        }
        if (++digits > MaximumDigits) return 0;
        mantissa = mantissa * 10 + unsigned(*c - '0');
        if (point) { ++decimals; divisor *= 10; }
    }
    if (point && !decimals) return 0; // "8.kSps".
    const uint64_t scaled = mantissa * scale;
    if (scaled % divisor) return 0; // Not a whole number of S/s ("1.5Sps", "8.1925kSps").
    const uint64_t rate = scaled / divisor;
    if (rate > UINT32_MAX || !generator::ArbitraryLimits::rate(uint32_t(rate))) return 0;
    return uint32_t(rate);
}
bool AwgFiles::scan(unsigned first) {
    count_ = visible_ = 0; first_ = first;
    if (!fs_.mounted()) return fail(tr(TextId::MsgStorageNotAvailable));
    DIR directory{};
    FRESULT result = f_opendir(&directory, Layout::Awg);
    if (result == FR_NO_PATH) { // The first time: the directory a computer copies the files into.
        if (storage::ensureDirectory(Layout::Awg) != FR_OK) return fail(tr(TextId::MsgCannotCreateOpenoscAwg));
        return true;
    }
    if (result != FR_OK) return fail(tr(TextId::MsgCannotReadOpenoscAwg));
    FILINFO info{};
    while ((result = f_readdir(&directory, &info)) == FR_OK && info.fname[0]) {
        if ((info.fattrib & (AM_DIR | AM_HID | AM_SYS)) || !supportedName(info.fname)) continue;
        if (count_ >= first && visible_ < PageSize) {
            std::memcpy(names_[visible_], info.fname, std::strlen(info.fname) + 1); // supportedName: shorter than NameBytes.
            sizes_[visible_++] = uint32_t(info.fsize);
        }
        ++count_;
    }
    const FRESULT closed = f_closedir(&directory);
    return result == FR_OK && closed == FR_OK ? true : fail(tr(TextId::MsgCannotReadOpenoscAwg));
}
bool AwgFiles::refresh() {
    error_ = nullptr;
    if (!scan(selected_ / PageSize * PageSize)) return false;
    if (!count_) { selected_ = first_ = 0; return true; }
    if (selected_ >= count_) { selected_ = count_ - 1; return scan(selected_ / PageSize * PageSize); }
    return true;
}
bool AwgFiles::move(int direction) {
    if (!count_ || !direction || open_) return false;
    selected_ = direction > 0 ? (selected_ + 1) % count_ : (selected_ + count_ - 1) % count_;
    return selected_ / PageSize * PageSize == first_ || refresh();
}
ui::ImageList AwgFiles::list() const {
    ui::ImageList page;
    page.visible = visible_; page.selected = selected_; page.first = first_; page.total = count_;
    page.empty = tr(TextId::MsgNoCsvFiles); page.location = Layout::Awg;
    for (unsigned i = 0; i < visible_; ++i) {
        page.names[i] = names_[i];
        const uint32_t bytes = sizes_[i];
        if (bytes < 1024) std::snprintf(values_[i], sizeof values_[i], "%lu B", (unsigned long)bytes);
        else std::snprintf(values_[i], sizeof values_[i], "%lu KiB", (unsigned long)((bytes + 1023) / 1024));
        page.values[i] = values_[i];
    }
    return page;
}
bool AwgFiles::open() {
    close();
    error_ = nullptr;
    if (!name()[0]) return fail(tr(TextId::MsgNoFileSelected));
    if (sizes_[selected_ - first_] > generator::ArbitraryCsv::MaximumBytes) return fail(tr(TextId::MsgFileLargerThan64Kib));
    return open(name());
}
bool AwgFiles::open(const char *filename) {
    close();
    error_ = nullptr;
    if (!supportedName(filename)) return fail(tr(TextId::MsgNoFileSelected));
    char path[sizeof "/openosc/AWG/" + NameBytes];
    std::snprintf(path, sizeof path, "%s/%s", Layout::Awg, filename);
    if (!fs_.mounted() || f_open(&file_, path, FA_READ) != FR_OK) return fail(tr(TextId::MsgCannotOpenFile));
    open_ = true;
    if (f_size(&file_) > generator::ArbitraryCsv::MaximumBytes) {
        close();
        return fail(tr(TextId::MsgFileLargerThan64Kib));
    }
    csv_.begin();
    return true;
}
AwgFiles::Step AwgFiles::read(generator::CodeSink &sink, uint32_t budget) {
    if (!open_) { fail(tr(TextId::MsgNoFileOpen)); return Step::Failed; }
    bool ok = true, end = false;
    while (ok && !end && budget) {
        UINT count = 0;
        const UINT want = UINT(budget < sizeof chunk_ ? budget : sizeof chunk_);
        if (f_read(&file_, chunk_, want, &count) != FR_OK) { close(); fail(tr(TextId::MsgFileReadFailed)); return Step::Failed; }
        budget -= count;
        end = count < want;
        ok = csv_.feed(chunk_, count, sink);
    }
    if (ok && end) ok = csv_.finish(sink);
    if (!ok) {
        const auto e = csv_.error();
        if (e == generator::ArbitraryCsv::Error::TooFew || e == generator::ArbitraryCsv::Error::Size || e == generator::ArbitraryCsv::Error::Stage)
            i18n::format<TextId::AwgNotLoaded>(message_, sizeof message_, tr(generator::ArbitraryCsv::text(e)));
        else i18n::format<TextId::AwgLineError>(message_, sizeof message_, i18n::Integer(long(csv_.line())), tr(generator::ArbitraryCsv::text(e)));
        close();
        error_ = message_;
        return Step::Failed;
    }
    if (!end) return Step::More;
    close();
    return Step::Done;
}
void AwgFiles::close() {
    if (open_) f_close(&file_);
    open_ = false;
}
} // namespace openosc
