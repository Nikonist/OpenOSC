#pragma once
#include "openosc/storage/block_device.hpp"
#include "openosc/usb/host_probe.hpp"
#ifndef OPENOSC_GD32H737
#include "usbd_core.h"
#include "usbd_msc.h"
#endif

namespace openosc {
#ifndef OPENOSC_GD32H737
extern USBD_HandleTypeDef usbDevice;
extern PCD_HandleTypeDef usbPcd;
extern USBD_DescriptorsTypeDef recoveryDescriptors;
extern USBD_StorageTypeDef recoveryStorage;
#endif
extern volatile bool usbHostClaimed;
extern volatile uint32_t usbLastActivity;
extern volatile uint32_t usbResets;
void setUsbStorage(BlockDevice* disk);
bool usbHostWritesOk();

class UsbMassStorage {
public:
    explicit UsbMassStorage(BlockDevice& disk) : disk_(disk) {}
    bool start();
    enum class Stop { Done, Confirm, Failed };
    Stop stop(bool confirmed = false);
    bool service(); // True while the bulk transport is idle.
    bool active() const { return active_; }
    uint32_t state() const;
private:
    BlockDevice& disk_;
    bool active_ = false;
    usb::HostProbe probe_;
};
}

