#include "cursor_values.hpp"
#include "openosc/acquisition/spectrum_level.hpp"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

using namespace openosc;
namespace {
using Kind = ui::FooterPages::Kind;
using Layout = ui::ScopeFooterLayout;
constexpr unsigned Samples = 20001;
uint16_t words[Samples];
bool ok = true;
void check(bool condition, const char *what) {
    if (condition) return;
    std::printf("Cursor values FAILED: %s\n", what);
    ok = false;
}
bool near(double value, double expected, double tolerance) { return std::abs(value - expected) <= tolerance; }

struct Bench {
    ApplicationView &view;
    scope::FrameMetadata m;
    plot::Options options;
    const plot::Model &model() const { return view.waveform().model(); }
    plot::CursorReadout read() const { return model().cursors(); }
    void show(bool held = false) {
        view.waveform().configure(options);
        capture(held);
    }
    void capture(bool held = false) {
        const uint16_t *banks[] = {words, nullptr, nullptr, nullptr};
        ++m.sequence;
        view.capture(scope::FrameView(m, banks, m.samples), held, 0, DataStatus::Ok);
    }
    std::string footer() const {
        char text[256];
        view.scopeFooter().describe(text, sizeof text);
        return text;
    }
    // The page on show writes the model's own values, whole and each inside its cell.
    void page(const char *what) const {
        const auto &footer = view.scopeFooter();
        const auto r = read();
        check(footer.pages().count() && footer.pages().kind() == Kind::Cursors, what);
        const double values[2][2] = {{r.lineA, r.lineB}, {r.levelA, r.levelB}};
        const char *units[] = {r.frequencyValid ? "Hz" : "s", r.levelUnit};
        for (unsigned p = 0; p < 2; ++p)
            for (unsigned k = 0; k < 2 && footer.panel(p).count(); ++k) {
                const auto &value = footer.panel(p).text(2 * k + 1);
                check(value.x + value.width <= int(k + 1) * Layout::CellWidth - Layout::CellGap, "a value leaves its cell");
                if (!std::strcmp(value.text, "--")) continue;
                char *end = nullptr;
                double shown = std::strtod(value.text, &end);
                const size_t unit = std::strlen(units[p]);
                check(std::strlen(end) >= unit && !std::strcmp(end + std::strlen(end) - unit, units[p]), "a value has another unit");
                if (std::strlen(end) > unit) shown *= *end == 'n' ? 1e-9 : *end == 'u' ? 1e-6 : *end == 'm' ? 1e-3 : *end == 'k' ? 1e3 : 1e6;
                check(near(shown, values[p][k], p && r.decibelsValid ? .051 : std::abs(values[p][k]) * 6e-5 + 1e-12), "the footer shows another value");
            }
    }
};
// The difference on the plot is B - A of the values in the footer, as it was before they were there.
void differences(const Bench &b) {
    const auto r = b.read();
    const auto &c = b.model().options().cursors;
    const auto &v = b.model().viewport();
    if (r.timeValid) {
        const double before = double(v.spanQ16) / 65536 * (int(c.xB) - c.xA) / 1000 / b.m.samplesPerSecond.value();
        check(r.deltaSeconds == r.lineB - r.lineA && near(r.deltaSeconds, before, std::abs(before) * 1e-9), "dT is not B - A");
    }
    if (r.frequencyValid) check(r.deltaFrequencyHz == r.lineB - r.lineA, "dF is not B - A");
    if (r.voltsValid) check(near(r.deltaVolts, r.levelB - r.levelA, 1e-12), "dV is not b - a");
    if (r.decibelsValid) check(near(r.deltaDecibels, r.levelB - r.levelA, 1e-9), "dL is not b - a");
}
void timeViews(Bench &b) {
    // 10 divisions of 200 us at 1 MS/s, the trigger in the middle; CH1 at 1.2 V behind a 10x probe, a pulse 300 us after it.
    for (unsigned i = 0; i < Samples; ++i) words[i] = uint8_t(i == 1300 ? 90 : 42) | uint16_t(uint8_t(-20)) << 8;
    b.m.samples = b.m.ring = 2001; b.m.samplesPerSecond = {1000000, 1}; b.m.timebaseNs = 200000;
    b.m.triggered = b.m.pretriggerKnown = true; b.m.triggerIndex = b.m.pretrigger = 1000;
    b.m.channels[0].zeroCode = 30; b.m.channels[0].probeNumerator = 10; b.m.channels[0].millivoltsPerDivision = 100;
    for (const auto mode : {plot::Mode::Time, plot::Mode::SpectrumOverlay}) {
        b.options.mode = mode;
        b.show();
        const auto r = b.read();
        check(r.timeValid && near(r.lineA, -500e-6, 1e-15) && near(r.lineB, 500e-6, 1e-15), "Y-T time from the trigger");
        b.page("the Y-T cursors' page"); differences(b);
        check(b.footer().find("A|-500us|B|500us|a|") == 0, "Y-T footer text");
        // Lines on the trace read what it holds: the pulse's time and the level under it.
        const auto &view = b.model().viewport();
        auto lines = b.options.cursors;
        lines.xB = uint16_t(std::lround(view.sampleX(1300) * 1000.0 / (view.width - 1)));
        lines.yA = uint16_t(std::lround(b.model().axis(0).pixel(42 * 256) * 1000.0 / (view.height - 1)));
        lines.yB = uint16_t(std::lround(b.model().axis(0).pixel(30 * 256) * 1000.0 / (view.height - 1)));
        b.view.cursorLines(lines);
        check(near(b.read().lineB, 300e-6, 2000e-6 / view.width) && near(b.read().levelA, 1.2, 10. / view.height), "a line on the trace");
        check(b.read().levelB == 0, "a line on 0 V");
        b.page("the page after a move"); differences(b);
    }
    // The crossing between two points is 0 s, as the trigger's marker has it.
    b.options.mode = plot::Mode::Time; b.options.zoom = 50;
    for (unsigned i = 0; i < Samples; ++i) words[i] = uint8_t(i < 1000 ? 0 : 40);
    b.m.triggerEdge = {10, scope::Channel::Ch1, true, true};
    b.show();
    check(b.model().viewport().phaseQ16 != 0, "the window has no crossing");
    b.options.cursors.xA = uint16_t(std::lround(b.model().triggerX() * 1000.0 / (b.model().viewport().width - 1)));
    b.view.cursorLines(b.options.cursors);
    check(near(b.read().lineA, 0, 40e-6 / b.model().viewport().width), "0 s is off the trigger's marker");
    b.options.zoom = 1; b.options.cursors.xA = 250; b.m.triggerEdge = {};
    // Untriggered: the pretrigger point, else the record's first one.
    b.m.triggered = false; b.m.triggerIndex = 0; b.m.pretrigger = 500;
    b.show(); check(near(b.read().lineA, 0, 1e-15) && b.footer().find("A|0s|B|1ms|") == 0, "0 s at the pretrigger point");
    b.m.pretriggerKnown = false; b.m.pretrigger = 0;
    b.show(); check(near(b.read().lineA, 500e-6, 1e-15), "0 s at the first point");
}
void roll(Bench &b) {
    // 2 s across the plot at 10 kS/s, the history moving on by any number of points.
    for (unsigned i = 0; i < Samples; ++i) words[i] = uint8_t(i == 9000 ? 90 : 0);
    b.m.samples = b.m.ring = Samples; b.m.samplesPerSecond = {10000, 1}; b.m.timebaseNs = 200000000;
    b.m.rolling = true;
    b.options.cursors.xB = 1000;
    for (const auto mode : {plot::Mode::Time, plot::Mode::SpectrumOverlay})
        for (const int32_t pan : {0, -250000000}) {
            b.options.mode = mode; b.options.panPpb = pan; b.m.rollPhase = 7;
            b.show();
            const auto first = b.read();
            const auto text = b.footer();
            check(near(first.lineB, pan / 1e9 * 2, 1e-9) && near(first.lineA, first.lineB - 1.5, 1e-9), "Roll's 0 s is the newest point");
            for (unsigned i = 0; i < 60; ++i) {
                b.m.rollPhase += 1 + i * 37 % 211;
                b.capture();
                const auto next = b.read();
                check(next.lineA == first.lineA && next.lineB == first.lineB && b.footer() == text, "a reading moves with Roll");
            }
            b.capture(true);
            check(b.read().lineA == first.lineA && b.footer() == text, "HOLD changes a reading");
            b.page("the Roll cursors' page"); differences(b);
        }
    // In HOLD the pulse keeps its time to a column wherever the pan takes it: 11000 points before the newest.
    b.options.mode = plot::Mode::Time;
    for (int32_t pan = -400000000; pan <= 400000000; pan += 33333333) {
        b.options.panPpb = pan;
        b.show(true);
        const auto &view = b.model().viewport();
        b.options.cursors.xA = uint16_t(std::lround(view.sampleX(9000) * 1000.0 / (view.width - 1)));
        b.view.cursorLines(b.options.cursors);
        check(near(b.read().lineA, -1.1, 2 * 2.0 / view.width), "a held pulse changes its time with the pan");
    }
    b.options.panPpb = 0; b.options.cursors.xA = 250; b.options.cursors.xB = 750;
    b.m.rolling = false; b.m.rollPhase = scope::FrameMetadata::NoRollPhase;
}
void spectrum(Bench &b) {
    for (unsigned i = 0; i < Samples; ++i) words[i] = uint8_t(std::lround(64 * std::sin(i * 2 * 3.141592653589793 / 16)));
    b.m.samples = b.m.ring = 4096; b.m.samplesPerSecond = {1024000, 1}; b.m.timebaseNs = 100000;
    b.m.channels[0].zeroCode = 0; b.m.channels[0].probeNumerator = 1;
    b.options.mode = plot::Mode::Spectrum;
    b.options.cursors.xB = 500;
    using Scale = scope::SpectrumScale;
    for (const auto scale : {Scale::Dbfs, Scale::Dbv, Scale::Dbu, Scale::Linear})
        for (const bool calibrated : {true, false}) {
            b.options.spectrum.scale = scale; b.m.channels[0].calibrated = calibrated;
            b.options.cursors.yA = scale == Scale::Linear ? 150 : 75; // The peak of a tone at half of the full scale: -6 dBFS.
            b.show();
            const auto r = b.read();
            check(r.frequencyValid && r.lineA == b.model().spectrumFrequency(250) && r.lineB == b.model().spectrumFrequency(500), "FFT frequencies");
            const double peak = scale == Scale::Dbv && calibrated ? 20 * std::log10(.64 / std::sqrt(2.))
                                : scale == Scale::Dbu && calibrated ? 20 * std::log10(.64 / std::sqrt(2.) / std::sqrt(.6))
                                : scale == Scale::Linear ? (calibrated ? .64 : 64) : 20 * std::log10(.5);
            check(near(r.levelA, peak, scale == Scale::Linear ? peak * .02 : .05), "a line on the FFT's peak");
            const char *units[] = {"Vpk", "dBFS", "dBV", "dBu"};
            check(!std::strcmp(r.levelUnit, calibrated ? units[unsigned(scale)] : scale == Scale::Linear ? "cnt" : "dBFS"), "the FFT level's unit");
            b.page("the FFT cursors' page"); differences(b);
        }
    b.m.channels[0].calibrated = true;
    b.options.spectrum.scale = Scale::Dbfs;
}
// A current probe at 100 mV/A on CH1 (GitHub #324): its levels in amperes, and in dBFS where a scale names volts.
void current(Bench &b) {
    auto &channel = b.m.channels[0];
    channel.probeKind = scope::ProbeKind::Current; channel.probeNumerator = 10;
    using Scale = scope::SpectrumScale;
    const struct { Scale scale; const char *unit; double peak; } levels[] = {
        {Scale::Linear, "Apk", 6.4}, {Scale::Dbfs, "dBFS", 20 * std::log10(.5)},
        {Scale::Dbv, "dBFS", 20 * std::log10(.5)}, {Scale::Dbu, "dBFS", 20 * std::log10(.5)}};
    for (const auto &level : levels) {
        b.options.spectrum.scale = level.scale;
        b.options.cursors.yA = level.scale == Scale::Linear ? 150 : 75;
        b.show();
        check(!std::strcmp(b.read().levelUnit, level.unit), "a current probe's FFT unit");
        check(near(b.read().levelA, level.peak, level.scale == Scale::Linear ? .13 : .05), "a current probe's FFT level");
        b.page("the FFT cursors' page of a current probe"); differences(b);
    }
    b.options.mode = plot::Mode::Time;
    b.show();
    const auto amperes = b.read();
    check(!std::strcmp(amperes.levelUnit, "A"), "a current probe's Y-T unit");
    b.page("the Y-T cursors' page of a current probe"); differences(b);
    channel.probeKind = scope::ProbeKind::Voltage;
    b.show();
    check(!std::strcmp(b.read().levelUnit, "V") && b.read().levelA == amperes.levelA, "the probe type changes a level's value");
    channel.probeNumerator = 1;
    b.options.mode = plot::Mode::Spectrum;
    b.options.spectrum.scale = Scale::Dbfs;
}
void unavailable(Bench &b) {
    const auto ends = [&](const char *text) { const auto f = b.footer(); const size_t n = std::strlen(text); return f.size() > n && !f.compare(f.size() - n, n, text); };
    b.options.mode = plot::Mode::Time;
    b.options.channels[0].visible = false; b.show();
    check(ends("a|--|b|--|") && b.read().timeValid && !b.read().codesValid, "a hidden channel's level");
    b.options.channels[0].visible = true; b.options.cursors.channel = 1; b.m.channels[1].enabled = false; b.show();
    check(ends("a|--|b|--|") && b.footer().find("A|--") != 0, "a level of a channel that is off");
    b.options.mode = plot::Mode::Spectrum; b.options.spectrum.channel = 1; b.show();
    check(!b.model().hasFrame() || b.footer().find("A|--|B|--|a|--|b|--|") == 0, "an FFT of a channel that is off");
    b.m.channels[1].enabled = true; b.options.spectrum.channel = 0; b.options.cursors.channel = 0; b.options.mode = plot::Mode::Time;
    b.options.cursors.voltage = false; b.show();
    check(b.footer().find("A|") == 0 && b.footer().find("a|") == std::string::npos, "level cursors off leave their cells empty");
    b.options.cursors.voltage = true; b.options.cursors.time = false; b.show();
    check(b.footer().find("a|") == 0, "time cursors off leave their cells empty");
    b.options.cursors.time = true;
    for (const auto mode : {plot::Mode::XY, plot::Mode::Waterfall, plot::Mode::Eye}) {
        b.options.mode = mode; b.show();
        const auto &pages = b.view.scopeFooter().pages();
        for (unsigned i = 0; i < pages.count(); ++i) check(pages.kind(i) != Kind::Cursors, "a cursors' page in a view without cursors");
    }
    b.options.mode = plot::Mode::Time; b.show();
}
void following(Bench &b) {
    const auto kind = [&] { return b.view.scopeFooter().pages().kind(); };
    // Held: a moved line and the active one are taken without a frame, the page turned to stays.
    b.capture(true);
    auto lines = b.options.cursors;
    lines.xA = 300; b.view.cursorLines(lines); b.page("a line moved in HOLD");
    const uint32_t dim = b.view.scopeFooter().panel(0).text(0).color;
    b.view.cursorFocus(plot::CursorLine::TimeA);
    check(b.view.scopeFooter().panel(0).text(0).color != dim && b.view.scopeFooter().panel(0).text(2).color == dim, "the active line's letter");
    b.view.cursorFocus(plot::CursorLine::None);
    b.view.scopeFooterPage(); check(kind() == Kind::Readouts, "REL leaves the cursors' page");
    lines.xA = 350; b.view.cursorLines(lines); check(kind() == Kind::Readouts, "a moved line turned the page back");
    lines.voltage = false; b.view.cursorLines(lines); check(kind() == Kind::Cursors, "another pair shows the page");
    b.view.scopeFooterPage(); lines.time = false; b.view.cursorLines(lines); check(kind() == Kind::Readouts, "the cursors off turned the page");
    lines = b.options.cursors; b.view.cursorLines(lines); check(kind() == Kind::Cursors, "the cursors on show their page");
    // The record's samples are gone: another window and V/div apply to the columns on show, and to the values.
    const auto before = b.read();
    b.options.channels[0].gainPercent = 200; b.options.zoom = 2;
    b.view.waveform().configure(b.options);
    b.view.previewScopeWindow(); b.view.previewScopePositions(nullptr, nullptr);
    const auto after = b.read();
    check(after.lineA != before.lineA && after.levelA != before.levelA, "the values do not follow a window without a record");
    b.page("the page of a window without a record"); differences(b);
    b.capture();
    check(near(b.read().lineA, after.lineA, 1e-12) && near(b.read().levelA, after.levelA, 1e-6), "the record's own projection reads another value");
}
} // namespace

bool cursorValues(ApplicationView &view, const Theme &theme) {
    view.build(theme);
    view.measurement(ApplicationState{});
    Bench b{view, {}, {}};
    b.m.layout = scope::Layout::Linear;
    for (auto &channel : b.m.channels) { channel.enabled = channel.calibrated = true; channel.voltsPerCode = .01; channel.millivoltsPerDivision = 500; }
    b.options.cursors.time = b.options.cursors.voltage = true;
    timeViews(b); roll(b); spectrum(b); current(b); unavailable(b); following(b);
    view.waveform().configure({});
    if (ok) std::puts("Cursor values: Y-T, Y-T+FFT, Roll in RUN and HOLD, FFT scales, a current probe, channels off, the footer's page");
    return ok;
}
