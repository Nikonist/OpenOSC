// Freestanding Cortex-M7 routine loaded into AXI SRAM by scripts/gd32_swd.py.
// Each call handles one verified staging buffer, then halts for the debugger.
#include "openosc/companion/debug_access.hpp"
#include "openosc/gd32h737/fmc.hpp"
#include "openosc/update/layout.hpp"

namespace {
using namespace openosc;
using namespace gd32h737::fmc;
using namespace layout;

bool complete() {
    for (unsigned left = 16000000; left; --left) {
        const auto status = reg(Status);
        if (status & Busy) continue;
        reg(Status) = status & (Done | Errors);
        return !(status & Errors);
    }
    return false;
}

bool writeBlock(uint32_t address, uint32_t bytes, bool commit) {
    using Access = companion::DebugAccess;
    if (!bytes || bytes > BLOCK_BYTES || (bytes & 3) || address % SectorBytes ||
        !matchingDensity() || !Access::unprotected(*reinterpret_cast<volatile const uint32_t *>(Access::Options)) ||
        (reg(0x50) & 0xff) != 0x87) return false;
    const bool app = address >= ApplicationBase && address < FlashEnd && bytes <= FlashEnd - address;
    const bool boot = address >= LoaderBase && address < FactoryBase && bytes <= FactoryBase - address;
    if (!app && !(FIRST_INSTALL && boot)) return false;
    if (commit && (bytes != 16 || (address != ApplicationBase && address != LoaderBase))) return false;
    auto *dst = reinterpret_cast<volatile uint32_t *>(address);
    auto *src = reinterpret_cast<const uint32_t *>(STAGING);
    if (!complete() || !unlockController()) return false;
    struct Relock {
        ~Relock() { if (!(reg(Status) & Busy)) reg(Control) = Locked; }
    } relock;
    // First installation only writes blank flash. Updates never touch Recovery.
    if (!FIRST_INSTALL && !commit) {
        for (unsigned off = 0; off < bytes; off += SectorBytes) {
            startErase(address + off);
            if (!complete()) return false;
            reg(Control) = 0;
        }
    }
    for (unsigned i = 0; i < bytes / 4; ++i)
        if (dst[i] != UINT32_MAX) return false;
    // Commit the header (or the initial stack pointer on blank silicon) last.
    for (unsigned i = bytes / 4; i-- > 0;) {
        if (!(i & 255)) *reinterpret_cast<volatile uint32_t *>(0x58004800) = 0xaaaa; // Reload an active FWDGT.
        if (src[i] == UINT32_MAX) continue;
        startProgram(dst + i, src[i]);
        if (!complete() || dst[i] != src[i]) return false;
        reg(Control) = 0;
    }
    return true;
}
}

extern "C" [[noreturn, gnu::section(".entry")]] void run(uint32_t address, uint32_t bytes, uint32_t commit) {
    __asm volatile("cpsid i" ::: "memory");
    const bool ok = writeBlock(address, bytes, commit != 0);
    *reinterpret_cast<volatile uint32_t *>(RESULT) = ok ? 1 : 2;
    __asm volatile("dsb\nbkpt 0" ::: "memory");
    for (;;) __asm volatile("wfi");
}
