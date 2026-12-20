#include "openosc/application/controller.hpp"
#include "openosc/data/memory.hpp"
#include "openosc/data/recorder_files.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/platform/input.hpp"
#include "openosc/ui/components/recorder_view.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <new>

namespace openosc {
namespace {
using State = TrendRecorder::State;
using Phase = ui::RecorderFrame::Phase;
using Browser = ui::RecorderFrame::Browser;
using Status = dmm::LogStatus;
using Measurement = scope::Measurement;
constexpr Measurement Fields[] = {Measurement::PeakToPeak, Measurement::Frequency, Measurement::Duty,
                                  Measurement::Rms, Measurement::Mean};
constexpr unsigned FieldCount = sizeof Fields / sizeof *Fields;
constexpr unsigned Meter = 2;
constexpr const char *Sources[] = {"CH1", "CH2", "DMM"};
const char *meterField(dmm::Function function) {
    using F = dmm::Function;
    switch (dmm::LogContext::family(function)) {
    case F::VoltageDc: case F::CurrentDc: return "DC";
    case F::VoltageAc: case F::CurrentAc: return "AC";
    case F::Resistance: return "Ohm";
    case F::Capacitance: return "Cap";
    case F::Diode: return "Diode";
    case F::Continuity: return "Cont";
    case F::Temperature: return "Temp";
    case F::CurrentLoop: return "Loop";
    default: return "--";
    }
}
}

// The instrument keeps acquiring behind the plot. Only this screen owns a trend, a
// directory page and a file. Ordinary Scope and DMM screens pay no buffer cost.
struct ApplicationController::RecorderScreen {
    explicit RecorderScreen(Filesystem &fs) : log(fs), files(fs, profile) {}
    TrendRecorder log;
    const FileCatalog::Profile profile = recorderFileProfile();
    FileCatalog files;
    ui::RecorderView view;
    dmm::LogContext context;
    unsigned source = 0, field = 0;
    uint32_t sequence = 0, painted = 0, revision = 0;
    uint64_t frameTime = 0;
    unsigned progress = 0;
    bool warning = false;
    uint8_t warningColor = 0;
    Browser browser = Browser::Closed;
    bool leaving = false, dirty = true, sourceHeld = false;
    MeasurementMode exitMode = MeasurementMode::Count;
    const char *notice = nullptr;

