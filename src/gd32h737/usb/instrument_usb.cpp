#ifdef OPENOSC_APPLICATION
#include "openosc/gd32h737/hot_code.h"
#include "openosc/usb/instrument_usb.hpp"
#include "openosc/gd32h737/usb/instrument_function.hpp"
#include "openosc/usb/usb_device.hpp"
#include "openosc/platform/board.hpp"
#include "openosc/platform/cooperative_service.hpp"
#include "openosc/platform/critical_section.hpp"
#include "openosc/platform/usb_core.hpp"

// InstrumentUsb on the GD32H737 device stack. The policy (quiet attach, reattach plan, address
// watchdog, host presence, sessions) is the STM32 build's; only the controller access differs.
namespace openosc {
namespace {
using gd32::usb::controller;
using gd32::usb::device;
constexpr uint32_t InterruptPriority = 4; // Control/data completions precede acquisition bookkeeping.

// The controller for USBTMC split transactions (TmcRecovery::Port): the global OUT NAK, the TMC
// OUT endpoint's pending transfer-complete and whether the TMC IN endpoint still holds a
// transfer; register accesses only, never a wait.
class ControllerPort final : public usb::TmcRecovery::Port {
public:
    void request(bool on) override { controller.globalOutNak(on); }
    bool effective() const override { return controller.globalOutNakEffective(); }
    bool completionPending() const override { return controller.outCompletionPending(1); }
    bool bulkInBusy() const override { return controller.inBusy(1); }
    uint32_t milliseconds() const override { return Board::milliseconds(); }
};
ControllerPort controllerPort;
} // namespace

bool InstrumentUsb::start() {
    if (!allowed()) return false;
    if (active_) return true;
    if (!initialized_) {
        initialized_ = device.start(gd32::usb::instrumentFunction, true, InterruptPriority);
        if (!initialized_) release(true);
    }
    // A failed set-up or connect abandons this request: the capture is released at once.
    return attach_.start(Board::milliseconds(), initialized_, hostPresent_);
}

bool InstrumentUsb::connect(void *context, usb::QuietAttach::Kind kind) {
    auto &self = *static_cast<InstrumentUsb *>(context);
    if (kind == usb::QuietAttach::Kind::Reconnect) {
        if (!self.active_) return false;
        // D+ released: the host then enumerates afresh.
        device.detach();
        // Give a hub time to report the disconnect after a failed enumeration.
        Board::delay(usb::ReattachPlan::DetachMs);
        device.attach();
        return true;
    }
    if (self.active_ || !self.initialized_) return self.active_;
    // Recovery may leave a connected core while validating the application. Give the host a real
    // detach interval before presenting a different USB function, unless stop() already detached
    // long enough (ReattachPlan).
    if (self.reattach_.needsDetach(Board::milliseconds())) {
        device.detach();
        Board::delay(usb::ReattachPlan::DetachMs);
    }
    device.attach();
    self.active_ = true;
    self.initialized_ = false;
    self.reattach_.started();
    self.watchdog_ = usb::AddressWatchdog{}; // A new session: no host, deadline or retry of the last one.
    self.host_ = usb::HostPresence{};
    self.hostPresent_ = false;
    self.busResets_ = usbResets;
    CooperativeService::install([](void *context, uint32_t now) { static_cast<InstrumentUsb *>(context)->background(now); }, &self);
    return true;
}

// The one teardown of every path (stop, failed set-up, failed connect): the function deconfigured
// (a new session generation), the core reset, its clock and interrupt off.
void InstrumentUsb::release(bool setUp) {
    CriticalSection lock;
    if (setUp) device.stop();
    UsbCore::powerOff();
}

void InstrumentUsb::stop() {
    CooperativeService::remove(this);
    releaseOutNak(); // Not left set when the controller stops.
    reattach_.cancel(); // Also when already stopped: a pending planned attach does not outlive a stop.
    attach_.stop();     // Nor an attach waiting for a quiet capture; the capture may run.
    watchdog_ = usb::AddressWatchdog{};
    host_ = usb::HostPresence{};
    hostPresent_ = false;
    release(active_ || initialized_); // initialized_: set up, never on the bus.
    if (active_) {
        active_ = false;
        reattach_.stopped(Board::milliseconds());
    }
    initialized_ = false;
    tmc_.reset();
    tmcEngine_.closeFile();
    if (!companionSerial_) {
        serialEngine_.reset();
        serialEngine_.closeFile();
        serialZlp_ = false;
    }
}

bool InstrumentUsb::connected() const {
    return active_ && usb::instrument.configured && device.state() == gd32::usb::Device::Configured;
}

bool InstrumentUsb::hostActive(uint32_t now) const { return connected() || hostPresent_ || enumerating(now); }

OPENOSC_GD32_HOT_CODE("service") void InstrumentUsb::poll(uint32_t now) {
    // The SOF stream at the tick of its read (the loop's `now` may be older than the register).
    const uint32_t at = Board::milliseconds();
    if (active_) host_.sample(at, controller.frame());
    hostPresent_ = active_ && host_.present(at);
    // A bus reset opens the quiet window only once its host's SOFs prove it there.
    if (hostPresent_ && usbResets != busResets_) {
        busResets_ = usbResets;
        attach_.window().reset(now);
    }
    if (polling_) return;
    Polling guard(polling_);
    if (connected()) attach_.configured(); // A healthy host: the capture runs again at once, no stale reconnect.
    if (reattach_.due(now)) start(); // start() services the attach itself (and abandons a failed one).
    else attach_.service(now, hostPresent_);
    if (!active_) return;
    // The watchdog's reconnects only for a host proven by its SOFs; without one the device stays
    // passively attached. A host gone HostLostMs ends the episode.
    if (!hostPresent_) {
        if (host_.absentFor(at) >= HostLostMs) watchdog_ = usb::AddressWatchdog{};
    } else {
        // A suspended host still owns the configured device, so it must not be reattached.
        const bool enumerated = connected() || (usb::instrument.configured && device.state() == gd32::usb::Device::Suspended &&
                                                device.previousState() == gd32::usb::Device::Configured);
        if (watchdog_.update(now, usbResets, boot_diagnostics.usbReads, enumerated && controller.addressed())) {
            attach_.window().reset(now); // A retry of the same episode: no new budget.
            attach_.want(usb::QuietAttach::Kind::Reconnect);
            attach_.service(Board::milliseconds(), hostPresent_);
        }
    }
    synchronize();
    if (!connected()) { // A host gone mid-reply: free its file or lease.
        tmcEngine_.idle(now);
        tmcEngine_.closeFile();
        if (!companionSerial_) {
            serialEngine_.idle(now);
            serialEngine_.closeFile();
        }
        return;
    }
    if (!companionSerial_) serialEngine_.poll(now);
    serviceTmc(now); // USBTMC: split transactions first, then the bulk pipe.
    transfer(now);
    if (!companionSerial_) serialEngine_.refill();
    boot_diagnostics.usbState = device.state();
}

void InstrumentUsb::releaseOutNak() { usb::tmcRecovery.release(controllerPort); }
void InstrumentUsb::serviceTmc(uint32_t now) { tmcPipe_.dispatch(now, generation_, controllerPort); }

void InstrumentUsb::synchronize() {
    unsigned mask;
    {
        CriticalSection lock;
        mask = usb::instrument.clearMask;
        usb::instrument.clearMask = 0;
        if (generation_ != usb::instrument.generation) {
            generation_ = usb::instrument.generation;
            mask = 3;
        }
    }
    if (mask & 1) tmc_.reset();
    if ((mask & 2) && !companionSerial_) {
        serialEngine_.reset();
        serialZlp_ = false;
    }
}

bool InstrumentUsb::cdcOpen() const {
    CriticalSection lock;
    const auto &pipe = usb::instrument.pipes[1];
    return connected() && (usb::instrument.dtr || pipe.receiveReady || pipe.transmitBusy);
}

bool InstrumentUsb::takeCompanionSerial() {
    if (cdcOpen() || companionSerial_) return false;
    serialEngine_.reset();
    serialEngine_.closeFile();
    serialEngine_.transport(scpi::Engine::Transport::Companion);
    serialZlp_ = false;
    companionSerial_ = true;
    return true;
}

void InstrumentUsb::releaseCompanionSerial() {
    if (!companionSerial_) return;
    serialEngine_.reset();
    serialEngine_.closeFile();
    serialEngine_.transport(scpi::Engine::Transport::Usb);
    companionSerial_ = false;
}

void InstrumentUsb::transfer(uint32_t now) {
    if (companionSerial_) return;
    auto &serialPipe = usb::instrument.pipes[1];
    // Only into this session's engine (usb::consume).
    usb::consume(1, generation_, [] { return true; }, [&](uint8_t byte) { return serialEngine_.feed(byte, now); });
    if (!serialPipe.transmitBusy) {
        if (serialEngine_.available()) {
            const auto count = serialEngine_.read(serialPipe.transmit, usb::TransferBytes);
            if (count && usb::transmit(1, count, generation_)) serialZlp_ = !(count & 63);
        } else if (serialZlp_ && !serialEngine_.more() && usb::transmit(1, 0, generation_)) serialZlp_ = false; // Not mid-file.
    }
}

void InstrumentUsb::background(uint32_t now) {
    if (!active_ || polling_) return;
    Polling guard(polling_);
    synchronize();
    if (!connected()) return;
    // Queue input and send already prepared output. Instrument commands are dispatched by the
    // main poll only, never recursively inside a FAT write.
    tmcPipe_.service(now, generation_, controllerPort);
    transfer(now);
}
} // namespace openosc
#endif
