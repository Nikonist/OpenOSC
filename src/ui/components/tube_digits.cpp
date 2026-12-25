#include "openosc/ui/components/tube_digits.hpp"
#include "openosc/ui/components/stroke_raster.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace openosc::ui {
namespace {
// A stroke of a glyph on its outline box: x and y in percent of the box, an arc's angles in degrees.
struct Stroke {
    enum Shape : uint8_t { Line, Arc, Curve }; // x0 y0 x1 y1; cx cy rx ry from to; four control points.
    char letter;
    Shape shape;
    int16_t v[8];
};
using S = Stroke;
constexpr Stroke nixie[] = {
    {'0', S::Arc, {50, 50, 45, 50, 0, 360}},
    {'1', S::Line, {26, 20, 54, 0}}, {'1', S::Line, {54, 0, 54, 100}},
    {'2', S::Arc, {50, 26, 43, 26, 175, 370}}, {'2', S::Curve, {92, 31, 86, 61, 15, 68, 7, 100}}, {'2', S::Line, {7, 100, 93, 100}},
    {'3', S::Line, {12, 0, 88, 0}}, {'3', S::Line, {88, 0, 47, 46}}, {'3', S::Arc, {47, 73, 44, 27, -90, 155}},
    {'4', S::Line, {72, 100, 72, 0}}, {'4', S::Line, {72, 0, 7, 66}}, {'4', S::Line, {7, 66, 93, 66}},
    {'5', S::Line, {87, 0, 13, 0}}, {'5', S::Line, {13, 0, 12, 57}}, {'5', S::Arc, {52, 70, 44, 30, -155, 145}},
    {'6', S::Arc, {50, 73, 44, 27, 0, 360}}, {'6', S::Curve, {6, 73, 6, 24, 32, 2, 72, 0}},
    {'7', S::Line, {8, 0, 92, 0}}, {'7', S::Line, {92, 0, 34, 100}},
    {'8', S::Arc, {50, 23, 38, 23, 0, 360}}, {'8', S::Arc, {50, 73, 44, 27, 0, 360}},
    {'9', S::Arc, {50, 27, 44, 27, 0, 360}}, {'9', S::Curve, {94, 27, 94, 76, 68, 98, 28, 100}},
    // OL is one tube's monogram, as on an NL-5448: the O does not advance and the L stands on its centre.
    {'O', S::Arc, {50, 40, 45, 40, 0, 360}},
    {'L', S::Line, {62, 40, 62, 100}}, {'L', S::Line, {62, 100, 102, 100}},
    {'-', S::Line, {0, 50, 100, 50}},
    {'+', S::Line, {0, 50, 100, 50}}, {'+', S::Line, {50, 35, 50, 65}},
    {'~', S::Curve, {0, 50, 18, 39, 32, 39, 50, 50}}, {'~', S::Curve, {50, 50, 68, 61, 82, 61, 100, 50}}};
// Segments A to G. The middle bar stands above the centre.
constexpr int Middle = 45;
constexpr Stroke segments[] = {
    {0, S::Line, {0, 0, 100, 0}}, {0, S::Line, {100, 0, 100, Middle}}, {0, S::Line, {100, Middle, 100, 100}}, {0, S::Line, {0, 100, 100, 100}},
    {0, S::Line, {0, Middle, 0, 100}}, {0, S::Line, {0, 0, 0, Middle}}, {0, S::Line, {0, Middle, 100, Middle}}};
constexpr uint8_t litSegments[] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f}; // 0..9
constexpr uint8_t LitO = 0x3f, LitL = 0x38, LitMinus = 0x40;

// One size of a face. The outline box holds the strokes' centre lines: its top is the first row, its
// left the glyph's `left`; the top edge is `slant` pixels right of the bottom one.
struct Size {
    bool segments;
    float radius;        // Half the stroke.
    uint8_t width, height, slant, advance, left;
    uint8_t arm, signAdvance, signLeft; // The sign's box width and place.
    uint8_t point;       // The decimal point's centre in its PointAdvance.
};
constexpr int PointAdvance = 12, Margin = 6, PointMargin = Margin + 1; // Room for the glow around the strokes.
constexpr float PointGrowth = 1; // The point's radius over the stroke's.
constexpr int CoreRows = 2;      // Of a stroke below its centre line, for either stroke width.
constexpr int GlowRows = 3;      // A line's rows above and below the digits.
constexpr Size PanaplexLargeSize{true, 2.5f, 38, 63, 7, 51, 3, 18, 27, 1, 3}, PanaplexSmallSize{true, 2, 31, 48, 5, 42, 2, 14, 22, 1, 3},
               NixieLargeSize{false, 2.5f, 42, 63, 0, 51, 4, 19, 27, 4, 6}, NixieSmallSize{false, 2.5f, 34, 47, 0, 42, 4, 15, 22, 3, 6};