    const char *parameter() const {
        return source == Meter ? meterField(context.function) : scope::Measurements::Tags[unsigned(Fields[field])];
    }
    const char *unit() const {
        return source == Meter ? dmm::LogContext::siUnit(context.quantity) : scope::Measurements::Units[unsigned(Fields[field])];
    }
    uint64_t silence(const DataAccess &data) const {
        const auto &m = data.scopeMetadata();
        if (source == Meter || m.rolling || !m.samplesPerSecond.valid()) return TrendRecorder::SilenceUs;
        const uint64_t capture = uint64_t(1000000.0 * m.samples / m.samplesPerSecond.value());
        return std::max<uint64_t>(TrendRecorder::SilenceUs, 2 * capture + 1000000);
    }
    bool manualHold(DataAccess &data) const {
        // A completed Single is rearmed on Run. Never discard a manually frozen frame.
        return source == Meter ? data.meter().userHeld() : data.scopeHeld() && !data.scopeSingleDone();
    }
    void preview(ApplicationController &app) {
        sourceHeld = manualHold(app.data_);
        app.readouts_.reset(app.data_);
        log.preview(app.data_.nowUs(), silence(app.data_));
        context = {};
        sequence = 0;
        browser = Browser::Closed;
        notice = nullptr;
        dirty = true;
    }
    void stopClear() {
        files.cancelClear();
        browser = Browser::List;
        files.refresh(); // Discard rows already deleted, including after a partial failure.
        dirty = true;
    }
    void browseKeys(ApplicationController &app, uint32_t keys, uint32_t repeat) {
        if (!keys) return;
        const bool back = keys & (Keypad::F4 | Keypad::Mode);
        if (browser == Browser::Clearing) {
            if (back) stopClear();
            return;
        }
        if (browser == Browser::Delete || browser == Browser::DeleteAll) {
            if (back) browser = Browser::List;
            // A screenshot can defer painting. Never accept F1 while the prompt is still pending.
            else if (keys == Keypad::F1 && !repeat && !dirty) {
                const bool all = browser == Browser::DeleteAll;
                browser = Browser::List;
                if (app.fs_.readOnly()) notice = tr(TextId::LogDeleteFailed);
                else if (!(all ? files.beginClear() : files.eraseSelected())) notice = files.error();
                else if (files.clearing()) browser = Browser::Clearing;
            }
            return;
        }
        notice = nullptr;
        if (back) preview(app);
        else if (!files.count()) return;
        else if (keys & (Keypad::Up | Keypad::Left)) files.move(-1);
        else if (keys & (Keypad::Down | Keypad::Right)) files.move(1);
        else if (!repeat && keys == Keypad::F2) browser = Browser::DeleteAll;
        else if (!repeat && keys == Keypad::F3) browser = Browser::Delete;
        else if (keys & (Keypad::Menu | Keypad::F1 | Keypad::HoldSave)) {
            char path[TrendRecorder::PathBytes];
            if (files.path(path, sizeof path)) { browser = Browser::Closed; log.open(path); }
        }
    }
    void start(ApplicationController &app) {
        auto &data = app.data_;
        if (source == Meter) {
            if (!context.valid()) { notice = tr(TextId::NoData); return; }
        } else if (data.scopeHeld() && !data.runScope()) { notice = tr(TextId::NoData); return; }
        char name[TrendRecorder::SourceBytes];
        std::snprintf(name, sizeof name, "%s %s", Sources[source], parameter());
        app.readouts_.reset(data);
        // Only new acquisitions go to disk, never a previous preview or a frozen record.
        sequence = source == Meter ? data.meter().live().sequence : data.scopeFrameSequence();
        notice = nullptr;
        if (!log.begin(name, unit(), data.nowUs(), silence(data))) {
            const auto status = log.status();
            log.preview(data.nowUs(), silence(data));
            notice = tr(status == DataStatus::NoSpace ? TextId::LogEndStorageFull : TextId::MsgCannotStartCsvLogging);
        }
    }
    void sample(ApplicationController &app, uint32_t now, uint64_t us) {
        auto &data = app.data_;
        if (source == Meter) {
            const auto &m = data.meter();
            const auto &r = m.live();
            if (!r.sequence || r.sequence == sequence || m.status(us, TrendRecorder::SilenceUs) == DataStatus::Stale) return;
            sequence = r.sequence;
            const auto function = m.functionOf(r);
            const auto type = m.temperatureSettings().type;
            if (!log.recording()) {
                dmm::LogContext next;
                if (!dmm::LogContext::of(r, function, next, type)) return;
                if (context.valid() && context.classify(r, function, type) == Status::OtherFunction)
                    log.preview(r.timestampUs);
                context = next;
            }
            log.sample(r.timestampUs, r.primary.si, m.userHeld() ? Status::Held : context.classify(r, function, type));
        } else {
            const unsigned input = app.view_.channelView().input(source);
            // Capture the publication time before starting the sliced job. Other records
            // can arrive before it finishes. A Roll snapshot's first point can be much older.
            if (!app.readouts_.recordRunning()) frameTime = data.scopeFrameTimeUs();
            app.readouts_.sample(data, input, Fields[field], now);
            const auto &r = app.readouts_.shown();
            if (!r.valid || r.sequence == sequence) return;
            sequence = r.sequence;
            double v = 0;
            const bool valid = r.computed[input] && r.values[input].value(Fields[field], v);
            log.sample(frameTime, v, valid ? Status::Ok : Status::NoReading);
            if (log.recording() && data.scopeSingleDone() && r.sequence == data.scopeFrameSequence()) data.runScope();
        }
        notice = nullptr;
    }
    void paint(uint32_t now) {
        if (!dirty && (uint32_t(now - painted) < (log.busy() ? 250U : 100U) ||
            (revision == log.revision() && (!log.busy() || progress == log.progress())))) return;
        painted = now;
        revision = log.revision();
        dirty = false;
        ui::RecorderFrame f;
        f.input = Sources[source];
        f.meter = f.returnToMeter = source == Meter;
        f.field = parameter();
        f.unit = unit();
        f.message = notice;
        f.warning = warning;
        f.warningColor = warningColor;
        if (browser != Browser::Closed) {
            static_assert(ui::RecorderFrame::Page == FileCatalog::PageSize);
            f.browser = browser;
            f.progress = files.erased();
            f.selected = files.selected() - files.first();
            f.count = files.count();
            for (unsigned i = 0; i < files.visible(); ++i) f.files[i] = files.entry(i).name;
            if (!files.listed()) f.message = files.error();
            else if (!files.count()) f.message = tr(TextId::MsgNoCsvFiles);
            view.show(f);
            return;
        }
        f.elapsed = log.elapsedUs();
        f.count = log.count();
        const char *slash = std::strrchr(log.path(), '/');
        f.file = slash ? slash + 1 : log.path();
        if (log.state() == State::Preview && sourceHeld) {
            f.phase = Phase::SourceHeld;
            f.message = tr(TextId::RecorderReleaseHold);
        } else if (log.live()) {
            const auto latest = log.latest();
            f.phase = log.recording() ? Phase::Recording : Phase::Ready;
            f.status = latest.status;
            f.low = f.high = latest.value;
            f.graph = &log.graph();
        } else if (log.state() == State::Viewing) {
            f.phase = Phase::Held;
            f.graph = &log.graph();
            f.zoom = log.navigator().zoomFactor();
            f.cursor = log.cursorColumn();
            f.unit = log.unit();
            f.input = "CSV";
            f.field = log.source();
            for (const char *input : Sources) {
                if (!std::strncmp(input, log.source(), 3) && log.source()[3] == ' ') {
                    f.input = input;
                    f.field = log.source() + 4;
                    break;
                }
            }
            f.meter = f.input == Sources[Meter];
            const auto r = log.readout();
            f.cursorTime = r.startUs;
            f.low = r.minimum;
            f.high = r.maximum;
            if (r.flags & TrendBin::Value) f.status = Status::Ok;
            else if (r.flags & TrendBin::Overload) f.status = Status::Overload;
            if (log.end() == dmm::LogEnd::StorageFull) f.message = tr(TextId::LogEndStorageFull);
            else if (log.invalid()) f.message = tr(TextId::MsgCsvLoggingFailed);
        } else if (log.busy()) {
            f.phase = log.state() == State::Loading ? Phase::Loading : Phase::Saving;
            f.progress = progress = log.progress();
        } else {
            f.phase = Phase::Failed;
            f.message = tr(log.status() == DataStatus::NoSpace ? TextId::LogEndStorageFull : TextId::MsgCsvLoggingFailed);
        }
        view.show(f);
    }
};

bool ApplicationController::canOpenRecorder() const {
    return panel_ == Panel::None && !state_.settingsOpen && !remote_ && uiReady_ &&
           state_.mode != MeasurementMode::Generator && !bodeOwns() && !autoBusy() && !shots_.busy() &&
           shutdown_ == Shutdown::None && !recoveryPending_;
}
void ApplicationController::openRecorder(uint32_t now) {
    if (!canOpenRecorder()) {
        if (!remote_ && uiReady_ && !recorder_ && !shots_.busy())
            view_.notify(Tooltip::Unavailable, tr(TextId::SettingsActionUnavailable), now);
        return;
    }
    // The DMM's retained trend belongs to its source, including on allocation failure.
    // LVGL also needs room for draw descriptors, text and the screen object.
    MemorySnapshot heap;
    void *memory = GuiHeap::read(heap) && heap.largestFree >= sizeof(RecorderScreen) + 512 &&
                   heap.free >= sizeof(RecorderScreen) + 6144 ? lv_malloc(sizeof(RecorderScreen)) : nullptr;
    if (!memory) { view_.notify(Tooltip::Critical, tr(TextId::RecorderMemory), now); return; }
    recorder_ = new (memory) RecorderScreen(fs_);
    auto &r = *recorder_;
    panel_ = Panel::Recorder;
    r.source = state_.mode == MeasurementMode::Multimeter ? Meter : view_.channelView().slot(selectedChannel_);
    if (r.source != Meter && !data_.scopeRequest().frontend.enabled[selectedChannel_]) r.source ^= 1;
    r.preview(*this);
    r.view.create(activeTheme());
    r.paint(now);
}
void ApplicationController::closeRecorder() {
    if (!recorder_) return;
    readouts_.reset(data_);
    recorder_->view.destroy();
    recorder_->~RecorderScreen();
    lv_free(recorder_);
    recorder_ = nullptr;
    closePanel();
}
bool ApplicationController::recorderBusy() const {
    return recorder_ && (recorder_->log.recording() || recorder_->log.busy());
}
bool ApplicationController::logsClearing() const {
    return (recorder_ && recorder_->files.clearing()) || (sessions_ && sessions_->catalog().clearing());
}
bool ApplicationController::recorderLive() const {
    return recorder_ && recorder_->log.live() && recorder_->browser == Browser::Closed && !recorder_->sourceHeld;
}
void ApplicationController::finishRecorderExit(uint32_t now) {
    const auto target = recorder_->exitMode;
    closeRecorder();
    if (target != MeasurementMode::Count && target != state_.mode && selectMode(target, now) != ModeChange::Selected)
        view_.notify(Tooltip::Unavailable, tr(TextId::MsgCannotSwitchMeasurementHardware), now);
}
void ApplicationController::leaveRecorder(uint32_t now, MeasurementMode target) {
    if (!recorder_) return;
    auto &r = *recorder_;
    readouts_.reset(data_);
    r.exitMode = target;
    if (r.log.recording()) {
        const bool shutdown = target == MeasurementMode::Count;
        if (!r.log.stop(data_.nowUs(), shutdown ? dmm::LogEnd::Shutdown : dmm::LogEnd::Manual) && !shutdown)
            return; // Keep a failed final write visible, just like a failed commit.
    }
    if (r.log.state() == State::Committing) r.leaving = true;
    else finishRecorderExit(now);
}
void ApplicationController::serviceRecorder(uint32_t now) {
    auto &r = *recorder_;
    const uint64_t us = data_.nowUs();
    const bool warning = data_.meterEnabled() && meterWarning_.update(prefs_.meter.voltageWarning, data_.meter().latest());
    if (r.warning != warning) { r.warning = warning; r.warningColor = prefs_.meter.voltageWarningColor; r.dirty = true; }
    if (r.log.state() == State::Preview && r.browser == Browser::Closed && r.sourceHeld != r.manualHold(data_))
        r.preview(*this); // A host may change HOLD while the preview is visible.
    if (recorderLive()) r.sample(*this, now, us);
    if (!recorderLive() || r.source == Meter) {
        if (readouts_.recordRunning()) readouts_.reset(data_);
        if (data_.scopeEnabled()) data_.skipScopeDisplayFrame();
    }
    if (r.browser == Browser::Clearing) {
        if (!r.files.clearStep()) {
            r.notice = r.files.error();
            r.stopClear();
        } else if (!r.files.clearing()) r.browser = Browser::List;
        r.dirty = true;
    } else if (r.browser == Browser::Closed && !(r.log.state() == State::Preview && r.sourceHeld)) r.log.service(us);
    if (r.leaving && r.log.state() != State::Committing) {
        if (r.log.state() != State::Failed || shutdown_ != Shutdown::None) { finishRecorderExit(now); return; }
        r.leaving = false;
    }
    if (!shots_.busy() && shutdown_ == Shutdown::None) r.paint(now);
}
void ApplicationController::recorderKeys(const KeyEvents &events, uint32_t keys, uint32_t now) {
    auto &r = *recorder_;
    auto &log = r.log;
    if (r.leaving) return;
    if (r.browser != Browser::Closed) {
        r.browseKeys(*this, keys, events.repeat);
        r.dirty = true;
        return;
    }
    r.dirty = true;
    if (events.longPress & Keypad::Mode) { leaveRecorder(now, MeasurementMode::Generator); return; }
    if (keys & (Keypad::Mode | Keypad::F4)) { leaveRecorder(now, state_.mode); return; }
    if (log.busy()) return;
    // CSV browsing is still available without changing a held measurement.
    if (log.state() == State::Preview && (r.sourceHeld || r.manualHold(data_)) && !(keys & Keypad::Menu)) return;
    if (keys & (Keypad::HoldSave | Keypad::F3)) {
        if (log.recording()) { readouts_.reset(data_); log.stop(data_.nowUs()); }
        else if (log.state() == State::Preview) r.start(*this);
        else r.preview(*this);
        return;
    }
    if (log.state() == State::Viewing) {
        const int step = events.repeat ? 8 : 1;
        if (keys & Keypad::F1) log.zoom(-1);
        else if (keys & Keypad::F2) log.zoom(1);
        else if (keys & Keypad::Menu) log.fit();
        else if (keys & Keypad::Left) log.cursor(-step);
        else if (keys & Keypad::Right) log.cursor(step);
        else if (keys & Keypad::Up) log.pan(-1);
        else if (keys & Keypad::Down) log.pan(1);
        return;
    }
    if (log.recording()) return;
    if (keys & Keypad::Menu) {
        readouts_.reset(data_);
        if (r.files.refresh() && r.files.count() && !r.files.selected()) r.files.move(-1);
        r.notice = nullptr;
        r.browser = Browser::List;
    } else if (keys & Keypad::F1) {
        const auto channels = view_.channelView();
        unsigned next = (r.source + 1) % 3;
        if (next != Meter && !data_.scopeRequest().frontend.enabled[channels.input(next)]) ++next;
        const auto mode = next == Meter ? MeasurementMode::Multimeter : MeasurementMode::Oscilloscope;
        readouts_.reset(data_);
        panel_ = Panel::None;
        const auto result = selectMode(mode, now);
        panel_ = Panel::Recorder;
        if (result != ModeChange::Selected) { r.notice = tr(TextId::MsgRunModeBusyFinishTheCurrentOperation); return; }
        r.source = next;
        r.preview(*this);
    } else if ((keys & Keypad::F2) && r.source != Meter) {
        r.field = (r.field + 1) % FieldCount;
        r.preview(*this);
    }
}
} // namespace openosc
