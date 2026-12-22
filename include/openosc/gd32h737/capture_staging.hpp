#pragma once
#include "openosc/acquisition/arena.hpp"

namespace openosc::gd32 {
// At full word rate four direct AXI writers saturate the AHB bridge.
// Stage one stream per DMA controller through the otherwise idle Roll ring.
class CaptureStaging {
public:
    void configure(scope::CaptureBuffer &buffer, bool fast);
    bool staged(unsigned index) const { return enabled_ && index < 2; }
    static uint16_t *lane(unsigned index);
    bool copy(const scope::CaptureBuffer &buffer, uint64_t segment, uint32_t remaining);
    bool drain();
    bool finish(const scope::CaptureBuffer &buffer, uint64_t end) const;

private:
    static constexpr uint32_t Words = scope::AcquisitionArena::AhbBytes / sizeof(uint16_t) / 4;
    uint64_t copied_ = 0;
    bool enabled_ = false, pending_ = false;
};
}
