#include "openosc/application/controller.hpp"
#include "openosc/board/current.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/ui/scope/format.hpp"
#include <algorithm>
#include <cstdio>
#include "openosc/platform/clocks.hpp"
#include "openosc/platform/power.hpp"
#include "openosc/platform/usb_trace.hpp"
#include "openosc/platform/board.hpp"
#include "openosc/platform/watchdog.hpp"
#include "openosc/usb/instrument_usb.hpp"
#ifdef OPENOSC_GD32H737
#include "openosc/companion/link.hpp"
#include "openosc/platform/interrupts.hpp"
#endif

namespace openosc {
namespace {
// The firmware's steps of a run-mode change: the data owners, PLL1, then the platform timers
// that are not data owners (backlight PWM, the USB trace sampler in trace builds).
class ClockSteps final : public RunModeSwitch::Steps {
public:
    ClockSteps(DataAccess &data, ReadoutScheduler &readouts, BootGuard *guard, BootConfirmation &confirmation)
        : data_(data), readouts_(readouts), guard_(guard), confirmation_(confirmation) {}
    ClockSuspend suspend() override {
#ifdef OPENOSC_GD32H737
        if (companion::link().clockBusy()) return ClockSuspend::Busy;
#endif
        readouts_.suspend(data_); // A background readout holds a frame lease; give it back first.
        return data_.suspendClockUsers();
    }
    // Arm before switching to the guarded profile. A failed start falls back to profile zero.
    bool prepare(uint32_t mode) override {
        if (mode != GuardedRunMode) return true;
        const bool armed = guard_ && guard_->arm();
        Watchdog::progress(); // A finished NOR step, written or not.
        return armed;
    }
    // A deliberate change away from an unconfirmed profile: "stopped", once. A
    // failed write leaves "starting" (conservative). An exit from a confirmed one writes nothing.
    void finished(uint32_t previous, uint32_t active) override {
#ifdef OPENOSC_GD32H737
        if (active != previous) companion::link().retime(TimerClock::apb2());
#endif
        if (!guard_ || !confirmation_.left(previous, active, GuardedRunMode)) return;
        guard_->stop();
        Watchdog::progress();
    }
    bool retime(uint32_t mode) override {
        const bool locked = ClockControl::selectPerformance(mode);
        PowerControl::retime(); // From whatever runs now, also after a failed attempt.
        usbtrace::start();
        return locked && ClockControl::activeMode() == mode;
    }
    bool resume() override { return data_.resumeClockUsers(); }
    uint32_t active() const override { return ClockControl::activeMode(); }
private:
    DataAccess &data_;
    ReadoutScheduler &readouts_;
    BootGuard *guard_;
    BootConfirmation &confirmation_;
};
// STM32 must detach before changing PLL1. GD32 keeps PLL1Q and the PHY
// running while switching PLL0P, so the host can keep its USB session.
class UsbLink final : public RunModeSwitch::Link {
public:
    explicit UsbLink(InstrumentUsb *usb) : usb_(usb) {}
    bool attached() const override { return usb_ && usb_->attached(); }
    void detach() override {
#ifndef OPENOSC_GD32H737
        usb_->stop();
#endif
    }
    void settle(uint32_t active) override {
        if (!usb_) return;
        usb_->followClock(active);
        if (!usb_->attached()) usb_->reattach(Board::milliseconds());
    }
private:
    InstrumentUsb *usb_;
};
} // namespace
RunModeSwitch::Result ApplicationController::changeRunMode(uint32_t mode, uint32_t now) {
    // Operations that time themselves or hold a file across polls finish first.
    if (autoBusy() || shots_.busy() || imageReader_.busy() || recoveryPending_ || shutdown_ != Shutdown::None)
        return {RunModeSwitch::Outcome::Refused, ClockControl::activeMode()};
    ClockSteps steps(data_, readouts_, guard_, guardConfirmation_);
    UsbLink link(usb_);
    const auto result = RunModeSwitch::change(steps, mode, link);
    const bool runs = result.outcome == RunModeSwitch::Outcome::Applied || result.outcome == RunModeSwitch::Outcome::Unchanged ||
                      result.outcome == RunModeSwitch::Outcome::ResumeFailed;
    if (runs && result.active == mode && prefs_.scope.runMode != mode) {
        prefs_.scope.runMode = mode; // Saved to settings.json at power-off, no restart.
        changed(now);
    }
    // Armed and now running: confirmed after its stable time, like a boot on it.
    if (result.active == GuardedRunMode && result.outcome != RunModeSwitch::Outcome::Unchanged && runs) guardConfirmation_.armed(now);
    readouts_.reset(data_); // Measurement caches and their timings start again.
    dataRefresh_ = true;
    return result;
}
// The Video view's acquisition: set on entering it, the previous values back on leaving it (those the
// user changed since stay). Not while an operation owns the instrument: tried again on a later pass.
void ApplicationController::serviceVideoPreset(uint32_t now) {
    if (!uiReady_ || state_.mode != MeasurementMode::Oscilloscope) return;
    const bool video = view_.waveform().options().mode == plot::Mode::Video;
    auto &p = videoPreset_;
    if (video == p.active) return;
    if (autoBusy() || panel_ == Panel::Bode || recorder_ || shots_.busy() || recoveryPending_ || shutdown_ != Shutdown::None) return;
    constexpr auto Features = board::Current::Features;
    const auto off = unsigned(scope::InterleaveMode::Off);
    if (video) {
        const auto &request = data_.scopeRequest();
        p = {};
        p.active = true;
        p.runMode = ClockControl::activeMode();
        p.recordPoints = request.recordPoints;
        p.longerRecord = request.longerRecord;
        p.timebaseNs = request.timebaseNs;
        p.range = uint8_t(request.frontend.range[0]);
        p.interleave = uint8_t(prefs_.scope.interleave);
#ifndef OPENOSC_GD32H737
        if (ClockControl::activeMode() != OverclockedRunMode) changeRunMode(OverclockedRunMode, now); // 360/90.
#endif
        if (Features.interleaveControl() && prefs_.scope.interleave != off && data_.selectInterleave(scope::InterleaveMode::Off)) {
            prefs_.scope.interleave = off;
            changed(now);
        }
        ScopeRequest next = data_.scopeRequest();
        next.recordPoints = std::min<uint32_t>(scope::RecordBudget::Maximum, 524288);
        next.longerRecord = false; // Deep memory: higher sample rate.
        next.timebaseNs = 2000000;
        unsigned range = 0;
        const uint32_t millivolts = uint32_t(500ULL * next.probeDenominator[0] / std::max<uint16_t>(1, next.probeNumerator[0]));
        if (scope::AnalogFrontend::rangeForMillivolts(millivolts, range)) next.frontend.range[0] = uint8_t(range);
        applyEdited(next, now);
        const auto &taken = data_.scopeRequest();
        p.setRecordPoints = taken.recordPoints;
        p.setTimebaseNs = taken.timebaseNs;
        p.setRange = uint8_t(taken.frontend.range[0]);
        if (prefs_.scopeAdjustmentPopups) {
            const uint32_t mode = ClockControl::activeMode();
            const i18n::Integer mhz(long(mode < RunModeCount ? RunModes[mode].coreHz / 1000000 : 0));
            char points[16], scale[16], time[16], text[160];
            std::snprintf(points, sizeof points, "%luK", static_cast<unsigned long>(taken.recordPoints / 1024));
            plot::Format::quantity(scope::AnalogFrontend::millivoltsForRange(taken.frontend.range[0]) / 1000.0 * taken.probeNumerator[0] /
                                       std::max<uint16_t>(1, taken.probeDenominator[0]), "V", scale, sizeof scale, 3);
            plot::Format::quantity(double(taken.timebaseNs) * 1e-9, "s", time, sizeof time, 3);
            i18n::format<TextId::MsgVideoAcquisition>(text, sizeof text, mhz, static_cast<const char *>(points),
                                                      static_cast<const char *>(scale), static_cast<const char *>(time));
            view_.notify(Tooltip::Done, text, now);
        }
        return;
    }
    p.active = false;
#ifndef OPENOSC_GD32H737
    if (ClockControl::activeMode() == OverclockedRunMode && p.runMode != OverclockedRunMode && p.runMode < RunModeCount) changeRunMode(p.runMode, now);
#endif
    if (Features.interleaveControl() && prefs_.scope.interleave == off && p.interleave != off &&
        data_.selectInterleave(scope::InterleaveMode(p.interleave))) {
        prefs_.scope.interleave = p.interleave;
        changed(now);
    }
    ScopeRequest previous = data_.scopeRequest();
    if (previous.recordPoints == p.setRecordPoints) previous.recordPoints = p.recordPoints;
    if (!previous.longerRecord) previous.longerRecord = p.longerRecord;
    if (previous.timebaseNs == p.setTimebaseNs) previous.timebaseNs = p.timebaseNs;
    if (previous.frontend.range[0] == p.setRange) previous.frontend.range[0] = p.range;
    applyEdited(previous, now);
    if (prefs_.scopeAdjustmentPopups) view_.notify(Tooltip::Done, tr(TextId::MsgVideoAcquisitionRestored), now);
}
} // namespace openosc
