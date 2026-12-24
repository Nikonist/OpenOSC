#include "openosc/ui/scope/mask_test.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace openosc::plot {
namespace {
// The lowest and highest of a column's points (rows), false when it has none.
bool extent(const Column &c, int &low, int &high) {
    low = INT32_MAX; high = INT32_MIN;
    for (const int16_t y : {c.first, c.a, c.b, c.last})
        if (y != Missing) { low = std::min<int>(low, y); high = std::max<int>(high, y); }
    return low <= high;
}
int16_t clampRow(long value) { return int16_t(std::clamp<long>(value, -30000, 30000)); }
} // namespace

uint32_t ScopeQcSettings::step125(uint32_t value, int direction, uint32_t minimum, uint32_t maximum, bool all) {
    // 1, 2, 5, 10, 20, 50 ... (with all: 1, 2, 4, 5, 10, 20, 25, 40, 50 ...): the next above `value`, or
    // the last below it; 0 only where minimum is 0.
    static constexpr unsigned Steps125[] = {10, 20, 50}, StepsAll[] = {10, 20, 25, 40, 50}; // In tenths of the decade.
    const unsigned *steps = all ? StepsAll : Steps125;
    const unsigned count = all ? 5 : 3;
    uint64_t previous = minimum;
    for (uint64_t decade = 1; decade <= maximum; decade *= 10)
        for (unsigned i = 0; i < count; ++i) {
            if ((decade * steps[i]) % 10) continue; // 2.5 of a unit: not a whole one.
            const uint64_t v = decade * steps[i] / 10;
            if (v > maximum) return direction > 0 ? maximum : uint32_t(std::min<uint64_t>(previous, maximum));
            if (direction > 0 && v > value) return uint32_t(std::max<uint64_t>(v, minimum));
            if (direction <= 0 && v >= value) return uint32_t(std::min<uint64_t>(previous, maximum));
            if (v >= minimum) previous = v;
        }
    return direction > 0 ? maximum : uint32_t(std::min<uint64_t>(previous, maximum));
}

bool maskTolerance(const ScopeQcSettings &s, const MaskGeometry &g, int span, int &rows, int &columns) {
    rows = columns = 0;
    if (!g.width || !g.height || !g.divisions) return false;
    const double rowsPerDivision = double(g.height) / g.divisions, columnsPerDivision = double(g.width) / 10;
    using T = ScopeQcSettings::Tolerance;
    switch (s.tolerance) {
    case T::Divisions:
        rows = int(std::lround(rowsPerDivision * ScopeQcSettings::DivisionTenthsV[s.divisionV % 5] / 10));
        columns = int(std::lround(columnsPerDivision * ScopeQcSettings::DivisionTenthsH[s.divisionH % 5] / 10));
        break;
    case T::Percent:
        rows = int(std::lround(double(std::max(span, 0)) * ScopeQcSettings::PercentV[s.percentV % 5] / 100));
        columns = int(std::lround(double(g.width) * ScopeQcSettings::PercentH[s.percentH % 5] / 100));
        break;
    case T::Values:
        if (!(g.voltsPerRow > 0) || !(g.secondsPerColumn > 0)) return false;
        rows = int(std::lround(s.millivolts / 1000.0 / g.voltsPerRow));
        columns = int(std::lround(s.nanoseconds * 1e-9 / g.secondsPerColumn));
        break;
    }
    rows = std::clamp(rows, 1, int(g.height)); // At least a row: a trace on the reference itself passes.
    columns = std::clamp(columns, 0, int(g.width));
    return true;
}

int MaskTest::span(const Trace &reference, unsigned width) {
    int top = INT32_MAX, bottom = INT32_MIN;
    for (unsigned x = 0; x < std::min<unsigned>(width, MaximumWidth); ++x) {
        int low, high;
        if (extent(reference.columns[x], low, high)) { top = std::min(top, low); bottom = std::max(bottom, high); }
    }
    return top <= bottom ? bottom - top : 0;
}

bool MaskTest::build(const Trace &reference, int offset, unsigned width, int rows, int columns) {
    built_ = false;
    marks(false);
    width_ = uint16_t(std::min<unsigned>(width, MaximumWidth));
    if (!reference.enabled || !width_) return false;
    // Each column's extent, then the widest over +-columns, then +-rows.
    int16_t top[MaximumWidth], bottom[MaximumWidth];
    bool any = false;
    for (unsigned x = 0; x < width_; ++x) {
        int low, high;
        if (extent(reference.columns[x], low, high)) { top[x] = clampRow(low + offset); bottom[x] = clampRow(high + offset); any = true; }
        else top[x] = bottom[x] = None;
    }
    if (!any) return false;
    columns = std::max(columns, 0);
    for (unsigned x = 0; x < width_; ++x) {
        int low = INT32_MAX, high = INT32_MIN;
        const unsigned from = x > unsigned(columns) ? x - columns : 0, to = std::min<unsigned>(width_ - 1, x + columns);
        for (unsigned i = from; i <= to; ++i)
            if (top[i] != None) { low = std::min<int>(low, top[i]); high = std::max<int>(high, bottom[i]); }
        if (low > high) { low_[x] = high_[x] = None; continue; }
        low_[x] = clampRow(long(low) - rows);
        high_[x] = clampRow(long(high) + rows);
    }
    built_ = true;
    return true;
}

