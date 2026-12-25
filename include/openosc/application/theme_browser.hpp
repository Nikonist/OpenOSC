#pragma once
#include "openosc/settings/theme_catalog.hpp"

namespace openosc {
// Settings > Display > Appearance > Theme while it is open (theme_keys.cpp), allocated from the LVGL heap
// (about 7 KiB): the themes listed, and the framed one shown live. `preview` is the theme in force under
// the framed theme's colours; ThemeStore and the settings keep the theme in force until F4.
struct ThemeBrowser {
    ThemeCatalog catalog;
    Theme preview;
    bool loading = false; // The themes are being read, one after the other (serviceThemes).
    unsigned row = 0;     // The row a confirmation was asked on: the list comes back to it.
};
} // namespace openosc
