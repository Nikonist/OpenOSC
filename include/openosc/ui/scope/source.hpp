#pragma once
#include "openosc/ui/scope/model.hpp"
#include "openosc/ui/scope/channel_filter.hpp"

namespace openosc::plot {
class Source {
public:
    // `filters`: Channel > Filter, for the channels' own traces (prepareFilters); none in other views.
    Source(const scope::FrameView &frame, const Options &options, Statistics &statistics, const ChannelFilters *filters = nullptr);
    bool sample(uint32_t index, int32_t (&values)[3]);
    bool interpolate(int64_t positionQ16, int32_t (&values)[3]);
    bool enabled(unsigned channel) const { return channel < 3 && enabled_[channel]; }
    double mathDivisionQ8(int divisions) const;
    static constexpr int32_t MathLimitQ8 = (1 << 30) - 1;
    // MATH's combination of the two inputs, a value whose constants a sample loop keeps in registers.
    // Both inputs are signed ADC codes in Q8, including any per-sample correction.
    struct Combination {
        int64_t ratioQ24 = 16777216;
        int32_t zero1Q8 = 0, zero2Q8 = 0; // Bounded by 2^23 (|zero code| <= 32768).
        __attribute__((always_inline)) int32_t operator()(int32_t first, int32_t second) const {
            return clamp(first - zero1Q8 + int64_t(second - zero2Q8) * ratioQ24 / 16777216);
        }
        // A ratio within 32 bits (below 128 in magnitude) lets narrow() give the same value.
        bool narrowRatio() const { return ratioQ24 == int32_t(ratioQ24); }
        // One 32 x 32-bit product for codes of at most 32768 in magnitude: both differences stay
        // within 2^23 + 2^15 and the scaled one within 2^30 + 2^22, so the sum fits 32 bits. The
        // bias truncates toward zero as the division does.
        __attribute__((always_inline)) int32_t narrow(int32_t first, int32_t second) const {
            const int64_t product = int64_t(second - zero2Q8) * int32_t(ratioQ24);
            return clamp(first - zero1Q8 + int32_t((product + (product < 0 ? 0xFFFFFF : 0)) >> 24));
        }
        template <class T> __attribute__((always_inline)) static int32_t clamp(T value) {
            return int32_t(value < -MathLimitQ8 ? -MathLimitQ8 : value > MathLimitQ8 ? MathLimitQ8 : value);
        }
    };
    // Inline in the projection's sample loop, with the limits compared directly (no call).
    __attribute__((always_inline)) int32_t combine(int32_t first, int32_t second) const { return combination_(first, second); }
    const Combination &combination() const { return combination_; }
    // Advanced MATH (Math::Multiply onwards, docs/SCOPE_MATH.md): its value at a record index, in Q8 of its own unit
    // (mathUnitPerQ8). The filters, the integral, the average and the notch keep a state that steps forward from a
    // warm-up point before the span the projection reads (prepareMath, once per projection, with the samples a
    // column covers); a few earlier outputs are kept for interpolation, which looks a little back.
    bool advanced() const { return advanced_; }
    // Out of line: the projection's loop calls them (on the GD32H737 that loop is in its fast RAM, which has no
    // room for them).
    // `edge`: the record position of the screen's left edge, where the integral is zero (below 0: `first`).
    [[gnu::noinline]] bool prepareMath(uint32_t first, uint32_t last, double columnSamples, double edge = -1);
    [[gnu::noinline]] int32_t mathAt(uint32_t index);
    MathIssue mathIssue() const { return issue_; }
    // What one Q8 of the MATH trace is worth, in its unit (calibrated: volts at the probe tip; else codes), and
    // the unit's text ("V", "V\xc2\xb2", "V/s", "V\xc2\xb7s", "" for a ratio; "cnt" and its kin uncalibrated).
    double mathUnitPerQ8() const { return unitPerQ8_; }
    const char *mathUnit() const { return unit_; }
    unsigned mathReference() const { return reference_; } // The channel whose calibration MATH's volts follow.
    [[gnu::noinline]] static double niceStep(double wanted); // The 1-2-5 step at or above `wanted`.
    // Channel > Filter: MATH's low-pass, high-pass and notch (the same Filter) on a channel's own trace.
    // prepareFilters takes the span the projection reads, once per projection, as prepareMath; a filter
    // it cannot apply (filterIssue) leaves its channel unfiltered. sample() and interpolate() then give
    // the filtered values; filteredQ8 one channel's alone, in its codes in Q8 (its zero included).
    [[gnu::noinline]] void prepareFilters(uint32_t first, uint32_t last);
    bool filtering() const { return filtered_[0] || filtered_[1]; }
    bool filtered(unsigned channel) const { return channel < 2 && filtered_[channel]; }
    MathIssue filterIssue(unsigned channel) const { return channel < 2 ? filterIssue_[channel] : MathIssue::None; }
    [[gnu::noinline]] int32_t filteredQ8(uint32_t index, unsigned channel);

private:
    uint8_t byteAt(uint32_t index, unsigned channel) const;
    uint8_t resolved(uint8_t byte, uint32_t index, unsigned channel) const;
    uint16_t word(uint32_t position) const { // FourBanks: lane position & 3, lane offset position >> 2.
        // (Not InterleavedCh1: its points come from FrameView::code.)
        return split_.historyWords ? split_.word(banks_, position & 3, position >> 2, ring_ >> 2) : banks_[position & 3][position >> 2];
    }
    const scope::FrameView &frame_; // InterleavedCh1 is read through it (its pairs and correction).
    const uint16_t *banks_[4]{};
    scope::SplitHistory split_{};
    uint32_t count_ = 0, origin_ = 0, ring_ = 0, mask_ = 0;
    scope::Layout layout_ = scope::Layout::Linear;
    bool valid_ = false, powerOfTwo_ = false;
    const Options &options_;
    Statistics &statistics_;
    bool enabled_[3]{}, read_[2]{};
    Combination combination_;
    // Advanced MATH.
    int32_t rawQ8(uint32_t index, unsigned channel) const; // One input's code in Q8, less its zero.
    [[gnu::noinline]] int32_t step(uint32_t index);        // The stateful operations' next output.
    [[gnu::noinline]] void restart(uint32_t index);
    double span(unsigned channel) const; // The largest |rawQ8| of an input: its ADC span less its zero.
    bool advanced_ = false;
    MathIssue issue_ = MathIssue::None;
    Math op_ = Math::Off;
    unsigned input_ = 0, reference_ = 0;
    int32_t zeroQ8_[2]{};
    double unitPerQ8_ = 1.0 / 256;
    const char *unit_ = "cnt";
    uint32_t first_ = 0, last_ = 0, half_ = 1, window_ = 16;
    double scale_ = 1;           // Integral, derivative: the factor to the trace's Q8.
    double edge_ = 0;            // Integral: the left edge's record position.
    double x1_ = 0, sum_ = 0;    // Integral, average.
    // A second-order resonator per mains harmonic. With an input it evaluates a Goertzel
    // sum. Without one it generates the fitted sinusoid for subtraction.
    struct Harmonic {
        double factor = 0, value = 0, delta = 0, sine = 0, cosine = 0;
        void advance(double input) {
            delta += input - factor * value;
            value += delta;
        }
    };
    // One input's filter, MATH's and each channel's: a second-order Butterworth low-pass or high-pass
    // (bilinear transform), or the mains notch (a fit over [first, last) and its resonators).
    struct Filter {
        FilterKind kind = FilterKind::Off;
        unsigned input = 0;
        double hz = 0;                       // Low-pass, high-pass: the cutoff.
        uint32_t first = 0, last = 0, warmup = 0;
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; // The biquad.
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        double omega = 0;
        Harmonic hum[3]{};
        double angle(uint32_t index) const { return omega * (index - (double(first) + last - 1) * 0.5); }
    };
    // Its coefficients for `fs` (the notch: its fit). Not None: it cannot apply (cutoff, period).
    [[gnu::noinline]] MathIssue design(Filter &filter, double fs);
    [[gnu::noinline]] MathIssue fitNotch(Filter &filter, double fs);
    void seedNotch(Filter &filter, uint32_t index);
    void settle(Filter &filter, uint32_t &start); // Its state at `start` (moved back by a warm-up).
    double stepFilter(Filter &filter, uint32_t index);
    Filter filter_;              // MATH's low-pass, high-pass, notch.
    uint32_t next_ = 0;                 // The index the state's next output is for (0 with none yet).
    bool started_ = false;
    static constexpr unsigned Kept = 8;
    int32_t kept_[Kept]{};              // The outputs of next_ - Kept .. next_ - 1.
    // Channel > Filter. Their states live outside the Source, off the projection's stack: one Source
    // filters at a time.
    struct ChannelState {
        Filter filter;
        uint32_t next = 0;
        bool started = false;
        int32_t kept[Kept]{};
    };
    static ChannelState channels_[2];
    bool wanted_[2]{}, filtered_[2]{};
    MathIssue filterIssue_[2]{};
};
} // namespace openosc::plot