MaskTest::Result MaskTest::check(const Trace &trace, int offset, unsigned width) {
    Result r;
    if (!built_ || !trace.enabled) return r;
    r.checked = true;
    marks(false);
    for (unsigned x = 0; x < std::min<unsigned>(width, width_); ++x) {
        int low, high;
        if (low_[x] == None || !extent(trace.columns[x], low, high)) continue;
        if (low + offset < low_[x] || high + offset > high_[x]) {
            if (r.first == None) r.first = int16_t(x);
            ++r.outside;
            marks_[x >> 3] |= uint8_t(1u << (x & 7));
        } else {
            const int room = std::min(low + offset - low_[x], high_[x] - (high + offset));
            if (r.margin == None || room < r.margin) r.margin = int16_t(room);
        }
    }
    r.pass = !r.outside;
    if (r.outside) r.margin = 0;
    return r;
}

void CsvReference::begin(unsigned channel, const MaskGeometry &geometry) {
    geometry_ = geometry;
    channel_ = channel & 1;
    for (auto &c : columns_) c = Column{};
    rate_ = 0; trigger_ = 0; points_ = onScreen_ = rows_ = 0;
    header_ = rateKnown_ = false;
    issue_ = Issue::None;
}

void CsvReference::feedLine(const char *line, size_t length) {
    if (!length) return;
    char text[160];
    length = std::min(length, sizeof text - 1);
    std::memcpy(text, line, length);
    text[length] = 0;
    if (text[0] == '#') {
        if (!std::strncmp(text, "# OpenOSC CSV", 13)) header_ = true;
        if (const char *p = std::strstr(text, "sample_rate=")) {
            char *end = nullptr;
            const double n = std::strtod(p + 12, &end), d = end && *end == '/' ? std::strtod(end + 1, nullptr) : 1;
            if (n > 0 && d > 0) { rate_ = n / d; rateKnown_ = true; }
        }
        if (const char *p = std::strstr(text, "trigger_index=")) trigger_ = uint32_t(std::strtoul(p + 14, nullptr, 10));
        return;
    }
    if (!header_ || !rateKnown_ || text[0] < '0' || text[0] > '9') return; // The column names, or not ours.
    // index,time_seconds,ch1_code,ch2_code,ch1_volts,ch2_volts
    const char *field[6]{};
    unsigned n = 0;
    field[n++] = text;
    for (char *p = text; *p && n < 6; ++p)
        if (*p == ',') { *p = 0; field[n++] = p + 1; }
    if (n < 6) return;
    ++rows_;
    const char *volts = field[4 + channel_];
    if (!*volts || *volts == '\r') return; // Uncalibrated: no volts.
    const double index = std::strtod(field[0], nullptr), value = std::strtod(volts, nullptr);
    ++points_;
    if (!(geometry_.secondsPerColumn > 0) || !(geometry_.voltsPerRow > 0)) return;
    const double seconds = (index - double(trigger_)) / rate_;
    const long x = std::lround(geometry_.triggerX + seconds / geometry_.secondsPerColumn);
    if (x < 0 || x >= long(std::min<unsigned>(geometry_.width, MaximumWidth))) return;
    const int16_t y = clampRow(std::lround(geometry_.zeroRow - value / geometry_.voltsPerRow));
    auto &c = columns_[x];
    if (c.first == Missing) c.first = c.a = c.b = y;
    c.a = std::min(c.a, y); c.b = std::max(c.b, y);
    c.last = y;
    ++onScreen_;
}

bool CsvReference::finish(Trace &trace) {
    if (!header_ || !rateKnown_) { issue_ = Issue::NotScopeCsv; return false; }
    if (!points_) { issue_ = rows_ ? Issue::NoVolts : Issue::NotScopeCsv; return false; }
    if (!onScreen_) { issue_ = Issue::OffScreen; return false; }
    // Columns between two samples (a slow record on a fast view) join their neighbours.
    const unsigned width = std::min<unsigned>(geometry_.width, MaximumWidth);
    int previous = -1;
    for (unsigned x = 0; x < width; ++x) {
        if (columns_[x].first == Missing) continue;
        if (previous >= 0 && int(x) - previous > 1) {
            const auto &a = columns_[previous], &b = columns_[x];
            for (unsigned i = previous + 1; i < x; ++i) {
                const int16_t y = int16_t(a.last + (b.first - a.last) * int(i - previous) / int(x - previous));
                columns_[i] = {y, y, y, y};
            }
        }
        previous = int(x);
    }
    trace = Trace{};
    std::memcpy(trace.columns, columns_, sizeof columns_);
    trace.zero = int16_t(geometry_.zeroRow);
    trace.enabled = true;
    trace.sparsePoints = false;
    return true;
}
} // namespace openosc::plot
