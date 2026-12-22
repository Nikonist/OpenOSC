#pragma once
#include "openosc/settings/theme_catalog.hpp"
#include "openosc/ui/editors/property_list.hpp"
#include <cstdio>

namespace openosc::ui {
// Settings > Display > Appearance > Theme (ThemeCatalog): Built-in, the themes of /openosc/UI by name, then
// Reload theme JSON. The theme in force says "Active", a file that is not a theme says so. The row the
// frame is on is shown live, F1 deletes a theme (ApplicationController::themeKeys).
class ThemeList final : public PropertyList {
public:
    static constexpr unsigned Builtin = 0, First = 1;
    ThemeList(const ThemeCatalog &catalog, unsigned active) : catalog_(catalog), active_(active) {}
    unsigned reloadRow() const { return First + catalog_.count(); }
    bool theme(unsigned row) const { return row >= First && row < reloadRow(); }
    unsigned index(unsigned row) const { return row - First; } // A theme row's catalog entry.
    const char *title() const override { return tr(TextId::PageTheme); }
    unsigned count() const override { return reloadRow() + 1; }
    bool separatorAbove(unsigned row) const override { return row == reloadRow(); }
    PropertyKind kind(unsigned) const override { return PropertyKind::Action; }
    TextId nameId(unsigned row) const override {
        return row == Builtin ? TextId::ThemeBuiltInRow : row == reloadRow() ? TextId::SettingsReloadThemeJson : TextId::Count;
    }
    void name(unsigned row, char *output, size_t capacity) const override {
        if (theme(row)) ThemeCatalog::displayName(catalog_.entry(index(row)).name, catalog_.entry(index(row)).folder, output, capacity);
        else PropertyList::name(row, output, capacity);
    }
    void value(unsigned row, char *output, size_t capacity) const override {
        if (!capacity) return;
        output[0] = 0;
        if (row == active_) i18n::copy(output, capacity, TextId::ThemeActive);
        else if (theme(row) && !catalog_.entry(index(row)).valid) i18n::copy(output, capacity, TextId::MsgNotATheme);
    }
private:
    const ThemeCatalog &catalog_;
    unsigned active_;
};
} // namespace openosc::ui
