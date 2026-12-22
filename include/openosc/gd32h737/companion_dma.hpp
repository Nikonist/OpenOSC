#pragma once
#include "openosc/platform/board.hpp"
#include "openosc/platform/dma_stream.hpp"

namespace openosc::gd32h737 {
// The H737 has no BDMA or LPTIM2/3. Use the two independent advanced
// timers TIMER15/16 and DMA0 channels 5/6, leaving the capture lanes free.
struct CompanionDma {
    static constexpr IRQn_Type TxIrq = DMA1_Stream5_IRQn, RxIrq = DMA1_Stream6_IRQn;
    static constexpr uint32_t TxMask = 0x3du << 6, RxMask = 0x3du << 16;
    static constexpr uint32_t Error = 0x0d, Half = 0x10, Complete = 0x20;

    static void enable() {
        __HAL_RCC_DMA1_CLK_ENABLE();
        gd32_enable(0x44, 3u << 17);
        gd32_enable(0x24, 3u << 17);
        gd32_release(0x24, 3u << 17);
    }
    static void disable() { gd32_release(0x44, 3u << 17); }
    static void prepare(TIM_TypeDef *timer, unsigned ticks) {
        timer->CR1 = 0;
        timer->DIER = 0;
        timer->PSC = 0;
        timer->ARR = ticks - 1;
        timer->EGR = TIM_EGR_UG;
        timer->SR = 0;
        timer->DIER = TIM_DIER_UDE;
    }
    static bool setup(const uint8_t *bits, unsigned bytes, const uint32_t *rx, unsigned samples,
                      unsigned ticks, unsigned oversample) {
        if (!DmaStream::disable(DMA1_Stream5) || !DmaStream::disable(DMA1_Stream6)) return false;
        DMA1->HIFCR = TxMask | RxMask;
        prepare(TIM16, ticks);
        DMAMUX1_Channel5->CCR = 118;
        DMA1_Stream5->PAR = reinterpret_cast<uint32_t>(&GPIOA->ODR) + 1;
        DMA1_Stream5->M0AR = reinterpret_cast<uint32_t>(bits);
        DMA1_Stream5->NDTR = bytes;
        DMA1_Stream5->FCR = 0;
        constexpr uint32_t config = DMA_SxCR_MINC | DMA_SxCR_TCIE | DMA_SxCR_TEIE | DMA_SxCR_DMEIE;
        DMA1_Stream5->CR = config | DMA_SxCR_DIR_0;
        if (rx) {
            prepare(TIM17, ticks / oversample);
            DMAMUX1_Channel6->CCR = 122;
            // GD32H73x user manual §10.4.5 requires word reads of GPIOx_ISTAT.
            // Reading the high byte by address returns zero even when PA13 is high.
            DMA1_Stream6->PAR = reinterpret_cast<uint32_t>(&GPIOA->IDR);
            DMA1_Stream6->M0AR = reinterpret_cast<uint32_t>(rx);
            DMA1_Stream6->NDTR = samples;
            DMA1_Stream6->FCR = 0;
            DMA1_Stream6->CR = config | DMA_SxCR_PSIZE_1 | DMA_SxCR_MSIZE_1 | DMA_SxCR_CIRC | DMA_SxCR_HTIE;
        }
        return true;
    }
    static void startTx() { DMA1_Stream5->CR |= DMA_SxCR_EN; TIM16->CR1 = TIM_CR1_CEN; }
    static void startRx() { DMA1_Stream6->CR |= DMA_SxCR_EN; TIM17->CR1 = TIM_CR1_CEN; }
    static uint32_t sent() {
        TIM16->CR1 = 0;
        const uint32_t status = DMA1->HISR & TxMask;
        DMA1->HIFCR = status;
        return status >> 6;
    }
    static uint32_t received() {
        const uint32_t status = DMA1->HISR & RxMask;
        DMA1->HIFCR = status;
        return status >> 16;
    }
    static bool stop() {
        TIM16->CR1 = TIM17->CR1 = 0;
        if (!DmaStream::disable(DMA1_Stream5) || !DmaStream::disable(DMA1_Stream6)) return false;
        DMA1->HIFCR = TxMask | RxMask;
        return true;
    }
};
} // namespace openosc::gd32h737
