#pragma once
#include "openosc/gd32h737/usb/device.hpp"
#include "openosc/usb/instrument_class.hpp"

namespace openosc::gd32::usb {
// The application's composite function: USBTMC (interface 0; Bulk-OUT 0x01, Bulk-IN 0x81) and
// CDC ACM (interfaces 1 and 2; notification 0x82, data 0x03/0x83) over openosc::usb::instrument.
class InstrumentFunction final : public Function {
public:
    const uint8_t *deviceDescriptor() const override;
    const uint8_t *configuration(uint16_t &size) const override;
    const char *string(uint8_t index) const override;
    bool hasEndpoint(uint8_t address) const override;
    bool configure(bool on) override;
    Reply request(const SetupPacket &packet) override;
    void dataIn(uint8_t ep) override;
    void dataOut(uint8_t ep, uint32_t size) override;
};
extern InstrumentFunction instrumentFunction;
} // namespace openosc::gd32::usb
