#pragma once
#include "openosc/gd32h737/peripherals.h"

namespace openosc::gd32 {
// The foreground alternates between estimating leakage and drawing. Consume
// all Q1.31 results before changing the TMU mode.
class SpectrumTmu {
public:
    // GD32H73x UM §15.5.1. Keep reserved bits 7:4 at reset. SinCos takes
    // angle/pi and modulus, ln takes one operand with a scale factor of 1.
    enum class Mode : uint32_t { SinCos = 0x50U | (1U << 20) | (1U << 19), Log = 0x50U | (1U << 8) | 8U };

    static void begin(Mode mode) {
        const auto control = uint32_t(mode);
        if (configured_ == control) return;
        if (!configured_) {
            // Reset only on first use or after a timeout to limit GPIO bus contention.
            constexpr uint32_t Clock = 1U << 7;
            gd32_enable(0x34, Clock);
            gd32_enable(0x14, Clock);
            gd32_release(0x14, Clock);
        }
        unit().control = control;
        configured_ = unit().control == control ? control : 0;
    }

    static bool logarithm(uint32_t input, int32_t &result) {
        if (configured_ != uint32_t(Mode::Log)) return false;
        unit().input = input;
        if (!ready()) return false;
        result = unit().output;
        return true;
    }

    static bool sinCos(int32_t angle, double &sine, double &cosine) {
        if (configured_ != uint32_t(Mode::SinCos)) return false;
        unit().input = uint32_t(angle);
        unit().input = 0x7fffffffU; // Unit modulus in Q1.31.
        if (!ready()) return false;
        cosine = unit().output * (1. / 2147483648.);
        sine = unit().output * (1. / 2147483648.);
        return true;
    }
private:
    static bool ready() {
        for (unsigned i = 0; i < 32; ++i)
            if (unit().control & (1U << 31)) return true;
        configured_ = 0; // Use software until the next batch.
        return false;
    }
    struct Registers { volatile uint32_t control, input; volatile int32_t output; };
    static Registers &unit() { return *reinterpret_cast<Registers *>(0x48024400U); }
    inline static uint32_t configured_ = 0;
};
}
