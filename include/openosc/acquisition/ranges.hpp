#pragma once
#include <cstdint>

namespace openosc::scope {
class VoltageRanges {
public:
    static constexpr uint32_t Values[] = {20, 40, 50, 100, 200, 500, 1000, 2000, 2500, 5000, 10000};
    static constexpr unsigned Count = sizeof(Values) / sizeof(*Values);
    static bool index(uint32_t millivolts, unsigned &output) {
        for (unsigned i = 0; i < Count; ++i)
            if (Values[i] == millivolts) {
                output = i;
                return true;
            }
        return false;
    }
    static bool contains(uint32_t millivolts) {
        unsigned result;
        return index(millivolts, result);
    }
    static constexpr uint32_t millivolts(unsigned index) { return index < Count ? Values[index] : 0; }
    // The 1-2-5 sequence of the V/div keys (GitHub #649). 40 mV and 2.5 V stay ranges of their own:
    // Auto Setup, the Channel menu, SCPI, calibration and saved settings keep using them.
    static constexpr bool standard(unsigned index) {
        if (index >= Count) return false;
        uint32_t mantissa = Values[index];
        while (mantissa >= 10 && mantissa % 10 == 0) mantissa /= 10;
        return mantissa == 1 || mantissa == 2 || mantissa == 5;
    }
    // The next range a key selects from `index`, up (direction > 0) or down, at the ends unchanged.
    // `every`: each range in turn; otherwise the next 1-2-5 one, also from 40 mV or 2.5 V.
    static constexpr unsigned step(unsigned index, int direction, bool every) {
        if (index >= Count || !direction) return index;
        if (direction > 0) {
            for (unsigned next = index + 1; next < Count; ++next)
                if (every || standard(next)) return next;
        } else {
            for (unsigned next = index; next-- > 0;)
                if (every || standard(next)) return next;
        }
        return index;
    }
};
static_assert(VoltageRanges::standard(0) && !VoltageRanges::standard(1) && !VoltageRanges::standard(8) &&
              VoltageRanges::standard(VoltageRanges::Count - 1), "40 mV and 2.5 V lie outside the 1-2-5 sequence");
} // namespace openosc::scope
