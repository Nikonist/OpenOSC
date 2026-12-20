#pragma once
#include <stdint.h>

// The shared drivers use the STM names for the compatible GPIO, timer,
// DMA, SPI and TLI register layouts. Clock gates live in a different RCU.
static inline volatile uint32_t *gd32_rcu(unsigned offset) {
    return (volatile uint32_t *)(uintptr_t)(0x58024400u + offset);
}
static inline void gd32_enable(unsigned offset, uint32_t mask) {
    volatile uint32_t *reg = gd32_rcu(offset);
    *reg |= mask;
    (void)*reg;
}
static inline void gd32_release(unsigned offset, uint32_t mask) {
    volatile uint32_t *reg = gd32_rcu(offset);
    *reg &= ~mask;
    (void)*reg;
}

#undef UID_BASE
#define UID_BASE 0x1ff0f7e8UL

#undef __HAL_RCC_DMA1_CLK_ENABLE
#define __HAL_RCC_DMA1_CLK_ENABLE() gd32_enable(0x30, 1u << 21 | 1u << 23)
#undef __HAL_RCC_DMA2_CLK_ENABLE
#define __HAL_RCC_DMA2_CLK_ENABLE() gd32_enable(0x30, 1u << 22 | 1u << 23)

#undef __HAL_RCC_DMA2D_CLK_ENABLE
#define __HAL_RCC_DMA2D_CLK_ENABLE() gd32_enable(0x38, 1u << 1)
#undef __HAL_RCC_DMA2D_FORCE_RESET
#define __HAL_RCC_DMA2D_FORCE_RESET() gd32_enable(0x18, 1u << 1)
#undef __HAL_RCC_DMA2D_RELEASE_RESET
#define __HAL_RCC_DMA2D_RELEASE_RESET() gd32_release(0x18, 1u << 1)
#undef __HAL_RCC_MDMA_CLK_ENABLE
#define __HAL_RCC_MDMA_CLK_ENABLE() gd32_enable(0x38, 1u << 3)

#undef __HAL_RCC_GPIOA_CLK_ENABLE
#define __HAL_RCC_GPIOA_CLK_ENABLE() gd32_enable(0x3c, 1u << 0)
#undef __HAL_RCC_GPIOB_CLK_ENABLE
#define __HAL_RCC_GPIOB_CLK_ENABLE() gd32_enable(0x3c, 1u << 1)
#undef __HAL_RCC_GPIOC_CLK_ENABLE
#define __HAL_RCC_GPIOC_CLK_ENABLE() gd32_enable(0x3c, 1u << 2)
#undef __HAL_RCC_GPIOD_CLK_ENABLE
#define __HAL_RCC_GPIOD_CLK_ENABLE() gd32_enable(0x3c, 1u << 3)
#undef __HAL_RCC_GPIOE_CLK_ENABLE
#define __HAL_RCC_GPIOE_CLK_ENABLE() gd32_enable(0x3c, 1u << 4)

#undef __HAL_RCC_TIM2_CLK_ENABLE
#define __HAL_RCC_TIM2_CLK_ENABLE() gd32_enable(0x40, 1u << 0)
#undef __HAL_RCC_TIM3_CLK_ENABLE
#define __HAL_RCC_TIM3_CLK_ENABLE() gd32_enable(0x40, 1u << 1)
#undef __HAL_RCC_TIM4_CLK_ENABLE
#define __HAL_RCC_TIM4_CLK_ENABLE() gd32_enable(0x40, 1u << 2)
#undef __HAL_RCC_TIM5_CLK_ENABLE
#define __HAL_RCC_TIM5_CLK_ENABLE() gd32_enable(0x40, 1u << 3)
#undef __HAL_RCC_TIM6_CLK_ENABLE
#define __HAL_RCC_TIM6_CLK_ENABLE() gd32_enable(0x40, 1u << 4)
#undef __HAL_RCC_TIM7_CLK_ENABLE
#define __HAL_RCC_TIM7_CLK_ENABLE() gd32_enable(0x40, 1u << 5)
#undef __HAL_RCC_USART3_CLK_ENABLE
#define __HAL_RCC_USART3_CLK_ENABLE() gd32_enable(0x40, 1u << 18)
#undef __HAL_RCC_UART5_CLK_ENABLE
#define __HAL_RCC_UART5_CLK_ENABLE() gd32_enable(0x40, 1u << 20)

#undef __HAL_RCC_TIM1_CLK_ENABLE
#define __HAL_RCC_TIM1_CLK_ENABLE() gd32_enable(0x44, 1u << 0)
#undef __HAL_RCC_TIM8_CLK_ENABLE
#define __HAL_RCC_TIM8_CLK_ENABLE() gd32_enable(0x44, 1u << 1)
#undef __HAL_RCC_TIM15_CLK_ENABLE
#define __HAL_RCC_TIM15_CLK_ENABLE() gd32_enable(0x44, 1u << 16)
#undef __HAL_RCC_USART6_CLK_ENABLE
#define __HAL_RCC_USART6_CLK_ENABLE() gd32_enable(0x44, 1u << 5)
#undef __HAL_RCC_USART6_FORCE_RESET
#define __HAL_RCC_USART6_FORCE_RESET() gd32_enable(0x24, 1u << 5)
#undef __HAL_RCC_USART6_RELEASE_RESET
#define __HAL_RCC_USART6_RELEASE_RESET() gd32_release(0x24, 1u << 5)
#undef __HAL_RCC_SPI4_CLK_ENABLE
#define __HAL_RCC_SPI4_CLK_ENABLE() gd32_enable(0x44, 1u << 13)
#undef __HAL_RCC_SPI4_FORCE_RESET
#define __HAL_RCC_SPI4_FORCE_RESET() gd32_enable(0x24, 1u << 13)
#undef __HAL_RCC_SPI4_RELEASE_RESET
#define __HAL_RCC_SPI4_RELEASE_RESET() gd32_release(0x24, 1u << 13)

#undef __HAL_RCC_LTDC_CLK_ENABLE
#define __HAL_RCC_LTDC_CLK_ENABLE() gd32_enable(0x48, 1u << 0)
#undef __HAL_RCC_LTDC_FORCE_RESET
#define __HAL_RCC_LTDC_FORCE_RESET() gd32_enable(0x28, 1u << 0)
#undef __HAL_RCC_LTDC_RELEASE_RESET
#define __HAL_RCC_LTDC_RELEASE_RESET() gd32_release(0x28, 1u << 0)

#undef __HAL_RCC_SYSCFG_CLK_ENABLE
#define __HAL_RCC_SYSCFG_CLK_ENABLE() gd32_enable(0x4c, 1u << 0)

#undef __HAL_RCC_LTDC_IS_CLK_ENABLED
#define __HAL_RCC_LTDC_IS_CLK_ENABLED() ((*gd32_rcu(0x48) & 1u) != 0)

// GD32H73x_75x DMAMUX request routing.
#undef DMA_REQUEST_UART5_RX
#define DMA_REQUEST_UART5_RX 79u
#undef DMA_REQUEST_SPI4_RX
#define DMA_REQUEST_SPI4_RX 97u
#undef DMA_REQUEST_SPI4_TX
#define DMA_REQUEST_SPI4_TX 98u
#undef DMA_REQUEST_USART6_TX
#define DMA_REQUEST_USART6_TX 86u
