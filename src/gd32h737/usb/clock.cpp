#include "openosc/gd32h737/clocks.hpp"
#include "openosc/gd32h737/usb/clock.hpp"
#include "openosc/platform/board.hpp"
#include "openosc/usb/supply_ready.hpp"

namespace openosc::gd32::usb {
namespace {
constexpr uint32_t Usbhs0 = 1U << 14;
volatile uint32_t &pmuCtl2() { return *reinterpret_cast<volatile uint32_t *>(0x58005810U); }
constexpr uint32_t Usb33DetectorEnable = 1U << 24, Usb33Ready = 1U << 26;
void reset() {
    gd32_enable(0x30, Usbhs0);
    gd32_enable(0x10, Usbhs0);
    __DSB();
    gd32_release(0x10, Usbhs0);
}
} // namespace

bool Clock::enable() {
    if (!gd32h737::Clocks::configureUsb()) return false;
    reset();
    return true;
}
void Clock::disable() {
    reset();
    gd32_release(0x30, Usbhs0);
}

bool Clock::supplyReady() {
    pmuCtl2() |= Usb33DetectorEnable;
    return openosc::usb::supplyReady([] { return (pmuCtl2() & Usb33Ready) != 0; }, Board::milliseconds, 10, 2000000);
}
} // namespace openosc::gd32::usb
