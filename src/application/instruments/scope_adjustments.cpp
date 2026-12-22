#include "openosc/application/controller.hpp"
#include "openosc/acquisition/spectrum_level.hpp"
#include "openosc/acquisition/trigger_level.hpp"
#include "openosc/data/decimal.hpp"
#include "openosc/ui/scope/display_scale.hpp"
#include "openosc/ui/scope/format.hpp"
#include "openosc/ui/scope/math_scale.hpp"
#include "openosc/ui/scope/view_zoom.hpp"
#include <cstdio>
#include <cstring>

namespace openosc {
bool ApplicationController::scopeAdjustmentsEnabled() const {
    return prefs_.scopeAdjustmentPopups && scopeScreen();
}
// A pop-up belongs to the screen in front (a screen change dismisses it): only that screen's choice matters.
void ApplicationController::dismissDisabledAdjustment() {
    const bool enabled = state_.mode == MeasurementMode::Multimeter ? prefs_.meterAdjustmentPopups : prefs_.scopeAdjustmentPopups;
    if (!enabled) view_.dismissAdjustment();
}

[[gnu::noinline]] bool ApplicationController::scopeAdjustment(const char *title, double value, const char *unit, uint32_t now,
                                            const char *suffix, unsigned channel) {
    char number[32];
    char text[40];
    if (!std::strcmp(unit, "dBFS") || !std::strcmp(unit, "dBV") || !std::strcmp(unit, "dBu")) {
        if (!Decimal::fixed(value, 2, number, sizeof number)) return false;
        std::snprintf(text, sizeof text, "%s %s", number, unit);
    } else {
        if (!plot::Format::adjustment(value, unit, number, sizeof number)) return false;
        std::snprintf(text, sizeof text, "%s%s", number, suffix);
    }
    return channel < 2 ? scopeChannelAdjustment(channel, title, text, now) : view_.showAdjustment(title, text, now);
}

[[gnu::noinline]] bool ApplicationController::scopeChannelAdjustment(unsigned channel, const char *title, const char *value,
                                                                     uint32_t now, bool editor) {
    char caption[88];
    std::snprintf(caption, sizeof caption, "CH%u  %s", view_.channelView().number(channel), title);
    return view_.showAdjustment(caption, value, now, editor);
}

[[gnu::noinline]] void ApplicationController::scopeChoiceAdjustment(const char *title, const char *value, uint32_t now,
                                                                     bool editor, unsigned channel) {
    char caption[88];
    if (data_.scopeHeld()) {
        i18n::format<TextId::AdjustmentForRun>(caption, sizeof caption, title);
        title = caption;
    }
    if (channel < 2) scopeChannelAdjustment(channel, title, value, now, editor);
    else view_.showAdjustment(title, value, now, editor);
}

[[gnu::noinline]] void ApplicationController::scopeCouplingAdjustment(unsigned channel, uint32_t now) {
    constexpr unsigned row = ui::ChannelEditor::Coupling;
    char value[8];
    channelEditor_.optionName(row, channelEditor_.option(row), value, sizeof value);
    if (prefs_.scopeAdjustmentPopups) {
        scopeChoiceAdjustment(tr(TextId::Coupling), value, now, panel_ == Panel::Channel, channel);
    } else {
        // Confirm a direct shortcut even without the large adjustment pop-up.
        char label[16], message[80];
        std::snprintf(label, sizeof label, "CH%u %s", view_.channelView().number(channel), value);
        const bool held = data_.scopeHeld();
        if (held) i18n::format<TextId::AdjustmentForRun>(message, sizeof message, label);
        view_.notify(Tooltip::Done, held ? message : label, now);
    }
}

[[gnu::noinline]] void ApplicationController::scopeTriggerChoiceAdjustment(unsigned row, uint32_t now) {
    char value[80];
    triggerEditor_.optionName(row, triggerEditor_.option(row), value, sizeof value);
    scopeChoiceAdjustment(tr(triggerEditor_.nameId(row)), value, now, true);
}

[[gnu::noinline]] void ApplicationController::scopePositionAdjustment(unsigned channel, const plot::Options &options, bool held, uint32_t now) {
    const double divisions = options.mode == plot::Mode::XY && channel == 0
        ? plot::PlotFrame::HorizontalDivisions : plot::PlotFrame::DefaultVerticalDivisions;
    const auto &model = view_.waveform().model();
    if (channel == plot::MathView::TraceIndex) {
        if (model.hasFrame() && model.mathPerDivision() > 0) {
            const double shift = (500 - options.mathView.positionPermille) * divisions / 1000;
            scopeAdjustment("MATH", shift * model.mathPerDivision(), model.mathUnit(), now);
        }
        return;
    }
    const auto &metadata = held && model.hasFrame() ? model.metadata() : data_.scopeMetadata();
    const auto &input = metadata.channels[channel];
    const auto &display = options.channels[channel];
    const double analog = (80 - input.analogPosition) * divisions / 160;
    const double digital = (500 - display.positionPermille) * divisions / 1000;
    const double shift = analog + digital;
    const double value = input.calibrated ? shift * plot::DisplayScale::channel(input, display).perDivision : shift;
    scopeAdjustment(tr(TextId::CardPosition), value, input.calibrated ? "V" : "div", now, "", channel);
}

[[gnu::noinline]] void ApplicationController::scopePanAdjustment(int32_t pan, uint32_t now) {
    const auto &model = view_.waveform().model();
    const auto &frame = model.metadata();
    if (!model.hasFrame() || frame.samples < 2 || !frame.samplesPerSecond.valid()) return;
    scopeAdjustment(tr(TextId::ControlsPan), plot::ViewZoom::panSeconds(frame, pan), "s", now);
}

[[gnu::noinline]] bool ApplicationController::scopePretriggerAdjustment(unsigned position, uint32_t now) {
    char title[88], percent[16];
    std::snprintf(percent, sizeof percent, "%u.%u%%", position / 10, position % 10);
    if (data_.scopeHeld()) i18n::format<TextId::PretriggerForRun>(title, sizeof title, percent);
    else i18n::format<TextId::PretriggerValue>(title, sizeof title, percent);
    // Same relative-to-center convention as TIMebase:OFFSet. The plot spans ten divisions.
    const double seconds = (500 - int(position)) * double(data_.scopeRequest().timebaseNs) / 1e11;
    return scopeAdjustment(title, seconds, "s", now);
}

[[gnu::noinline]] void ApplicationController::scopeTriggerAdjustment(unsigned channel, int level, uint32_t now) {
    const auto &input = data_.scopeMetadata().channels[channel];
    const bool volts = input.calibrated && input.probeDenominator;
    scopeAdjustment(tr(TextId::Level), volts ? scope::TriggerLevel::shownVolts(level, input) : level,
                    volts ? "V" : "cnt", now, "", channel);
}

[[gnu::noinline]] void ApplicationController::scopeMathScaleAdjustment(const plot::MathView &math, uint32_t now) {
    const auto &model = view_.waveform().model();
    const auto &options = model.options();
    const auto &input = model.metadata().channels[options.mathReference()];
    if (!plot::mathInVolts(options.math)) {
        scopeAdjustment("MATH", model.mathScaleAtGain(math.gainPercent), model.mathUnit(), now, "/div");
    } else if (input.calibrated) {
        const double scale = plot::MathScale::volts(math.scaleStep) * input.probeNumerator / input.probeDenominator;
        scopeAdjustment("MATH", scale, "V", now, "/div");
    } else scopeAdjustment("MATH", math.gainPercent, "%", now);
}

[[gnu::noinline]] void ApplicationController::scopeCursorAdjustment(plot::CursorLine line, uint32_t now) {
    const auto &model = view_.waveform().model();
    const auto &options = model.options();
    const auto &frame = model.metadata();
    const auto &area = model.viewport();
    if (!model.hasFrame() || line == plot::CursorLine::None) return;
    const auto &cursor = options.cursors;
    const bool time = line == plot::CursorLine::TimeA || line == plot::CursorLine::TimeB;
    const bool spectrum = options.mode == plot::Mode::Spectrum;
    const char *title = plot::CursorControl::lineName(line, spectrum);
    if (spectrum && !model.spectrumCurrent()) return;
    if (time) {
        const unsigned position = line == plot::CursorLine::TimeA ? cursor.xA : cursor.xB;
        if (spectrum) scopeAdjustment(title, model.spectrumFrequency(position), "Hz", now);
        else if (area.width > 1 && frame.samplesPerSecond.valid()) {
            const int64_t zero = frame.triggered ? int64_t(frame.triggerIndex) * 65536 - area.phaseQ16
                                 : frame.pretriggerKnown ? int64_t(frame.pretrigger) * 65536 : 0;
            const double seconds = double(area.position(plot::cursorPixel(position, area.width - 1)) - zero) /
                                   65536 / frame.samplesPerSecond.value();
            scopeAdjustment(title, seconds, "s", now);
        }
        return;
    }
    const unsigned position = line == plot::CursorLine::LevelA ? cursor.yA : cursor.yB;
    const unsigned channel = spectrum ? options.spectrum.channel : cursor.channel;
    const auto &input = frame.channels[channel];
    if (spectrum && scope::logarithmic(options.spectrum.scale)) {
        // dBV and dBu: the dBFS line's level at the probe tip (SpectrumLevel), dBFS without calibration.
        const double voltsPerCode = input.calibrated ? input.voltsPerCode * input.probeNumerator / input.probeDenominator : 0;
        const auto scale = scope::SpectrumLevel::shown(options.spectrum.scale, voltsPerCode);
        scopeAdjustment(title, -80.0 * position / 1000 + scope::SpectrumLevel::offset(scale, voltsPerCode),
                        scope::SpectrumLevel::unit(scale), now);
        return;
    }
    if (!spectrum && (area.height < 2 || !input.enabled || !model.axis(channel).factor)) return;
    const double codes = spectrum ? model.spectrum().maximum / .85 * (1000 - position) / 1000
                                  : model.axis(channel).code(plot::cursorPixel(position, area.height - 1));
    if (input.calibrated) {
        const double zero = spectrum ? 0 : input.zeroCode;
        scopeAdjustment(title, (codes - zero) * input.voltsPerCode * input.probeNumerator / input.probeDenominator,
                        spectrum ? "Vpk" : "V", now, "", channel);
    } else scopeAdjustment(title, codes, "cnt", now, "", channel);
}
} // namespace openosc
