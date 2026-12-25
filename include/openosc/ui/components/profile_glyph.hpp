#pragma once
#include "openosc/settings/color_value.hpp"
#include "openosc/settings/run_mode.hpp"
#include <cstdint>

namespace openosc::ui {
// The Scope top bar's run profile mark (GitHub #47, Settings > Display > Clock indicator): L, M, H or B
// for RunModes[0..3] (200, 280, 360, 250 MHz), the profile the core runs (ClockControl::activeMode), not
// the frame rate or the sample rate. A 5 x 7 one-bit raster as TagDigits: drawn as opaque runs, the
// same pixels at any position, no antialiasing; the letters differ by shape, colour only adds to it.
struct ProfileGlyph {
    static constexpr int Width = 5, Height = 7;
#ifdef OPENOSC_GD32H737
    // Numeric markers match the order of the five GD32 clock plans.
    static constexpr char Letters[] = {'1', '2', '3', '4', '5'};
    static constexpr uint8_t Rows[][Height] = {
        {4, 12, 4, 4, 4, 4, 14},
        {14, 17, 1, 2, 4, 8, 31},
        {30, 1, 1, 14, 1, 1, 30},
        {2, 6, 10, 18, 31, 2, 2},
        {31, 16, 16, 30, 1, 1, 30},
    };
    static constexpr uint8_t Warning[] = {0, 1, 2, 2, 2};
#else
    static constexpr char Letters[] = {'L', 'M', 'H', 'B'};
    // Rows top to bottom; bit Width-1 is the leftmost column.
    static constexpr uint8_t Rows[][Height] = {
        {0b10000, 0b10000, 0b10000, 0b10000, 0b10000, 0b10000, 0b11111}, // L
        {0b10001, 0b11011, 0b10101, 0b10101, 0b10001, 0b10001, 0b10001}, // M
        {0b10001, 0b10001, 0b10001, 0b11111, 0b10001, 0b10001, 0b10001}, // H
        {0b11110, 0b10001, 0b10001, 0b11110, 0b10001, 0b10001, 0b11110}, // B
    };
    static constexpr uint8_t Warning[] = {0, 1, 2, 1};
#endif
    static constexpr bool shown(uint32_t mode) { return mode < RunModeCount; } // No glyph for the HSI fallback.
    static constexpr bool ink(uint32_t mode, int x, int y) {
        return shown(mode) && x >= 0 && x < Width && y >= 0 && y < Height && (Rows[mode][y] >> (Width - 1 - x)) & 1U;
    }
    // Warning 0, L, in the bar's neutral (secondary) ink; the clocks above it in warning inks of their
    // own: 1 amber and 2, beyond the data sheet on STM32, red; deep on a light bar (WCAG >= 4.5 on #f8fafc), bright on a dark one.
    static constexpr uint32_t WarningDark[2] = {0xfbbf24, 0xf87171}, WarningLight[2] = {0xb45309, 0xb91c1c};
    static uint32_t color(uint32_t mode, uint32_t background, uint32_t neutral) {
        if (!shown(mode) || !Warning[mode]) return neutral;
        const auto &colors = ColorContrast::light(background) ? WarningLight : WarningDark;
        return colors[Warning[mode] - 1];
    }
};
static_assert(RunModeCount == sizeof ProfileGlyph::Letters && RunModeCount == sizeof ProfileGlyph::Warning &&
              RunModeCount == sizeof ProfileGlyph::Rows / sizeof ProfileGlyph::Rows[0]);
} // namespace openosc::ui
