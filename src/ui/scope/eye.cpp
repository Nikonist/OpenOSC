// The eye diagram's fold and statistics (include/openosc/ui/scope/eye.hpp, docs/EYE_DIAGRAM.md).
//
// One record, in three reads of its samples:
//  1. levels: a histogram of the data's codes (and the clock's) gives the two levels, the swing and the
//     decision threshold (halfway, or the percent set), with a hysteresis of a tenth of the swing;
//  2. clock: the intervals between the first edges give the unit interval (the shortest common
//     multiple they fit, or the bit rate set; the clock channel's period in the clock modes), and a
//     least-squares line through those edges the starting phase;
//  3. fold: every sample is placed by its phase within its bit and the traces between them are counted
//     into the plane, while the clock tracks the edges (a second-order PLL with a loop bandwidth of the
//     bit rate / 1667, as a "golden PLL"), and the statistics take the samples at the bit's centre, the
//     edges' timing against the clock, the 10-90 % edge times and where the edges cross.
// For slow signals we draw every k-th point (about 20 per unit interval) and keep the samples
// between them for edge timing. SampleBudget limits the number of strides in the fold and
// DrawBudget limits the traces drawn.
#include "openosc/ui/scope/eye.hpp"
#include "density_fade.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

namespace openosc::plot {
namespace {
constexpr double Infinity = std::numeric_limits<double>::infinity();
constexpr uint32_t Magic = 0x31455945; // "EYE1"
constexpr uint32_t HistogramReads = 65536, RateReads = 1U << 19;
// The PLL's gains per edge, for a natural frequency of 2 pi / 1667 radians a unit interval, damping 0.707.
constexpr double LoopOmega = 2 * 3.141592653589793 / 1667, LoopProportional = 2 * 0.707 * LoopOmega,
                 LoopIntegral = LoopOmega * LoopOmega;
constexpr unsigned WarmupEdges = 8;
uint32_t xorshift(uint32_t &state) {
    state ^= state << 13; state ^= state >> 17; state ^= state << 5;
    return state;
}
double fraction(double value) { return value - std::floor(value); }

// The two levels of a record and its threshold.
struct Levels {
    bool valid = false;
    double low = 0, high = 0, threshold = 0, hysteresis = 0;
    double amplitude() const { return high - low; }
};
Levels levelsOf(const scope::FrameView &frame, unsigned channel, uint32_t count, uint8_t percent) {
    uint32_t histogram[256]{};
    // Short contiguous runs include both sample phases, even for a two-sample clock.
    // Spread them over the edge search so a leading UART idle cannot hide the signal.
    const uint32_t n = std::min(count, HistogramReads);
    const uint32_t runs = count > n ? 128 : 1;
    const uint32_t length = n / runs;
    for (uint32_t i = 0; i < runs; ++i) {
        const uint32_t first = runs == 1 ? 0 : i * (count - length) / (runs - 1);
        auto cursor = frame.cursor(scope::Channel(channel), first);
        cursor.run(length, [&](int16_t code) { ++histogram[unsigned(code + 128)]; });
    }
    Levels levels;
    if (n < 16) return levels;
    // Otsu: the split that leaves the two classes the most apart.
    double total = 0;
    for (unsigned i = 0; i < 256; ++i) total += double(i) * histogram[i];
    double weight0 = 0, sum0 = 0, best = -1;
    unsigned split = 0;
    for (unsigned i = 0; i < 255; ++i) {
        weight0 += histogram[i]; sum0 += double(i) * histogram[i];
        const double weight1 = n - weight0;
        if (!histogram[i] || weight1 < 1) continue;
        const double m0 = sum0 / weight0, m1 = (total - sum0) / weight1;
        const double between = weight0 * weight1 * (m0 - m1) * (m0 - m1);
        if (between > best) { best = between; split = i; }
    }
    double w0 = 0, s0 = 0, w1 = 0, s1 = 0;
    for (unsigned i = 0; i < 256; ++i) {
        if (i <= split) { w0 += histogram[i]; s0 += double(i) * histogram[i]; }
        else { w1 += histogram[i]; s1 += double(i) * histogram[i]; }
    }
    if (w0 < 1 || w1 < 1) return levels;
    levels.low = s0 / w0 - 128; levels.high = s1 / w1 - 128;
    // A record mostly at one level (a rare pulse) still counts both classes; a swing of a few codes is noise.
    if (levels.amplitude() < 6 || std::min(w0, w1) < n / 1000.0 + 2) return levels;
    levels.threshold = percent ? levels.low + percent / 100.0 * levels.amplitude() : 0.5 * (levels.low + levels.high);
    // Even at 10% and 90% a clean plateau must clear the hysteresis band.
    levels.hysteresis = std::min({std::max(1.5, 0.1 * levels.amplitude()),
                                  0.9 * (levels.threshold - levels.low), 0.9 * (levels.high - levels.threshold)});
    levels.valid = true;
    return levels;
}
// Edges with hysteresis, timed where the samples cross the threshold itself (interpolated): the last
// crossing of the threshold before the signal clears the hysteresis band.
struct EdgeDetector {
    double level = 0;
    int split = 0, below = 0, above = 0;
    double straddle = -1;
    int state = -1; // -1 unknown, 0 low, 1 high.
    int16_t previous = 0;
    bool primed = false;
    void configure(const Levels &l) {
        level = l.threshold;
        split = int(std::ceil(level));
        below = int(std::ceil(level - l.hysteresis));
        above = int(std::floor(level + l.hysteresis));
    }
    // +1 a rising edge at `when`, -1 a falling one, 0 none.
    [[gnu::always_inline]] int feed(uint32_t index, int16_t code, double &when) {
        if (primed && (previous < split) != (code < split))
            straddle = double(index) - 1 + (level - previous) / double(code - previous);
        previous = code; primed = true;
        if (state != 1 && code > above) {
            const bool edge = state == 0;
            state = 1;
            if (edge && straddle >= 0) { when = straddle; return 1; }
        } else if (state != 0 && code < below) {
            const bool edge = state == 1;
            state = 0;
            if (edge && straddle >= 0) { when = straddle; return -1; }
        }
        return 0;
    }
};
// The last crossing of one level each way (no hysteresis): the 10 % and 90 % points of the edges.
struct LevelCrossing {
    explicit LevelCrossing(double value) : level(value), split(int(std::ceil(value))) {}
    double level, up = -1, down = -1;
    int split;
    [[gnu::always_inline]] int feed(uint32_t index, int16_t previous, int16_t code) {
        int result = 0;
        if ((previous < split) != (code < split)) {
            const double t = double(index) - 1 + (level - previous) / double(code - previous);
            if (code >= split) { up = t; result = 1; } else { down = t; result = -1; }
        }
        return result;
    }
};
// Both rate acquisition and clock look-ahead use the corrected samples of FrameView.
class ClockEdges {
public:
    ClockEdges(const scope::FrameView &frame, unsigned channel, const Levels &levels, EyeClock mode, uint32_t limit, uint32_t first = 0)
        : cursor_(frame.cursor(scope::Channel(channel), first)), mode_(mode), remaining_(limit) {
        detector_.configure(levels);
    }
    int next(double &time) {
        for (;;) {
            if (pos_ == count_) {
                if (!remaining_) return 0;
                pos_ = 0;
                count_ = cursor_.run(std::min<uint32_t>(remaining_, sizeof codes_),
                                     [this](int16_t code) { codes_[pos_++] = int8_t(code); });
                if (!count_) return 0;
                remaining_ -= count_;
                pos_ = 0;
            }
#if defined(__ARM_FEATURE_DSP)
            // Compare four signed codes at once. Only skip a settled plateau on the same
            // side of the threshold as the preceding code. Retain that last code for interpolation.
            if (pos_ + 4 <= count_ && detector_.state >= 0) {
                uint32_t word;
                std::memcpy(&word, codes_ + pos_, sizeof word);
                word ^= 0x80808080U;
                const int split = detector_.split;
                const bool high = detector_.state == 1;
                const uint32_t bound = uint32_t(split + 127 + high) * density::Lanes;
                if ((detector_.previous >= split) == high &&
                    !(high ? __uqsub8(bound, word) : __uqsub8(word, bound))) {
                    pos_ += 4;
                    index_ += 4;
                    detector_.previous = codes_[pos_ - 1];
                    continue;
                }
            }
#endif
            const int edge = detector_.feed(index_++, codes_[pos_++], time);
            if (edge && (mode_ == EyeClock::Both || (edge > 0) == (mode_ == EyeClock::Rising))) return edge;
        }
    }
private:
    scope::FrameView::Cursor cursor_;
    EdgeDetector detector_;
    EyeClock mode_;
    uint32_t remaining_, index_ = 0, pos_ = 0, count_ = 0;
    int8_t codes_[128];
};
} // namespace

struct EyeHistory::Header {
    uint32_t magic;
    uint16_t width, height; // The plot's columns and the eye's rows.
    uint16_t columns;       // The planes' columns: one unit interval, its opening centred (the window repeats it).
    int16_t offset;         // The plane column of the window's first column, less one: column(x) = (x + offset) mod columns.
    uint32_t records, rng, agedAt;
    uint8_t status, clock, flags;
    int16_t thresholdRow, edgeColumn;
    uint8_t clockTrace, window, failures, maskTested; // failures: records in a row that could not be folded.
    double bitRate, samplesPerUi, threshold, uis;
    // The decayed sums (EyeOptions::history halves them all): the levels at the bits' centre ...
    double highN, highS, highS2, lowN, lowS, lowS2;
    // ... the edges' timing against the clock (seconds), extremes in two epochs (now, the one before) ...
    double tieN, tieS, tieS2, tieMin[2], tieMax[2];
    // ... the crossing level, the edge times, the clock modes' setup and hold, the Uart rate ...
    double crossN, crossS, riseN, riseS, fallN, fallS;
    double setupMin[2], holdMin[2];
    double baudN, baudSn, baudSnn, baudSe, baudSne, baudPeriod;
    double maskHits;
    int16_t maskX[6], maskY[6];
    double swing;
};
namespace {
constexpr uint8_t FewSamples = 1, PhaseGaps = 2, BeyondBandwidth = 4, MaskOn = 8, BaudSet = 16;
// Leave the row spans in the borrowed bitmap. Only the small statistics header is copied
// onto the stack, including when LVGL asks about the mask during a redraw.
constexpr size_t LeftOffset = sizeof(EyeHistory::Header), RightOffset = LeftOffset + 2 * MaximumHeight;
constexpr size_t HeaderBytes = RightOffset + 2 * MaximumHeight;
uint16_t span(const uint8_t *rows, unsigned y) {
    uint16_t value;
    std::memcpy(&value, rows + 2 * y, sizeof value);
    return value;
}
size_t dataBytes(unsigned width, unsigned height) { return (size_t(width) * height + 1) / 2; }
size_t clockBytes(unsigned width, unsigned height) { return (size_t(width) * height + 3) / 4; }
void resetEpoch(EyeHistory::Header &h, unsigned e) {
    h.tieMin[e] = h.setupMin[e] = h.holdMin[e] = Infinity;
    h.tieMax[e] = -Infinity;
}
void initialize(EyeHistory::Header &h, unsigned width, unsigned height, unsigned columns, unsigned window, uint32_t now) {
    std::memset(&h, 0, sizeof h);
    h.magic = Magic;
    h.width = uint16_t(width); h.height = uint16_t(height); h.columns = uint16_t(columns); h.window = uint8_t(window);
    h.rng = 0x9e3779b9u;
    h.agedAt = now;
    h.thresholdRow = h.edgeColumn = -1;
    resetEpoch(h, 0); resetEpoch(h, 1);
}
// Halves every decayed sum (the history's half-life): the extremes keep two epochs.
void halve(EyeHistory::Header &h) {
    for (double *v : {&h.uis, &h.highN, &h.highS, &h.highS2, &h.lowN, &h.lowS, &h.lowS2, &h.tieN, &h.tieS, &h.tieS2,
                      &h.crossN, &h.crossS, &h.riseN, &h.riseS, &h.fallN, &h.fallS, &h.baudN, &h.baudSn, &h.baudSnn,
                      &h.baudSe, &h.baudSne, &h.maskHits})
        *v *= 0.5;
    h.tieMin[1] = h.tieMin[0]; h.tieMax[1] = h.tieMax[0]; h.setupMin[1] = h.setupMin[0]; h.holdMin[1] = h.holdMin[0];
    resetEpoch(h, 0);
}

// One record's fold: places the samples, draws their traces into the planes and takes the statistics.
class Fold {
public:
    Fold(EyeHistory::Header &h, uint8_t *data, uint8_t *clock, const Axis &dataAxis, const Axis *clockAxis,
         uint32_t drawBudget, float *work)
        : h_(h), data_(data), clock_(clock), rows_(reinterpret_cast<uint8_t *>(work)), columns_(h.columns), height_(h.height),
          drawBudget_(drawBudget), maskOn_((h.flags & MaskOn) != 0), rng_(h.rng) {
        // The interval buffer is free now. Compute the exact axis transform once per code.
        static_assert(2 * TableBytes <= EyeHistory::ScratchCount * sizeof(float));
        project(dataAxis, rows_);
        if (clockAxis) project(*clockAxis, rows_ + TableBytes);
    }
    uint32_t randomState() const { return rng_; }
    bool saturated() const { return saturated_; }
    // A sample at phase `u` (unit intervals; bits start at whole numbers, or the clock edges are there).
    // `sampled`: one of the drawn points (every stride-th, while the draw budget lasts); `clock`: the clock
    // channel's code, in clock modes.
    [[gnu::always_inline]] void sample(double u, int16_t code, bool sampled, int16_t clock = 0) {
        // Phase within the bit, the opening's centre at 0.5 in every mode (the clock modes sample on whole
        // numbers): also the planes' column, which hold one unit interval.
        const double p = clock_ ? fraction(u + 0.5) : fraction(u);
        if (std::fabs(p - 0.5) < 0.1) {
            const double v = code;
            if (v >= threshold_) { h_.highN += 1; h_.highS += v; h_.highS2 += v * v; }
            else { h_.lowN += 1; h_.lowS += v; h_.lowS2 += v * v; }
        }
        if (crossKnown_) {
            double d = std::fabs(p - crossPhase_);
            d = std::min(d, 1 - d);
            if (d < 0.03 && code > crossLow_ && code < crossHigh_) { h_.crossN += 1; h_.crossS += code; }
        }
        if (!sampled || !drawBudget_) return;
        --drawBudget_;
        coverage_ |= uint64_t(1) << unsigned(p * EyeHistory::Coverage) % EyeHistory::Coverage;
        const int y = row(rows_, code);
        const int yc = clock_ ? row(rows_ + TableBytes, clock) : 0;
        if (chain_ && u - lastU_ > 0 && u - lastU_ <= 0.5) trace(lastP_, lastY_, lastP_ + (u - lastU_), y, lastYc_, yc);
        chain_ = true; lastU_ = u; lastP_ = p; lastY_ = y; lastYc_ = yc;
    }
    void breakChain() { chain_ = false; }
    void levels(double threshold) { threshold_ = threshold; }
    // Where the edges cross (in p, the phase sample() uses) and the codes counted there: between 20 and 80 %.
    void crossing(double phase, double low, double high) {
        crossKnown_ = true; crossPhase_ = phase;
        crossLow_ = low + 0.2 * (high - low); crossHigh_ = high - 0.2 * (high - low);
    }
    uint64_t coverage() const { return coverage_; }

private:
    static constexpr unsigned TableBytes = 256 * sizeof(int16_t);
    static void project(const Axis &axis, uint8_t *table) {
        for (int code = -128; code <= 127; ++code) {
            const int16_t y = axis.pixel(code * 256);
            std::memcpy(table + 2 * (code + 128), &y, sizeof y);
        }
    }
    static int row(const uint8_t *table, int code) {
        int16_t y;
        std::memcpy(&y, table + 2 * (code + 128), sizeof y);
        return y;
    }
    static int round(double v) { return int(std::floor(v + 0.5)); }
    // The trace from phase a to b (b may pass 1: it wraps to the start of the unit interval).
    void trace(double a, int ya, double b, int yb, int yca, int ycb) {
        const double w = columns_;
        const int last = int(columns_) - 1;
        const int xa = std::min(int(a * w + 0.5), last);
        if (b <= 1) {
            const int xb = std::min(int(b * w + 0.5), last);
            line(xa, ya, xb, yb, false);
            if (clock_) line(xa, yca, xb, ycb, true);
            return;
        }
        const double t = (1 - a) / (b - a);
        const int ym = round(ya + t * (yb - ya)), xb = int((b - 1) * w + 0.5);
        line(xa, ya, last, ym, false);
        const int cm = clock_ ? round(yca + t * (ycb - yca)) : 0;
        if (clock_) line(xa, yca, last, cm, true);
        line(0, ym, xb, yb, false);
        if (clock_) line(0, cm, xb, ycb, true);
    }
    void line(int x1, int y1, int x2, int y2, bool clock) {
        if ((y1 < 0 && y2 < 0) || (y1 >= int(height_) && y2 >= int(height_))) return;
        if (y1 == y2) {
            for (int x = x1; x <= x2; ++x) clock ? bumpClock(x, y1) : bump(x, y1);
            return;
        }
        const int dx = std::abs(x2 - x1), dy = -std::abs(y2 - y1), sx = x1 < x2 ? 1 : -1, sy = y1 < y2 ? 1 : -1;
        int error = dx + dy;
        for (;;) {
            if (unsigned(y1) < height_) clock ? bumpClock(x1, y1) : bump(x1, y1);
            if (x1 == x2 && y1 == y2) break;
            const int twice = 2 * error;
            if (twice >= dy) { error += dy; x1 += sx; }
            if (twice <= dx) { error += dx; y1 += sy; }
        }
    }
    // The probabilistic count: level L (1 .. 15) stands for about 2^(L-1) crossings, so a crossing raises
    // it with a chance of 2^-(L-1). A pixel at the top asks for the plane to be halved after the record.
    [[gnu::always_inline]] void bump(int x, int y) {
        if (maskOn_ && x >= span(data_ - (HeaderBytes - LeftOffset), y) &&
            x <= span(data_ - (HeaderBytes - RightOffset), y)) h_.maskHits += 1;
        const unsigned i = unsigned(y) * columns_ + unsigned(x), shift = (i & 1) * 4;
        uint8_t &byte = data_[i >> 1];
        const unsigned level = byte >> shift & 15;
        if (level >= 2 && (xorshift(rng_) & ((1U << (level - 1)) - 1))) return;
        if (level == EyeHistory::DataLevels - 1) { saturated_ = true; return; }
        byte = uint8_t(byte + (1U << shift));
    }
    [[gnu::always_inline]] void bumpClock(int x, int y) {
        const unsigned i = unsigned(y) * columns_ + unsigned(x), shift = (i & 3) * 2;
        uint8_t &byte = clock_[i >> 2];
        const unsigned level = byte >> shift & 3;
        if (level == EyeHistory::ClockLevels - 1 || (level && (xorshift(rng_) & ((1U << (3 * level)) - 1)))) return;
        byte = uint8_t(byte + (1U << shift));
    }
    EyeHistory::Header &h_;
    uint8_t *data_, *clock_;
    uint8_t *rows_;
    unsigned columns_, height_;
    uint32_t drawBudget_;
    bool maskOn_, chain_ = false, saturated_ = false, crossKnown_ = false;
    double lastU_ = 0, lastP_ = 0, threshold_ = 0, crossPhase_ = 0, crossLow_ = 0, crossHigh_ = 0;
    int lastY_ = 0, lastYc_ = 0;
    uint32_t rng_;
    uint64_t coverage_ = 0;
};
// A borrowed plane need not be word-aligned. Keep the last partial word inside its own plane.
template<class Transform>
void rewrite(uint8_t *plane, size_t bytes, Transform transform) {
    while (bytes >= 4) {
        uint32_t word;
        std::memcpy(&word, plane, 4);
        word = transform(word);
        std::memcpy(plane, &word, 4);
        plane += 4;
        bytes -= 4;
    }
    for (; bytes; --bytes, ++plane) *plane = uint8_t(transform(*plane));
}
void halveData(uint8_t *plane, size_t bytes) {
    rewrite(plane, bytes, [](uint32_t word) {
        // Decrement each nibble >= 2. Leave single crossings visible until the timed fade.
        const uint32_t pairs = (word >> 1) | (word >> 2) | (word >> 3);
        return word - (pairs & 0x11111111U);
    });
}
void fadeClock(uint8_t *plane, size_t bytes, unsigned steps) {
    if (steps >= 3) { std::memset(plane, 0, bytes); return; }
    rewrite(plane, bytes, [steps](uint32_t word) {
        const uint32_t high = (word >> 1) & 0x55555555U;
        return steps == 2 ? word & high : word - ((word | high) & 0x55555555U);
    });
}
// The unit interval (samples) the edge intervals fit: the shortest runs give its first guess (or the
// bit rate set), then T = sum(d) / sum(n) over each interval's whole number of bits n = round(d / T).
// False when they fit no rate (or not the one set).
bool unitInterval(const float *d, unsigned count, float *sorted, double guess, double &period) {
    if (count < 4) return false;
    double t = guess;
    if (!(t > 0)) {
        std::copy(d, d + count, sorted);
        const unsigned k = count / 10;
        std::nth_element(sorted, sorted + k, sorted + count);
        const double p10 = sorted[k];
        double sum = 0; unsigned n = 0;
        for (unsigned i = 0; i < count; ++i) if (d[i] < 1.5 * p10) { sum += d[i]; ++n; }
        if (!n) return false;
        t = sum / n;
    }
    for (unsigned pass = 0; pass < 4; ++pass) {
        double sd = 0, sn = 0;
        for (unsigned i = 0; i < count; ++i) {
            const double n = std::round(d[i] / t);
            if (n < 1 || n > 32) continue;
            sd += d[i]; sn += n;
        }
        if (sn < 4) return false;
        t = sd / sn;
    }
    double residual = 0; unsigned used = 0;
    for (unsigned i = 0; i < count; ++i) {
        const double n = std::round(d[i] / t);
        if (n < 1 || n > 32) continue;
        const double e = d[i] - n * t;
        residual += e * e; ++used;
    }
    if (!used || std::sqrt(residual / used) > 0.15 * t) return false;
    if (guess > 0 && std::fabs(t - guess) > 0.05 * guess) return false;
    period = t;
    return true;
}
} // namespace

EyeHistory::MaskShape EyeHistory::maskShape(EyeMask mask) {
    switch (mask) {
    case EyeMask::Small: return {0.25, 0.10, 0.15};
    case EyeMask::Medium: return {0.32, 0.16, 0.25};
    case EyeMask::Large: return {0.38, 0.22, 0.35};
    default: return {};
    }
}
size_t EyeHistory::bytesFor(unsigned width, unsigned height) { return HeaderBytes + dataBytes(width, height) + clockBytes(width, height); }
bool EyeHistory::load(Header &header) const {
    if (size_ < HeaderBytes) return false;
    std::memcpy(&header, bytes_, sizeof header);
    return header.magic == Magic && header.width <= MaximumWidth && header.height && header.height <= MaximumHeight && header.columns >= 2 && header.columns <= header.width &&
           bytesFor(header.width, header.height) <= size_;
}
void EyeHistory::store(const Header &header) { if (size_ >= HeaderBytes) std::memcpy(bytes_, &header, sizeof header); }
uint8_t *EyeHistory::data(const Header &) { return bytes_ + HeaderBytes; }
const uint8_t *EyeHistory::data(const Header &) const { return bytes_ + HeaderBytes; }
uint8_t *EyeHistory::clock(const Header &h) { return bytes_ + HeaderBytes + dataBytes(h.columns, h.height); }
const uint8_t *EyeHistory::clock(const Header &h) const { return bytes_ + HeaderBytes + dataBytes(h.columns, h.height); }
bool EyeHistory::empty() const { Header h; return !load(h) || !h.records; }
unsigned EyeHistory::width() const { Header h; return load(h) ? h.width : 0; }
unsigned EyeHistory::height() const { Header h; return load(h) ? h.height : 0; }
uint32_t EyeHistory::records() const { Header h; return load(h) ? h.records : 0; }
bool EyeHistory::hasClockTrace() const { Header h; return load(h) && h.clockTrace; }
int EyeHistory::thresholdRow() const { Header h; return load(h) && h.records ? h.thresholdRow : -1; }
int EyeHistory::edgeColumn() const { Header h; return load(h) && h.records ? h.edgeColumn : -1; }
EyeHistory::Planes EyeHistory::planes() const {
    Header h;
    if (!load(h) || !h.records) return {};
    Planes p;
    p.data = data(h); p.clock = h.clockTrace ? clock(h) : nullptr;
    p.width = h.columns; p.height = h.height; p.offset = h.offset; p.shown = uint16_t(std::min<unsigned>(h.width, unsigned(h.columns) * h.window));
    if (h.flags & MaskOn) {
        p.maskLeft = bytes_ + LeftOffset;
        p.maskRight = bytes_ + RightOffset;
    }
    return p;
}
void EyeHistory::clear() { if (size_) std::memset(bytes_, 0, std::min(size_, HeaderBytes)); }
void EyeHistory::changeMask(EyeMask mask, const Axis &axis) {
    Header h;
    if (!load(h) || !h.records) return;
    h.maskHits = 0;
    h.maskTested = 0;
    placeMask(h, mask, axis);
    store(h);
}
void EyeHistory::placeMask(Header &h, EyeMask mask, const Axis &dataAxis) {
    h.flags &= ~MaskOn;
    if (mask == EyeMask::Off) return;
    h.flags |= MaskOn;
    const unsigned columns = h.columns;
    const auto setSpan = [&](int y, uint16_t l, uint16_t r) {
        std::memcpy(bytes_ + LeftOffset + 2 * y, &l, sizeof l);
        std::memcpy(bytes_ + RightOffset + 2 * y, &r, sizeof r);
    };
    for (int y = 0; y < h.height; ++y) setSpan(y, 1, 0);
    const auto shape = maskShape(mask);
    const double cx = 0.5 * columns, outer = shape.outer * columns, inner = shape.inner * columns;
    const double amplitude = h.swing;
    const int top = dataAxis.pixel(int32_t(std::lround((h.threshold + shape.height * amplitude) * 256)));
    const int bottom = dataAxis.pixel(int32_t(std::lround((h.threshold - shape.height * amplitude) * 256)));
    const int middle = dataAxis.pixel(int32_t(std::lround(h.threshold * 256)));
    const int ys[6] = {middle, top, top, middle, bottom, bottom};
    const double xs[6] = {cx - outer, cx - inner, cx + inner, cx + outer, cx + inner, cx - inner};
    for (unsigned i = 0; i < 6; ++i) { h.maskX[i] = int16_t(std::lround(xs[i] - h.offset)); h.maskY[i] = int16_t(ys[i]); }
    for (int y = std::max(0, std::min(top, bottom)); y <= std::min(int(h.height) - 1, std::max(top, bottom)); ++y) {
        const int edgeRow = (y <= middle) == (top <= bottom) ? top : bottom;
        const double t = middle == edgeRow ? 1 : double(y - middle) / double(edgeRow - middle); // 0 at the threshold.
        const double half = outer + (inner - outer) * std::clamp(t, 0.0, 1.0);
        setSpan(y, uint16_t(std::max(0L, std::lround(cx - half))),
                uint16_t(std::min(long(columns) - 1, std::lround(cx + half))));
    }
}
bool EyeHistory::maskSpan(unsigned y, uint16_t &left, uint16_t &right) const {
    return planes().mask(y, left, right);
}
bool EyeHistory::maskCorners(int16_t (&x)[6], int16_t (&y)[6]) const {
    Header h;
    if (!load(h) || !(h.flags & MaskOn) || !h.records) return false;
    std::copy(h.maskX, h.maskX + 6, x); std::copy(h.maskY, h.maskY + 6, y);
    return true;
}
bool EyeHistory::age(uint32_t now, uint8_t history) {
    Header h;
    if (!load(h)) return false;
    const uint16_t halfLife = EyeOptions::halfLifeMs(history);
    if (!halfLife || !h.records) {
        std::memcpy(bytes_ + offsetof(Header, agedAt), &now, sizeof now);
        return false;
    }
    const int32_t elapsed = int32_t(now - h.agedAt);
    if (elapsed < halfLife) return false;
    const unsigned steps = std::min<unsigned>(unsigned(elapsed) / halfLife, 16);
    h.agedAt += steps * halfLife;
    for (unsigned s = 0; s < steps; ++s) halve(h);
    const uint32_t ticks = steps * density::Lanes;
    rewrite(data(h), dataBytes(h.columns, h.height), [ticks](uint32_t word) { return density::fadeWord(word, ticks); });
    if (h.clockTrace) fadeClock(clock(h), clockBytes(h.columns, h.height), steps);
    store(h);
    return true;
}
EyeStatus EyeHistory::add(const scope::FrameView &frame, const EyeOptions &options, const Axis *axes, unsigned width,
                          unsigned plotHeight, float *scratch, uint32_t now) {
    const unsigned height = rows(plotHeight);
    if (!axes || width < 2 || !height || width > MaximumWidth || height > MaximumHeight || bytesFor(width, height) > size_ || !scratch)
        return EyeStatus::Waiting;
    const unsigned window = std::clamp<unsigned>(options.window, 1, EyeOptions::MaximumWindow);
    const unsigned columns = std::max(2U, width / window);
    Header h;
    if (!load(h) || h.width != width || h.height != height || h.columns != columns) {
        initialize(h, width, height, columns, window, now);
        std::memset(bytes_ + HeaderBytes, 0, dataBytes(columns, height) + clockBytes(columns, height));
    }
    // A record that cannot be folded: the signal is gone (no swing, too few edges, no clock) and the eye
    // starts again, ready for the next one; a record that fits no rate (or too few samples a bit) clears
    // it after three in a row, so one noisy record does not lose what was folded.
    const auto finish = [&](EyeStatus status) {
        if (status == EyeStatus::Locked) h.failures = 0;
        else if (h.records && (status == EyeStatus::NoSignal || status == EyeStatus::FewBits || status == EyeStatus::NoClock ||
                               ++h.failures >= 3)) {
            initialize(h, width, height, columns, window, now);
            std::memset(bytes_ + HeaderBytes, 0, dataBytes(columns, height) + clockBytes(columns, height));
        }
        h.status = uint8_t(status);
        store(h);
        return status;
    };
    const auto &m = frame.metadata();
    const unsigned dataChannel = options.channel & 1, clockChannel = dataChannel ^ 1;
    const bool interleaved = m.layout == scope::Layout::InterleavedCh1;
    if (!frame.valid() || !m.channels[dataChannel].enabled || (interleaved && dataChannel)) return finish(EyeStatus::NoSignal);
    const double rate = m.samplesPerSecond.value();
    const uint32_t samples = m.samples;
    if (!(rate > 0) || samples < 64) return finish(EyeStatus::FewBits);
    const bool clocked = options.clocked();
    if (clocked && (!m.channels[clockChannel].enabled || interleaved)) return finish(EyeStatus::NoClock);

    // 1. Levels.
    const Levels levels = levelsOf(frame, dataChannel, std::min<uint32_t>(samples, RateReads), options.threshold);
    if (!levels.valid) return finish(EyeStatus::NoSignal);
    Levels clockLevels;
    if (clocked) {
        clockLevels = levelsOf(frame, clockChannel, std::min<uint32_t>(samples, RateReads), 0);
        if (!clockLevels.valid) return finish(EyeStatus::NoClock);
    }

    // 2. The clock: the unit interval in samples and the first phase.
    const unsigned capacity = ScratchCount / 2;
    float *intervals = scratch, *work = scratch + capacity;
    unsigned count = 0;
    double first = -1, last = -1, period = 0, phase = 0;
    bool idleHigh = true;
    if (clocked) {
        ClockEdges edges(frame, clockChannel, clockLevels, options.clock, RateReads);
        double t;
        while (count < capacity && edges.next(t)) {
            if (first < 0) first = t; else intervals[count++] = float(t - last);
            last = t;
        }
        if (count < 8) return finish(EyeStatus::NoClock);
        std::copy(intervals, intervals + count, work);
        std::nth_element(work, work + count / 2, work + count);
        const double median = work[count / 2];
        double sum = 0; unsigned n = 0;
        for (unsigned i = 0; i < count; ++i) if (std::fabs(intervals[i] - median) < 0.25 * median) { sum += intervals[i]; ++n; }
        if (n < count / 2) return finish(EyeStatus::Unstable);
        period = sum / n;
    } else {
        ClockEdges edges(frame, dataChannel, levels, EyeClock::Both, RateReads);
        double longest = 0;
        while (count < capacity) {
            double t;
            const int edge = edges.next(t);
            if (!edge) break;
            if (first >= 0) {
                const double d = t - last;
                intervals[count++] = float(d);
                if (d > longest) { longest = d; idleHigh = edge < 0; } // The level before this edge.
            } else {
                first = longest = t;
                idleHigh = edge < 0;
            }
            last = t;
        }
        if (count < 8) return finish(EyeStatus::FewBits);
        const double guess = options.bitRate ? rate / options.bitRate : 0;
        if (!unitInterval(intervals, count, work, guess, period)) return finish(EyeStatus::Unstable);
        // The starting phase: a least-squares line through the edges against their bit numbers.
        double n = 0, t = first, sn = 0, st = first, snn = 0, snt = 0;
        unsigned used = 1;
        for (unsigned i = 0; i < count; ++i) {
            t += intervals[i];
            const double bits = std::round(intervals[i] / period);
            if (bits < 1) continue;
            n += bits;
            sn += n; st += t; snn += n * n; snt += n * t; ++used;
        }
        const double den = used * snn - sn * sn;
        if (den > 0) {
            const double slope = (used * snt - sn * st) / den;
            if (std::fabs(slope - period) < 0.01 * period) period = slope;
            phase = (st - period * sn) / used;
        } else phase = first;
        if (options.clock == EyeClock::Uart && options.bitRate) period = guess; // A receiver at the rate set.
    }
    if (period < 2) return finish(EyeStatus::Undersampled);

    // 3. The fold.
    h.records++;
    h.clock = uint8_t(options.clock);
    h.flags = uint8_t((period < 4 ? FewSamples : 0) | (rate / period > BandwidthHz / 2 ? BeyondBandwidth : 0) |
                      (options.clock == EyeClock::Uart && options.bitRate ? BaudSet : 0));
    h.samplesPerUi = period;
    h.bitRate = rate / period;
    h.threshold = levels.threshold;
    h.clockTrace = clocked;
    h.baudPeriod = period;
    const Axis &dataAxis = axes[dataChannel];
    const int thresholdRow = dataAxis.pixel(int32_t(std::lround(levels.threshold * 256)));
    h.thresholdRow = int16_t(thresholdRow >= 0 && thresholdRow < int(height) ? thresholdRow : -1);
    // The window shows the plane's unit interval `window` times, its middle opening (centre()) at the
    // plane's middle column.
    const double scale = columns, left = EyeHistory::left(options), shownCentre = (centre(options) - left) * scale;
    h.offset = int16_t(std::lround(0.5 * columns - shownCentre));
    h.edgeColumn = int16_t(clocked ? std::lround(-left * scale) : -1);
    h.swing = levels.amplitude();
    placeMask(h, options.mask, dataAxis);
    const unsigned stride = std::max(1U, unsigned(period / 20));
    // Keep the first transition inside the fold even after a long idle.
    const uint32_t startAt = first > SampleBudget / 2 && first > period ? uint32_t(first - period) : 0;
    phase -= startAt;
    const uint32_t limit = uint32_t(std::min<uint64_t>(samples - startAt, uint64_t(SampleBudget) * stride + 1));
    const uint32_t drawn = uint32_t(std::min(double(limit), DrawBudget * period / stride + 1));
    Fold fold(h, data(h), clocked ? clock(h) : nullptr, dataAxis, clocked ? &axes[clockChannel] : nullptr, drawn, scratch);
    fold.levels(levels.threshold);
    // Where the edges cross: at the bit's start, or (clock modes) where the data's edges have been.
    if (!clocked) fold.crossing(0, levels.low, levels.high);
    else if (h.tieN > 0) fold.crossing(fraction(h.tieS / h.tieN * h.bitRate + 0.5), levels.low, levels.high);
    EdgeDetector edges;
    edges.configure(levels);
    LevelCrossing ten(levels.low + 0.1 * levels.amplitude()), ninety(levels.low + 0.9 * levels.amplitude());
    double pendingRise = -1, pendingFall = -1;
    const double toSeconds = 1 / rate;
    const auto tie = [&](double seconds) {
        h.tieN += 1; h.tieS += seconds; h.tieS2 += seconds * seconds;
        h.tieMin[0] = std::min(h.tieMin[0], seconds); h.tieMax[0] = std::max(h.tieMax[0], seconds);
    };
    // The 10-90 % times of each edge: from the last 10 % crossing before it to the next 90 % one (rising).
    const auto dataEdge = [&](uint32_t index, int16_t code, double &when) {
        const int16_t previous = edges.previous;
        const int edge = edges.feed(index, code, when);
        if (!index || (previous == code && !edge)) return edge;
        const int t10 = ten.feed(index, previous, code), t90 = ninety.feed(index, previous, code);
        if (edge > 0) { pendingRise = ten.up >= 0 && when - ten.up < 1.5 * period ? ten.up : -1; pendingFall = -1; }
        if (edge < 0) { pendingFall = ninety.down >= 0 && when - ninety.down < 1.5 * period ? ninety.down : -1; pendingRise = -1; }
        // With a threshold near either rail, hysteresis can confirm the edge after
        // the 90% (or 10%) crossing. Complete it using the crossing already seen.
        if ((t90 > 0 || edge > 0) && pendingRise >= 0 && ninety.up > pendingRise) {
            const double d = ninety.up - pendingRise;
            if (d > 0 && d < 1.5 * period) { h.riseN += 1; h.riseS += d * toSeconds; }
            pendingRise = -1;
        }
        if ((t10 < 0 || edge < 0) && pendingFall >= 0 && ten.down > pendingFall) {
            const double d = ten.down - pendingFall;
            if (d > 0 && d < 1.5 * period) { h.fallN += 1; h.fallS += d * toSeconds; }
            pendingFall = -1;
        }
        return edge;
    };
    double folded = 0;
    if (options.clock == EyeClock::Recovered) {
        double t0 = phase, ui = period, bit = 0;
        const double nominal = period;
        unsigned edgeCount = 0;
        auto cursor = frame.cursor(scope::Channel(dataChannel), startAt);
        uint32_t index = 0;
        cursor.run(limit, [&](int16_t code) __attribute__((always_inline)) {
            double when = 0;
            const int edge = dataEdge(index, code, when);
            if (edge) {
                const double n = std::floor((when - t0) / ui + 0.5);
                const double e = when - (t0 + n * ui);
                if (std::fabs(e) < 0.5 * ui) {
                    if (++edgeCount > WarmupEdges) tie(e * toSeconds);
                    // Anchor the new period at this edge. Applying it to all past bits
                    // multiplies each frequency correction by the record length.
                    t0 += n * ui + LoopProportional * e;
                    bit += n;
                    ui = std::clamp(ui + LoopIntegral * e, 0.99 * nominal, 1.01 * nominal);
                }
            }
            fold.sample(bit + (index - t0) / ui, code, index % stride == 0);
            ++index;
        });
        folded = index / period;
        h.bitRate = rate / ui;
    } else if (options.clock == EyeClock::Uart) {
        auto cursor = frame.cursor(scope::Channel(dataChannel), startAt);
        uint32_t index = 0;
        bool inFrame = false;
        double start = 0, end = 0;
        unsigned frames = 0;
        // The last samples before each one: a start bit's edge begins before the hysteresis confirms it,
        // so its first half is drawn from them (those within half a UI of the crossing).
        constexpr uint32_t Recent = 32;
        int16_t recent[Recent];
        cursor.run(limit, [&](int16_t code) __attribute__((always_inline)) {
            double when = 0;
            const int edge = dataEdge(index, code, when);
            if (inFrame && index > end) { inFrame = false; fold.breakChain(); }
            if (edge) {
                if (!inFrame) {
                    if ((edge < 0) == idleHigh) { // Away from idle: a start bit.
                        inFrame = true; start = when; end = when + (options.frameBits - 0.5) * period; ++frames;
                        fold.breakChain();
                        const uint32_t next = (index + stride - 1) / stride;
                        for (uint32_t j = next - std::min(next, Recent); j < next; ++j) {
                            const double u = (j * stride - start) / period;
                            if (u >= -0.5) fold.sample(u, recent[j % Recent], true);
                        }
                    }
                } else {
                    const double n = std::round((when - start) / period), e = when - (start + n * period);
                    if (n >= 1 && std::fabs(e) < 0.5 * period) {
                        tie(e * toSeconds);
                        h.baudN += 1; h.baudSn += n; h.baudSnn += n * n; h.baudSe += e; h.baudSne += n * e;
                    }
                }
            }
            if (inFrame) fold.sample((index - start) / period, code, index % stride == 0);
            if (index % stride == 0) recent[index / stride % Recent] = code;
            ++index;
        });
        folded = double(frames) * options.frameBits;
    } else {
        ClockEdges clockEdges(frame, clockChannel, clockLevels, options.clock, limit + uint32_t(2 * period), startAt);
        double before = -1, after = -1, older = -1;
        long k = -1;
        bool more = clockEdges.next(after);
        auto pairs = frame.pairCursor(startAt);
        uint32_t index = 0;
        pairs.run(limit, [&](int16_t ch1, int16_t ch2) {
            const int16_t code = dataChannel ? ch2 : ch1, clockCode = dataChannel ? ch1 : ch2;
            while (more && index >= after) { older = before; before = after; ++k; more = clockEdges.next(after); }
            double when = 0;
            const int edge = dataEdge(index, code, when);
            if (!more || before < 0) { ++index; fold.breakChain(); return; }
            if (edge) { // The data's edge between two clock edges: its time after one and before the next.
                double a = before, b = after;
                if (when < before && older >= 0) { a = older; b = before; }
                if (when >= a && when < b) {
                    const double holdSeconds = (when - a) * toSeconds, setupSeconds = (b - when) * toSeconds;
                    h.holdMin[0] = std::min(h.holdMin[0], holdSeconds);
                    h.setupMin[0] = std::min(h.setupMin[0], setupSeconds);
                    tie(holdSeconds);
                }
            }
            fold.sample(double(k) + (index - before) / (after - before), code, index % stride == 0, clockCode);
            ++index;
        });
        folded = double(std::max(k, 0L));
    }
    h.maskTested = (h.flags & MaskOn) && folded > 0;
    h.rng = fold.randomState();
    h.uis += folded;
    // Phases the record never sampled: a bit clock locked to the sample clock at few samples a UI (the
    // traces between them are then all there is of the edges). Finer bins than the phases a UI of 16
    // samples holds, so a phase on a bin's border is not taken for coverage.
    const uint64_t coverage = fold.coverage();
    unsigned empty = 0;
    for (unsigned b = 0; b < Coverage; ++b) empty += !(coverage >> b & 1);
    h.flags = uint8_t(h.flags | (empty >= Coverage / 4 && period < 16 ? PhaseGaps : 0));
    if (fold.saturated()) halveData(data(h), dataBytes(h.columns, h.height));
    return finish(EyeStatus::Locked);
}
EyeResult EyeHistory::result() const {
    EyeResult r;
    Header h;
    if (!load(h)) return r;
    r.status = EyeStatus(h.status < uint8_t(EyeStatus::Count) ? h.status : 0);
    r.clock = EyeClock(h.clock < uint8_t(EyeClock::Count) ? h.clock : 0);
    r.fewSamples = h.flags & FewSamples; r.phaseGaps = h.flags & PhaseGaps; r.beyondBandwidth = h.flags & BeyondBandwidth;
    r.bitRate = h.bitRate; r.samplesPerUi = h.samplesPerUi; r.uis = h.uis; r.threshold = h.threshold;
    r.mask = h.flags & MaskOn; r.maskTested = h.maskTested; r.maskHits = h.maskHits;
    if (!h.records) return r;
    if (h.highN >= 2 && h.lowN >= 2) {
        r.levels = true;
        r.high = h.highS / h.highN; r.low = h.lowS / h.lowN;
        r.sigmaHigh = std::sqrt(std::max(0.0, h.highS2 / h.highN - r.high * r.high));
        r.sigmaLow = std::sqrt(std::max(0.0, h.lowS2 / h.lowN - r.low * r.low));
        r.amplitude = r.high - r.low;
        r.height = std::max(0.0, (r.high - 3 * r.sigmaHigh) - (r.low + 3 * r.sigmaLow));
        r.q = r.sigmaHigh + r.sigmaLow > 0 ? r.amplitude / (r.sigmaHigh + r.sigmaLow) : 999;
    }
    if (h.tieN >= 2 && h.bitRate > 0 && std::isfinite(std::min(h.tieMin[0], h.tieMin[1]))) {
        r.timing = true;
        const double mean = h.tieS / h.tieN;
        r.jitterRms = std::sqrt(std::max(0.0, h.tieS2 / h.tieN - mean * mean));
        r.jitterPp = std::max(h.tieMax[0], h.tieMax[1]) - std::min(h.tieMin[0], h.tieMin[1]);
        r.widthUi = std::max(0.0, 1 - r.jitterPp * h.bitRate);
    }
    if (h.crossN >= 4 && r.levels && r.amplitude > 0) {
        r.crossing = true;
        r.crossingPercent = 100 * (h.crossS / h.crossN - r.low) / r.amplitude;
    }
    if (h.riseN >= 1) { r.rise = true; r.riseTime = h.riseS / h.riseN; }
    if (h.fallN >= 1) { r.fall = true; r.fallTime = h.fallS / h.fallN; }
    const double samplePeriod = h.bitRate > 0 && h.samplesPerUi > 0 ? 1 / (h.bitRate * h.samplesPerUi) : 0;
    r.edgesUnresolved = samplePeriod > 0 && ((r.rise && r.riseTime < 2 * samplePeriod) || (r.fall && r.fallTime < 2 * samplePeriod) ||
                                             (!r.rise && !r.fall && h.tieN > 0));
    const double setup = std::min(h.setupMin[0], h.setupMin[1]), hold = std::min(h.holdMin[0], h.holdMin[1]);
    if (std::isfinite(setup) && std::isfinite(hold)) { r.setupHold = true; r.setup = setup; r.hold = hold; }
    if ((h.flags & BaudSet) && h.baudN >= 8) {
        const double den = h.baudN * h.baudSnn - h.baudSn * h.baudSn;
        if (den > 0) { // e = n (T_line - T): the line's own period from the slope.
            const double slope = (h.baudN * h.baudSne - h.baudSn * h.baudSe) / den;
            r.baud = true;
            r.baudErrorPercent = 100 * (h.baudPeriod / (h.baudPeriod + slope) - 1);
        }
    }
    return r;
}
} // namespace openosc::plot
