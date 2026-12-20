#include "openosc/update/internal_flash.hpp"
#include "openosc/update/layout.hpp"
#include "openosc/platform/board.hpp"
#include <cstring>

namespace openosc {
namespace {
// GD32H73x/75x user manual, section 3.3. Recovery runs in AXI SRAM throughout.
constexpr uintptr_t Fmc = 0x52002000;
constexpr uint32_t Key = 0x04, Control = 0x0c, Status = 0x10, Address = 0x14;
constexpr uint32_t Locked = 1, Program = 2, Erase = 4, CheckErased = 16, Start = 128;
constexpr uint32_t Busy = 1, Done = 1u << 16;
constexpr uint32_t Errors = (3u << 17) | (15u << 23);
volatile uint32_t &reg(uint32_t offset) {
    return *reinterpret_cast<volatile uint32_t *>(Fmc + offset);
}
constexpr bool writable(uint32_t address, size_t size) {
    return address >= layout::ApplicationBase && address < layout::FlashEnd &&
           size && size <= layout::FlashEnd - address;
}
static_assert(layout::SectorBytes == 4096 && layout::FlashEnd == 0x083c0000);
static_assert(!writable(layout::LoaderBase, 4) && !writable(layout::CalibrationBase, 4));
static_assert(writable(layout::FlashEnd - 4, 4) && !writable(layout::FlashEnd - 4, 8));
}

bool InternalFlash::fail(const char *message) {
    error_ = message;
    return false;
}

bool InternalFlash::wait(uint32_t) {
    const uint32_t start = Board::milliseconds();
    while (reg(Status) & Busy) {
        if (Board::milliseconds() - start >= 1000) return fail("GD32 FLASH TIMEOUT");
        Board::service();
    }
    const uint32_t flags = reg(Status);
    reg(Status) = flags & (Done | Errors);
    return !(flags & Errors) || fail("GD32 FLASH ERROR");
}

bool InternalFlash::unlock(uint32_t address) {
    // Read the factory density word before touching the FMC key register.
    const auto density = *reinterpret_cast<volatile const uint32_t *>(0x1ff0f7e0);
    if ((density >> 16) != (layout::FlashEnd - layout::LoaderBase) / 1024)
        return fail("GD32 FLASH SIZE MISMATCH");
    if (!wait(address)) return false;
    if (reg(Control) & Locked) {
        reg(Key) = 0x45670123;
        reg(Key) = 0xcdef89ab;
    }
    return !(reg(Control) & Locked) || fail("GD32 FLASH LOCKED");
}

// Keep the validation boundary intact even when LTO can infer constraints
// from the current installer callers (notably a nonzero write length).
[[gnu::noipa]] bool InternalFlash::eraseSector(uint32_t address) {
    if ((address % layout::SectorBytes) || !writable(address, layout::SectorBytes))
        return fail("PROTECTED FLASH ERASE REJECTED");
    if (!unlock(address)) return false;
    reg(Control) = Erase;
    reg(Address) = address;
    reg(Control) = Erase | Start;
    __DSB();
    const bool ok = wait(address);
    reg(Control) = 0;
    if (!ok) return false;
    const auto *words = reinterpret_cast<volatile const uint32_t *>(address);
    for (unsigned i = 0; i < layout::SectorBytes / sizeof(uint32_t); ++i)
        if (words[i] != UINT32_MAX) return fail("GD32 ERASE VERIFY FAILED");
    return true;
}

[[gnu::noipa]] bool InternalFlash::program(uint32_t address, const void *data, size_t size) {
    if (!data || !writable(address, size) || (address | size) % layout::ProgramBytes)
        return fail("PROTECTED FLASH WRITE REJECTED");
    if (!unlock(address)) return false;
    const auto *source = static_cast<const uint8_t *>(data);
    // The installer commits the 16-byte header prefix last. Use individual
    // 32-bit writes with a completion barrier and readback for each word.
    // Write the first magic word last so an interrupted commit stays invalid.
    for (size_t position = 0; position < size; position += 4) {
        const size_t offset = address == layout::ApplicationBase ? size - position - 4 : position;
        uint32_t value;
        std::memcpy(&value, source + offset, sizeof value);
        if (value == UINT32_MAX) continue;
        auto *word = reinterpret_cast<volatile uint32_t *>(address + offset);
        reg(Control) = Program | CheckErased;
        *word = value;
        __DSB();
        const bool ok = wait(address + offset);
        reg(Control) = 0;
        if (!ok) return false;
        if (*word != value) return fail("GD32 FLASH READBACK FAILED");
        if (!(offset & 255)) Board::service();
    }
    return true;
}

void InternalFlash::lock() { reg(Control) = Locked; }
} // namespace openosc
