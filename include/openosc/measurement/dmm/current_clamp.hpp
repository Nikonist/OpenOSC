#pragma once
#include <cstdint>

namespace openosc::dmm {
// An external current clamp on the V jack (GitHub #741): its output as the clamp is marked. V and mV,
// DC and AC, then read its current. Every scale is a power of ten, so the reading keeps the meter's own
// digits: only the decimal point and the unit move (Session).
struct CurrentClamp {
    enum Scale : uint8_t { Off, MillivoltsPerAmpere100, MillivoltsPerAmpere10, MillivoltsPerAmpere1, Count };
    // The power of ten from volts to amperes: 100 mV/A is 10 A per volt.
    static constexpr int exponent(Scale scale) { return int(scale); }
    static constexpr double amperesPerVolt(Scale scale) {
        double factor = 1;
        for (int i = 0; i < exponent(scale); ++i) factor *= 10;
        return factor;
    }
    static constexpr unsigned millivoltsPerAmpere(Scale scale) { return scale == Off ? 0 : unsigned(1000 / amperesPerVolt(scale)); }
    // The clamp's marking, the same in every language; empty for Off.
    static constexpr const char *name(Scale scale) {
        constexpr const char *names[] = {"", "100 mV/A", "10 mV/A", "1 mV/A"};
        static_assert(sizeof names / sizeof *names == Count);
        return scale < Count ? names[scale] : "";
    }
};
static_assert(CurrentClamp::millivoltsPerAmpere(CurrentClamp::MillivoltsPerAmpere100) == 100 &&
              CurrentClamp::millivoltsPerAmpere(CurrentClamp::MillivoltsPerAmpere10) == 10 &&
              CurrentClamp::millivoltsPerAmpere(CurrentClamp::MillivoltsPerAmpere1) == 1);
// Where a current clamp's reading (Result::clamp) was measured: the voltage function and its range.
struct ClampReading {
    static constexpr uint8_t NoRange = 0xFF;
    CurrentClamp::Scale scale = CurrentClamp::Off;
    uint8_t function = 0, range = NoRange; // The dmm::Function and the index in its Ranges table.
    bool active() const { return scale != CurrentClamp::Off; }
};
} // namespace openosc::dmm
