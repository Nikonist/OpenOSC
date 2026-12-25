// The Panaplex and Nixie reading faces (GitHub #732): glyphs drawn from strokes at run time.
#include "openosc/ui/components/stroke_raster.hpp"
#include "openosc/ui/components/tube_digits.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <string>
#include <unity.h>
#include <vector>

using openosc::ui::StrokeRaster;
using openosc::ui::TubeDigits;

namespace {
struct Face { const char *name; const lv_font_t *font; int digits; bool nixie; };
const Face faces[] = {{"panaplex large", &TubeDigits::PanaplexLarge, 68, false}, {"panaplex small", &TubeDigits::PanaplexSmall, 52, false},
                      {"nixie large", &TubeDigits::NixieLarge, 68, true}, {"nixie small", &TubeDigits::NixieSmall, 52, true}};
struct Glyph {
    lv_font_glyph_dsc_t dsc{};
    std::vector<uint8_t> pixels; // box_w x box_h, no padding.
    uint8_t at(int x, int y) const { return pixels[size_t(y * dsc.box_w + x)]; }
};
Glyph draw(const Face &face, uint32_t letter) {
    Glyph glyph;
    TEST_ASSERT_TRUE_MESSAGE(lv_font_get_glyph_dsc(face.font, &glyph.dsc, letter, 0), face.name);
    auto *buffer = lv_draw_buf_create(glyph.dsc.box_w, glyph.dsc.box_h, LV_COLOR_FORMAT_A8, 0);
    TEST_ASSERT_NOT_NULL(buffer);
    std::memset(buffer->data, 0xa5, buffer->data_size); // The buffer holds the glyph drawn before.
    TEST_ASSERT_EQUAL_PTR(buffer, lv_font_get_glyph_bitmap(&glyph.dsc, buffer));
    for (int y = 0; y < glyph.dsc.box_h; ++y)
        glyph.pixels.insert(glyph.pixels.end(), buffer->data + y * int(buffer->header.stride), buffer->data + y * int(buffer->header.stride) + glyph.dsc.box_w);
    lv_draw_buf_destroy(buffer);
    return glyph;
}
int width(const Face &face, const char *text) {
    int sum = 0;
    for (const char *p = text; *p; ++p) sum += lv_font_get_glyph_width(face.font, uint32_t(*p), 0);
    return sum;
}
const char digits[] = "0123456789";
} // namespace

void setUp() {}
void tearDown() {}

void test_digits_fill_their_rows_and_keep_their_glow_inside() {
    for (const auto &face : faces) {
        std::vector<std::vector<uint8_t>> seen;
        for (const char *c = digits; *c; ++c) {
            const auto glyph = draw(face, uint32_t(*c));
            const std::string where = std::string(face.name) + " " + *c;
            int top = -1, bottom = -1;
            for (int y = 0; y < glyph.dsc.box_h; ++y)
                for (int x = 0; x < glyph.dsc.box_w; ++x)
                    if (glyph.at(x, y) > 200) { if (top < 0) top = y; bottom = y; }
            TEST_ASSERT_EQUAL_INT_MESSAGE(face.digits, bottom - top + 1, where.c_str());
            // The digits stand on the baseline.
            TEST_ASSERT_EQUAL_INT_MESSAGE(glyph.dsc.box_h + glyph.dsc.ofs_y, bottom + 1, where.c_str());
            for (int y = 0; y < glyph.dsc.box_h; ++y) // The glow ends inside the box (1: a float's rounding).
                for (int x = 0; x < glyph.dsc.box_w; ++x)
                    if (!x || !y || x == glyph.dsc.box_w - 1 || y == glyph.dsc.box_h - 1) TEST_ASSERT_LESS_OR_EQUAL_UINT8_MESSAGE(1, glyph.at(x, y), where.c_str());
            for (const auto &other : seen) TEST_ASSERT_TRUE_MESSAGE(other != glyph.pixels, where.c_str());
            seen.push_back(glyph.pixels);
        }
    }
}

// A digit change moves nothing, and an indicator takes the minus's place.
void test_columns_are_fixed() {
    for (const auto &face : faces) {
        for (const char *c = digits; *c; ++c)
            TEST_ASSERT_EQUAL_INT_MESSAGE(lv_font_get_glyph_width(face.font, '0', 0), lv_font_get_glyph_width(face.font, uint32_t(*c), 0), face.name);
        TEST_ASSERT_EQUAL_MESSAGE(face.nixie, TubeDigits::hasMarks(face.font), face.name);
        lv_font_glyph_dsc_t glyph;
        for (char mark : {'+', '~'}) {
            TEST_ASSERT_EQUAL_MESSAGE(face.nixie, lv_font_get_glyph_dsc(face.font, &glyph, uint32_t(mark), 0), face.name);
            if (face.nixie) TEST_ASSERT_EQUAL_INT_MESSAGE(lv_font_get_glyph_width(face.font, '-', 0), lv_font_get_glyph_width(face.font, uint32_t(mark), 0), face.name);
        }
        for (uint32_t other : {uint32_t('A'), uint32_t('E'), uint32_t(0x416), uint32_t(0x7f)})
            TEST_ASSERT_FALSE_MESSAGE(lv_font_get_glyph_dsc(face.font, &glyph, other, 0), face.name); // Another face draws the text.
    }
}

// The DMM's reading box is 296 px. Beside the digits, small ones leave room for the widest unit.
void test_five_digits_fit_the_reading_box() {
    for (const auto &face : faces) TEST_ASSERT_LESS_OR_EQUAL_INT_MESSAGE(face.digits > 60 ? 296 : 250, width(face, "-12.345"), face.name);
}