constexpr uint32_t MinusSign = 0x2212;
bool sign(char c) { return c == '-' || c == '+' || c == '~'; }
bool drawn(const Size &size, uint32_t letter) {
    if (letter < 0x20 || letter > 0x7e) return false;
    const char c = char(letter);
    if (c == '.' || c == ' ' || c == '-' || c == 'O' || c == 'L' || (c >= '0' && c <= '9')) return true;
    return !size.segments && sign(c);
}
const Size &sizeOf(const lv_font_t *font) { return *static_cast<const Size *>(font->dsc); }
bool describe(const lv_font_t *font, lv_font_glyph_dsc_t *glyph, uint32_t letter, uint32_t) {
    const auto &size = sizeOf(font);
    if (letter == MinusSign) letter = '-';
    if (!drawn(size, letter)) return false;
    const char c = char(letter);
    glyph->gid.index = letter;
    glyph->format = LV_FONT_GLYPH_FORMAT_A8;
    if (c == ' ') { glyph->adv_w = size.advance / 2; return true; } // No box: nothing is drawn.
    glyph->box_h = uint16_t(size.height + 2 * Margin + 1);
    glyph->ofs_y = CoreRows - Margin;
    if (c == '.') {
        glyph->adv_w = PointAdvance; glyph->box_w = 2 * PointMargin + 1; glyph->ofs_x = int16_t(size.point - PointMargin);
        return true;
    }
    const bool narrow = sign(c);
    glyph->adv_w = narrow ? size.signAdvance : !size.segments && c == 'O' ? 0 : size.advance;
    glyph->box_w = uint16_t((narrow ? size.arm : size.width) + size.slant + 2 * Margin + 1);
    glyph->ofs_x = int16_t((narrow ? size.signLeft : size.left) - Margin);
    return true;
}
class Outline {
public:
    Outline(const Size &size, StrokeRaster &raster, int width)
        : size_(size), raster_(raster), width_(float(width)), phase_(size.radius == std::floor(size.radius) ? .5f : 0) {}
    void draw(const Stroke &s) const {
        const auto &v = s.v;
        if (s.shape == Stroke::Line) return line(at(v[0], v[1]), at(v[2], v[3]));
        if (s.shape == Stroke::Arc)
            return raster_.arc(at(v[0], v[1]), {v[2] * width_ / 100, v[3] * float(size_.height) / 100}, v[4], v[5]);
        raster_.curve({at(v[0], v[1]), at(v[2], v[3]), at(v[4], v[5]), at(v[6], v[7])});
    }

private:
    using Point = StrokeRaster::Point;
    Point at(int x, int y) const {
        return {Margin + phase_ + (x * width_ + (100 - y) * float(size_.slant)) / 100, Margin + phase_ + y * float(size_.height) / 100};
    }
    // Upright and level lines on whole pixels keep both edges sharp.
    float whole(float v) const { return std::round(v - phase_) + phase_; }
    void line(Point a, Point b) const {
        if (a.x == b.x) a.x = b.x = whole(a.x);
        if (a.y == b.y) a.y = b.y = whole(a.y);
        raster_.line(a, b);
    }
    const Size &size_;
    StrokeRaster &raster_;
    float width_, phase_; // phase_: an even stroke's centre line runs between two pixels.
};
void drawSegments(const Size &size, StrokeRaster &raster, const Outline &outline, char c) {
    const uint8_t lit = c == '-' ? LitMinus : c == 'O' ? LitO : c == 'L' ? LitL : litSegments[c - '0'];
    const auto draw = [&](unsigned mask) {
        for (unsigned i = 0; i < sizeof segments / sizeof *segments; ++i) if (mask >> i & 1) outline.draw(segments[i]);
    };
    if (c != '-') { raster.unlit(size.radius); draw(~unsigned(lit)); }
    raster.lit(size.radius);
    draw(lit);
}
const void *render(lv_font_glyph_dsc_t *glyph, lv_draw_buf_t *buffer) {
    if (!buffer) return nullptr;
    const auto &size = sizeOf(glyph->resolved_font);
    const char c = char(glyph->gid.index);
    const unsigned stride = buffer->header.stride;
    std::memset(buffer->data, 0, size_t(stride) * glyph->box_h);
    StrokeRaster raster(buffer->data, stride, glyph->box_w, glyph->box_h);
    if (c == '.') { // Its bottom on the digits' bottom.
        const StrokeRaster::Point centre{float(PointMargin), float(Margin + size.height + CoreRows) + .5f - size.radius - PointGrowth};
        raster.lit(size.radius + PointGrowth);
        raster.line(centre, centre);
    } else {
        const Outline outline(size, raster, sign(c) ? size.arm : size.width);
        if (size.segments) drawSegments(size, raster, outline, c);
        else {
            raster.lit(size.radius);
            for (const auto &stroke : nixie) if (stroke.letter == c) outline.draw(stroke);
        }
    }
    lv_draw_buf_flush_cache(buffer, nullptr);
    return buffer;
}
constexpr lv_font_t font(const Size &size) {
    lv_font_t f{};
    f.dsc = &size;
    f.get_glyph_dsc = describe;
    f.get_glyph_bitmap = render;
    f.line_height = size.height + 2 * CoreRows + 1 + 2 * GlowRows;
    f.base_line = GlowRows;
    f.subpx = LV_FONT_SUBPX_NONE;
    f.kerning = LV_FONT_KERNING_NONE;
    return f;
}
} // namespace
constexpr lv_font_t TubeDigits::PanaplexLarge = font(PanaplexLargeSize), TubeDigits::PanaplexSmall = font(PanaplexSmallSize),
                    TubeDigits::NixieLarge = font(NixieLargeSize), TubeDigits::NixieSmall = font(NixieSmallSize);
} // namespace openosc::ui
