#include "openosc/platform/dma_memory.hpp"
#include "openosc/platform/board.hpp"

namespace openosc {
void DmaMemory::initialize() {
    // GD32H73x §1.7/1.9 maps SP0 (AHB) and SP5 (TLI) like STM32
    // INI1 and INI6 (RM0455 §2.2). Give the capture FIFO priority over
    // CPU and graphics transfers. Scanout has the tightest deadline.
    GPV->AXI_INI1_READ_QOS=8; GPV->AXI_INI1_WRITE_QOS=8;
    GPV->AXI_INI6_READ_QOS=15;
    __DSB();
    MPU->CTRL = 0;
    for (unsigned region = 0; region < ((MPU->TYPE >> 8) & 255); ++region) {
        MPU->RNR = region;
        MPU->RASR = 0;
    }
    const auto ram = [](uint32_t size, uint32_t disabled = 0) {
        // Normal, shareable, non-cacheable, execute-never.
        return ARM_MPU_RASR(1, ARM_MPU_AP_FULL, 1, 1, 0, 0, disabled, size);
    };
    struct Region { uint32_t address, attributes; };
#ifdef OPENOSC_GD32H737
    const auto code = [](uint32_t disabled) {
        return ARM_MPU_RASR_EX(0, ARM_MPU_AP_RO,
            ARM_MPU_ACCESS_NORMAL(ARM_MPU_CACHEP_WB_WRA, ARM_MPU_CACHEP_WB_WRA, 0),
            disabled, ARM_MPU_REGION_SIZE_32KB);
    };
    // Limit speculative accesses to populated memory. Keep the default map
    // for peripherals and the system space (512 MiB subregions 2 and 7).
    // Higher region numbers override the background and the flash tail.
    constexpr Region regions[] = {
        {0, ARM_MPU_RASR(1, ARM_MPU_AP_NONE, 0, 0, 0, 0, 0x84, ARM_MPU_REGION_SIZE_4GB)},
        {0x00000000, ram(ARM_MPU_REGION_SIZE_64KB)},  // ITCM workspace
        {0x20000000, ram(ARM_MPU_REGION_SIZE_128KB)}, // DTCM
        {0x08000000, ARM_MPU_RASR(0, ARM_MPU_AP_RO, 0, 0, 1, 0, 0, ARM_MPU_REGION_SIZE_4MB)},
        {0x083c0000, ARM_MPU_RASR(1, ARM_MPU_AP_NONE, 0, 0, 0, 0, 0, ARM_MPU_REGION_SIZE_256KB)},
        {0x1ff00000, ARM_MPU_RASR(1, ARM_MPU_AP_RO, 0, 0, 0, 0, 0, ARM_MPU_REGION_SIZE_64KB)},
        {0x24000000, ram(ARM_MPU_REGION_SIZE_512KB)},
        {0x24080000, ram(ARM_MPU_REGION_SIZE_512KB, 0xe0)}, // Five 64 KiB shared RAM banks
        {0x30000000, ram(ARM_MPU_REGION_SIZE_32KB)},
        // application.ld reserves this range for CPU-only plot and glyph data.
        {0x24060000, ARM_MPU_RASR_EX(1, ARM_MPU_AP_FULL,
            ARM_MPU_ACCESS_NORMAL(ARM_MPU_CACHEP_WB_WRA, ARM_MPU_CACHEP_WB_WRA, 0),
            0, ARM_MPU_REGION_SIZE_128KB)},
        // Keep instruction fetches in dedicated AXI SRAM, on a different
        // target from the AXI capture banks.
        {0x24058000, code(0x07)}, // 0x2405b000, 20 KiB
        {0x24078000, code(0x07)}, // 0x2407b000, 20 KiB
    };
#else
    constexpr Region regions[] = {{0x24000000, ram(ARM_MPU_REGION_SIZE_1MB)},
                                  {0x30000000, ram(ARM_MPU_REGION_SIZE_128KB)},
                                  {0x38000000, ram(ARM_MPU_REGION_SIZE_32KB)}};
#endif
    for (unsigned i = 0; i < sizeof regions / sizeof *regions; ++i) {
        MPU->RNR = i;
        MPU->RBAR = regions[i].address;
        MPU->RASR = regions[i].attributes;
    }
    MPU->CTRL = MPU_CTRL_PRIVDEFENA_Msk | MPU_CTRL_ENABLE_Msk;
    __DSB();
    __ISB();
    SCB_EnableICache();
    SCB_EnableDCache();
}
} // namespace openosc
