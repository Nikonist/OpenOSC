#pragma once

namespace openosc {
// The optional third function of F4 on the voltage and current inputs.
struct MeterF4 {
    bool temperature = true;
    bool currentLoop = true;
};
} // namespace openosc
