#include "openosc/gd32h737/usb/device.hpp"
#include "openosc/platform/board.hpp"
#include "openosc/usb/usb_device.hpp"
#include <algorithm>

namespace openosc {
volatile bool usbHostClaimed = false;
volatile uint32_t usbLastActivity = 0;
volatile uint32_t usbResets = 0;
} // namespace openosc

namespace openosc::gd32::usb {
Device device;
namespace {
enum : uint8_t { GetStatus = 0, ClearFeature = 1, SetFeature = 3, SetAddress = 5, GetDescriptor = 6,
                 GetConfiguration = 8, SetConfiguration = 9 };
constexpr uint16_t EndpointHalt = 0, RemoteWakeup = 1;
constexpr uintptr_t UniqueId = 0x1FF0F7E8U; // 96-bit unique device ID (User Manual section 1.10.2).
const uint8_t language[] = {4, 3, 0x09, 0x04};
alignas(4) const uint8_t zeros[2] = {0, 0};
void activity() { usbLastActivity = Board::milliseconds(); }
} // namespace

const char *serialNumber() {
    static char text[25];
    const auto *uid = reinterpret_cast<const volatile uint32_t *>(UniqueId);
    constexpr char hex[] = "0123456789ABCDEF";
    for (unsigned word = 0; word < 3; ++word)
        for (unsigned i = 0; i < 8; ++i) text[word * 8 + i] = hex[(uid[word] >> (28 - 4 * i)) & 15];
    text[24] = 0;
    return text;
}

bool Device::start(Function &function, bool interrupt, uint32_t priority) {
    function_ = &function;
    configuration_ = 0;
    phase_ = Phase::Idle;
    state_ = previous_ = Default;
    if (controller.initialize(*this, interrupt, priority)) return true;
    stop();
    return false;
}

void Device::stop() {
    if (function_ && configuration_) function_->configure(false);
    configuration_ = 0;
    controller.shutdown();
    state_ = previous_ = Off;
    phase_ = Phase::Idle;
}

void Device::deconfigure() {
    if (configuration_) function_->configure(false);
    configuration_ = 0;
}

void Device::busReset() {
#ifdef OPENOSC_APPLICATION
    ++usbResets;
#else
    activity();
#endif
    deconfigure();
    phase_ = Phase::Idle;
    state_ = Default;
}

void Device::suspend() {
    if (state_ != Suspended) previous_ = state_;
    state_ = Suspended;
}

void Device::resume() {
#ifndef OPENOSC_APPLICATION
    activity();
#endif
    if (state_ == Suspended) state_ = previous_;
}

void Device::setup(const SetupPacket &packet) {
#ifdef OPENOSC_APPLICATION
    ++boot_diagnostics.usbReads; // Control requests, useful even before class configuration.
#else
    activity();
#endif
    request_ = packet;
    phase_ = Phase::Idle;
    inLeft_ = 0;
    zlp_ = false;
    if (state_ == Suspended) state_ = previous_;
    const uint8_t type = (packet.requestType >> 5) & 3, recipient = packet.requestType & 31;
    if (recipient == 2) { // Endpoint: only those of the configuration, and EP0.
        const uint8_t ep = uint8_t(packet.index);
        if ((packet.index >> 8) || ((ep & 0x7F) && !function_->hasEndpoint(ep)) || (ep & 0x70)) {
            answer(Reply::stall());
            return;
        }
    }
    answer(type == 0 ? standard(packet) : function_->request(packet));
    if (state_ == Configured) usbHostClaimed = true;
}

Reply Device::standard(const SetupPacket &p) {
    const uint8_t recipient = p.requestType & 31;
    if (recipient == 1) {
        if (state_ != Configured) return Reply::stall();
        if (p.request == GetStatus && p.length == 2) return Reply::send(zeros, 2);
        return function_->request(p);
    }
    if (recipient == 2) {
        const uint8_t ep = uint8_t(p.index);
        if ((ep & 0x7F) && state_ != Configured) return Reply::stall();
        if (p.request == GetStatus && p.length == 2) {
            control_[0] = controller.stalled(ep) ? 1 : 0;
            control_[1] = 0;
            return Reply::send(control_, 2);
        }
        if ((p.request == ClearFeature || p.request == SetFeature) && p.value == EndpointHalt && !p.length) {
            if (!(ep & 0x7F)) return Reply::status();
            if (p.request == SetFeature) controller.stall(ep);
            else {
                controller.clearStall(ep);
                function_->haltCleared(ep);
            }
            return Reply::status();
        }
        return Reply::stall();
    }
    if (recipient != 0) return Reply::stall();
    switch (p.request) {
    case GetStatus:
        control_[0] = 1; // Self-powered (bmAttributes 0xC0), no remote wakeup.
        control_[1] = 0;
        return p.length == 2 ? Reply::send(control_, 2) : Reply::stall();
    case ClearFeature:
    case SetFeature:
        return p.value == RemoteWakeup ? Reply::status() : Reply::stall();
    case SetAddress:
        if (p.value > 127 || p.index || p.length || state_ == Configured) return Reply::stall();
        // The core applies the address after this request's status stage.
        controller.setAddress(uint8_t(p.value));
        state_ = p.value ? Addressed : Default;
        return Reply::status();
    case GetDescriptor:
        return descriptor(p);
    case GetConfiguration:
        control_[0] = configuration_;
        return p.length == 1 ? Reply::send(control_, 1) : Reply::stall();
    case SetConfiguration:
        if (p.value > 1 || state_ == Default) return Reply::stall();
        if (p.value != configuration_) { // The same configuration again: only its status stage.
            deconfigure();
            if (p.value) {
                if (!function_->configure(true)) return Reply::stall();
                configuration_ = 1;
            }
        }
        state_ = configuration_ ? Configured : Addressed;
        return Reply::status();
    default:
        return Reply::stall();
    }
}

Reply Device::descriptor(const SetupPacket &p) {
    switch (p.value >> 8) {
    case 1:
        return Reply::send(function_->deviceDescriptor(), 18);
    case 2: {
        uint16_t size = 0;
        const uint8_t *data = function_->configuration(size);
        return Reply::send(data, size);
    }
    case 3:
        return stringDescriptor(uint8_t(p.value));
    default: // A full-speed-only device has no qualifier or other-speed configuration.
        return Reply::stall();
    }
}

Reply Device::stringDescriptor(uint8_t index) {
    if (!index) return Reply::send(language, sizeof language);
    const char *value = index == 3 ? serialNumber() : function_->string(index);
    if (!value) return Reply::stall();
    unsigned length = 0;
    while (value[length] && length < 63) {
        text_[2 + 2 * length] = uint8_t(value[length]);
        text_[3 + 2 * length] = 0;
        ++length;
    }
    text_[0] = uint8_t(2 + 2 * length);
    text_[1] = 3;
    return Reply::send(text_, text_[0]);
}

void Device::answer(const Reply &reply) {
    switch (reply.kind) {
    case Reply::Kind::Stall:
        controller.stall(0x80);
        controller.stall(0x00);
        return;
    case Reply::Kind::Status:
        phase_ = Phase::StatusIn;
        controller.transmit(0, nullptr, 0);
        return;
    case Reply::Kind::In: {
        const uint32_t size = std::min<uint32_t>(reply.size, request_.length);
        in_ = reply.in;
        inLeft_ = size;
        zlp_ = size < request_.length && !(size % Controller::ControlPacket);
        phase_ = Phase::DataIn;
        sendChunk();
        return;
    }
    case Reply::Kind::Out:
        if (reply.size != request_.length || reply.size > Controller::ControlPacket) {
            answer(Reply::stall());
            return;
        }
        if (!reply.size) {
            answer(Reply::status());
            return;
        }
        phase_ = Phase::DataOut;
        controller.receive(0, reply.out, reply.size);
        return;
    }
}

void Device::sendChunk() {
    const uint32_t size = std::min<uint32_t>(inLeft_, Controller::ControlPacket);
    controller.transmit(0, in_, size);
    in_ += size;
    inLeft_ -= size;
}

void Device::dataIn(uint8_t ep) {
    if (ep) {
        activity();
        function_->dataIn(ep);
        return;
    }
    if (phase_ == Phase::DataIn) {
        if (inLeft_) sendChunk();
        else if (zlp_) {
            zlp_ = false;
            controller.transmit(0, nullptr, 0);
        } else {
            phase_ = Phase::StatusOut;
            controller.receive(0, control_, sizeof control_);
        }
    } else if (phase_ == Phase::StatusIn) {
        phase_ = Phase::Idle;
    }
}

void Device::dataOut(uint8_t ep, uint32_t size) {
    if (ep) {
        activity();
        function_->dataOut(ep, size);
        return;
    }
    if (phase_ == Phase::DataOut) {
        function_->controlReceived(request_, size);
        answer(Reply::status());
    } else if (phase_ == Phase::StatusOut) {
        phase_ = Phase::Idle;
    }
}
} // namespace openosc::gd32::usb
