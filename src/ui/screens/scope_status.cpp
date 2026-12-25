#include "openosc/ui/screens/scope_screen.hpp"

namespace openosc::ui {
void ScopeScreen::status(DataStatus health, bool held) {
    health_ = health; statusHeld_ = held;
    const bool newFrame = newFrame_;
    newFrame_ = false;
    const auto &model = host_.waveform().model();
    const auto &m = model.metadata();
    // RAW: a frame of an uncalibrated channel. No frame says nothing either way: a view rebuilt under a menu
    // (Settings > Theme shows each theme at once) has none until the Scope is back, and is no RAW.
    const bool calibrated = !model.hasFrame() || ((!m.channels[0].enabled || m.channels[0].calibrated) &&
                                                  (!m.channels[1].enabled || m.channels[1].calibrated));
    // The run states are the instrument's annunciators (as on the RUN/STOP key), the same in every
    // language; the other states and the errors are localized. Their colour follows the state.
    StatusTone tone = held ? StatusTone::Alert : StatusTone::Good;
    TextRef text = held ? calibrated ? "STOP" : "STOP RAW" : calibrated ? "RUN" : "RUN RAW";
    if (!held && model.hasFrame() && m.rolling) text=calibrated ? "ROLL" : "ROLL RAW";
    else if (!held && model.hasFrame() && triggerMode_ == scope::TriggerMode::Auto) {
        // Auto: TRIG'D from a triggered frame until TrigdHoldMs without one, then AUTO (forced sweeps).
        // Only a new frame stamps it: a redraw for another reason (trigger mode, WAIT, AUTO SETUP)
        // must not keep an old triggered frame's TRIG'D alive.
        const uint32_t now = lv_tick_get();
        // A trial can trigger on the input noise even when Auto Setup returns No signal.
        if (automatic_) trigd_ = false;
        else if (m.triggered && newFrame) { trigd_ = true; trigdAt_ = now; }
        else if (trigd_ && now - trigdAt_ >= TrigdHoldMs) trigd_ = false;
        if (trigd_) text = calibrated ? "TRIG'D" : "TRIG'D RAW";
        else { text = calibrated ? "AUTO" : "AUTO RAW"; tone = StatusTone::Warning; }
    } else if (!held && model.hasFrame() && triggerMode_ == scope::TriggerMode::Normal && m.triggered)
        text = calibrated ? "TRIG'D" : "TRIG'D RAW"; // Armed with none: WAIT below.
    if (model.hasFrame()) framed_ = {true, held, triggerMode_, text, tone};
    else if (framed_.known && framed_.held == held && framed_.mode == triggerMode_) { text = framed_.text; tone = framed_.tone; }
    if (waiting_) { text = triggerMode_ == scope::TriggerMode::Single ? "SGL WAIT" : "WAIT"; tone = StatusTone::Warning; }
    if (held && triggerMode_ == scope::TriggerMode::Single && m.triggered) { text = "SINGLE"; tone = StatusTone::Alert; }
    switch (health) {
    case DataStatus::NoData: text = TextId::StatusWaitingForData; tone = StatusTone::Warning; break;
    case DataStatus::Timeout: text = TextId::StatusCaptureTimeout; tone = StatusTone::Alert; break;
    case DataStatus::HardwareError: text = TextId::StatusCaptureError; tone = StatusTone::Alert; break;
    case DataStatus::Uncalibrated: text = TextId::StatusCalibrationError; tone = StatusTone::Alert; break;
    case DataStatus::Overflow:
        if (m.rolling) { text = TextId::StatusRollGap; tone = StatusTone::Warning; }
        else { text = TextId::StatusCaptureOverflow; tone = StatusTone::Alert; }
        break;
    case DataStatus::InvalidArgument:
    case DataStatus::Unsupported: text = TextId::StatusConfigError; tone = StatusTone::Alert; break;
    default: break;
    }
    if (automatic_ && (health==DataStatus::Ok || health==DataStatus::NoData)) { text = TextId::StatusAutoSetup; tone = StatusTone::Warning; }
    if (calibrating_ && (health==DataStatus::Ok || health==DataStatus::NoData)) { text = TextId::StatusCalibrating; tone = StatusTone::Warning; }
    if (status_.id != text.id || status_.raw != text.raw) { // A rebuilt view (a theme, a language) starts again in build().
        status_ = text;
        host_.status(text, tone);
    }
}
} // namespace openosc::ui
