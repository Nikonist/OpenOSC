#include "openosc/screenshot/reader.hpp"
#include <cstring>
#ifdef OPENOSC_GD32H737
#include "openosc/gd32h737/frame_copy.hpp"
#endif

namespace openosc::screenshot {
namespace {
alignas(64) uint16_t pixels[BitmapLayout::Width*BitmapLayout::Height]
    __attribute__((section(".image_preview")));
}
uint16_t *previewMemory() { return pixels; }
uint16_t *snapshotFrame(const uint16_t *frame) {
#ifdef OPENOSC_GD32H737
    // Two equal blocks fit the 17-bit byte count.
    static_assert(sizeof pixels / 2 <= 0x1ffff);
    if (gd32::FrameCopy::transfer(pixels, frame, sizeof pixels / 2, 2, 0)) return pixels;
#endif
    std::memcpy(pixels, frame, sizeof pixels);
    return pixels;
}
} // namespace openosc::screenshot
