#include "openosc/application/qc_file_browser.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/i18n/utf8.hpp"
#include "openosc/measurement/meter_function.hpp"
#include "openosc/storage/layout.hpp"
#include "openosc/ui/format/qc_text.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>

namespace openosc {
bool QcFileBrowser::parseName(const char *name, uint32_t &number) {
    if (std::strlen(name) != 11 || strncasecmp(name, "QC", 2) || strcasecmp(name + 7, ".CSV")) return false;
    number = 0;
    for (unsigned i = 2; i < 7; ++i) {
        if (name[i] < '0' || name[i] > '9') return false;
        number = number * 10 + unsigned(name[i] - '0');
    }
    return number != 0;
}
bool QcFileBrowser::path(uint32_t number, char *output, size_t capacity) const {
    return std::snprintf(output, capacity, "%s/QC%05lu.CSV", storage::Layout::Logs, (unsigned long)number) < int(capacity);
}
bool QcFileBrowser::refresh() {
    error_ = nullptr;
    const uint32_t keep = count_ && selected_ < count_ ? numbers_[selected_] : 0;
    count_ = 0;
    DIR dir;
    if (f_opendir(&dir, storage::Layout::Logs) != FR_OK) { error_ = tr(TextId::MsgNoQcFiles); return false; }
    FILINFO info;
    while (f_readdir(&dir, &info) == FR_OK && info.fname[0]) {
        uint32_t number;
        if ((info.fattrib & (AM_DIR | AM_HID | AM_SYS)) || !parseName(info.fname, number)) continue;
        // Newest first, the newest MaxFiles kept.
        unsigned at = count_;
        while (at && numbers_[at - 1] < number) --at;
        if (at >= MaxFiles) continue;
        const unsigned end = std::min<unsigned>(count_, MaxFiles - 1);
        for (unsigned i = end; i > at; --i) numbers_[i] = numbers_[i - 1];
        numbers_[at] = number;
        count_ = std::min<unsigned>(count_ + 1, MaxFiles);
    }
    f_closedir(&dir);
    selected_ = 0;
    for (unsigned i = 0; keep && i < count_; ++i) if (numbers_[i] == keep) selected_ = i;
    return true;
}
bool QcFileBrowser::move(int direction) {
    if (!count_) return false;
    const int next = int(selected_) + direction;
    if (next < 0 || next >= int(count_)) return false;
    selected_ = unsigned(next);
    return true;
}
bool QcFileBrowser::selectedName(char *output, size_t capacity) const {
    if (!count_ || selected_ >= count_) return false;
    return std::snprintf(output, capacity, "QC%05lu.CSV", (unsigned long)numbers_[selected_]) < int(capacity);
}
bool QcFileBrowser::eraseSelected() {
    char file[40];
    if (!count_ || !path(numbers_[selected_], file, sizeof file)) return false;
    const bool ok = f_unlink(file) == FR_OK;
    const unsigned keep = selected_;
    refresh();
    selected_ = std::min(keep, count_ ? count_ - 1 : 0);
    return ok;
}
unsigned QcFileBrowser::eraseAll() {
    unsigned erased = 0;
    for (unsigned pass = 0; pass < 20 && refresh() && count_; ++pass) {
        unsigned done = 0;
        for (unsigned i = 0; i < count_; ++i) {
            char file[40];
            if (path(numbers_[i], file, sizeof file) && f_unlink(file) == FR_OK) ++done;
        }
        erased += done;
        if (!done) break;
    }
    refresh();
    return erased;
}
void QcFileBrowser::close() {
    if (fileOpen_) f_close(&file_);
    fileOpen_ = viewing_ = false;
    rows_ = selectedRow_ = pageFirst_ = 0;
    pageVisible_ = 0;
}
// The first two lines are the comment and the header; the rows after them are the checks.
bool QcFileBrowser::open() {
    close();
    char file[40];
    error_ = nullptr;
    if (!count_ || !path(numbers_[selected_], file, sizeof file)) return false;
    std::snprintf(opened_, sizeof opened_, "QC%05lu.CSV", (unsigned long)numbers_[selected_]);
    if (f_open(&file_, file, FA_READ) != FR_OK) { error_ = tr(TextId::LogInvalidCsv); return false; }
    fileOpen_ = true;
    uint8_t buffer[512];
    uint32_t offset = 0, lineStart = 0, line = 0;
    bool filled = false;
    const auto endLine = [&]() {
        if (line >= 2) {
            const uint32_t index = line - 2;
            if (index >= MaxViewRows) return;
            if (index % Stride == 0) checkpoints_[index / Stride] = lineStart;
            rows_ = index + 1;
        }
        ++line;
    };
    for (;;) {
        UINT got = 0;
        if (f_read(&file_, buffer, sizeof buffer, &got) != FR_OK) { error_ = tr(TextId::LogInvalidCsv); close(); return false; }
        if (!got) break;
        for (UINT i = 0; i < got; ++i) {
            const uint8_t c = buffer[i];
            ++offset;
            if (c == '\n') { endLine(); lineStart = offset; filled = false; }
            else if (c != '\r') filled = true;
        }
    }
    if (filled) endLine();
    viewing_ = true;
    selectedRow_ = 0;
    return readPage(0);
}
bool QcFileBrowser::readPage(uint32_t first) {
    pageVisible_ = 0;
    pageFirst_ = first;
    if (!rows_ || first >= rows_ || first / Stride >= MaxCheckpoints) return true;
    if (f_lseek(&file_, checkpoints_[first / Stride]) != FR_OK) return false;
    unsigned skip = first % Stride;
    char line[96];
    size_t length = 0;
    bool overlong = false;
    uint8_t buffer[256];
    while (pageVisible_ < Rows) {
        UINT got = 0;
        if (f_read(&file_, buffer, sizeof buffer, &got) != FR_OK) return false;
        if (!got) {
            if (length && !overlong && !skip) { line[length] = 0; parse(pageVisible_++, line); }
            break;
        }
        for (UINT i = 0; i < got && pageVisible_ < Rows; ++i) {
            const char c = char(buffer[i]);
            if (c == '\n') {
                if (skip) --skip;
                else if (length && !overlong) { line[length] = 0; parse(pageVisible_++, line); }
                length = 0; overlong = false;
            } else if (c != '\r') {
                if (length + 1 < sizeof line) line[length++] = c;
                else overlong = true;
            }
        }
    }
    return true;
}
// number,function,result,value,low,high,unit[,method]: a check, or line 0 (result SETUP) with the parameters.
void QcFileBrowser::parse(unsigned slot, const char *line) {
    char text[96];
    std::snprintf(text, sizeof text, "%s", line);
    char *field[8] = {};
    unsigned n = 0;
    for (char *p = text; n < 8;) {
        field[n++] = p;
        char *comma = std::strchr(p, ',');
        if (!comma) break;
        *comma = 0;
        p = comma + 1;
    }
    names_[slot][0] = 0;
    if (n < 4) { std::snprintf(values_[slot], sizeof values_[slot], "?"); return; }
    auto function = dmm::Function::Unknown;
    for (unsigned i = 0; i < MeterFunctionCount; ++i) if (!std::strcmp(MeterFunctions[i].key, field[1])) function = dmm::Function(i);
    if (!strcasecmp(field[2], "SETUP")) { // Line 0: the parameters, "#0 ±5.0%" or "#0 Min-Max" and the limits.
        const char *method = n >= 8 ? field[7] : "";
        char name[64];
        if (!std::strncmp(method, "tolerance ", 10)) std::snprintf(name, sizeof name, "#0 \xC2\xB1%.8s", method + 10);
        else std::snprintf(name, sizeof name, "#0 %s-%s", tr(TextId::QcLow), tr(TextId::QcHigh));
        utf8::copy(names_[slot], sizeof names_[slot], name); // Whole characters only.
        if (n < 6 || function == dmm::Function::Unknown) { std::snprintf(values_[slot], sizeof values_[slot], "--"); return; }
        char low[20], high[20];
        ui::QcText::value(function, std::strtod(field[4], nullptr), low, sizeof low);
        ui::QcText::value(function, std::strtod(field[5], nullptr), high, sizeof high);
        std::snprintf(values_[slot], sizeof values_[slot], "%s..%s", low, high);
        return;
    }
    const bool pass = !strcasecmp(field[2], "PASS");
    std::snprintf(names_[slot], sizeof names_[slot], "#%.5s %s", field[0], tr(pass ? TextId::QcPass : TextId::QcFail));
    if (function == dmm::Function::Unknown) std::snprintf(values_[slot], sizeof values_[slot], "%.30s", field[3]);
    else ui::QcText::value(function, std::strtod(field[3], nullptr), values_[slot], sizeof values_[slot]);
}
bool QcFileBrowser::moveCheck(int delta) {
    if (!viewing_ || !rows_) return false;
    const int64_t target = std::clamp<int64_t>(int64_t(selectedRow_) + delta, 0, int64_t(rows_) - 1);
    if (uint32_t(target) == selectedRow_) return false;
    selectedRow_ = uint32_t(target);
    const uint32_t first = selectedRow_ - selectedRow_ % Rows;
    if (first != pageFirst_) readPage(first);
    return true;
}
ui::ImageList QcFileBrowser::list() const {
    ui::ImageList page;
    page.location = storage::Layout::Logs;
    if (viewing_) {
        page.location = "";
        page.empty = tr(TextId::MsgNoRecords);
        page.visible = pageVisible_;
        page.first = pageFirst_;
        page.selected = selectedRow_;
        page.total = rows_;
        for (unsigned i = 0; i < pageVisible_; ++i) { page.names[i] = names_[i]; page.values[i] = values_[i]; }
        return page;
    }
    page.empty = error_ ? error_ : tr(TextId::MsgNoQcFiles);
    page.total = count_;
    page.selected = selected_;
    page.first = selected_ - selected_ % Rows;
    page.visible = std::min<unsigned>(Rows, count_ - std::min(count_, page.first));
    for (unsigned i = 0; i < page.visible; ++i) {
        std::snprintf(names_[i], sizeof names_[i], "QC%05lu.CSV", (unsigned long)numbers_[page.first + i]);
        values_[i][0] = 0;
        page.names[i] = names_[i];
        page.values[i] = values_[i];
    }
    return page;
}
} // namespace openosc
