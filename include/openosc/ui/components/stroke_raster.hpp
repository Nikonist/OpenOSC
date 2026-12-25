#pragma once
#include <cstdint>

namespace openosc::ui {
// Round-ended strokes drawn into an A8 bitmap. A pixel keeps the strongest alpha of the strokes over it,
// so strokes that meet or cross do not add up. Coordinates are pixel centres.
class StrokeRaster {
public:
    struct Point { float x, y; };
    static constexpr float MaximumRadius = 3.5f, Glow = 3; // A pen's largest core radius; its glow beyond the core.
    StrokeRaster(uint8_t *pixels, unsigned stride, int width, int height)
        : pixels_(pixels), stride_(stride), width_(width), height_(height) {}
    void lit(float radius);   // An opaque core of this radius with a two-step glow around it.
    void unlit(float radius); // A faint core alone.
    void line(Point a, Point b);
    void arc(Point centre, Point radii, float from, float to); // Degrees; clockwise on the screen from +x.
    void curve(const Point (&control)[4]);                     // A cubic Bezier curve.

private:
    static constexpr int Steps = 4; // Alpha entries per unit of squared distance.
    static constexpr float MaximumReach = MaximumRadius + Glow + .5f;
    static constexpr float SegmentLength = 5; // An arc's chords: within 0.2 px of the smallest digit's bowls.
    void chord(Point a, Point b, float before, float after);
    template<class Alpha> void pen(float reach, Alpha alpha);
    uint8_t *pixels_;
    unsigned stride_;
    int width_, height_;
    float reach_ = 0; // Beyond this distance from a stroke's centre line nothing is drawn.
    uint8_t alpha_[unsigned(MaximumReach * MaximumReach * Steps) + 2]{};
};
} // namespace openosc::ui
