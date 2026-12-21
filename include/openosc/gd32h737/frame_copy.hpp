#pragma once
#include <cstdint>

namespace openosc::gd32 {
// Synchronous copies between disjoint, non-cacheable RGB565 buffers in AXI SRAM.
struct FrameCopy {
    static bool transfer(void *destination, const void *source, uint32_t bytes, uint32_t rows, uint32_t gap);
};
}
