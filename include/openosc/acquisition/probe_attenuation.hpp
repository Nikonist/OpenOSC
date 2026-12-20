#pragma once
#include <cstdint>

namespace openosc::scope {
// Probe presets shared by the channel editor and SCPI, in ascending order. Stored ratios remain
// numeric. A preset scales the readings only. The 10000:1 preset supports high-voltage probes
// such as the Hantek HT25 (issue #97).
class ProbeAttenuation {
public:
    static constexpr uint32_t Values[] = {1, 10, 20, 50, 100, 200, 500, 1000, 10000};
    // The largest numerator a saved ratio may have (the denominator keeps its own 1000 limit).
    static constexpr uint32_t MaximumNumerator = 10000;
    static constexpr unsigned Count = sizeof Values / sizeof Values[0];
    static constexpr bool contains(double factor) {
        for (auto value : Values) if (value == factor) return true;
        return false;
    }
    // The adjacent preset to a saved ratio, wrapping at either end. Comparing fractions keeps
    // non-preset ratios from settings meaningful until the user adjusts them.
    static constexpr uint32_t step(uint32_t numerator, uint32_t denominator, int direction) {
        if (!direction) return numerator;
        if (direction > 0) {
            for (auto value : Values) if (uint64_t(value) * denominator > numerator) return value;
            return Values[0];
        }
        for (unsigned i = Count; i-- > 0;)
            if (uint64_t(Values[i]) * denominator < numerator) return Values[i];
        return Values[Count - 1];
    }
    // MENU's quick cycle on the Probe row (GitHub #595): 1:1, 10:1, 100:1, then 1:1 again. Any other
    // ratio goes up to the next of those three, or wraps to 1:1 above 100:1.
    static constexpr uint32_t Cycle[] = {1, 10, 100};
    static constexpr uint32_t cycle(uint32_t numerator, uint32_t denominator) {
        for (auto value : Cycle) if (uint64_t(value) * denominator > numerator) return value;
        return Cycle[0];
    }
    // The preset's place in Values; Count for a ratio that is none of them.
    static constexpr unsigned index(uint32_t value) {
        for (unsigned i = 0; i < Count; ++i) if (Values[i] == value) return i;
        return Count;
    }
};
static_assert([] {
    for (const uint32_t value : ProbeAttenuation::Cycle) if (ProbeAttenuation::index(value) == ProbeAttenuation::Count) return false;
    return true;
}(), "MENU's probe cycle takes presets only");
// step() and the editor's option order rely on ascending presets that a saved ratio may hold.
static_assert([] {
    uint32_t previous = 0;
    for (const uint32_t value : ProbeAttenuation::Values) {
        if (value <= previous || value > ProbeAttenuation::MaximumNumerator) return false;
        previous = value;
    }
    return true;
}(), "Probe presets must ascend within the saved ratio limit");
} // namespace openosc::scope
