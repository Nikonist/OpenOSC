#pragma once
#include "openosc/settings/theme.hpp"
#include <cstdint>

namespace openosc {
// A theme's twelve colours (Theme's palette): what Settings > Display > Appearance > Theme takes from a
// theme of /openosc/UI (ThemeCatalog) into the theme in force. Its layout, element positions, icons and the
// Scope's plot settings stay as they are.
struct ThemeColors {
    static constexpr unsigned Count = 12;
    uint32_t values[Count]{};
    static ThemeColors of(const Theme &theme) {
        return {{theme.background, theme.foreground, theme.accent, theme.grid, theme.channel1, theme.channel2,
                 theme.panel, theme.muted, theme.generator, theme.math, theme.reference, theme.cursor}};
    }
    // The colours into `theme`, and each element whose colour followed the old palette's text, accent,
    // CH1 or generator colour (as ThemeParser gives them) to the new one; a colour of its own stays.
    void applyTo(Theme &theme) const {
        const auto old = of(theme);
        const auto follow = [&](uint32_t c) {
            c &= 0xffffff;
            return c == (old.values[2] & 0xffffff) ? values[2] & 0xffffff : c == (old.values[4] & 0xffffff) ? values[4] & 0xffffff
                 : c == (old.values[8] & 0xffffff) ? values[8] & 0xffffff : c == (old.values[1] & 0xffffff) ? values[1] & 0xffffff : c;
        };
        for (auto &screen : theme.elements) for (auto &e : screen) e.color = follow(e.color);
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
