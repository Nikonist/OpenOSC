#include "openosc/gd32h737/frame_copy.hpp"
#include "stm32h7xx.h"

namespace openosc::gd32 {
bool FrameCopy::transfer(void *destination, const void *source, uint32_t bytes, uint32_t rows, uint32_t gap) {
    // Use the widest access supported on every row, including rectangles
    // beginning on odd pixels. MDMA shortens the final burst as needed.
    const auto alignment = reinterpret_cast<uintptr_t>(destination) | reinterpret_cast<uintptr_t>(source) | bytes | gap;
    if ((alignment & 1) || !bytes || bytes > 0x1ffff || !rows || rows > 4096 || gap > 0xffff) return false;
    const uint32_t width = (alignment & 2) ? 1 : (alignment & 4) ? 2 : 3;
    const uint32_t config = MDMA_CTCR_SWRM | MDMA_CTCR_TRGM_1 |
        (63U << MDMA_CTCR_TLEN_Pos) | (3U << MDMA_CTCR_SBURST_Pos) | (3U << MDMA_CTCR_DBURST_Pos) |
        (width << MDMA_CTCR_SSIZE_Pos) | (width << MDMA_CTCR_DSIZE_Pos) |
        (width << MDMA_CTCR_SINCOS_Pos) | (width << MDMA_CTCR_DINCOS_Pos) |
        (2U << MDMA_CTCR_SINC_Pos) | (2U << MDMA_CTCR_DINC_Pos);
    __HAL_RCC_MDMA_CLK_ENABLE();
    auto *channel = MDMA_Channel4;
    if (channel->CCR & MDMA_CCR_EN) return false;
    channel->CIFCR = 0x1f;
    channel->CTCR = config;
    channel->CBNDTR = bytes | ((rows - 1) << MDMA_CBNDTR_BRC_Pos);
    channel->CSAR = reinterpret_cast<uintptr_t>(source);
    channel->CDAR = reinterpret_cast<uintptr_t>(destination);
    channel->CBRUR = gap | (gap << 16);
    channel->CLAR = 0;
    channel->CTBR = 0;
    channel->CMAR = 0;
    __DSB();
    channel->CCR = MDMA_CCR_EN;
    channel->CCR = MDMA_CCR_EN | MDMA_CCR_SWRQ;
    for (unsigned i = 0; i < 200000; ++i) {
        const uint32_t state = channel->CISR;
        if (state & MDMA_CISR_TEIF) break;
        if (state & MDMA_CISR_CTCIF) {
            __DSB();
            return true;
        }
    }
    channel->CCR = 0;
    for (unsigned i = 0; i < 10000; ++i) {
        if (!(channel->CCR & MDMA_CCR_EN) && !(channel->CISR & MDMA_CISR_CRQA)) {
            __DSB();
            return false;
        }
    }
    // GD32 capture does not use the split-history MDMA channels. Stop the
    // only writer before the synchronous CPU fallback touches its target.
    gd32_enable(0x18, 1U << 3);
    gd32_release(0x18, 1U << 3);
    __DSB();
    return false;
}
}
