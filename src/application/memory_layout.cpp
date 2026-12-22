#include "openosc/application/memory_layout.hpp"
#include "openosc/update/image.hpp"
#include <cstdint>

// ld/application.ld: each region's origin and limit, where its linked objects end, the program's end in
// Flash (after the load images of .data and .dma_data) and the GUI heap's pool.
extern "C" const uint8_t __openosc_dtcm_origin[], __openosc_dtcm_end[], __openosc_dtcm_limit[], __openosc_axi_origin[],
    __openosc_axi_end[], __openosc_axi_limit[], __openosc_ahb_origin[], __openosc_ahb_end[], __openosc_ahb_limit[],
    __openosc_sram4_origin[], __openosc_sram4_end[], __openosc_sram4_limit[], __openosc_itcm_origin[], __openosc_itcm_end[],
    __openosc_itcm_limit[], __openosc_flash_origin[], __openosc_flash_end[], __openosc_image_end[], __openosc_gui_heap[];

namespace openosc {
namespace {
uint32_t address(const uint8_t *symbol) { return uint32_t(reinterpret_cast<uintptr_t>(symbol)); }
// A linker region: its origin, where its linked objects end, and its limit.
struct Region {
    const uint8_t *origin, *end, *limit;
};
struct Bank {
    const char *name;
    uint32_t start, bytes;
    Region region;
    bool stack;
    Region second; // A further region in the same bank, or none.
};
constexpr Region Dtcm{__openosc_dtcm_origin, __openosc_dtcm_end, __openosc_dtcm_limit};
constexpr Region Axi{__openosc_axi_origin, __openosc_axi_end, __openosc_axi_limit};
constexpr Region Ahb{__openosc_ahb_origin, __openosc_ahb_end, __openosc_ahb_limit};
constexpr Region Sram4{__openosc_sram4_origin, __openosc_sram4_end, __openosc_sram4_limit};
constexpr Region Itcm{__openosc_itcm_origin, __openosc_itcm_end, __openosc_itcm_limit};
// The RAM banks around the regions the linker configures in them: ITCM's first 1 KiB stays unused (no
// object at the null address) and DTCM's last 256 bytes keep the reset and Recovery request records;
// the main stack fills DTCM from the end of .bss to the region's limit.
#ifdef OPENOSC_GD32H737
// The GD32H737 with its factory option bytes (GD32H73x_75x user manual, table 1-4): 64 KiB ITCM, 128 KiB
// DTCM and 832 KiB AXI SRAM (its 512 KiB, then the shared RAM's 320 KiB), whose last 32 KiB hold region
// SRAM4. SRAM0-1 (32 KiB) hold the Roll ring.
const Bank banks[] = {
    {"DTCM", 0x20000000, 128U << 10, Dtcm, true, {}},
    {"AXI", 0x24000000, 832U << 10, Axi, false, Sram4},
    {"SRAM0-1", 0x30000000, 32U << 10, Ahb, false, {}},
    {"ITCM", 0x00000000, 64U << 10, Itcm, false, {}},
};
#else
// The STM32H7B0's RAM banks (RM0455).
const Bank banks[] = {
    {"DTCM", 0x20000000, 128U << 10, Dtcm, true, {}},
    {"AXI", 0x24000000, 1024U << 10, Axi, false, {}},
    {"AHB", 0x30000000, 128U << 10, Ahb, false, {}},
    {"SRAM4", 0x38000000, 32U << 10, Sram4, false, {}},
    {"ITCM", 0x00000000, 64U << 10, Itcm, false, {}},
};
#endif
bool regionOf(MemoryRegion &out, const Bank &bank, const Region &region) {
    return MemoryRegion::of(out, bank.name, bank.start, bank.bytes, address(region.origin), address(region.end),
                            address(region.limit), bank.stack);
}
} // namespace

void MemoryLayout::read(MemoryReport &report) {
    report.count = 0;
    report.heapBank = nullptr;
    const uint32_t heap = address(__openosc_gui_heap);
    for (const auto &bank : banks) {
        MemoryRegion region;
        if (!regionOf(region, bank, bank.region)) continue;
        // A bank with two regions: the first one's count takes the whole bank outside it as used, so
        // the second one's free bytes come off.
        if (bank.second.origin) {
            MemoryRegion second;
            if (!regionOf(second, bank, bank.second) || address(bank.second.origin) < address(bank.region.limit)) continue;
            region.used -= second.free();
        }
        if (heap - bank.start < bank.bytes) report.heapBank = bank.name;
        report.add(region);
    }
    // The application's Flash area: Recovery's image header, the linked program, then the board trailer
    // the build appends to it (scripts/package_image.py). The rest up to the board's end is free.
    MemoryRegion flash;
    if (MemoryRegion::of(flash, "Flash", layout::ApplicationBase, layout::FlashEnd - layout::ApplicationBase,
                         address(__openosc_flash_origin), address(__openosc_image_end) + uint32_t(sizeof(ImageTrailer)),
                         address(__openosc_flash_end)))
        report.add(flash);
}
} // namespace openosc
