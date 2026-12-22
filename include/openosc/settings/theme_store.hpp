#pragma once
#include "openosc/i18n/text.hpp"
#include "openosc/settings/theme.hpp"
#include "openosc/settings/theme_colors.hpp"
#include "openosc/storage/filesystem.hpp"

namespace openosc {
class ThemeStore {
public:
    explicit ThemeStore(Filesystem& fs) : fs_(fs) {}
    bool reload() { return load(true, true); }
    // Built-in appearance still uses the saved plot settings. Read the theme without touching files
    // or its visual resources. Repair, if needed, before the next explicit plot save.
    void loadBuiltin() { load(false, false); }
    bool savePlot(const plot::Options& options);
    // Settings > Display > Appearance > Theme: a theme's colours shown (in memory alone, put back by
    // another preview), then kept: written to theme.json with the view's plot settings.
    void previewColors(const ThemeColors& colors) { colors.applyTo(theme_); }
    bool saveColors(const ThemeColors& colors, const plot::Options& options);
    const Theme& theme() const { return theme_; }
    // The last failure in the language in force when it is read (nullptr: none): a message kept on
    // screen follows a language switch.
    const char* error() const { return error_ == TextId::Count ? nullptr : tr(error_); }
    bool repaired() const { return repaired_; } // An invalid theme file was archived.
    bool restored() const { return restored_; } // The theme came from theme.previous.json.
private:
    enum class ResourceState { Valid, Invalid, StorageError };
    ResourceState resources(const Theme& theme);
    Filesystem& fs_;
    Theme theme_ = Theme::defaults();
    TextId error_ = TextId::Count;
    bool repaired_ = false, restored_ = false;
    bool repairBeforeSave_ = false;
    bool load(bool visualResources, bool repair);
    bool write(const Theme& theme); // theme.json through JsonFiles::write.
};
}
