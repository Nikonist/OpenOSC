#pragma once
#include "openosc/platform/board.hpp"
#include <cstdint>

namespace openosc::scope {
// A fast capture's start, spread over time for the USB PHY's supply (usb::ClockPolicy): first the ADC
// clock, then the DMA requests climb in even steps of their rate, so neither the converters with their
// data lines nor the four DMA lanes load the 3.3 V rail at once.
struct SoftStart {
    static constexpr uint32_t Steps = 16, StepUs = 25;
    // ADC periods, in timer ticks, that load the rail enough: every profile's fastest (2 to 4).
    static constexpr bool applies(uint32_t prescaler, uint32_t period) { return !prescaler && period <= 4; }
    // The timer period of `step` (1..Steps, the last one `full`): step/Steps of the final rate, in
    // whole multiples of `unit`, so that the requests keep their phase to the ADC clock.
    static constexpr uint32_t period(uint32_t full, uint32_t unit, uint32_t step) {
        return (full * Steps / step + unit - 1) / unit * unit;
    }
    // How much later than at the full rate the transfers of the climb arrive, with room for the
    // interrupts taken inside it.
    static constexpr uint32_t LateUs = StepUs * (Steps - 1) / 2 + 20;
    // One step's time. The core stays busy on purpose: a pause would be a load step of its own.
    static void hold() {
        const uint32_t start = DWT->CYCCNT, cycles = SystemCoreClock / 1000000 * StepUs;
        while (uint32_t(DWT->CYCCNT - start) < cycles) __NOP();
    }
};
} // namespace openosc::scope
