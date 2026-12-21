#pragma once
#include <cstdint>

namespace openosc::gd32::usb {
// USBHS0's clocks and supply in the RCU and PMU (GD32H73x_75x User Manual chapters 6 and 5).
// PLL1Q supplies 48 MHz to the embedded FS PHY from the 25 MHz crystal
// (/5 x96 /10), independent of the system clock.
class Clock {
public:
    // The 48 MHz source selected and running, the bus clock on and the core held through a reset
    // pulse. False when no 48 MHz source became stable.
    static bool enable();
    // The core reset, its bus clock off. The 48 MHz source is left running.
    static void disable();
    // VDD33USB detector on, then USB33RF (bounded). False: the supply is not ready.
    static bool supplyReady();
};
} // namespace openosc::gd32::usb
