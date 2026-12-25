#include "openosc/settings/theme_catalog.hpp"
#include "openosc/settings/json_workspace.hpp"
#include "openosc/storage/directories.hpp"
#include "openosc/storage/json_files.hpp"
#include "openosc/storage/layout.hpp"
#include <cctype>
#include <cstdio>
#include <cstring>

namespace openosc {
ThemeCatalog::File ThemeCatalog::parse(const char *path, ThemeColors &colors) {
    if (!JsonWorkspace::idle()) return File::Invalid;
    JsonWorkspace::Text text;
    if (!text) return File::Invalid;
    size_t bytes = 0;
    const auto read = JsonFiles::read(path, text.data(), text.capacity(), bytes);
    if (read != JsonFiles::ReadResult::Complete) return read == JsonFiles::ReadResult::Missing ? File::Missing : File::Invalid;
    JsonWorkspace::ThemeLease slot(JsonWorkspace::ThemeSlot::Store); // Off the stack.
    if (!slot) return File::Invalid;
    Theme &theme = slot.make([] { return Theme{}; });
    if (!ThemeParser::parse(text.data(), bytes, theme)) return File::Invalid;
    colors = ThemeColors::of(theme);
    return File::Theme;
}
bool ThemeCatalog::path(unsigned i, char *output, size_t capacity) const {
    if (i >= count_) return false;
    const auto &e = entries_[i];
    const int n = e.folder ? std::snprintf(output, capacity, "%s/%s/theme.json", storage::Layout::Ui, e.name)
                           : std::snprintf(output, capacity, "%s/%s", storage::Layout::Ui, e.name);
    return n > 0 && size_t(n) < capacity;
}
bool ThemeCatalog::read(unsigned i, ThemeColors &colors) const {
    char file[JsonFiles::PathBytes];
    return path(i, file, sizeof file) && parse(file, colors) == File::Theme;
}
unsigned ThemeCatalog::find(const ThemeColors &colors) const {
    const uint32_t h = hash(colors);
    for (unsigned i = 0; i < count_; ++i) if (entries_[i].valid && entries_[i].hash == h) return i;
    return count_;
}
// The directory in a frame of its own (FILINFO holds a long name): the list sorted as it is read. The themes
// are read afterwards (checkNext).
[[gnu::noinline]] bool ThemeCatalog::list() {
    clear();
    DIR directory{};
    FRESULT result = f_opendir(&directory, storage::Layout::Ui);
    if (result == FR_NO_PATH || result == FR_NO_FILE) return true;
    if (result != FR_OK) return false;
    FILINFO info{};
    while ((result = f_readdir(&directory, &info)) == FR_OK && info.fname[0]) {
        if (info.fattrib & (AM_HID | AM_SYS) || info.fname[0] == '.') continue;
        const bool folder = info.fattrib & AM_DIR;
        if (!folder && !themeFile(info.fname)) continue;
        if (std::strlen(info.fname) >= NameBytes) continue;
        Entry entry;
        std::strcpy(entry.name, info.fname);
        entry.folder = folder;
        add(entry);
    }
    const bool listed = result == FR_OK;
    f_closedir(&directory);
    if (!listed) clear();
    return listed;
}
// A folder without a theme.json is no theme at all (an icon folder): it leaves the list.
bool ThemeCatalog::checkNext() {
    if (checked_ >= count_) return false;
    auto &e = entries_[checked_];
    char file[JsonFiles::PathBytes];
    ThemeColors colors;
    const auto result = path(checked_, file, sizeof file) ? parse(file, colors) : File::Invalid;
    if (result == File::Missing) { --found_; remove(checked_); return true; }
    e.valid = result == File::Theme;
    e.hash = e.valid ? hash(colors) : 0;
    ++checked_;
    return true;
}
// A folder: its files, then itself. One that holds another folder stays on the drive without its theme.json,
// so it is no theme any more.
[[gnu::noinline]] bool ThemeCatalog::erase(unsigned i) {
    if (i >= count_) return false;
    const auto &e = entries_[i];
    char file[JsonFiles::PathBytes];
    if (!e.folder) {
        if (!path(i, file, sizeof file) || f_unlink(file) != FR_OK) return false;
        remove(i);
        return true;
    }
    char folder[JsonFiles::PathBytes];
    std::snprintf(folder, sizeof folder, "%s/%s", storage::Layout::Ui, e.name);
    DIR directory{};
    if (f_opendir(&directory, folder) != FR_OK) return false;
    FILINFO info{};
    bool removed = true;
    while (f_readdir(&directory, &info) == FR_OK && info.fname[0]) {
        if (info.fattrib & AM_DIR) continue;
        const int n = std::snprintf(file, sizeof file, "%s/%s", folder, info.fname);
        if (n <= 0 || size_t(n) >= sizeof file || f_unlink(file) != FR_OK) removed = false;
    }
    f_closedir(&directory);
    if (!removed || f_unlink(folder) != FR_OK) {
        if (!path(i, file, sizeof file) || f_stat(file, &info) == FR_OK) return false; // Its theme.json is still there.
    }
    remove(i);
    return true;
}
[[gnu::noinline]] bool ThemeCatalog::create(const ThemeColors &colors, LayoutPreset layout, char *name, size_t capacity) {
    if (!JsonWorkspace::idle()) return false;
    JsonWorkspace::Text text; // Off the stack.
    if (!text) return false;
    char folder[64], file[JsonFiles::PathBytes];
    const size_t length = encode(colors, layout, text.data(), text.capacity());
    if (!length || storage::ensureDirectory(storage::Layout::Ui) != FR_OK) return false;
    for (unsigned n = 1; n <= 99; ++n) {
        std::snprintf(folder, sizeof folder, "%s/My_theme_%u", storage::Layout::Ui, n);
        FILINFO info{};
        const FRESULT exists = f_stat(folder, &info);
        if (exists == FR_OK) continue;
        if (exists != FR_NO_FILE && exists != FR_NO_PATH) return false;
        if (f_mkdir(folder) != FR_OK) return false;
        std::snprintf(file, sizeof file, "%s/theme.json", folder);
        if (!JsonFiles::write(file, text.data(), length)) { f_unlink(folder); return false; }
        std::snprintf(name, capacity, "My_theme_%u", n);
        return true;
    }
    return false;
}
} // namespace openosc
