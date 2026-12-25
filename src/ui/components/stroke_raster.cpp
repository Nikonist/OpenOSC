#include "openosc/ui/components/stroke_raster.hpp"
#include <algorithm>
#include <cmath>

namespace openosc::ui {
namespace {
constexpr float Degree = 3.14159265f / 180;
constexpr float InnerGlow = 1; // The brighter step's width; the fainter one reaches StrokeRaster::Glow.
constexpr float InnerAlpha = 255 * .55f, OuterAlpha = 255 * .22f, UnlitAlpha = 255 * .10f;
constexpr float Overlap = 2;   // Of an arc's chord over the next one: closes the wedge outside a joint at any reach.
constexpr float Level = 1e-4f; // The least slope a bound is divided by.
// The x of a row where low <= x * slope + (the row's term) <= high.
struct Bounds {
    float middle, half, step; // The middle moves by `step` with each row.
    Bounds(float slope, float low, float high, float term, float termStep) {
        const float per = 1 / std::copysign(std::fmax(std::fabs(slope), Level), slope);
        middle = ((low + high) / 2 - term) * per;
        half = std::fabs((high - low) / 2 * per);
        step = -termStep * per;
    }
};
float coverage(float radius, float distance) { return std::fmin(std::fmax(radius + .5f - distance, 0.f), 1.f); }
} // namespace
template<class Alpha> void StrokeRaster::pen(float reach, Alpha alpha) {
    reach_ = std::min(reach, MaximumReach);
    const unsigned last = unsigned(reach_ * reach_ * Steps);
    for (unsigned i = 0; i < last; ++i) alpha_[i] = uint8_t(alpha(std::sqrt(float(i) / Steps)) + .5f);
    alpha_[last] = 0; // Every farther pixel's.
}
void StrokeRaster::lit(float radius) {
    pen(radius + Glow + .5f, [radius](float d) {
        return std::fmax(255 * coverage(radius, d), std::fmax(InnerAlpha * coverage(radius + InnerGlow, d), OuterAlpha * coverage(radius + Glow, d)));
    });
}
void StrokeRaster::unlit(float radius) {
    pen(radius + .5f, [radius](float d) { return UnlitAlpha * coverage(radius, d); });
}
void StrokeRaster::line(Point a, Point b) { chord(a, b, reach_, reach_); }
// Visits only the chord's own strip, which goes on for `before` and `after` past its ends. A pixel is `along`
// the chord from its start and `across` from its line.
void StrokeRaster::chord(Point a, Point b, float before, float after) {
    const float dx = b.x - a.x, dy = b.y - a.y, length = std::sqrt(dx * dx + dy * dy);
    const float ux = length > 0 ? dx / length : 1, uy = length > 0 ? dy / length : 0; // A dot: any direction.
    const float first = -before * uy, last = (length + after) * uy, side = reach_ * std::fabs(ux);
    const int top = std::max(0, int(std::ceil(a.y + std::fmin(first, last) - side)));
    const int bottom = std::min(height_ - 1, int(std::floor(a.y + std::fmax(first, last) + side)));
    float rise = (float(top) - a.y) * uy, drop = (float(top) - a.y) * ux; // The row's part of `along` and of `across`.
    Bounds ends(ux, -before, length + after, rise, uy), sides(uy, -reach_, reach_, -drop, -ux);
    const float farthest = reach_ * reach_;
    const uint8_t *const alpha = alpha_;
    auto *row = pixels_ + unsigned(top) * stride_;
    for (int y = top; y <= bottom; ++y, row += stride_, rise += uy, drop += ux, ends.middle += ends.step, sides.middle += sides.step) {
        const float left = std::fmax(-a.x, std::fmax(ends.middle - ends.half, sides.middle - sides.half));
        const float right = std::fmin(float(width_ - 1) - a.x, std::fmin(ends.middle + ends.half, sides.middle + sides.half));
        const int x1 = int(std::ceil(a.x + left)), x2 = int(std::floor(a.x + right));
        float along = (float(x1) - a.x) * ux + rise, across = (float(x1) - a.x) * uy - drop;
        for (int x = x1; x <= x2; ++x, along += ux, across += uy) {
            const float past = along - std::fmin(std::fmax(along, 0.f), length);
            const auto value = alpha[unsigned(std::fmin(across * across + past * past, farthest) * Steps)];
            if (value > row[x]) row[x] = value;
        }
    }
}
void StrokeRaster::arc(Point centre, Point radii, float from, float to) {
    const float span = (to - from) * Degree;
    const int chords = std::max(1, int(std::ceil(std::fabs(span) * std::max(radii.x, radii.y) / SegmentLength)));
    const float stepCos = std::cos(span / chords), stepSin = std::sin(span / chords);
    float c = std::cos(from * Degree), s = std::sin(from * Degree);
    Point last{centre.x + radii.x * c, centre.y + radii.y * s};
    for (int i = 1; i <= chords; ++i) {
        const float next = c * stepCos - s * stepSin;
        s = s * stepCos + c * stepSin;
        c = next;
        const Point point{centre.x + radii.x * c, centre.y + radii.y * s};
        chord(last, point, i == 1 ? reach_ : 0, i == chords ? reach_ : Overlap);
        last = point;
    }
}
void StrokeRaster::curve(const Point (&p)[4]) {
    constexpr int Chords = 12;
    Point last = p[0];
    for (int i = 1; i <= Chords; ++i) {
        const float t = float(i) / Chords, u = 1 - t;
        const float w[] = {u * u * u, 3 * u * u * t, 3 * u * t * t, t * t * t};
        const Point point{w[0] * p[0].x + w[1] * p[1].x + w[2] * p[2].x + w[3] * p[3].x,
                          w[0] * p[0].y + w[1] * p[1].y + w[2] * p[2].y + w[3] * p[3].y};
        chord(last, point, i == 1 ? reach_ : 0, i == Chords ? reach_ : Overlap);
        last = point;
    }
}
} // namespace openosc::ui
