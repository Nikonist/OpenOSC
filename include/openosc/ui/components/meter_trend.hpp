#pragma once
#include "openosc/ui/components/elements.hpp"
#include "openosc/measurement/dmm/session.hpp"
#include "openosc/ui/components/meter_style.hpp"

namespace openosc::ui {
// The DMM's live trend (display 2): the plot across the measurements block, its time axis under it
// (the span on the left, the grid's steps in the middle, Now on the right), the scale's maximum and
// minimum over its top and bottom left corners. The window is History's fixed span ending now: the
// curve enters at the right and fills it. The time grid is in round steps (2 s .. 10 min a division);
// the value scale runs exactly from the window's lowest to its highest reading (the labels' values),
// its lines on round values (1, 2 or 5 x 10^n of the unit as shown) between them.
class MeterTrend {
public:
    void create(lv_obj_t *parent, const Theme &theme);
    void visible(bool value) { lv_obj_set_hidden(plot_, !value); }
    void palette(const MeterLook &look); // Plot in Background, curve in Bar, grid in the base line colour.
    void update(const dmm::History *history, uint64_t nowUs, Quantity quantity, double reference, bool relative,
                bool peerRelative = false, const char *temperatureUnit = "degC", const dmm::TrendArchive *archive = nullptr);
    static constexpr int32_t MarkerSize = 3; // The single column's marker (px).
    static constexpr uint8_t NoRow = 255; // A column without readings (rows_).
    // The max and min labels (LabelHeight rows, 1 row inside the plot's top and bottom) and the
    // extrema's dashed lines through their middle: the curve runs between those lines.
    static constexpr int32_t LabelHeight = 14, Inset = 1 + LabelHeight / 2;
    // In the measurements block (no meta row there): the plot, then the axis row, ending BottomGap above the block's end.
    static constexpr int Top = 4, AxisHeight = 13, BottomGap = 6;
    // The axis row from AxisY; the plot reaches AxisOverlap rows into it (above its labels' ink).
    static constexpr int AxisOverlap = 2, AxisY = 79 - Top - AxisHeight - BottomGap; // ScreenLayout::DigitalMeasurements.
    static constexpr int ExtraHeight = 24; // History browsing borrows these rows from the digits.
    static constexpr int PlotHeight = AxisY + AxisOverlap; // 58 rows.
    static void spanText(unsigned seconds, char *output, size_t capacity); // "-10 s", "-2 min", "-1 h".
    // A round value step (1, 2 or 5 x 10^n) for about `divisions` steps over range (> 0).
    static double valueStep(double range, unsigned divisions);
    // The time grid of a span: its divisions (each a round step) and their step in seconds.
    static unsigned timeDivisions(unsigned seconds);
private:
    static void drawPlot(lv_event_t *event);
    void drawCurve(lv_layer_t *layer, const lv_area_t &area) const;
    static int columnX(const lv_area_t &area, unsigned column);
    void grid(double bottom, double top, double step); // The value lines' scale; redrawn on a change.
    void holdMarks(const int16_t *columns, unsigned count); // The HOLD marks' columns; redrawn on a change.
    // The texts, from the LVGL heap: the max and min, the span ("-1 min"), the grid's steps.
    struct Texts { char maximum[24], minimum[24], span[16], end[16], scale[64]; bool empty; };
    void text(char *into, size_t capacity, const char *value); // Redrawn on a change.
    lv_obj_t *plot_ = nullptr;
    Texts *texts_ = nullptr;
    uint8_t *rows_ = nullptr; // Per column: its minimum's and maximum's row; from the LVGL heap (AXI): not in DTCM.
    uint32_t curveColor_ = 0, backgroundColor_ = 0, inkColor_ = 0xffffff;
    double gridBottom_ = 0, gridTop_ = 0, gridStep_ = 0;
    unsigned timeDivisions_ = 6, drawnDivisions_ = 0; // The time lines' divisions (drawPlot), and as last drawn.
    int16_t marks_[dmm::History::MaxMarks] = {};
    unsigned markCount_ = 0;
    uint32_t gridColor_ = 0, zeroColor_ = 0xffffff; // The value lines; the zero line (the time axis labels' muted colour).
};
} // namespace openosc::ui
