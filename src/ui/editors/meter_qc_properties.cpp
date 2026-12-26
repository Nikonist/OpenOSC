#include "openosc/ui/editors/meter_qc_properties.hpp"
#include "openosc/board/current.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/i18n/utf8.hpp"
#include "openosc/measurement/meter_function.hpp"
#include "openosc/ui/format/qc_text.hpp"
#include <cstdio>

namespace openosc::ui {
using Row = MeterQcProperties::Row;
// The rows show in the order of Row: the method's own rows after the method, the same place in both. Results (the
// PASS and FAIL counts) and Statistics only while the check is on: with it off they said nothing ("QC check: Off").
// Beep only where the board has tones.
bool MeterQcProperties::shown(Row row) const {
    switch (row) {
    case Row::Nominal: case Row::Tolerance: return settings_.mode != dmm::QcMode::Limits;
    case Row::Low: case Row::High: return settings_.mode == dmm::QcMode::Limits;
    case Row::Beep: return board::Current::Features.diodeTones;
    case Row::Results: case Row::Statistics: return settings_.enabled;
    default: return true;
    }
}
unsigned MeterQcProperties::count() const {
    unsigned rows = 0;
    for (unsigned i = 0; i < unsigned(Row::Count); ++i) rows += shown(Row(i));
    return rows;
}
Row MeterQcProperties::row(unsigned index) const {
    unsigned before = 0;
    for (unsigned i = 0; i < unsigned(Row::Count); ++i) {
        if (!shown(Row(i))) continue;
        if (before == index) return Row(i);
        ++before;
    }
    return Row::Count;
}
unsigned MeterQcProperties::index(Row wanted) const { // 0 for a row that is not shown.
    if (wanted == Row::Count || !shown(wanted)) return 0;
    unsigned before = 0;
    for (unsigned i = 0; i < unsigned(wanted); ++i) before += shown(Row(i));
    return before;
}
// "QC check", with the function the limits are for once there is one ("QC check: Resistance").
const char *MeterQcProperties::title() const {
    if (settings_.function == dmm::Function::Unknown || unsigned(settings_.function) >= MeterFunctionCount) return tr(TextId::QcTitle);
    std::snprintf(title_, sizeof title_, "%s: %s", tr(TextId::QcTitle), tr(MeterFunctions[unsigned(settings_.function)].name));
    return title_;
}
const char *MeterQcProperties::notice() const {
    if (capturing()) return tr(TextId::QcNoticeCapture);
    // How to take a value from the probes: only on the rows that take one (Nominal, Min, Max).
    const Row r = row(focus_);
    return r == Row::Nominal || r == Row::Low || r == Row::High ? tr(TextId::QcNotice) : nullptr;
}
PropertyKind MeterQcProperties::kind(unsigned index) const {
    switch (row(index)) {
    case Row::Beep: case Row::CpkOnScreen: return PropertyKind::Toggle;
    case Row::Display: case Row::Method: case Row::Tolerance: return PropertyKind::Choice;
    case Row::Results: return PropertyKind::Info;
    default: return PropertyKind::Action;
    }
}
TextId MeterQcProperties::nameId(unsigned index) const {
    switch (row(index)) {
    case Row::Method: return TextId::QcLimits;
    case Row::Nominal: return TextId::QcNominal;
    case Row::Tolerance: return TextId::QcTolerance;
    case Row::Low: return TextId::QcLow;
    case Row::High: return TextId::QcHigh;
    case Row::Beep: return settings_.beep && tonesSilent_ ? TextId::Count : TextId::QcBeep; // Count: name() builds it.
    case Row::Display: return TextId::AnalyzeDisplay;
    case Row::CpkOnScreen: return TextId::QcCpkOnScreen;
    case Row::Results: return TextId::QcResults;
    case Row::Statistics: return TextId::QcStatistics;
    case Row::Reset: return TextId::QcReset;
    default: return TextId::QcFiles;
    }
}
// "Beep: No module": in the name, since a switch stands in the value's place (PropertyRows).
void MeterQcProperties::name(unsigned index, char *output, size_t capacity) const {
    if (nameId(index) != TextId::Count) PropertyList::name(index, output, capacity);
    else std::snprintf(output, capacity, "%s: %s", tr(TextId::QcBeep), tr(TextId::MeterTonesNoModule));
}
void MeterQcProperties::value(unsigned index, char *output, size_t capacity) const {
    if (!capacity) return;
    const auto &s = settings_;
    const Row r = row(index);
    const auto number = [&](bool set, double si) {
        if (r == capture_) {
            if (liveValid_) QcText::value(s.function, live_, output, capacity, fahrenheit_);
            else std::snprintf(output, capacity, "--");
        } else if (set) QcText::value(s.function, si, output, capacity, fahrenheit_);
        else std::snprintf(output, capacity, "--");
    };
    switch (r) {
    case Row::Nominal: number(s.nominalSet, s.nominal); break;
    case Row::Low: number(s.lowSet, s.low); break;
    case Row::High: number(s.highSet, s.high); break;
    case Row::Results:
        std::snprintf(output, capacity, "%s %lu  %s %lu", tr(TextId::QcPass), (unsigned long)passes_, tr(TextId::QcFail), (unsigned long)fails_);
        break;
    case Row::Beep: case Row::CpkOnScreen: case Row::Display: case Row::Method: case Row::Tolerance: PropertyList::value(index, output, capacity); break;
    default: output[0] = 0; break;
    }
}
unsigned MeterQcProperties::options(unsigned index) const {
    switch (row(index)) {
    case Row::Beep: case Row::CpkOnScreen: case Row::Display: return 2;
    case Row::Method: return unsigned(dmm::QcMode::Count);
    case Row::Tolerance: return dmm::QcSettings::ToleranceCount;
    default: return 0;
    }
}
unsigned MeterQcProperties::option(unsigned index) const {
    switch (row(index)) {
    case Row::Beep: return settings_.beep;
    case Row::CpkOnScreen: return settings_.cpkOnScreen;
    case Row::Display: return settings_.directional;
    case Row::Method: return unsigned(settings_.mode);
    case Row::Tolerance:
        for (unsigned i = 0; i < dmm::QcSettings::ToleranceCount; ++i) if (dmm::QcSettings::Tolerances[i] >= settings_.tolerancePermille) return i;
        return dmm::QcSettings::ToleranceCount - 1;
    default: return 0;
    }
}
void MeterQcProperties::optionName(unsigned index, unsigned choice, char *output, size_t capacity) const {
    if (!capacity) return;
    switch (row(index)) {
    case Row::Display:
        if (choice) std::snprintf(output, capacity, "%s / OK / %s", tr(TextId::LevelLow), tr(TextId::LevelHigh));
        else std::snprintf(output, capacity, "%s / %s", tr(TextId::QcPass), tr(TextId::QcFail));
        break;
    case Row::Method: utf8::copy(output, capacity, tr(choice == 0 ? TextId::QcModeTolerance : TextId::QcModeLimits)); break;
    case Row::Tolerance: {
        const unsigned permille = choice < dmm::QcSettings::ToleranceCount ? dmm::QcSettings::Tolerances[choice] : 0;
        std::snprintf(output, capacity, "%u.%u %%", permille / 10, permille % 10);
        break;
    }
    default: PropertyList::optionName(index, choice, output, capacity); break;
    }
}
bool MeterQcProperties::choose(unsigned index, unsigned choice) {
    switch (row(index)) {
    case Row::Display: settings_.directional = choice != 0; return true;
    case Row::Beep: settings_.beep = choice != 0; return true;
    case Row::CpkOnScreen: settings_.cpkOnScreen = choice != 0; return true;
    case Row::Method:
        if (choice >= unsigned(dmm::QcMode::Count)) return false;
        settings_.mode = dmm::QcMode(choice);
        return true;
    case Row::Tolerance:
        if (choice >= dmm::QcSettings::ToleranceCount) return false;
        settings_.tolerancePermille = dmm::QcSettings::Tolerances[choice];
        return true;
    default: return false;
    }
}
} // namespace openosc::ui
