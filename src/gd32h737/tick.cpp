#include "openosc/platform/board.hpp"

namespace {
volatile uint32_t ticks;
}

extern "C" HAL_StatusTypeDef HAL_InitTick(uint32_t priority) {
    if (SysTick_Config(SystemCoreClock / 1000U)) return HAL_ERROR;
    NVIC_SetPriority(SysTick_IRQn, priority);
    return HAL_OK;
}
extern "C" HAL_StatusTypeDef HAL_Init() {
    NVIC_SetPriorityGrouping(3);
    return HAL_InitTick(TICK_INT_PRIORITY);
}
extern "C" uint32_t HAL_GetTick() { return ticks; }
extern "C" void HAL_IncTick() { ++ticks; }
