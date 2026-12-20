#include "openosc/usb/usb_device.hpp"
#include "openosc/platform/board.hpp"
#include "usbd_msc_scsi.h"
#include "usbd_msc_bot.h"

namespace openosc {
USBD_HandleTypeDef usbDevice{};
PCD_HandleTypeDef usbPcd{};
volatile bool usbHostClaimed = false;
volatile uint32_t usbLastActivity = 0;

bool UsbMassStorage::start() {
    if (active_) return true;
    usbHostClaimed = false;
    usbLastActivity = Board::milliseconds();
    probe_ = {};
    // A previous detach can leave a failed host block pending with MSC already stopped.
    if (disk_.owner() == MediaOwner::Host && !disk_.flush()) return false;
    if (!disk_.setOwner(MediaOwner::Host)) return false; // The cached block first.
    setUsbStorage(&disk_);
    if (USBD_Init(&usbDevice, &recoveryDescriptors, 0) != USBD_OK
        || USBD_RegisterClass(&usbDevice, &USBD_MSC) != USBD_OK
        || USBD_MSC_RegisterStorage(&usbDevice, &recoveryStorage) != USBD_OK
        || USBD_Start(&usbDevice) != USBD_OK) {
        USBD_DeInit(&usbDevice);
        disk_.setOwner(MediaOwner::Local);
        return false;
    }
    active_ = true;
    return true;
}
bool UsbMassStorage::service() {
    if (!active_) return true;
    if (usbPcd.State != HAL_PCD_STATE_READY) {
        probe_ = {};
        return false;
    }
    HAL_PCD_IRQHandler(&usbPcd);
    const auto *msc = static_cast<const USBD_MSC_BOT_HandleTypeDef*>(usbDevice.pClassDataCmsit[0]);
    const bool idle = !msc || msc->bot_state == USBD_BOT_IDLE;
    if (!usbHostClaimed) return idle;
    const auto *registers = reinterpret_cast<const USB_OTG_DeviceTypeDef*>(
        reinterpret_cast<uintptr_t>(usbPcd.Instance) + USB_OTG_DEVICE_BASE);
    const uint32_t frame = (registers->DSTS & USB_OTG_DSTS_FNSOF) >> USB_OTG_DSTS_FNSOF_Pos;
    probe_.sample(Board::milliseconds(), frame, usbLastActivity, idle,
                  msc && msc->scsi_medium_state == SCSI_MEDIUM_EJECTED, usbHostWritesOk());
    return idle;
}
UsbMassStorage::Stop UsbMassStorage::stop(bool confirmed) {
    if (!active_) return disk_.setOwner(MediaOwner::Local) ? Stop::Done : Stop::Failed;
    const uint32_t start = Board::milliseconds();
    while (true) {
        const bool idle = service();
        // Recheck after every poll, including the final one before detach. A
        // newly configured or resumed host must get the same confirmation.
        if (!confirmed && usbHostClaimed && !probe_.released()) return Stop::Confirm;
        const uint32_t now = Board::milliseconds();
        if (usbPcd.State != HAL_PCD_STATE_READY) return Stop::Failed;
        if ((idle && now - usbLastActivity >= 20)
            || (now - start >= 1000 && usbDevice.dev_state != USBD_STATE_CONFIGURED)) break;
        if (now - start >= 1000) return Stop::Failed;
        Board::service();
    }
    if (USBD_DeInit(&usbDevice) != USBD_OK) return Stop::Failed;
    active_ = false;
    usbHostClaimed = false;
    Board::delay(30);
    return disk_.setOwner(MediaOwner::Local) && disk_.sync() ? Stop::Done : Stop::Failed;
}
uint32_t UsbMassStorage::state() const {
    const uint32_t result = active_ ? usbDevice.dev_state : 0;
    boot_diagnostics.usbState = result;
    return result;
}
}

