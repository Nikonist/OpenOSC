#include "openosc/storage/spi_bus.hpp"
#include "openosc/platform/board.hpp"
#ifdef OPENOSC_APPLICATION
#include "openosc/storage/storage_admission.hpp"
#include "openosc/storage/read_deadline.hpp"
#endif

namespace openosc {
bool SpiBus::initialize() {
    __HAL_RCC_SPI4_CLK_ENABLE();
    __HAL_RCC_SPI4_FORCE_RESET();
    __HAL_RCC_SPI4_RELEASE_RESET();
#ifndef OPENOSC_GD32H737
    RCC_PeriphCLKInitTypeDef clock{};
    clock.PeriphClockSelection = RCC_PERIPHCLK_SPI4;
#ifdef OPENOSC_APPLICATION
    clock.Spi45ClockSelection=RCC_SPI45CLKSOURCE_HSI; // Fixed64 MHz across core200/280 profiles.
#else
    clock.Spi45ClockSelection = RCC_SPI45CLKSOURCE_PCLK2;
#endif
    if (HAL_RCCEx_PeriphCLKConfig(&clock) != HAL_OK) return false;
#endif
    GPIO_InitTypeDef gpio{};
    gpio.Pin = GPIO_PIN_2 | GPIO_PIN_5 | GPIO_PIN_6;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF5_SPI4;
    HAL_GPIO_Init(GPIOE, &gpio);
    HAL_GPIO_WritePin(GPIOE, GPIO_PIN_4, GPIO_PIN_SET);
    gpio.Pin = GPIO_PIN_4;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    HAL_GPIO_Init(GPIOE, &gpio);
    handle_.Instance = SPI4;
    handle_.Init.Mode = SPI_MODE_MASTER;
    handle_.Init.Direction = SPI_DIRECTION_2LINES;
    handle_.Init.DataSize = SPI_DATASIZE_8BIT;
    handle_.Init.CLKPolarity = SPI_POLARITY_HIGH;
    handle_.Init.CLKPhase = SPI_PHASE_2EDGE;
    handle_.Init.NSS = SPI_NSS_SOFT;
#ifdef OPENOSC_APPLICATION
    handle_.Init.BaudRatePrescaler=SPI_BAUDRATEPRESCALER_8;
#else
    handle_.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_16;
#endif
    handle_.Init.FirstBit = SPI_FIRSTBIT_MSB;
    handle_.Init.NSSPMode = SPI_NSS_PULSE_DISABLE;
    handle_.Init.NSSPolarity = SPI_NSS_POLARITY_LOW;
    handle_.Init.FifoThreshold = SPI_FIFO_THRESHOLD_01DATA;
#ifdef OPENOSC_GD32H737
    // GD32 SPI3 forbids AFCTL in full-duplex master mode.
    handle_.Init.MasterKeepIOState = SPI_MASTER_KEEP_IO_STATE_DISABLE;
#else
    handle_.Init.MasterKeepIOState = SPI_MASTER_KEEP_IO_STATE_ENABLE;
#endif
    if (HAL_SPI_Init(&handle_)!=HAL_OK) return false;
#ifdef OPENOSC_GD32H737
    // GD32 CFG0.BYTEN selects one FIFO byte per access for both CPU and DMA.
    constexpr uint32_t byteEnable = 1U << 23;
    SPI4->CFG1 |= byteEnable;
#endif
#if defined(OPENOSC_APPLICATION) && !defined(OPENOSC_GD32H737)
    dma_.initialize();
#endif
    return true;
}

bool SpiBus::transfer(const uint8_t* write, uint8_t* read, uint16_t size) {
#if defined(OPENOSC_APPLICATION) && !defined(OPENOSC_GD32H737)
    return dma_.transfer(write, read, size);
#elif defined(OPENOSC_GD32H737)
    // Keep both directions enabled across command and payload. The STM32 HAL
    // switches direction and packs multiple frames into one register access.
    const uint32_t start = Board::milliseconds();
#ifdef OPENOSC_APPLICATION
    const uint32_t timeout = storage::ReadDeadline::cap(start, 100);
    if (!timeout) return false;
#else
    constexpr uint32_t timeout = 100;
#endif
    auto ready = [start, timeout](uint32_t flags) {
        for (;;) {
            const uint32_t status = SPI4->SR;
            if (status & (SPI_SR_OVR | SPI_SR_MODF | SPI_SR_TIFRE)) return false;
            if ((status & flags) == flags) return true;
            if (uint32_t(Board::milliseconds() - start) >= timeout) return false;
        }
    };
    SPI4->CR1 = SPI_CR1_SSI;
    SPI4->IFCR = SPI_IFCR_EOTC | SPI_IFCR_TXTFC | SPI_IFCR_OVRC | SPI_IFCR_TIFREC | SPI_IFCR_MODFC;
    SPI4->CR2 = size;
    SPI4->CR1 |= SPI_CR1_SPE;
    SPI4->CR1 |= SPI_CR1_CSTART;
    bool ok = true;
    for (uint16_t i = 0; i < size; ++i) {
#ifdef OPENOSC_APPLICATION
        if (!(i & 127U) && uint32_t(Board::milliseconds() - start) >= timeout) { ok = false; break; }
#endif
        if (!ready(SPI_SR_TXP)) { ok = false; break; }
        *reinterpret_cast<volatile uint8_t*>(&SPI4->TXDR) = write ? write[i] : 0xff;
        if (!ready(SPI_SR_RXP)) { ok = false; break; }
        const uint8_t byte = *reinterpret_cast<volatile uint8_t*>(&SPI4->RXDR);
        if (read) read[i] = byte;
    }
    ok = ok && ready(SPI_SR_EOT | SPI_SR_TXC);
    SPI4->CR1 &= ~SPI_CR1_SPE;
    return ok;
#else
    if (write) return HAL_SPI_Transmit(&handle_, const_cast<uint8_t*>(write), size, 100) == HAL_OK;
    return HAL_SPI_Receive(&handle_, read, size, 100) == HAL_OK;
#endif
}

bool SpiBus::transaction(const uint8_t* command, uint16_t commandSize,
                         const uint8_t* write, uint8_t* read, size_t size) {
    if (!command || !commandSize || (size && !write && !read) || (write && read)) return false;
#if defined(OPENOSC_APPLICATION) && defined(OPENOSC_GD32H737)
    // Give the whole SPI3 polling transaction priority over fast capture
    // before asserting chip select, including reads from NOR.
    if (!StorageAdmission::begin()) return false;
#elif defined(OPENOSC_APPLICATION)
    // Nested in a transfer in progress (StorageAdmission): refused before chip select changes. A
    // failed stop of an ended transfer is no transaction in progress; SpiDma retries it first.
    if (StorageAdmission::active() && !StorageAdmission::stuck()) return false;
#endif
    GPIOE->BSRR = uint32_t(GPIO_PIN_4) << 16;
    bool success = transfer(command, nullptr, commandSize);
    while (success && size) {
        const uint16_t chunk = size > 4096 ? 4096 : size;
        success = transfer(write, read, chunk);
        if (write) write += chunk;
        if (read) read += chunk;
        size -= chunk;
        Board::service();
    }
    GPIOE->BSRR = GPIO_PIN_4;
#if defined(OPENOSC_APPLICATION) && defined(OPENOSC_GD32H737)
    StorageAdmission::end(true, nullptr);
#endif
    return success;
}
}

