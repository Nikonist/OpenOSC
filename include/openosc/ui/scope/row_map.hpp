#pragma once
#include "openosc/ui/scope/viewport.hpp"
#include <algorithm>
#include <cmath>

namespace openosc::plot {
// Where the rows of a channel's columns lie at the V/div on show, which may have changed since they were
// projected (Model::shownAxis): stretched about the zero line. As ColumnMap, the columns stay as projected.
// The trace's own offset moves the zero line itself.
class RowMap {
public:
    RowMap() = default; // Every row at its own place.
    RowMap(const Axis &drawn, const Axis &shown)
        : zero_(drawn.origin), scaled_(drawn.factor && shown.factor != drawn.factor),
          ratio_(scaled_ ? float(double(shown.factor) / double(drawn.factor)) : 1) {}
    bool scaled() const { return scaled_; }
    int operator()(int row) const {
        return scaled_ ? int(std::lround(std::clamp(zero_ + ratio_ * float(row - zero_), -4096.f, 4096.f))) : row;
    }

private:
    int16_t zero_ = 0;
    bool scaled_ = false;
    float ratio_ = 1;
};
} // namespace openosc::plot
