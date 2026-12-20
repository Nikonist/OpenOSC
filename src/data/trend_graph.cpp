#include "openosc/data/trend_graph.hpp"
#include <cfloat>

namespace openosc {
using dmm::LogStatus;
uint8_t TrendBin::flagOf(LogStatus status) {
    return status == LogStatus::Ok ? TrendBin::Value : status == LogStatus::Overload ? TrendBin::Overload : TrendBin::Gap;
}
float TrendBin::narrow(double value) {
    if (value > FLT_MAX) return FLT_MAX;
    if (value < -FLT_MAX) return -FLT_MAX;
    return float(value);
}

void TrendGraph::begin(uint64_t startUs, uint64_t endUs) {
    start_ = startUs;
    end_ = endUs > startUs ? endUs : startUs + 1;
    for (auto &bin : bins_) bin = TrendBin{};
}
unsigned TrendGraph::columnOf(uint64_t us) const {
    if (us <= start_) return 0;
    if (us >= end_) return Columns - 1;
    return unsigned((us - start_) * Columns / (end_ - start_));
}
uint64_t TrendGraph::columnStart(unsigned index) const {
    return start_ + (end_ - start_) * (index < Columns ? index : Columns) / Columns;
}
void TrendGraph::hold(uint64_t fromUs, uint64_t toUs, double value, LogStatus status) {
    const uint64_t end = toUs > fromUs ? toUs : fromUs + 1; // A row of no length still marks its column.
    if (fromUs >= start_ && fromUs < end_) {
        auto &bin = bins_[columnOf(fromUs)];
        bin.flags |= TrendBin::Sample;
        if (bin.samples < UINT16_MAX) ++bin.samples;
    }
    if (end <= start_ || fromUs >= end_) return;
    const unsigned c0 = columnOf(fromUs > start_ ? fromUs : start_), c1 = columnOf((end < end_ ? end : end_) - 1);
    const uint8_t flag = TrendBin::flagOf(status);
    const float v = TrendBin::narrow(value);
    for (unsigned c = c0; c <= c1; ++c) {
        auto &bin = bins_[c];
        if (flag == TrendBin::Value) {
            if (!bin.value() || v < bin.minimum) bin.minimum = v;
            if (!bin.value() || v > bin.maximum) bin.maximum = v;
        }
        bin.flags |= flag;
    }
}
bool TrendGraph::range(float &low, float &high) const {
    bool any = false;
    for (const auto &bin : bins_) {
        if (!bin.value()) continue;
        if (!any || bin.minimum < low) low = bin.minimum;
        if (!any || bin.maximum > high) high = bin.maximum;
        any = true;
    }
    return any;
}
} // namespace openosc
