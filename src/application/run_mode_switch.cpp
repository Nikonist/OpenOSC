#include "openosc/application/run_mode_switch.hpp"
#include "openosc/i18n/text.hpp"

namespace openosc {
RunModeSwitch::Result RunModeSwitch::change(Steps &steps, uint32_t target, Link &link) {
    const uint32_t previous = steps.active();
    if (target >= SelectableRunModes) return {Outcome::Refused, previous};
    if (target == previous) return {Outcome::Unchanged, previous};
    switch (steps.suspend()) {
    case ClockSuspend::Suspended: break;
    case ClockSuspend::Busy: return {Outcome::Refused, steps.active()};
    case ClockSuspend::Disrupted: return {Outcome::Disrupted, steps.active()};
    }
    const bool linked = link.attached();
    if (linked) link.detach();
    if (!steps.prepare(target)) {
        const bool resumed = steps.resume();
        link.settle(steps.active());
        return {resumed ? Outcome::Unguarded : Outcome::Disrupted, steps.active()};
    }
    Outcome outcome = Outcome::Applied;
    if (!steps.retime(target)) {
        if (previous < RunModeCount && steps.retime(previous)) outcome = Outcome::Restored;
        else if (target != 0 && previous != 0 && steps.retime(0)) outcome = Outcome::Fallback; // Each profile tried once.
        else outcome = Outcome::Failed; // HSI: the users resume at its low clocks, the UI says so.
    }
    if (!steps.resume() && outcome == Outcome::Applied) outcome = Outcome::ResumeFailed;
    steps.finished(previous, steps.active());
    link.settle(steps.active());
    return {outcome, steps.active()};
}
const char *RunModeSwitch::describe(Outcome outcome) {
    switch (outcome) {
    case Outcome::Applied: return tr(TextId::MsgRunModeApplied);
    case Outcome::Unchanged: return tr(TextId::MsgRunModeAlreadyActive);
    case Outcome::Refused: return tr(TextId::MsgRunModeBusyFinishTheCurrentOperation);
    case Outcome::Disrupted: return tr(TextId::MsgRunModeNotChangedAcquisitionStopped);
    case Outcome::Restored: return tr(TextId::MsgClockDidNotLockPreviousModeRestored);
    case Outcome::Fallback: return tr(TextId::MsgClockDidNotLock200MhzFallback);
    case Outcome::Failed: return tr(TextId::MsgClockFailureRunningOnHsiRestart);
    case Outcome::ResumeFailed: return tr(TextId::MsgRunModeAppliedRestartAcquisition);
    case Outcome::Unguarded: return tr(TextId::Msg360MhzNotStartedBootGuardUnavailable);
    }
    return "";
}
} // namespace openosc
