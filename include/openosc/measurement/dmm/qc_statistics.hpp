#pragma once
#include "openosc/measurement/dmm/qc_check.hpp"
#include <cstdint>

namespace openosc::dmm {
// QC check statistics (docs/DMM_QC_CHECK.md#statistics), made by Nikonist: the parts' settled values (the
// ones QC counts and logs) against the limits in force: how many, PASS and FAIL, mean, standard deviation
// (of the sample, n - 1), min and max, process capability and a histogram.
//
//   Cp  = (upper - lower) / 6 sigma: the spread against the tolerance;
//   Cpk = min(upper - mean, mean - lower) / 3 sigma: the same, an off-centre batch counted.
//
// Over all parts since the limits were set (running sums, numerically stable), or over the last N parts
// (Windows): the newest Ring values are always kept, so a change of N needs no new parts. The histogram
// spans the limits with a quarter of the tolerance on each side: 16 of its Bins inside the limits, 4 on
// each side; a value beyond its ends counts in the end bin (and says so). QC's verdict chooses between
// the bins inside and outside the limits: a value on a limit passes.
class QcStatistics {
public:
    static constexpr unsigned Bins = 24, InsideFirst = 4, InsideLast = 19, Ring = 200, FewParts = 30;
    static constexpr uint16_t Windows[] = {0, 25, 50, 100, 200}; // 0: all parts.
    static constexpr unsigned WindowCount = sizeof Windows / sizeof *Windows;
    enum class Capability : uint8_t { None, Poor, Marginal, Capable }; // < 1, 1 .. 1.33, >= 1.33.
    // What Cp and Cpk say together, one line under the figures: good; a good spread near a limit (Cpk
    // 1 .. 1.33) or too near it (Cpk < 1); a spread that just fits (Cp 1 .. 1.33), centred enough or not;
    // a spread wider than the tolerance (Cp < 1); None: no Cp or Cpk yet.
    enum class Verdict : uint8_t { None, Good, NearUpper, NearLower, FailUpper, FailLower, Tight, TightOff, Wide };
    static Capability grade(double ratio) { return ratio >= 1.33 ? Capability::Capable : ratio >= 1.0 ? Capability::Marginal : Capability::Poor; }
    struct Summary {
        uint32_t count = 0, passes = 0, fails = 0;
        double mean = 0, sigma = 0, minimum = 0, maximum = 0, lower = 0, upper = 0;
        bool capable = false; // Cp and Cpk known: two parts at least, a spread, limits apart.
        double cp = 0, cpk = 0;
        uint32_t bins[Bins]{};
        bool below = false, above = false; // A value beyond the histogram's ends.
        Capability capability() const { return capable ? grade(cpk) : Capability::None; }   // Cpk's.
        Capability cpCapability() const { return capable ? grade(cp) : Capability::None; }
        Verdict verdict() const {
            if (!capable) return Verdict::None;
            if (cpk >= 1.33) return Verdict::Good;
            if (cp < 1.0) return Verdict::Wide;
            const bool high = mean >= (lower + upper) / 2;
            if (cp < 1.33) return cpk >= 1.0 ? Verdict::Tight : Verdict::TightOff;
            if (cpk >= 1.0) return high ? Verdict::NearUpper : Verdict::NearLower;
            return high ? Verdict::FailUpper : Verdict::FailLower;
        }
    };
    // Empty, for these limits (lower <= upper).
    void reset(double lower, double upper);
    bool limits(double lower, double upper) const { return lower == lower_ && upper == upper_; }
    void add(double value, bool pass); // A part counted, with QC's verdict on it.
    uint32_t count() const { return count_; }
    // Over all parts (window 0) or the last `window` of them (at most Ring).
    Summary summary(unsigned window = 0) const;
    // The histogram bin of a value with its verdict, and whether it lies beyond the histogram (-1 below,
    // 1 above, 0 within).
    unsigned bin(double value, bool pass, int &beyond) const;
    static unsigned window(unsigned index) { return Windows[index < WindowCount ? index : 0]; }

private:
    static void capability(Summary &s);
    double lower_ = 0, upper_ = 0, middle_ = 0;
    uint32_t count_ = 0, passes_ = 0;
    double mean_ = 0, m2_ = 0, minimum_ = 0, maximum_ = 0; // Welford.
    uint32_t bins_[Bins]{};
    bool below_ = false, above_ = false;
    float ring_[Ring]{}; // value - middle_, newest at head_ - 1 (precision kept for values far from zero).
    uint8_t passed_[Ring / 8]{}; // The verdicts of the ring's parts.
    uint16_t head_ = 0, filled_ = 0;
};
static_assert(QcStatistics::WindowCount == QcSettings::StatisticsWindows, "QcSettings::statisticsWindow indexes QcStatistics::Windows");
} // namespace openosc::dmm
