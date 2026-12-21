#pragma once
#include <cstddef>
#include <cstdint>
#include "stm32h7xx_hal.h"
#if defined(OPENOSC_APPLICATION) && !defined(OPENOSC_GD32H737)
#include "openosc/storage/spi_dma.hpp"
#endif

namespace openosc {
class SpiBus {
public:
    bool initialize();
    bool transaction(const uint8_t* command, uint16_t commandSize,
                     const uint8_t* write, uint8_t* read, size_t size);
private:
    bool transfer(const uint8_t* write, uint8_t* read, uint16_t size);
    SPI_HandleTypeDef handle_{};
#if defined(OPENOSC_APPLICATION) && !defined(OPENOSC_GD32H737)
    SpiDma dma_;
#endif
};
}

