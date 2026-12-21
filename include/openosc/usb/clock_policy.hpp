#pragma once
#include <cstdint>
#ifdef OPENOSC_GD32H737
#include "openosc/settings/run_mode.hpp"
#endif

namespace openosc::usb {
// On STM32 the instrument USB data link runs only at 200 MHz.
// At 360 MHz Root measured a configured device the host reset every 5-8 s (usbResets 53 -> 56 in 6 s,
// address 35 -> 0 -> 36; build/hardware/openosc-files-review/usb-icon-360-passive.json). On every
// other profile, and on the HSI fallback, the device is stopped. Charging, VBUS sensing and the battery
// do not depend on it; Recovery's MSC is a separate device.
struct ClockPolicy {
    static constexpr uint32_t Mode = 0;
#ifdef OPENOSC_GD32H737
    // PLL1Q supplies USB independently of the selected PLL0P clock.
    static constexpr bool allows(uint32_t activeMode) { return activeMode < RunModeCount; }
#else
    static constexpr bool allows(uint32_t activeMode) { return activeMode == Mode; }
#endif
};
} // namespace openosc::usb
