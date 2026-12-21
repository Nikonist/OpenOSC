#pragma once
#include "openosc/acquisition/frame.hpp"
#include "openosc/ui/scope/options.hpp"
#include "openosc/ui/scope/viewport.hpp"
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace openosc::plot {
// The eye diagram (docs/EYE_DIAGRAM.md, Mode::Eye). Each record's bits are placed by a clock (EyeClock)
// and folded onto a window of EyeOptions::window unit intervals: every sample keeps its phase within
// its bit, so the samples of thousands of bits, taken at phases the sample clock does not share with
// the bit clock, fill the eye far more finely than the sample period (an equivalent-time view of one
// record). The traces between those samples are counted per pixel in a log scale (a probabilistic
// counter: level n is about 2^(n-1) crossings; a plane whose peak would pass the top is halved), and
// the statistics are accumulated alongside from the samples themselves, never from pixels.
//
// Like the FFT waterfall, the history is a view over bytes it is lent: the Scope view lends the
// persistence bitmap, whose trails are unused in this view, so all-zero bytes are an empty eye and
// clearing the bitmap clears the eye. The bytes hold a header (the statistics and the mask's rows),
// the data plane (4 bits a pixel) and the clock plane (2 bits a pixel: the clock channel's own trace).
enum class EyeStatus : uint8_t {
    Waiting,      // No record folded yet.
    Locked,       // The last record was folded.
    NoSignal,     // The data swings less than a few ADC codes.
    FewBits,      // Fewer edges than the clock needs: lengthen the time/div.
    NoClock,      // A clock mode without the other channel on, or without edges on it.
    Undersampled, // Fewer than two samples a unit interval: shorten the time/div.
    Unstable,     // The edges fit no bit rate (or not the one set).
    Count
};
// What the eye's history holds now. Levels and amplitudes are in the data channel's ADC codes (its
// metadata turns them into volts); times are in seconds.
struct EyeResult {
    EyeStatus status = EyeStatus::Waiting;
    EyeClock clock = EyeClock::Recovered;
    bool fewSamples = false;    // Fewer than four samples a unit interval: edges are interpolated coarsely.
    bool phaseGaps = false;     // The sample clock repeats the same phases of the bit: parts of the UI are never sampled.
    bool beyondBandwidth = false; // A bit rate above half the input bandwidth: the scope closes the eye itself.
    // The edges rise or fall within two sample periods (a fast square at a long time/div): an edge between
    // two samples is timed only to within one of them, so jitter and edge times are upper limits and the
    // width a lower one.
    bool edgesUnresolved = false;
    double bitRate = 0, samplesPerUi = 0, uis = 0; // The last record's rate; bits folded in the history.
    double threshold = 0;       // The last record's decision level, in codes.
    bool levels = false;        // high/low: means at the bit's centre; height: the opening between their 3 sigma.
    double high = 0, low = 0, sigmaHigh = 0, sigmaLow = 0, height = 0, amplitude = 0, q = 0;
    bool timing = false;        // Edge timing against the clock: RMS and peak-to-peak jitter, the width they leave.
    double jitterRms = 0, jitterPp = 0, widthUi = 0;
    bool crossing = false;      // Where rising and falling edges cross, in percent of the swing.
    double crossingPercent = 0;
    bool rise = false, fall = false; // 10-90 % edge times.
    double riseTime = 0, fallTime = 0;
    bool setupHold = false;     // Clock modes: the shortest data stability before and after the clock edge.
    double setup = 0, hold = 0;
    bool baud = false;          // Uart with a bit rate set: how far the line's own rate is from it.
    double baudErrorPercent = 0;
    bool mask = false;          // A mask is on: the traces that crossed it (pixel visits) and the bits it saw.
    bool maskTested = false; // At least one record folded since changing the mask.
    double maskHits = 0;
    bool maskFailed() const { return maskTested && maskHits >= 0.5; }
};
class EyeHistory {
public:
    static constexpr unsigned DataLevels = 16, ClockLevels = 4;
    static constexpr unsigned StripHeight = 16;      // The scale strip below the eye, when there is room.
    static constexpr unsigned Coverage = 64;         // Phase bins the gaps check uses.
    // Bound the fold in strides (one sample or about 1/20 of a slow bit) and the drawing
    // in unit intervals. Keep full-rate samples within a stride for edge timing.
    static constexpr unsigned SampleBudget = 65536, DrawBudget = 1024;
    static constexpr unsigned ScratchCount = 2048;   // Edge intervals the rate estimate reads (the caller's floats).
    static constexpr double BandwidthHz = 50e6;      // ZT703S/ZT706S analog input bandwidth.
    // The rows a plot `height` rows high shows the eye in: the strip takes its bottom when there is room.
    static constexpr unsigned rows(unsigned height) { return height >= 3 * StripHeight ? height - StripHeight : height; }
    // The window's first unit interval: the eye's opening is centred (on the bit's middle, or on the
    // clock edge the data is sampled on).
    static double left(const EyeOptions &options) {
        return options.clocked() ? -0.5 * options.window : 0.5 - 0.5 * options.window;
    }
    // The opening the mask is in (at the window's middle), in unit intervals.
    static double centre(const EyeOptions &options) { return options.clocked() ? 0 : 0.5; }
    // The mask's hexagon: half-widths at the threshold (outer) and at its flat top (inner), in UI, and
    // its half-height in fractions of the swing.
    struct MaskShape { double outer = 0, inner = 0, height = 0; };
    static MaskShape maskShape(EyeMask mask);
    EyeHistory(uint8_t *bytes, size_t size) : bytes_(bytes), size_(bytes ? size : 0) {}
    // The bytes a plot of this size needs; fits(): whether they are lent.
    static size_t bytesFor(unsigned width, unsigned height);
    bool fits(unsigned width, unsigned height) const { return bytesFor(width, rows(height)) <= size_; }
    bool empty() const;
    unsigned width() const;
    unsigned height() const; // Rows of the eye (rows() of the plot it was made for).
    uint32_t records() const;
    // Folds one record into the planes and statistics. `axes` (two: CH1, CH2) place each channel's codes on the plot's
    // rows (Model's, as Y-T draws them); `scratch` holds ScratchCount floats the call may overwrite.
    // Returns the record's status; a record not folded leaves the eye as it was.
    EyeStatus add(const scope::FrameView &frame, const EyeOptions &options, const Axis *axes, unsigned width,
                  unsigned plotHeight, float *scratch, uint32_t now);
    // EyeOptions::history: halves every count and statistic once each half-life. True when it did.
    bool age(uint32_t now, uint8_t history);
    void clear();
    void changeMask(EyeMask mask, const Axis &axis); // Reposition even on HOLD and start counting again.
    EyeResult result() const;
    // The planes as a painter reads them: one unit interval `width` columns wide, which the window
    // repeats (column(x) of the plot's column x, over its first `shown` columns); a pixel's levels
    // 0 (never crossed) .. DataLevels-1 and 0 .. ClockLevels-1. Null planes: nothing folded yet.
    struct Planes {
        const uint8_t *data = nullptr, *clock = nullptr;
        uint16_t width = 0, height = 0, shown = 0;
        int16_t offset = 0;
        unsigned column(unsigned x) const {
            const int c = (int(x) + offset) % int(width);
            return unsigned(c < 0 ? c + width : c);
        }
        uint8_t level(unsigned x, unsigned y) const {
            const unsigned i = y * width + x;
            return uint8_t(data[i >> 1] >> ((i & 1) * 4) & 15);
        }
        uint8_t clockLevel(unsigned x, unsigned y) const {
            const unsigned i = y * width + x;
            return clock ? uint8_t(clock[i >> 2] >> ((i & 3) * 2) & 3) : 0;
        }
        // The mask's plane columns in row y, [left, right]; false outside it (or without a mask).
        const uint8_t *maskLeft = nullptr, *maskRight = nullptr;
        bool mask(unsigned y, uint16_t &l, uint16_t &r) const {
            if (!maskLeft || y >= height) return false;
            std::memcpy(&l, maskLeft + 2 * y, 2); std::memcpy(&r, maskRight + 2 * y, 2);
            return l <= r;
        }
    };
    Planes planes() const;
    bool hasClockTrace() const;
    // The mask's plane columns in row y (of the eye), [left, right]; false outside the mask or without one.
    bool maskSpan(unsigned y, uint16_t &left, uint16_t &right) const;
    // The mask's six corners in the window's middle opening as the last record placed them (plot pixels;
    // false: no mask).
    bool maskCorners(int16_t (&x)[6], int16_t (&y)[6]) const;
    // The last record's threshold row (-1: none) and, in a clock mode, the column of the sampling edge.
    int thresholdRow() const;
    int edgeColumn() const;

    struct Header; // The statistics at the start of the bytes (eye.cpp).

private:
    void placeMask(Header &header, EyeMask mask, const Axis &axis);
    bool load(Header &header) const;
    void store(const Header &header);
    uint8_t *data(const Header &header);
    const uint8_t *data(const Header &header) const;
    uint8_t *clock(const Header &header);
    const uint8_t *clock(const Header &header) const;
    uint8_t *bytes_;
    size_t size_;
};
} // namespace openosc::plot
