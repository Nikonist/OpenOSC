#pragma once
#include "openosc/settings/theme.hpp"
#include <cstdint>

namespace openosc {
// A theme's twelve colours (Theme's palette): what Settings > Display > Appearance > Theme takes from a
// theme of /openosc/UI (ThemeCatalog) into the theme in force. Its layout, element positions, icons and the
// Scope's plot settings stay as they are.
struct ThemeColors {
    // The order of `values`, and of theme.json's names (name()).
    enum Role : uint8_t { Background, Foreground, Accent, Grid, Channel1, Channel2, Panel, Muted, Generator, Math, Reference, Cursor, Count };
    uint32_t values[Count]{};
    static ThemeColors of(const Theme &theme) {
        return {{theme.background, theme.foreground, theme.accent, theme.grid, theme.channel1, theme.channel2,
                 theme.panel, theme.muted, theme.generator, theme.math, theme.reference, theme.cursor}};
    }
    // The palette colour an element takes when theme.json gives it none of its own: its colour in
    // Theme::defaults() (the stock accent, CH1 or generator colour) tells which.
    static constexpr Role followed(uint32_t stock) {
        return stock == 0x38bdf8 ? Accent : stock == 0xfacc15 ? Channel1 : stock == 0xfb923c ? Generator : Foreground;
    }
    // The colours into `theme`, and into each element whose colour followed the old palette; a colour of
    // its own stays. Two palette colours can be equal: the one the stock element takes goes first.
    void applyTo(Theme &theme) const {
        const auto old = of(theme);
        const auto follow = [&](uint32_t color, Role stock) {
            for (const Role role : {stock, Accent, Channel1, Generator, Foreground})
                if (((color ^ old.values[role]) & 0xffffff) == 0) return values[role] & 0xffffff;
            return color;
        };
        const auto &stock = Theme::builtin().elements;
        for (unsigned mode = 0; mode < InstrumentModeCount; ++mode)
            for (unsigned i = 0; i < ElementCount; ++i) {
                auto &e = theme.elements[mode][i];
                e.color = follow(e.color, followed(stock[mode][i].color));
            }
        uint32_t *const fields[Count] = {&theme.background, &theme.foreground, &theme.accent, &theme.grid, &theme.channel1,
                                         &theme.channel2, &theme.panel, &theme.muted, &theme.generator, &theme.math,
                                         &theme.reference, &theme.cursor};
        for (unsigned i = 0; i < Count; ++i) *fields[i] = values[i] & 0xffffff;
    }
    // The names theme.json gives them under "colors", in the order of `values`.
    static const char *name(unsigned i) {
        static constexpr const char *names[Count] = {"background", "foreground", "accent", "grid", "channel1", "channel2",
                                                     "panel", "muted", "generator", "math", "reference", "cursor"};
        return i < Count ? names[i] : "";
    }
    bool operator==(const ThemeColors &o) const {
        for (unsigned i = 0; i < Count; ++i) if ((values[i] & 0xffffff) != (o.values[i] & 0xffffff)) return false;
        return true;
    }
    bool operator!=(const ThemeColors &o) const { return !(*this == o); }
};
} // namespace openosc