// Overload: Panaplex spells OL, Nixie draws one tube's monogram.
void test_overload() {
    for (const auto &face : faces) {
        const int digit = lv_font_get_glyph_width(face.font, '0', 0);
        TEST_ASSERT_EQUAL_INT_MESSAGE(face.nixie ? digit : 2 * digit, width(face, "OL"), face.name);
    }
}

void test_unlit_segments_are_faint() {
    const Face &panaplex = faces[0], &nixie = faces[2];
    const auto eight = draw(panaplex, '8'), one = draw(panaplex, '1'), minus = draw(panaplex, '-');
    unsigned faint = 0;
    for (int y = 0; y < one.dsc.box_h; ++y)
        for (int x = 0; x < one.dsc.box_w / 2; ++x) { // The left half: every segment of 1 is on the right.
            const auto alpha = one.at(x, y);
            TEST_ASSERT_LESS_OR_EQUAL_UINT8(26, alpha);
            TEST_ASSERT_TRUE(!alpha || eight.at(x, y) > alpha);
            faint += alpha > 0;
        }
    TEST_ASSERT_GREATER_THAN_UINT(500, faint);
    for (int x = 0; x < minus.dsc.box_w; ++x) TEST_ASSERT_EQUAL_UINT8(0, minus.at(x, 6)); // No unlit frame around the sign.
    TEST_ASSERT_EQUAL_UINT8(0, draw(nixie, '1').at(6, 40)); // A tube shows one numeral.
}

// Strokes over each other keep the brighter pixel, and nothing is written outside the bitmap.
void test_raster() {
    constexpr int W = 24, H = 20, Stride = 28;
    uint8_t pixels[Stride * H + 1] = {};
    StrokeRaster raster(pixels, Stride, W, H);
    raster.lit(2.5f);
    raster.line({-30, 10}, {60, 10});
    raster.line({12, -30}, {12, 60});
    raster.line({12, 10}, {12, 10}); // A dot.
    for (int x = 0; x < W; ++x) {
        TEST_ASSERT_EQUAL_UINT8(255, pixels[8 * Stride + x]); // Five opaque rows, 8 to 12.
        TEST_ASSERT_EQUAL_UINT8(255, pixels[12 * Stride + x]);
    }
    TEST_ASSERT_EQUAL_UINT8(140, pixels[13 * Stride + 1]); // The glow's bright row, then its faint ones.
    TEST_ASSERT_EQUAL_UINT8(56, pixels[14 * Stride + 1]);
    TEST_ASSERT_EQUAL_UINT8(56, pixels[15 * Stride + 1]);
    TEST_ASSERT_EQUAL_UINT8(0, pixels[16 * Stride + 1]);
    for (int y = 0; y < H; ++y) for (int x = W; x < Stride; ++x) TEST_ASSERT_EQUAL_UINT8(0, pixels[y * Stride + x]);
    TEST_ASSERT_EQUAL_UINT8(0, pixels[Stride * H]);
}

// Each pixel's alpha follows its distance from the stroke: whole inside, bounded steps outside.
void test_raster_follows_the_distance() {
    constexpr int Side = 64;
    constexpr float Radius = 2.5f, Table = .27f; // The alpha table's own error in distance.
    for (int degrees = 0; degrees < 360; degrees += 7) {
        const float angle = float(degrees) * 3.14159265f / 180, ux = std::cos(angle), uy = std::sin(angle), length = 20;
        const StrokeRaster::Point a{31.3f, 32.1f}, b{a.x + length * ux, a.y + length * uy};
        uint8_t pixels[Side * Side] = {};
        StrokeRaster raster(pixels, Side, Side, Side);
        raster.lit(Radius);
        raster.line(a, b);
        for (int y = 0; y < Side; ++y)
            for (int x = 0; x < Side; ++x) {
                const float px = float(x) - a.x, py = float(y) - a.y, along = std::clamp(px * ux + py * uy, 0.f, length);
                const float distance = std::hypot(px - along * ux, py - along * uy), beyond = distance - Radius;
                const auto alpha = pixels[y * Side + x];
                const auto where = std::to_string(degrees) + " deg " + std::to_string(x) + "," + std::to_string(y) + " at " + std::to_string(distance);
                if (beyond < -.5f - Table) TEST_ASSERT_EQUAL_UINT8_MESSAGE(255, alpha, where.c_str());
                if (beyond > .5f + Table) TEST_ASSERT_LESS_OR_EQUAL_UINT8_MESSAGE(140, alpha, where.c_str());
                if (beyond > .5f && beyond < StrokeRaster::Glow - .5f - Table) TEST_ASSERT_GREATER_OR_EQUAL_UINT8_MESSAGE(56, alpha, where.c_str());
                if (beyond > StrokeRaster::Glow + .5f + Table) TEST_ASSERT_EQUAL_UINT8_MESSAGE(0, alpha, where.c_str());
            }
    }
}

int main() {
    lv_init();
    UNITY_BEGIN();
    RUN_TEST(test_digits_fill_their_rows_and_keep_their_glow_inside);
    RUN_TEST(test_columns_are_fixed);
    RUN_TEST(test_five_digits_fit_the_reading_box);
    RUN_TEST(test_overload);
    RUN_TEST(test_unlit_segments_are_faint);
    RUN_TEST(test_raster);
    RUN_TEST(test_raster_follows_the_distance);
    return UNITY_END();
}
