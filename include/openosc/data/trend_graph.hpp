#pragma once
#include "openosc/data/trend_window.hpp"

namespace openosc {
// One plot column of a trend (GitHub #592): what was in force during its time, as a zero-order hold.
// Each row of the record holds its value (or its status) from its own time until the next row; a
// column takes the extrema of every value in force over it, so a step draws as a vertical run and a
// short spike stays visible when zoomed out. Flags tell what else covered it. A column with no flags
// lies outside what is known (before the first row, after the end, or older than the live memory):
// nothing to draw there.
struct TrendBin {
    enum Flag : uint8_t {
        Value = 1,    // An Ok value was in force: minimum..maximum hold.
        Overload = 2, // An OL row was in force.
        Gap = 4,      // A row without a value was in force (no data, no reading, held, other function).
        Sample = 8,   // A row starts in this column: where the record actually has a new sample.
    };
    float minimum = 0, maximum = 0;
    uint16_t samples = 0; // Rows starting in it (saturates).
    uint8_t flags = 0;
    static float narrow(double value);
    static uint8_t flagOf(dmm::LogStatus status);
    bool value() const { return flags & Value; }
};
// Columns over [startUs, endUs) of a record's time (microseconds since its start). No file, no LVGL.
class TrendGraph {
public:
    static constexpr unsigned Columns = dmm::TrendWindow::Columns; // As dmm::TrendNavigator's cursor.
    void begin(uint64_t startUs, uint64_t endUs);
    // A row at `fromUs` in force until `toUs` (toUs == fromUs: a row of unknown length marks its column).
    void hold(uint64_t fromUs, uint64_t toUs, double value, dmm::LogStatus status);
    uint64_t startUs() const { return start_; }
    uint64_t endUs() const { return end_; }
    const TrendBin &column(unsigned index) const { return bins_[index < Columns ? index : Columns - 1]; }
    unsigned columnOf(uint64_t us) const;       // The column holding `us` (clamped to the window).
    uint64_t columnStart(unsigned index) const; // Its first microsecond.
    bool range(float &low, float &high) const;  // The values' envelope; false without any value.

private:
    TrendBin bins_[Columns];
    uint64_t start_ = 0, end_ = 1;
};
} // namespace openosc
