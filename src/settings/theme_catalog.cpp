#include "openosc/settings/theme_catalog.hpp"
#include "openosc/settings/json_workspace.hpp"
#include "openosc/storage/directories.hpp"
#include "openosc/storage/json_files.hpp"
#include "openosc/storage/layout.hpp"
#include <cctype>
#include <cstdio>
#include <cstring>

namespace openosc {
bool ThemeCatalog::parse(const char *path, ThemeColors &colors) {
    if (!JsonWorkspace::idle()) return false;
    JsonWorkspace::Text text;
    if (!text) return false;
    size_t bytes = 0;
    if (JsonFiles::read(path, text.data(), text.capacity(), bytes) != JsonFiles::ReadResult::Complete) return false;
    JsonWorkspace::ThemeLease slot(JsonWorkspace::ThemeSlot::Store); // Off the stack.
    if (!slot) return false;
    Theme &theme = slot.make([] { return Theme{}; });
    if (!ThemeParser::parse(text.data(), bytes, theme)) return false;
    colors = ThemeColors::of(theme);
    return true;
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
    return path(i, file, sizeof file) && parse(file, colors);
}
unsigned ThemeCatalog::find(const ThemeColors &colors) const {
    const uint32_t h = hash(colors);
    for (unsigned i = 0; i < count_; ++i) if (entries_[i].valid && entries_[i].hash == h) return i;
    return count_;
}
// The directory in a frame of its own (FILINFO holds a long name): the list sorted as it is read. A folder
// without a theme.json is no theme at all (an icon folder); the themes are read afterwards (checkNext).
[[gnu::noinline]] bool ThemeCatalog::list() {
    clear();
    if (!entries_) return false;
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
    if (!listed) { clear(); return false; }
    unsigned kept = 0;
    for (unsigned i = 0; i < count_; ++i) {
        const auto e = entries_[i];
        char file[JsonFiles::PathBytes];
        entries_[kept] = e;
        if (!path(kept, file, sizeof file)) continue;
        FILINFO found{};
        if (e.folder && f_stat(file, &found) != FR_OK) { --found_; continue; } // An icon folder: no theme.
        ++kept;
    }
    count_ = kept;
    return true;
}
bool ThemeCatalog::checkNext() {
    if (checked_ >= count_) return false;
    auto &e = entries_[checked_];
    char file[JsonFiles::PathBytes];
    ThemeColors colors;
    e.valid = path(checked_, file, sizeof file) && parse(file, colors);
    e.hash = e.valid ? hash(colors) : 0;
    ++checked_;
    return true;
}
bool ThemeCatalog::refresh() {
    if (!list()) return false;
    while (checkNext()) {}
    return true;
}
// A folder: its files, then itself (a folder inside it stays, and so does the theme).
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
        FILINFO left{};
        if (!path(i, file, sizeof file) || f_stat(file, &left) == FR_OK) return false; // Its theme.json is still there.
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
        if (!JsonFiles::write(file, text.data(), length)) return false;
        std::snprintf(name, capacity, "My_theme_%u", n);
        return true;
    }
    return false;
}
ThemeCatalog &themeCatalog() {
    static ThemeCatalog catalog;
    return catalog;
}
} // namespace openosc
