#pragma once
#include <cstdint>

namespace openosc::gd32h737::fmc {
// GD32H73x/75x user manual, section 3.3. Run from SRAM during erase and programming.
constexpr uintptr_t Fmc = 0x52002000;
constexpr uint32_t Key = 0x04, Control = 0x0c, Status = 0x10, Address = 0x14;
constexpr uint32_t Locked = 1, Program = 2, Erase = 4, CheckErased = 16, Start = 128;
constexpr uint32_t Busy = 1, Done = 1u << 16;
constexpr uint32_t Errors = (3u << 17) | (15u << 23);
inline volatile uint32_t &reg(uint32_t offset) {
    return *reinterpret_cast<volatile uint32_t *>(Fmc + offset);
}
inline bool matchingDensity() {
    return (*reinterpret_cast<volatile const uint32_t *>(0x1ff0f7e0u) >> 16) == 3840;
}
inline bool unlockController() {
    if (reg(Control) & Locked) {
        reg(Key) = 0x45670123;
        reg(Key) = 0xcdef89ab;
    }
    return !(reg(Control) & Locked);
}
inline void startErase(uint32_t address) {
    reg(Control) = Erase;
    reg(Address) = address;
    reg(Control) = Erase | Start;
    __asm volatile("dsb" ::: "memory");
}
inline void startProgram(volatile uint32_t *word, uint32_t value) {
    reg(Control) = Program | CheckErased;
    *word = value;
    __asm volatile("dsb" ::: "memory");
}
} // namespace openosc::gd32h737::fmc
