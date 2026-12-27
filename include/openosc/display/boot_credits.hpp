#pragma once
#include "openosc/display/display.hpp"
#include <cstdint>

namespace openosc::boot_splash {
// The names as scripts/boot_splash.py stores them: indices of characters, each with one antialiased mask.
struct CreditGlyph {
    uint16_t mask;    // Its first byte in CreditFont::masks.
    uint8_t advance;  // Quarters of a pixel.
    uint8_t top;      // Rows below the top of a slot.
    uint8_t width, height;
};
struct CreditFont {
    const CreditGlyph *glyphs;
    const uint8_t *masks; // Coverage in thirds, row by row, four pixels in a byte from its lowest bits.
    uint16_t ink;
};
template<typename Index>
struct CreditGroup {
    const CreditFont *font;
    const Index *text;
    const uint16_t *starts; // Where each name starts in `text`, then the end of the last one.
    uint16_t origin;        // The pixel where the first slot's text starts, at the top of the slot.
    uint8_t count;
};

constexpr uint32_t scramble(uint32_t word) {
    word ^= word << 13;
    word ^= word >> 17;
    return word ^ (word << 5);
}

// `ink` over an RGB565 `background`: blend() in scripts/boot_splash.py rounds the same way.
constexpr uint16_t blend(uint16_t background, uint16_t ink, unsigned coverage) {
    const auto channel = [=](unsigned shift, unsigned mask) {
        const unsigned a = background >> shift & mask, b = ink >> shift & mask;
        return (a * (3 - coverage) + b * coverage + 1) / 3 << shift;
    };
    return uint16_t(channel(11, 31) | channel(5, 63) | channel(0, 31));
}

// Neighboring characters may cover the same pixel: each one blends with what is already drawn.
template<typename Index>
void drawName(const CreditFont &font, const Index *text, const Index *end, uint16_t *slot) {
    for (unsigned pen = 0; text != end; ++text) {
        const auto &glyph = font.glyphs[*text];
        auto *row = slot + glyph.top * Display::Width + (pen + 2) / 4;
        unsigned at = glyph.mask * 4U;
        for (unsigned y = 0; y < glyph.height; ++y, row += Display::Width)
            for (unsigned x = 0; x < glyph.width; ++x, ++at)
                if (const unsigned coverage = font.masks[at / 4] >> at % 4 * 2 & 3)
                    row[x] = blend(row[x], font.ink, coverage);
        pen += glyph.advance;
    }
}

template<unsigned Slots, typename Index>
void drawCredits(const CreditGroup<Index> &group, uint16_t *frame, uint32_t &seed,
                 unsigned columns, unsigned columnWidth, unsigned rowStride) {
    uint8_t order[Slots];
    for (unsigned i = 0; i < group.count; ++i) order[i] = i;
    for (unsigned slot = 0; slot < group.count; ++slot) {
        // Pick one of the remaining names and replace it with the last one (Fisher–Yates).
        const unsigned remaining = group.count - slot;
        seed = scramble(seed);
        const unsigned pick = (uint64_t(seed) * remaining) >> 32;
        const unsigned name = order[pick];
        order[pick] = order[remaining - 1];
        const unsigned row = slot / columns;
        drawName(*group.font, group.text + group.starts[name], group.text + group.starts[name + 1],
                 frame + group.origin + row * rowStride + (slot % columns) * columnWidth);
    }
}
} // namespace openosc::boot_splash
