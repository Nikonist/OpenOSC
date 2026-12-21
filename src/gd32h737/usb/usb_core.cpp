#include "openosc/gd32h737/hot_code.h"
#include "openosc/platform/usb_core.hpp"
#include "openosc/gd32h737/usb/controller.hpp"

namespace openosc {
// noinline: keeps the register sequence out of the callers' frames (Board::initialize), also under LTO.
__attribute__((noinline)) void UsbCore::powerOff() { gd32::usb::controller.shutdown(); }
} // namespace openosc

// USBHS0_IRQn (77) occupies the STM32 OTG_HS_IRQn slot. Recovery leaves the line disabled and
// polls the controller in thread mode; the application services it here.
extern "C" OPENOSC_GD32_HOT_CODE("service") void OTG_HS_IRQHandler() {
    openosc::gd32::usb::controller.service();
}
