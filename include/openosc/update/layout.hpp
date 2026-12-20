#pragma once
#include "openosc/board/current.hpp"
#include <cstdint>

namespace openosc::layout {
#ifdef OPENOSC_GD32H737
// Recovery owns reset. Reserve the next 128 KiB for board data, outside the update range.
constexpr uint32_t LoaderBase = 0x08000000;
constexpr uint32_t FactoryBase = 0x08020000;
constexpr uint32_t SectorBytes = 4096;
constexpr uint32_t FlashEnd = 0x083C0000;
constexpr uint32_t BoardId = OPENOSC_BOARD == 703 ? 0x47373033 : 0x47373036; // G703 / G706
#else
constexpr uint32_t FactoryBase = 0x08000000;
constexpr uint32_t LoaderBase = 0x08020000;
constexpr uint32_t SectorBytes = 8192;
constexpr uint32_t FlashEnd = board::Current::FlashEnd;
constexpr uint32_t BoardId = board::Current::ImageBoardId;
#endif
constexpr uint32_t FactoryBytes = 0x20000;
// Stable 128 KiB reservation, including space for future Recovery features.
constexpr uint32_t LoaderBytes = 0x20000;
constexpr uint32_t ApplicationBase = 0x08000000 + FactoryBytes + LoaderBytes;
constexpr uint32_t HeaderBytes = 1024;
constexpr uint32_t VectorBase = ApplicationBase + HeaderBytes;
constexpr uint32_t MaxPayload = FlashEnd - VectorBase;
constexpr uint32_t ProgramBytes = 16;
constexpr uint32_t CalibrationBase = FactoryBase + 0x1c000;
static_assert(ApplicationBase >= FactoryBase + FactoryBytes && ApplicationBase >= LoaderBase + LoaderBytes);
static_assert((VectorBase & 1023U) == 0);
static_assert(ApplicationBase == 0x08040000);
static_assert(LoaderBase % SectorBytes == 0 && LoaderBytes % SectorBytes == 0);
}

