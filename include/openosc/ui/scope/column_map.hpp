#pragma once
#include "openosc/ui/scope/viewport.hpp"
#include <algorithm>
#include <cmath>

namespace openosc::plot {
// The part of a record that a trace's columns were projected for. No span: they are of no time window.
struct DrawnWindow {
    int64_t startQ16 = 0;
    uint64_t spanQ16 = 0;
    // The record position that reads 0 s, in any window of this record: the trigger's crossing, an untriggered
    // record's pretrigger point, or its first point. In Roll, the newest point (Viewport::rollZero).
    int64_t zeroQ16 = 0;
};
// Where those columns lie in the window on show, which may have moved or changed its time/div since
// (Model::previewWindow): several columns share one place when it is longer, and spread when it is
// shorter. The columns themselves stay as projected, so any number of steps and back loses nothing.
class ColumnMap {
public:
    ColumnMap() = default; // Every column at its own place.
    ColumnMap(const DrawnWindow &drawn, const Viewport &shown)
        : moved_(drawn.spanQ16 && shown.spanQ16 && (drawn.spanQ16 != shown.spanQ16 || drawn.startQ16 != shown.startQ16)) {
        if (!moved_) return;
        const double columns = (shown.width - 1) / double(shown.spanQ16);
        first_ = float(double(drawn.startQ16 - shown.startQ16) * columns);
        step_ = float(double(drawn.spanQ16) / double(shown.spanQ16));
    }
    bool moved() const { return moved_; }
    int operator()(unsigned column) const {
        return moved_ ? int(std::lround(std::clamp(first_ + step_ * float(column), -4096.f, 4096.f))) : int(column);
    }

private:
    float first_ = 0, step_ = 1;
    bool moved_ = false;
};
} // namespace openosc::plot
