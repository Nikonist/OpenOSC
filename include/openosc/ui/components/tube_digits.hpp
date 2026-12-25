#pragma once
#include "lvgl.h"

namespace openosc::ui {
// The gas-discharge reading faces: Panaplex (slanted seven segments, the unlit ones faint) and Nixie
// (wire numerals). They are LVGL fonts whose glyphs are drawn from strokes, with no bitmaps in flash
// (GitHub #732, after OTLamp's PR #731). Large digits are 68 px high, small ones 52 px; a sign, five
// digits and a point fill the DMM's reading box.
class TubeDigits {
public:
    static const lv_font_t PanaplexLarge, PanaplexSmall, NixieLarge, NixieSmall;
    static constexpr uint32_t Neon = 0xf59e0b; // Their colour over the Dark base colours.
    // Nixie also has an indicator tube's + and ~, each as wide as the minus.
    static bool hasMarks(const lv_font_t *font) { return font == &NixieLarge || font == &NixieSmall; }
    // One of these faces: its glow reaches up to 3 px out of a glyph's advance.
    static bool glows(const lv_font_t *font) { return hasMarks(font) || font == &PanaplexLarge || font == &PanaplexSmall; }
};
} // namespace openosc::ui
