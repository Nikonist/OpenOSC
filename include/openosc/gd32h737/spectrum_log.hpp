#pragma once
#include "openosc/gd32h737/spectrum_tmu.hpp"
#include <cmath>
#include <cstring>

namespace openosc::gd32 {
// Convert the display coordinates of one FFT trace or waterfall row.
class SpectrumLog {
public:
    explicit SpectrumLog(bool enabled) : active_(enabled) {
        if (active_) SpectrumTmu::begin(SpectrumTmu::Mode::Log);
    }
    SpectrumLog(const SpectrumLog &) = delete;
    SpectrumLog &operator=(const SpectrumLog &) = delete;

    bool normalized(float magnitude, unsigned steps, float &value) {
        if (!active_ || !(magnitude > 0)) return false;
        if (magnitude <= 0.0128f) { value = 0; return true; }
        if (magnitude >= 128.f) { value = 1; return true; }
        // For magnitude = m * 2^e, 1 <= m < 2, input m/4 is always
        // in range. The scaled TMU result is ln(m/2)/4.
        uint32_t bits;
        std::memcpy(&bits, &magnitude, sizeof bits);
        const uint32_t input = ((bits & 0x7fffffU) | 0x800000U) << 6;
        const int exponent = int(bits >> 23) - 127 + 1 - 7; // full scale = 2^7
        int32_t output;
        if (!SpectrumTmu::logarithm(input, output)) return false;
        const float db = output * (4.f * 8.685889638f / 2147483648.f)
                       + exponent * 6.020599913f;
        value = (db + 80.f) / 80.f;
        // UM table 15-16 gives at most 2^-17 + 2^-20 Q31 error.
        // Recompute near a half-pixel or half-colour using libm.
        const float position = value * steps;
        return std::abs(position - int(position) - .5f) > steps * 1.e-5f;
    }
private:
    bool active_;
};
}
