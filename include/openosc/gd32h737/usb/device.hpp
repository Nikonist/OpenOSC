#pragma once
#include "openosc/gd32h737/usb/controller.hpp"
#include <cstdint>

namespace openosc::gd32::usb {
// The answer of a function to a control request: a stall, a status stage only, data the host
// reads (In) or data the host writes (Out, into `data`; Function::controlReceived follows).
struct Reply {
    enum class Kind : uint8_t { Stall, Status, In, Out };
    Kind kind = Kind::Stall;
    const uint8_t *in = nullptr;
    uint8_t *out = nullptr;
    uint16_t size = 0;
    static Reply stall() { return {}; }
    static Reply status() { return {Kind::Status, nullptr, nullptr, 0}; }
    static Reply send(const uint8_t *data, uint16_t size) { return {Kind::In, data, nullptr, size}; }
    static Reply receive(uint8_t *data, uint16_t size) { return {Kind::Out, nullptr, data, size}; }
};

// One USB function (its descriptors and class behaviour) behind the standard device requests.
// Every call runs in Controller::service()'s context. String indexes: 1 manufacturer,
// 2 product, 3 serial number (Device answers it), 4 configuration, 5 interface.
class Function {
public:
    virtual const uint8_t *deviceDescriptor() const = 0; // 18 bytes.
    virtual const uint8_t *configuration(uint16_t &size) const = 0;
    virtual const char *string(uint8_t index) const = 0; // nullptr: no such string.
    virtual bool hasEndpoint(uint8_t address) const = 0;   // A non-control endpoint of the configuration.
    virtual bool configure(bool on) = 0;                    // SET_CONFIGURATION 1 (true) or 0, bus reset (false).
    virtual Reply request(const SetupPacket &packet) = 0;   // Class requests and standard interface requests.
    virtual void controlReceived(const SetupPacket &, uint32_t) {}
    virtual void haltCleared(uint8_t) {}                    // CLEAR_FEATURE(ENDPOINT_HALT) done by the device.
    virtual void dataIn(uint8_t ep) = 0;
    virtual void dataOut(uint8_t ep, uint32_t size) = 0;
protected:
    ~Function() = default;
};

// The device side of USB chapter 9 over the Controller: addressing, configuration, descriptors,
// endpoint halt and the EP0 control transfer stages.
class Device final : private ControllerEvents {
public:
    // The numeric states of the STM32 build's USBD (diagnostics compare them across builds).
    enum State : uint8_t { Off = 0, Default = 1, Addressed = 2, Configured = 3, Suspended = 4 };
    // The core initialized for `function`, D+ still released (attach() connects).
    bool start(Function &function, bool interrupt, uint32_t priority);
    void attach() { controller.connect(true); }
    void detach() { controller.connect(false); }
    // The function deconfigured, the core reset and its clock off.
    void stop();
    State state() const { return state_; }
    State previousState() const { return previous_; }
    bool configured() const { return state_ == Configured; }
    // Controller::service() for a polled device (Recovery).
    void service() { controller.service(); }

private:
    enum class Phase : uint8_t { Idle, DataIn, DataOut, StatusIn, StatusOut };
    void busReset() override;
    void setup(const SetupPacket &packet) override;
    void dataOut(uint8_t ep, uint32_t size) override;
    void dataIn(uint8_t ep) override;
    void suspend() override;
    void resume() override;
    Reply standard(const SetupPacket &packet);
    Reply descriptor(const SetupPacket &packet);
    Reply stringDescriptor(uint8_t index);
    void answer(const Reply &reply);
    void sendChunk();
    void deconfigure();
    Function *function_ = nullptr;
    SetupPacket request_{};
    const uint8_t *in_ = nullptr;
    uint32_t inLeft_ = 0;
    bool zlp_ = false;
    Phase phase_ = Phase::Idle;
    volatile State state_ = Off, previous_ = Off;
    uint8_t configuration_ = 0;
    alignas(4) uint8_t control_[Controller::ControlPacket]{};
    alignas(4) uint8_t text_[2 + 2 * 63]{};
};
extern Device device;

// The 24-digit hexadecimal serial number from the 96-bit unique device ID.
const char *serialNumber();
} // namespace openosc::gd32::usb
