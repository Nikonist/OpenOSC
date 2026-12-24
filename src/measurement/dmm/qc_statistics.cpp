#include "openosc/measurement/dmm/qc_statistics.hpp"
#include <algorithm>
#include <cmath>

namespace openosc::dmm {
void QcStatistics::reset(double lower, double upper) {
    *this = QcStatistics();
    lower_ = std::min(lower, upper);
    upper_ = std::max(lower, upper);
    middle_ = (lower_ + upper_) / 2;
}
unsigned QcStatistics::bin(double value, bool pass, int &beyond) const {
    double span = upper_ - lower_;
    if (!(span > 0)) span = std::max(std::fabs(middle_) * 0.01, 1e-12); // Min = Max: a window of 1 % around it.
    const double first = (lower_ + upper_) / 2 - span * 0.75, width = span * 1.5 / Bins;
    const double position = (value - first) / width;
    beyond = position < 0 ? -1 : position >= Bins ? 1 : 0;
    const unsigned at = beyond < 0 ? 0 : beyond > 0 ? Bins - 1 : unsigned(position);
    if (pass) return std::clamp(at, InsideFirst, InsideLast);
    return value < middle_ ? std::min(at, InsideFirst - 1) : std::max(at, InsideLast + 1);
}
void QcStatistics::add(double value, bool pass) {
    if (!std::isfinite(value)) return;
    ++count_;
    if (pass) ++passes_;
    const double delta = value - mean_;
    mean_ += delta / count_;
    m2_ += delta * (value - mean_);
    minimum_ = count_ == 1 ? value : std::min(minimum_, value);
    maximum_ = count_ == 1 ? value : std::max(maximum_, value);
    int beyond = 0;
    ++bins_[bin(value, pass, beyond)];
    below_ = below_ || beyond < 0;
    above_ = above_ || beyond > 0;
    ring_[head_] = float(value - middle_);
    if (pass) passed_[head_ / 8] |= uint8_t(1U << (head_ % 8)); else passed_[head_ / 8] &= uint8_t(~(1U << (head_ % 8)));
    head_ = uint16_t((head_ + 1) % Ring);
    if (filled_ < Ring) ++filled_;
}
void QcStatistics::capability(Summary &s) {
    s.capable = s.count >= 2 && s.sigma > 0 && s.upper > s.lower && std::isfinite(s.sigma);
    if (!s.capable) return;
    s.cp = (s.upper - s.lower) / (6 * s.sigma);
    s.cpk = std::min(s.upper - s.mean, s.mean - s.lower) / (3 * s.sigma);
}
QcStatistics::Summary QcStatistics::summary(unsigned window) const {
    Summary s;
    s.lower = lower_;
    s.upper = upper_;
    if (!window || window >= count_) window = 0; // The window holds every part: the same as all of them.
    if (!window) {
        s.count = count_;
        s.passes = passes_;
        s.fails = count_ - passes_;
        s.mean = mean_;
        s.sigma = count_ >= 2 ? std::sqrt(m2_ / (count_ - 1)) : 0;
        s.minimum = minimum_;
        s.maximum = maximum_;
        std::copy(bins_, bins_ + Bins, s.bins);
        s.below = below_;
        s.above = above_;
    } else {
        window = std::min<unsigned>(window, filled_);
        double mean = 0, m2 = 0;
        for (unsigned k = 0; k < window; ++k) {
            const unsigned at = (head_ + Ring - 1 - k) % Ring;
            const double value = middle_ + double(ring_[at]);
            const bool pass = passed_[at / 8] & (1U << (at % 8));
            ++s.count;
            if (pass) ++s.passes;
            const double delta = value - mean;
            mean += delta / s.count;
            m2 += delta * (value - mean);
            s.minimum = s.count == 1 ? value : std::min(s.minimum, value);
            s.maximum = s.count == 1 ? value : std::max(s.maximum, value);
            int beyond = 0;
            ++s.bins[bin(value, pass, beyond)];
            s.below = s.below || beyond < 0;
            s.above = s.above || beyond > 0;
        }
        s.fails = s.count - s.passes;
        s.mean = mean;
        s.sigma = s.count >= 2 ? std::sqrt(m2 / (s.count - 1)) : 0;
    }
    capability(s);
    return s;
}
} // namespace openosc::dmm
