// Verify the actual LVGL RLE decoder against fingerprints of the original
// uncompressed 4-bpp pixels and metrics (before the fonts were repacked).
#include "openosc/ui/fonts.hpp"
#include "lvgl.h"
#include <cstdint>
#include <unity.h>

namespace {
struct Face { const char *name; const lv_font_t *font; uint64_t expected; };
const Face faces[] = {
    {"ui_24", &openosc_ui_24, UINT64_C(0x0c6f892b8efb995b)},
    {"mono_24", &openosc_mono_24, UINT64_C(0xdacee688989f1c03)},
    {"numeric_32", &openosc_numeric_32, UINT64_C(0xfb28c4be137ff80c)},
    {"numeric_40", &openosc_numeric_40, UINT64_C(0x126c87b32bdaf8a6)},
    {"ibm_52", &openosc_ibm_52, UINT64_C(0x78497a617b1ef0d3)},
    {"ibm_64", &openosc_ibm_64, UINT64_C(0x8fb9212c352698d2)},
    {"ibm_72", &openosc_ibm_72, UINT64_C(0xbf78ebc8d417b5cb)},
    {"ibm_80", &openosc_ibm_80, UINT64_C(0xd559ad268724f6fb)},
    {"numeric_56", &openosc_numeric_56, UINT64_C(0x0d42f4a8b3a0f605)},
    {"mono_64", &openosc_mono_64, UINT64_C(0x1f93e96f79d6656d)},
    {"mono_72", &openosc_mono_72, UINT64_C(0xddddd3dbae964b1b)},
    {"mono_80", &openosc_mono_80, UINT64_C(0x68815203711b467c)},
    {"segment_52", &openosc_segment_52, UINT64_C(0x7c57485e72b5afa5)},
    {"segment_64", &openosc_segment_64, UINT64_C(0xb30468c6e59d95d3)},
    {"segment_72", &openosc_segment_72, UINT64_C(0xd1d662e26a5c8ac6)},
    {"segment_80", &openosc_segment_80, UINT64_C(0x08a731d7721f432f)},
};
const uint32_t characters[] = {32, 43, 44, 45, 46, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 76, 79, 0x2212};
void byte(uint64_t &hash, uint8_t value) { hash = (hash ^ value) * UINT64_C(1099511628211); }
void word(uint64_t &hash, int value) { uint16_t v=uint16_t(value); byte(hash,uint8_t(v)); byte(hash,uint8_t(v >> 8)); }
}
void setUp() {}
void tearDown() {}
void test_dmm_pixels_and_metrics() {
    for (const auto &face : faces) {
        uint64_t hash=UINT64_C(14695981039346656037);
        for (const uint32_t c : characters) {
            lv_font_glyph_dsc_t glyph{};
            TEST_ASSERT_TRUE_MESSAGE(lv_font_get_glyph_dsc(face.font, &glyph, c, 0), face.name);
            word(hash,glyph.adv_w); word(hash,glyph.box_w); word(hash,glyph.box_h);
            word(hash,glyph.ofs_x); word(hash,glyph.ofs_y);
            if (!glyph.box_w || !glyph.box_h) continue;
            lv_draw_buf_t *buffer=lv_draw_buf_create(glyph.box_w, glyph.box_h, LV_COLOR_FORMAT_A8, 0);
            TEST_ASSERT_NOT_NULL(buffer);
            TEST_ASSERT_NOT_NULL(lv_font_get_glyph_bitmap(&glyph,buffer));
            for (unsigned y=0; y<glyph.box_h; ++y)
                for (unsigned x=0; x<glyph.box_w; ++x) byte(hash,buffer->data[y*buffer->header.stride+x]);
            lv_draw_buf_destroy(buffer);
        }
        TEST_ASSERT_EQUAL_HEX64_MESSAGE(face.expected, hash, face.name);
    }
}
int main() { lv_init(); UNITY_BEGIN(); RUN_TEST(test_dmm_pixels_and_metrics); return UNITY_END(); }
