#pragma once
#include "openosc/settings/theme_colors.hpp"
#include <cstddef>
#include <cstdint>

namespace openosc {
// Settings > Display > Appearance > Theme: the themes of /openosc/UI. Each is a folder holding a theme.json
// ("07_Solarized_dark/theme.json"), or a .json file of its own ("Nord.json"); theme.json, its .previous and
// .bad.NNNN copies and the icons are not themes. Listed by their names (the folder's or the file's), in that
// order, so a "07_" prefix sorts them; at most Capacity of them, each read once when the list is made: its
// colours (hash) say which one is in force, and a file that is not a theme is marked so.
class ThemeCatalog {
public:
    static constexpr unsigned Capacity = 100, NameBytes = 40;
    struct Entry {
        char name[NameBytes]{}; // The folder's or the file's name in /openosc/UI.
        bool folder = false, valid = false;
        uint32_t hash = 0;      // Of its colours (ThemeColors), when valid.
    };
    // Read /openosc/UI and every theme in it. False: the folder cannot be read (an empty or missing one is
    // an empty list). In steps for a progress gauge: list() the names, then checkNext() reads one theme
    // after the other (false: all read).
    bool refresh();
    bool list();
    bool checkNext();
    unsigned checked() const { return checked_; }
    // An entry deleted from the device (a folder: its files and itself), then from the list.
    bool erase(unsigned i);
    void remove(unsigned i); // From the list alone.
    unsigned count() const { return count_; }
    bool truncated() const { return truncated_; } // More themes than Capacity: the first ones by name.
    unsigned found() const { return found_; }     // The themes in /openosc/UI, listed or not.
    const Entry &entry(unsigned i) const { static const Entry none; return i < count_ ? entries_[i] : none; }
    // The entries' room (Capacity of them, StorageBytes): lent while the browser is open, the GUI heap's
    // (about 4.8 KiB, not kept in RAM for the rest of the time); nullptr: none, an empty list.
    static constexpr size_t StorageBytes = sizeof(Entry) * Capacity;
    void storage(Entry *entries) { entries_ = entries; clear(); }
    bool hasStorage() const { return entries_ != nullptr; }
    // The entry whose colours are `colors` (count(): none).
    unsigned find(const ThemeColors &colors) const;
    // The theme file of an entry: "/openosc/UI/<folder>/theme.json" or "/openosc/UI/<file>".
    bool path(unsigned i, char *output, size_t capacity) const;
    // An entry's theme read again (it may have changed since the list): false when it is not a theme.
    bool read(unsigned i, ThemeColors &colors) const;
    // A new folder "My_theme_<n>" (the first free n, 1..99) holding a theme.json of `colors` and `layout`
    // alone: false when it cannot be written. `name`: the folder made.
    static bool create(const ThemeColors &colors, LayoutPreset layout, char *name, size_t capacity);

    // Pure helpers (host tests). The name shown: a leading "<digits>_" dropped, '_' as a space, a file's
    // ".json" dropped ("07_Solarized_dark" -> "Solarized dark").
    static void displayName(const char *name, bool folder, char *output, size_t capacity);
    // A plain file of /openosc/UI that may be a theme: a .json name other than theme.json and its copies.
    static bool themeFile(const char *name);
    // The colours' theme.json: schema, layout and colors (no plot, no element: they stay the device's).
    static size_t encode(const ThemeColors &colors, LayoutPreset layout, char *output, size_t capacity);
    static uint32_t hash(const ThemeColors &colors);
    // An entry in its place by name (refresh, host tests); the last by name drops off a full list.
    void add(const Entry &entry);
    void clear() { count_ = 0; checked_ = 0; found_ = 0; truncated_ = false; }

private:
    static bool parse(const char *path, ThemeColors &colors);
    Entry *entries_ = nullptr;
    unsigned count_ = 0, checked_ = 0, found_ = 0;
    bool truncated_ = false;
};
ThemeCatalog &themeCatalog(); // The one list (off the stack: Settings' key chain is the deepest).
} // namespace openosc
