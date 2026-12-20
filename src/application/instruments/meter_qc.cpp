#include "openosc/application/controller.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/measurement/meter_function.hpp"
#include "openosc/storage/directories.hpp"
#include "openosc/storage/json_files.hpp"
#include "openosc/storage/layout.hpp"
#include "openosc/ui/format/qc_text.hpp"
#include <ArduinoJson.h>
#include <cstdio>
#include <cstring>
#if defined(__arm__) && OPENOSC_BOARD == 703
#include "openosc/companion/link.hpp"
#include <iterator>
#endif

// DMM QC check (docs/DMM_QC_CHECK.md), made by Nikonist: a hold of a mode key turns the check on for that
// mode and opens its parameters; the verdict is on the DMM screen (a band over the bar's place, the
// digits' colour), a beep once a part has settled. The settings live in their own small file,
// /openosc/SETTINGS/qc.json, saved a moment after the last change. Every settled check is appended to
// /openosc/LOGS/QCWORK.TMP, which Save log (or leaving QC) renames to the next QCnnnnn.CSV.
namespace openosc {
namespace {
constexpr const char *SettingsPath = "/openosc/SETTINGS/qc.json";
constexpr const char *WorkPath = "/openosc/LOGS/QCWORK.TMP";
constexpr uint32_t SaveDelayMs = 1000, MaximumLogRows = QcFileBrowser::MaxViewRows - 64; // Saved before a file gets too long to browse.
// The functions the check works on: no diode, no continuity, no 4-20 mA loop.
bool supported(dmm::Function f) {
    using F = dmm::Function;
    return f != F::Unknown && f != F::Continuity && f != F::Diode && f != F::CurrentLoop;
}
#if defined(__arm__) && OPENOSC_BOARD == 703
using Note = companion::BuzzerNote;
constexpr Note PassNotes[] = {{2700, 120}};
constexpr Note FailNotes[] = {{1400, 300}, {0, 80}, {1400, 300}};
#endif
} // namespace

ui::MeterQcProperties ApplicationController::meterQc() const {
    return ui::MeterQcProperties(qc_).counts(qcPasses_, qcFails_);
}
void ApplicationController::openMeterQc(bool fromHold, unsigned row) {
    qcFromHold_ = fromHold;
    qcEditor_ = meterQc();
    qcEditor_.focus(row);
    openPanel(Panel::MeterQc, qcEditor_, row);
}
// The live reading of the function the check is on, for the fields taken from the probes.
bool ApplicationController::qcLive(double &si) const {
    const auto &meter = data_.meter();
    const auto &reading = meter.displayed();
    if (qc_.function == dmm::Function::Unknown || dmm::Functions::identify(reading) != qc_.function || !reading.primary.valid() ||
        meter.status(data_.nowUs(), 2000000) != DataStatus::Ok) return false;
    si = reading.primary.si;
    return true;
}
// F1-F4 held one second on the DMM screen: the check on (its parameters open) for the mode in use, or off
// when it is already on there. The key must be the one of that mode.
bool ApplicationController::meterQcHold(uint32_t holds, uint32_t now) {
    holds &= Keypad::F1 | Keypad::F2 | Keypad::F3 | Keypad::F4;
    if (!holds || state_.mode != MeasurementMode::Multimeter || panel_ != Panel::None || state_.settingsOpen || !uiReady_) return false;
    const auto f = meterMode().function;
    if (f == dmm::Function::Unknown) { view_.notify(Tooltip::Unavailable, tr(TextId::MsgQcNeedsReading), now); return true; }
    if (!supported(f)) { view_.notify(Tooltip::Unavailable, tr(TextId::MsgQcNotHere), now); return true; }
    auto group = dmm::CommandGroup::Voltage;
    if (holds & Keypad::F2) group = dmm::CommandGroup::ResistanceGroup;
    if (holds & Keypad::F3) group = dmm::CommandGroup::Current;
    if (holds & Keypad::F4) group = data_.meter().latest().currentInput ? dmm::CommandGroup::Milliamps : dmm::CommandGroup::Millivolts;
    if (dmm::Functions::group(f) != group) { view_.notify(Tooltip::Unavailable, tr(TextId::MsgQcOtherKey), now); return true; }
    if (qc_.enabled && qc_.function == f) { qcExit(now); return true; }
    char name[24];
    if (qc_.enabled && qcLogRows_) commitQcLog(name, sizeof name); // Another mode's checks: their own file.
    auto next = qc_;
    if (next.function != f) { next.nominal = next.low = next.high = 0; next.nominalSet = next.lowSet = next.highSet = false; }
    next.function = f;
    next.enabled = true;
    qc_ = next;
    qcPasses_ = qcFails_ = 0;
    qcTracker_.reset();
    qcDirty_ = true;
    qcChangedAt_ = now;
    dataRefresh_ = true;
    char text[96];
    i18n::format<TextId::MsgQcOn>(text, sizeof text, tr(MeterFunctions[unsigned(f)].name));
    view_.notify(Tooltip::Done, text, now);
    openMeterQc(true);
    return true;
}
// QC off: the checks of the session are saved as a file first.
void ApplicationController::qcExit(uint32_t now) {
    char name[24], text[96];
    const bool logged = qcLogRows_ != 0;
    const bool saved = logged && commitQcLog(name, sizeof name);
    qc_.enabled = false;
    qcPasses_ = qcFails_ = 0;
    qcTracker_.reset();
    dataRefresh_ = true;
    if (saved) i18n::format<TextId::MsgQcOffSaved>(text, sizeof text, name);
    if (uiReady_) view_.notify(logged && !saved ? Tooltip::Critical : Tooltip::Done, saved ? text : logged ? tr(TextId::MsgQcSaveFailed) : tr(TextId::MsgQcOff), now);
}
void ApplicationController::meterQcKeys(uint32_t keys, uint32_t now) {
    if (!keys) return;
    using Outcome = ui::PropertyNavigator::Outcome;
    using Row = ui::MeterQcProperties::Row;
    if (qcEditor_.capturing()) {
        if (keys & Keypad::Menu) { // The second MENU keeps what the field shows.
            const Row row = qcEditor_.row(navigator_.row());
            double si = 0;
            if (!qcLive(si)) { view_.notify(Tooltip::Unavailable, tr(TextId::MsgQcNeedsReading), now); return; }
            auto next = qc_;
            if (row == Row::Nominal) { next.nominal = si; next.nominalSet = true; }
            else if (row == Row::Low) { next.low = si; next.lowSet = true; }
            else if (row == Row::High) { next.high = si; next.highSet = true; }
            applyMeterQc(next, now);
            qcEditor_ = meterQc();
            char value[32], text[64];
            ui::QcText::value(qc_.function, si, value, sizeof value);
            i18n::format<TextId::MsgQcValueSaved>(text, sizeof text, value);
            view_.notify(Tooltip::Done, text, now);
            qcEditor_.focus(navigator_.row()); view_.properties(qcEditor_, navigator_);
            return;
        }
        qcEditor_ = meterQc(); // Any other key leaves the capture and acts as usual.
    }
    const auto outcome = navigator_.keys(keys, qcEditor_);
    if (outcome == Outcome::Back) {
        if (qcFromHold_) closePanel();
        else openMeterMenu(ui::MeterMenu::Page::Root, ui::MeterMenu::QcCheck);
        return;
    }
    if (outcome == Outcome::Activate) {
        meterQcAction(qcEditor_.row(navigator_.row()), now);
        if (panel_ != Panel::MeterQc) return;
    } else if (outcome == Outcome::Changed) {
        applyMeterQc(qcEditor_.settings(), now);
        qcEditor_ = meterQc();
    }
    qcEditor_.focus(navigator_.row()); view_.properties(qcEditor_, navigator_);
}
// The one path for new QC settings: valid ones are kept, saved a moment later and used by the next reading.
void ApplicationController::applyMeterQc(const dmm::QcSettings &settings, uint32_t now) {
    if (!settings.valid() || settings == qc_) return;
    double oldLow = 0, oldHigh = 0, newLow = 0, newHigh = 0;
    const bool before = qc_.bounds(oldLow, oldHigh), after = settings.bounds(newLow, newHigh);
    if (before != after || oldLow != newLow || oldHigh != newHigh || settings.mode != qc_.mode || settings.function != qc_.function)
        qcSetupLogged_ = false; // The next check writes the new parameters first (line 0).
    qc_ = settings;
    qcTracker_.reset();
    qcDirty_ = true;
    qcChangedAt_ = now;
    dataRefresh_ = true;
}
void ApplicationController::meterQcAction(ui::MeterQcProperties::Row row, uint32_t now) {
    using Row = ui::MeterQcProperties::Row;
    if (row == Row::Nominal || row == Row::Low || row == Row::High) { // MENU: the live reading in the field.
        if (!qc_.enabled) { // From the menu with the check off: the values are for the mode in use now.
            const auto f = meterMode().function;
            if (f == dmm::Function::Unknown) { view_.notify(Tooltip::Unavailable, tr(TextId::MsgQcNeedsReading), now); return; }
            if (!supported(f)) { view_.notify(Tooltip::Unavailable, tr(TextId::MsgQcNotHere), now); return; }
            if (qc_.function != f) {
                auto next = qc_;
                next.function = f;
                next.nominal = next.low = next.high = 0;
                next.nominalSet = next.lowSet = next.highSet = false;
                applyMeterQc(next, now);
                qcEditor_ = meterQc();
            }
        }
        double si = 0;
        const bool valid = qcLive(si);
        qcEditor_ = meterQc().capture(row, valid, si);
        qcLiveSequence_ = data_.meter().displayed().sequence;
    } else if (row == Row::Reset) {
        auto next = qc_;
        next.reset();
        applyMeterQc(next, now);
        qcEditor_ = meterQc();
        view_.notify(Tooltip::Done, tr(TextId::MsgQcReset), now);
    } else if (row == Row::Files) openQcFiles(now);
}
void ApplicationController::loadQc() {
    char text[384];
    size_t bytes = 0;
    if (JsonFiles::read(SettingsPath, text, sizeof text - 1, bytes) == JsonFiles::ReadResult::Complete) {
        text[bytes] = 0;
        StaticJsonDocument<384> document;
        if (!deserializeJson(document, text)) {
            dmm::QcSettings next;
            next.beep = document["beep"] | true; // The check itself is never on after power-up.
            const unsigned mode = document["mode"] | 0u;
            next.mode = mode < unsigned(dmm::QcMode::Count) ? dmm::QcMode(mode) : dmm::QcMode::Tolerance;
            const unsigned function = document["function"] | unsigned(dmm::Function::Unknown);
            next.function = function <= unsigned(dmm::Function::Unknown) ? dmm::Function(function) : dmm::Function::Unknown;
            next.tolerancePermille = uint16_t(document["tolerance"] | 50u);
            next.nominal = document["nominal"] | 0.0;
            next.low = document["low"] | 0.0;
            next.high = document["high"] | 0.0;
            next.nominalSet = document["nominal_set"] | false;
            next.lowSet = document["low_set"] | false;
            next.highSet = document["high_set"] | false;
            if (next.valid()) qc_ = next;
        }
    }
    FILINFO info{};
    if (f_stat(WorkPath, &info) == FR_OK) { // Checks left by a power cut: kept as a file.
        char name[24];
        qcLogRows_ = 1;
        commitQcLog(name, sizeof name);
    }
}
void ApplicationController::storeQc() {
    StaticJsonDocument<384> document;
    document["beep"] = qc_.beep;
    document["mode"] = unsigned(qc_.mode);
    document["function"] = unsigned(qc_.function);
    document["tolerance"] = qc_.tolerancePermille;
    document["nominal"] = qc_.nominal;
    document["low"] = qc_.low;
    document["high"] = qc_.high;
    document["nominal_set"] = qc_.nominalSet;
    document["low_set"] = qc_.lowSet;
    document["high_set"] = qc_.highSet;
    char text[384];
    const size_t bytes = serializeJson(document, text, sizeof text);
    if (bytes && bytes < sizeof text) JsonFiles::write(SettingsPath, text, bytes);
}
// Called as the DMM screen is drawn: the texts of the band.
void ApplicationController::qcPrepare(const dmm::Result &reading) {
    if (qc_.function == dmm::Function::Unknown) {
        std::snprintf(qcLimits_, sizeof qcLimits_, "%s", tr(TextId::QcNoLimits));
    } else if (dmm::Functions::identify(reading) != qc_.function) {
        i18n::format<TextId::QcOtherFunction>(qcLimits_, sizeof qcLimits_, tr(MeterFunctions[unsigned(qc_.function)].name));
    } else {
        double lower = 0, upper = 0;
        char low[24], high[24];
        if (qc_.bounds(lower, upper)) {
            ui::QcText::value(qc_.function, lower, low, sizeof low);
            ui::QcText::value(qc_.function, upper, high, sizeof high);
            std::snprintf(qcLimits_, sizeof qcLimits_, "%s .. %s", low, high);
        } else std::snprintf(qcLimits_, sizeof qcLimits_, "%s", tr(TextId::QcNoLimits));
    }
    // The method for the analog dial's tag: the tolerance, or the Min and Max words.
    if (qc_.mode == dmm::QcMode::Limits) std::snprintf(qcTag_, sizeof qcTag_, "QC %s-%s", tr(TextId::QcLow), tr(TextId::QcHigh));
    else if (qc_.tolerancePermille % 10) std::snprintf(qcTag_, sizeof qcTag_, "QC ±%u.%u%%", unsigned(qc_.tolerancePermille / 10), unsigned(qc_.tolerancePermille % 10));
    else std::snprintf(qcTag_, sizeof qcTag_, "QC ±%u%%", unsigned(qc_.tolerancePermille / 10));
    std::snprintf(qcCounts_, sizeof qcCounts_, "%s %lu  %s %lu", tr(TextId::QcPass), (unsigned long)qcPasses_, tr(TextId::QcFail), (unsigned long)qcFails_);
}
// Once a pass: the settings loaded after power-on and saved after a change; the parameters' live field;
// the verdict of the reading on the screen, and a settled part counted, logged and beeped once. Nothing is
// checked while a panel is open (the parameters are being taken from the probes then).
void ApplicationController::serviceMeterQc(uint32_t now) {
    if (qcLoaded_ == 0) {
        if (fs_.mounted()) { loadQc(); qcLoaded_ = 1; dataRefresh_ = true; }
        else if (now > 20000) qcLoaded_ = 1;
    }
    if (qcDirty_ && uint32_t(now - qcChangedAt_) >= SaveDelayMs) { qcDirty_ = false; storeQc(); }
    if (qcFiles_ && panel_ != Panel::QcFiles && !(panel_ == Panel::Confirmation && confirmationQcFiles_)) closeQcFiles(false);
    if (panel_ == Panel::MeterQc && qcEditor_.capturing() && uiReady_ && navigator_.mode() == ui::PropertyNavigator::Mode::Browse) {
        const auto &reading = data_.meter().displayed();
        double si = 0;
        const bool valid = qcLive(si);
        const uint32_t key = valid ? reading.sequence : 0;
        if (key != qcLiveSequence_) {
            qcLiveSequence_ = key;
            qcEditor_ = meterQc().capture(qcEditor_.row(navigator_.row()), valid, si);
            qcEditor_.focus(navigator_.row()); view_.properties(qcEditor_, navigator_);
        }
    }
    auto verdict = dmm::QcVerdict::None;
    const auto &meter = data_.meter();
    if (qc_.enabled && panel_ == Panel::None && !state_.settingsOpen && state_.mode == MeasurementMode::Multimeter && data_.meterEnabled() && shutdown_ == Shutdown::None) {
        const auto &reading = meter.displayed();
        const bool valid = meter.status(data_.nowUs(), 2000000) == DataStatus::Ok && meterSelecting() == dmm::Function::Unknown &&
                           reading.primary.valid();
        verdict = dmm::QcCheck::verdict(qc_, dmm::Functions::identify(reading), valid, reading.primary.si);
        const bool fresh = reading.sequence != qcSequence_;
        qcSequence_ = reading.sequence;
        double lower = 0, upper = 0;
        qc_.bounds(lower, upper);
        const auto settled = qcTracker_.update(verdict, fresh, reading.primary.si, lower, upper);
        if (settled != dmm::QcVerdict::None) {
            const bool pass = settled == dmm::QcVerdict::Pass;
            ++(pass ? qcPasses_ : qcFails_);
            if (!appendQcRow(qcPasses_ + qcFails_, qc_.function, pass, reading.primary.si, lower, upper) && uiReady_)
                view_.notify(Tooltip::Critical, tr(TextId::MsgQcSaveFailed), now);
            if (qcLogRows_ >= MaximumLogRows) { // A file this long is saved and a new one started.
                char name[24], text[96];
                if (commitQcLog(name, sizeof name) && uiReady_) {
                    i18n::format<TextId::MsgQcSaved>(text, sizeof text, name);
                    view_.notify(Tooltip::Done, text, now);
                }
            }
#if defined(__arm__) && OPENOSC_BOARD == 703
            auto &link = companion::link();
            if (qc_.beep && link.buzzerStatus().available) {
                if (pass) link.playBuzzer(PassNotes, std::size(PassNotes), true);
                else link.playBuzzer(FailNotes, std::size(FailNotes), true);
            }
#endif
            dataRefresh_ = true;
        }
    } else if (!qc_.enabled) qcTracker_.reset(); // A panel over the screen: the part in front stays counted.
    if (verdict != qcVerdict_) { qcVerdict_ = verdict; dataRefresh_ = true; }
}
// One check appended to the working file (created with its header): opened, written, closed each time.
bool ApplicationController::appendQcRow(uint32_t number, dmm::Function function, bool pass, double value, double low, double high) {
    if (!fs_.mounted() || fs_.readOnly() || storage::ensureDirectory(storage::Layout::Logs) != FR_OK) return false;
    auto *file = static_cast<FIL *>(lv_malloc(sizeof(FIL)));
    if (!file) return false;
    bool ok = f_open(file, WorkPath, FA_WRITE | FA_OPEN_APPEND) == FR_OK;
    if (ok) {
        char text[384], shown[3][32];
        size_t length = 0;
        static constexpr const char *Units[] = {"V", "A", "Ohm", "F", "degC"};
        const char *unit = Units[unsigned(ui::QcText::unit(function))];
        if (f_size(file) == 0)
            length = size_t(std::snprintf(text, sizeof text, "# OpenOSC QC check results\r\nnumber,function,result,value,low,high,unit,method\r\n"));
        // Line 0: the parameters the checks after it were made with (the DMM mode, the method, the nominal and the
        // limits), first in the file and again when they change while it is open.
        if (f_size(file) == 0 || !qcSetupLogged_) {
            char method[32];
            if (qc_.mode == dmm::QcMode::Limits) std::snprintf(method, sizeof method, "min-max");
            else std::snprintf(method, sizeof method, "tolerance %u.%u%%", unsigned(qc_.tolerancePermille / 10), unsigned(qc_.tolerancePermille % 10));
            shown[0][0] = 0;
            if (qc_.mode == dmm::QcMode::Tolerance) ui::QcText::plain(qc_.nominal, shown[0], sizeof shown[0]);
            ui::QcText::plain(low, shown[1], sizeof shown[1]);
            ui::QcText::plain(high, shown[2], sizeof shown[2]);
            length += size_t(std::snprintf(text + length, sizeof text - length, "0,%s,SETUP,%s,%s,%s,%s,%s\r\n", MeterFunctions[unsigned(function)].key,
                                           shown[0], shown[1], shown[2], unit, method));
        }
        // No float printf in the firmware (newlib-nano): the values are written by QcText::plain.
        ui::QcText::plain(value, shown[0], sizeof shown[0]);
        ui::QcText::plain(low, shown[1], sizeof shown[1]);
        ui::QcText::plain(high, shown[2], sizeof shown[2]);
        length += size_t(std::snprintf(text + length, sizeof text - length, "%lu,%s,%s,%s,%s,%s,%s\r\n", (unsigned long)number,
                                       MeterFunctions[unsigned(function)].key, pass ? "PASS" : "FAIL", shown[0], shown[1], shown[2], unit));
        if (length >= sizeof text) length = sizeof text - 1; // Cannot happen: three lines of short fields.
        UINT written = 0;
        ok = f_write(file, text, UINT(length), &written) == FR_OK && written == length;
        ok = (f_close(file) == FR_OK) && ok;
    }
    lv_free(file);
    if (ok) { ++qcLogRows_; qcSetupLogged_ = true; }
    return ok;
}
// Save log: the working file becomes the next QCnnnnn.CSV and the counts start again.
bool ApplicationController::commitQcLog(char *name, size_t size) {
    if (!qcLogRows_ || !fs_.mounted()) return false;
    char path[40];
    for (unsigned id = 1; id <= 99999; ++id) {
        std::snprintf(path, sizeof path, "%s/QC%05u.CSV", storage::Layout::Logs, id);
        FILINFO info{};
        const FRESULT exists = f_stat(path, &info);
        if (exists == FR_OK) continue;
        if (exists != FR_NO_FILE || f_rename(WorkPath, path) != FR_OK) return false;
        std::snprintf(name, size, "QC%05u.CSV", id);
        qcLogRows_ = 0;
        qcPasses_ = qcFails_ = 0;
        dataRefresh_ = true;
        return true;
    }
    return false;
}
} // namespace openosc
