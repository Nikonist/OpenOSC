#pragma once
#include "openosc/gd32h737/peripherals.h"
#include <cmath>
#include <cstring>

namespace openosc::gd32 {
// The foreground owns the TMU for one FFT trace or waterfall row. Only
// display coordinates use its approximation. Measurements keep the FFT bins.
class SpectrumLog {
public:
    explicit SpectrumLog(bool enabled) : active_(enabled) {
        if (!active_ || configured_) return;
        // Keep the unit configured between rows. Repeated clock/reset
        // transactions would contend with the GPIO capture bus.
        gd32_enable(0x34, Clock);
        gd32_enable(0x14, Clock);
        gd32_release(0x14, Clock);
        // GD32H73x UM §15.5.1. Keep reserved bits 7:4 at reset (0x50).
        constexpr uint32_t Control = 0x50U | (1U << 8) | 8U; // Q1.31, scale 1, ln
        unit().control = Control;
        configured_ = active_ = unit().control == Control;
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
        unit().input = ((bits & 0x7fffffU) | 0x800000U) << 6;
        const int exponent = int(bits >> 23) - 127 + 1 - 7; // full scale = 2^7
        for (unsigned i = 0; i < 32; ++i) {
            if (!(unit().control & (1U << 31))) continue;
            const float db = unit().output * (4.f * 8.685889638f / 2147483648.f)
                           + exponent * 6.020599913f;
            value = (db + 80.f) / 80.f;
            // UM table 15-16 gives at most 2^-17 + 2^-20 Q31 error.
            // Recompute near a half-pixel or half-colour using libm.
            const float position = value * steps;
            return std::abs(position - int(position) - .5f) > steps * 1.e-5f;
        }
        configured_ = active_ = false; // Retry with a reset on the next row.
        return false;
    }
private:
    static constexpr uint32_t Clock = 1U << 7;
    struct Registers { volatile uint32_t control, input; volatile int32_t output; };
    static Registers &unit() { return *reinterpret_cast<Registers *>(0x48024400U); }
    inline static bool configured_ = false;
    bool active_;
};
}
