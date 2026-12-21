#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace openosc::generator {
// The voltage at code 4095, entered by the user. Only the editor converts volts back to codes.
struct DacScale {
    static constexpr uint16_t Default = 2540, Minimum = 1000, Maximum = 2600;
    static constexpr unsigned Top = 4095;
    static bool valid(unsigned mv) { return mv >= Minimum && mv <= Maximum; }
    uint16_t millivolts = Default;

    // Round 50 mV to an even number of codes so amplitude steps move both ends equally.
    int step() const { return 2 * int((25 * Top + millivolts / 2) / millivolts); }
    unsigned centivolts(unsigned code) const { return (code * millivolts + 5 * Top) / (10 * Top); }
    void voltage(unsigned code, char *out, size_t size) const {
        const unsigned v = centivolts(code);
        std::snprintf(out, size, "%u.%02u V", v / 100, v % 100);
    }
    void range(unsigned minimum, unsigned maximum, char *out, size_t size, const char *prefix = "") const {
        const unsigned a = centivolts(minimum), b = centivolts(maximum);
        std::snprintf(out, size, "%s%u.%02u-%u.%02u V", prefix, a / 100, a % 100, b / 100, b % 100);
    }
};
} // namespace openosc::generator
