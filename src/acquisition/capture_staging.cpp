#ifdef OPENOSC_GD32H737
#include "openosc/gd32h737/capture_staging.hpp"
#include "stm32h7xx.h"
#include <algorithm>
#include <cstring>

namespace openosc::gd32 {
namespace {
auto *const channel = MDMA_Channel5; // Channel 4 serves display copies.
bool complete() {
    return (channel->CISR & (MDMA_CISR_TEIF | MDMA_CISR_CTCIF)) == MDMA_CISR_CTCIF;
}
}
void CaptureStaging::configure(scope::CaptureBuffer &buffer, bool fast) {
    enabled_ = fast && buffer.words() && (buffer.region & scope::AcquisitionArena::Slots);
    if (!enabled_) return;
    __HAL_RCC_MDMA_CLK_ENABLE();
    buffer.segmentTransfers = Words;
    copied_ = 0;
}
uint16_t *CaptureStaging::lane(unsigned index) {
    return scope::AcquisitionArena::stagingMemory() + index * 2 * Words;
}
bool CaptureStaging::copy(const scope::CaptureBuffer &buffer, uint64_t segment, uint32_t remaining) {
    // At 600 MHz and 150 MS/s a lane consumes one transfer every 16 CPU
    // cycles. The worst measured pair took 16,558 cycles alongside display
    // copies. Reserve 24,576 cycles, including MDMA setup and bus jitter.
    constexpr uint32_t minimumRemaining = 1536;
    if (remaining < minimumRemaining || (pending_ && !complete())) return false;
    // Copy two 8 KiB blocks in one request. Use short bursts so the capture
    // FIFOs can drain while MDMA reads SRAM0 and SRAM1. The destination
    // stride stays one full AXI bank even in the two-slot configurations.
    constexpr uint32_t bytes = Words * sizeof(uint16_t);
    constexpr uint32_t gap = scope::AcquisitionArena::BankBytes - bytes;
    static_assert(bytes <= 0xffff && gap <= 0xffff);
    channel->CIFCR = 0x1f;
    channel->CTCR = MDMA_CTCR_SWRM | MDMA_CTCR_TRGM_1 | MDMA_CTCR_PKE |
                    (63U << MDMA_CTCR_TLEN_Pos) | (1U << MDMA_CTCR_SBURST_Pos) | (1U << MDMA_CTCR_DBURST_Pos) |
                    (2U << MDMA_CTCR_SSIZE_Pos) | (3U << MDMA_CTCR_DSIZE_Pos) |
                    (2U << MDMA_CTCR_SINCOS_Pos) | (3U << MDMA_CTCR_DINCOS_Pos) |
                    (2U << MDMA_CTCR_SINC_Pos) | (2U << MDMA_CTCR_DINC_Pos);
    channel->CBNDTR = bytes | (1U << MDMA_CBNDTR_BRC_Pos);
    channel->CSAR = reinterpret_cast<uintptr_t>(lane(0) + (segment & 1) * Words);
    channel->CDAR = buffer.segmentAddress(0, segment);
    channel->CBRUR = bytes | (gap << 16);
    channel->CLAR = 0;
    channel->CTBR = 0;
    channel->CMAR = 0;
    __DSB();
    constexpr uint32_t start = MDMA_CCR_EN | MDMA_CCR_PL_1;
    channel->CCR = start;
    channel->CCR = start | MDMA_CCR_SWRQ;
    pending_ = true;
    copied_ = (segment + 1) * Words;
    return true;
}
bool CaptureStaging::drain() {
    if (!pending_) return true;
    for (unsigned i = 0; i < 20000; ++i) {
        if (channel->CISR & (MDMA_CISR_CTCIF | MDMA_CISR_TEIF)) break;
    }
    const bool ok = complete();
    channel->CCR = 0;
    for (unsigned i = 0; i < 10000; ++i) {
        if (!(channel->CCR & MDMA_CCR_EN) && !(channel->CISR & MDMA_CISR_CRQA)) {
            __DSB();
            pending_ = false;
            return ok;
        }
    }
    return false;
}
bool CaptureStaging::finish(const scope::CaptureBuffer &buffer, uint64_t end) const {
    if (!enabled_) return true;
    // A freeze can preempt a pending segment IRQ. The foreground owns both
    // rings until publication. Append only the guaranteed prefix of each lane.
    for (unsigned i = 0; i < 2; ++i) {
        const uint64_t count = end / 4 + (i < end % 4);
        if (count > copied_ + 2 * Words) return false;
        for (uint64_t pos = copied_; pos < count; pos += Words) {
            const auto n = std::min<uint64_t>(count - pos, Words);
            std::memcpy(buffer.lanes[i] + pos % buffer.laneTransfers, lane(i) + pos % (2 * Words), n * sizeof(uint16_t));
        }
    }
    return true;
}
}
#endif
