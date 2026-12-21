#pragma once
#include <cstdint>

namespace openosc::companion {
// Both targets expose the effective protection byte at the same address:
// STM32H7B0 FLASH_OPTSR_CUR.RDP and GD32H737 FMC_OBSTAT0_EFT.SPC.
// Read the effective status, never the shadow register for programming option bytes.
struct DebugAccess {
    static constexpr uint32_t Options = 0x5200201cu;
    static constexpr bool unprotected(uint32_t options) { return ((options >> 8) & 0xffu) == 0xaau; }
    static constexpr bool cortexM7(uint32_t cpuid) { return (cpuid & 0xff00fff0u) == 0x4100c270u; }
};
} // namespace openosc::companion
