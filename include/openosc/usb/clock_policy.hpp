#pragma once
#include "openosc/settings/run_mode.hpp"
#include <cstdint>

namespace openosc::usb {
// What the instrument's USB data link needs from the clock profile that runs. PLL3 (STM32) and PLL1Q
// (GD32) supply 48 MHz independently of it, so every profile carries the link; the HSI fallback does
// not. Charging, VBUS sensing and the battery do not depend on it; Recovery's MSC is a separate device.
//
// The STM32 PHY takes its supply from the 3.3 V rail, which reads about 2.95 V on the bench ZT703S: a
// load step that takes it below about 2.9 V for 50 us releases D+, and the host sees a disconnect.
// Above 200 MHz the steps are large enough for that, so while a host is there
// - a fast capture starts gradually (scope::SoftStart);
// - RailGuard watches the rail at the overclocked profile, where the foreground code alone can do it.
struct ClockPolicy {
    static constexpr bool allows(uint32_t activeMode) { return activeMode < RunModeCount; }
#ifdef OPENOSC_GD32H737
    static constexpr bool softCapture(uint32_t) { return false; }
#else
    static constexpr bool softCapture(uint32_t activeMode) { return activeMode && allows(activeMode); }
#endif
    static constexpr bool guardsRail(uint32_t activeMode) { return activeMode == OverclockedRunMode; }
};
} // namespace openosc::usb
