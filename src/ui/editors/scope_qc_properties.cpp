#include "openosc/ui/editors/scope_qc_properties.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/ui/scope/format.hpp"
#include <cstdio>
#include <cstring>

namespace openosc::ui {
namespace {
using Settings = plot::ScopeQcSettings;
constexpr ScopeQcProperties::Row Order[] = {
    ScopeQcProperties::Row::Active, ScopeQcProperties::Row::Channel, ScopeQcProperties::Row::Reference, ScopeQcProperties::Row::File,
    ScopeQcProperties::Row::Tolerance, ScopeQcProperties::Row::Vertical, ScopeQcProperties::Row::Horizontal, ScopeQcProperties::Row::Every,
    ScopeQcProperties::Row::NoSignal, ScopeQcProperties::Row::StopAfter, ScopeQcProperties::Row::Stop, ScopeQcProperties::Row::Save, ScopeQcProperties::Row::SaveWorst, ScopeQcProperties::Row::SaveMost,
    ScopeQcProperties::Row::SaveGap, ScopeQcProperties::Row::Log, ScopeQcProperties::Row::LogPasses, ScopeQcProperties::Row::Highlight,
    ScopeQcProperties::Row::Results, ScopeQcProperties::Row::Reset, ScopeQcProperties::Row::Again};
static_assert(sizeof Order / sizeof *Order == unsigned(ScopeQcProperties::Row::Count));
void tenths(unsigned value, char *output, size_t capacity) { std::snprintf(output, capacity, "\xC2\xB1%u.%u div", value / 10, value % 10); }
// The choices a row offers now, as indices into its table: End after and Time between saves leave out what
// Check every makes pointless (Settings::stopAllowed, gapAllowed); the other rows offer all.
unsigned choices(const Settings &s, ScopeQcProperties::Row row, uint8_t *out) {
    unsigned n = 0;
    if (row == ScopeQcProperties::Row::StopAfter) {
        for (unsigned k = 0; k < Settings::StopCount; ++k) if (s.stopAllowed(k)) out[n++] = uint8_t(k);
    } else if (row == ScopeQcProperties::Row::SaveGap) {
        for (unsigned k = 0; k < Settings::SaveGapCount; ++k) if (s.gapAllowed(k)) out[n++] = uint8_t(k);
    }
    return n;
}
unsigned position(const uint8_t *list, unsigned n, unsigned value) {
    for (unsigned i = 0; i < n; ++i) if (list[i] == value) return i;
    return 0;
}
// A duration as on the menu: "50 s", "17 min", "2.5 h", "28 h".
void duration(uint32_t seconds, char *output, size_t capacity) {
    if (seconds < 60) std::snprintf(output, capacity, "%lu s", (unsigned long)seconds);
    else if (seconds < 3600) std::snprintf(output, capacity, "%lu min", (unsigned long)((seconds + 30) / 60));
    else if (seconds < 36000 && seconds % 3600) std::snprintf(output, capacity, "%lu.%lu h", (unsigned long)(seconds / 3600), (unsigned long)(seconds % 3600 * 10 / 3600));
    else std::snprintf(output, capacity, "%lu h", (unsigned long)((seconds + 1800) / 3600));
}
} // namespace

const char *ScopeQcProperties::title() const { return tr(TextId::AnalyzeQcCheck); }
ScopeQcProperties::Row ScopeQcProperties::row(unsigned index) const {
    for (const Row r : Order) {
        const bool saving = settings_.save != Settings::Save::Off;
        const bool shown = (r != Row::File || settings_.source == Settings::Source::File) &&
                           (r != Row::Again || active_) && (r != Row::SaveWorst || saving) &&
                           ((r != Row::SaveMost && r != Row::SaveGap) || (saving && !settings_.saveWorst)) &&
                           (r != Row::SaveGap || settings_.gapAllowed(Settings::SaveGapCount - 1)) && // Checks 5 min apart or more: no gap to add.
                           (r != Row::LogPasses || (settings_.log && settings_.every)); // PASS rows: the periodic check's.
        if (!shown) continue;
        if (!index--) return r;
    }
    return Row::Count;
}
unsigned ScopeQcProperties::count() const {
    unsigned n = 0;
    while (row(n) != Row::Count) ++n;
    return n;
}
unsigned ScopeQcProperties::index(Row wanted) const {
    for (unsigned i = 0; i < count(); ++i)
        if (row(i) == wanted) return i;
    return count();
}
bool ScopeQcProperties::separatorAbove(unsigned index) const {
    const Row r = row(index);
    return r == Row::Tolerance || r == Row::Every || r == Row::Stop || r == Row::Results;
}
PropertyKind ScopeQcProperties::kind(unsigned index) const {
    switch (row(index)) {
    case Row::Active: case Row::Stop: case Row::Log: case Row::Highlight: case Row::SaveWorst: case Row::LogPasses: return PropertyKind::Toggle;
    case Row::Channel: case Row::Reference: case Row::Tolerance: case Row::Save: case Row::SaveMost: case Row::SaveGap:
    case Row::Every: case Row::NoSignal: case Row::StopAfter: return PropertyKind::Choice;
    case Row::Vertical: case Row::Horizontal: return values() ? PropertyKind::Number : PropertyKind::Choice;
    case Row::Results: return PropertyKind::Info;
    default: return PropertyKind::Action;
    }
}
TextId ScopeQcProperties::nameId(unsigned index) const {
    switch (row(index)) {
    case Row::Active: return TextId::ScopeQcActive;
    case Row::Channel: return TextId::Channel;
    case Row::Reference: return TextId::ScopeQcReference;
    case Row::File: return TextId::ScopeQcFile;
    case Row::Tolerance: return TextId::QcTolerance;
    case Row::Vertical: return TextId::ScopeQcVertical;
    case Row::Horizontal: return TextId::ScopeQcHorizontal;
    case Row::Every: return TextId::ScopeQcEvery;
    case Row::NoSignal: return TextId::ScopeQcNoSignal;
    case Row::StopAfter: return TextId::ScopeQcStopAfter;
    case Row::LogPasses: return TextId::ScopeQcLogPasses;
    case Row::Stop: return TextId::ScopeQcStop;
    case Row::Save: return TextId::ScopeQcSave;
    case Row::SaveWorst: return TextId::ScopeQcSaveWorst;
    case Row::SaveMost: return TextId::ScopeQcSaveMost;
    case Row::SaveGap: return TextId::ScopeQcSaveGap;
    case Row::Log: return TextId::ScopeQcLog;
    case Row::Highlight: return TextId::ScopeQcHighlight;
    case Row::Results: return TextId::QcResults;
    case Row::Reset: return TextId::ScopeQcResetCounts;
    case Row::Again: return TextId::ScopeQcAgain;
    default: return TextId::Count;
    }
}
void ScopeQcProperties::value(unsigned index, char *output, size_t capacity) const {
    if (!capacity) return;
    const Row r = row(index);
    if (r == Row::File) { std::snprintf(output, capacity, "%s", *file_ ? file_ : tr(TextId::ScopeQcChooseFile)); return; }
    if (r == Row::Results) {
        const int n = std::snprintf(output, capacity, "%s %lu  %s %lu", tr(TextId::QcPass), (unsigned long)passes_, tr(TextId::QcFail), (unsigned long)fails_);
        if (saved_ && n > 0 && size_t(n) < capacity) std::snprintf(output + n, capacity - n, "  (%lu)", (unsigned long)saved_);
        return;
    }
    if (r == Row::NoSignal && noSignals_ && settings_.noSignal != Settings::NoSignal::Off) { // "Count (3)": how many so far.
        char name[48];
        optionName(index, option(index), name, sizeof name);
        std::snprintf(output, capacity, "%s (%lu)", name, (unsigned long)noSignals_);
        return;
    }
    if ((r == Row::Vertical || r == Row::Horizontal) && values()) {
        char text[24];
        if (r == Row::Vertical) plot::Format::adjustment(settings_.millivolts / 1000.0, "V", text, sizeof text);
        else if (settings_.nanoseconds) plot::Format::adjustment(settings_.nanoseconds * 1e-9, "s", text, sizeof text);
        else std::snprintf(text, sizeof text, "0 s");
        std::snprintf(output, capacity, "\xC2\xB1%s", text);
        return;
    }
    PropertyList::value(index, output, capacity);
}
unsigned ScopeQcProperties::options(unsigned index) const {
    switch (row(index)) {
    case Row::Channel: return 2;
    case Row::Reference: return Settings::SourceCount;
    case Row::Tolerance: return Settings::ToleranceCount;
    case Row::Save: return Settings::SaveCount;
    case Row::SaveMost: return Settings::SaveMostCount;
    case Row::SaveGap: case Row::StopAfter: { uint8_t list[Settings::StopCount + Settings::SaveGapCount]; return choices(settings_, row(index), list); }
    case Row::Every: return Settings::EveryCount;
    case Row::NoSignal: return Settings::NoSignalCount;
    case Row::Vertical: case Row::Horizontal: return values() ? 0 : Settings::Choices;
    default: return kind(index) == PropertyKind::Toggle ? 2 : 0;
    }
}
unsigned ScopeQcProperties::option(unsigned index) const {
    const auto &s = settings_;
    const bool percent = s.tolerance == Settings::Tolerance::Percent;
    switch (row(index)) {
    case Row::Active: return active_;
    case Row::Channel: return s.channel;
    case Row::Reference: return unsigned(s.source);
    case Row::Tolerance: return unsigned(s.tolerance);
    case Row::Vertical: return percent ? s.percentV : s.divisionV;
    case Row::Horizontal: return percent ? s.percentH : s.divisionH;
    case Row::Stop: return s.stop;
    case Row::Save: return unsigned(s.save);
    case Row::SaveWorst: return s.saveWorst;
    case Row::SaveMost: return s.saveMost;
    case Row::SaveGap: { uint8_t list[Settings::StopCount + Settings::SaveGapCount]; return position(list, choices(s, Row::SaveGap, list), s.saveGap); }
    case Row::Every: return s.every;
    case Row::NoSignal: return unsigned(s.noSignal);
    case Row::StopAfter: { uint8_t list[Settings::StopCount + Settings::SaveGapCount]; return position(list, choices(s, Row::StopAfter, list), s.stopAfter); }
    case Row::LogPasses: return s.logPasses;
    case Row::Log: return s.log;
    case Row::Highlight: return s.highlight;
    default: return 0;
    }
}
void ScopeQcProperties::optionName(unsigned index, unsigned option, char *output, size_t capacity) const {
    if (!capacity) return;
    const bool percent = settings_.tolerance == Settings::Tolerance::Percent;
    switch (row(index)) {
    case Row::Channel: i18n::copy(output, capacity, option ? TextId::RoleChannel2 : TextId::RoleChannel1); return;
    case Row::Reference: {
        static constexpr TextId names[] = {TextId::ScopeQcRefCapture, TextId::ScopeQcRefTrace, TextId::ScopeQcRefFile};
        i18n::copy(output, capacity, names[option % 3]);
        return;
    }
    case Row::Tolerance: {
        static constexpr TextId names[] = {TextId::ScopeQcDivisions, TextId::ScopeQcPercent, TextId::ScopeQcValues};
        i18n::copy(output, capacity, names[option % 3]);
        return;
    }
    case Row::Save: {
        if (option == 0) i18n::copy(output, capacity, TextId::Off);
        else if (option == 3) i18n::copy(output, capacity, TextId::KeyGuideScreenshot);
        else std::snprintf(output, capacity, "%s", option == 1 ? "CSV.gz" : "RAW.gz");
        return;
    }
    case Row::SaveMost: {
        const unsigned most = Settings::SaveMost[option % Settings::SaveMostCount];
        if (most) std::snprintf(output, capacity, "%u", most);
        else i18n::copy(output, capacity, TextId::ScopeQcNoLimit);
        return;
    }
    case Row::SaveGap: {
        uint8_t list[Settings::StopCount + Settings::SaveGapCount];
        const unsigned n = choices(settings_, Row::SaveGap, list);
        const unsigned seconds = Settings::SaveGapSeconds[option < n ? list[option] : 0];
        if (!seconds) i18n::copy(output, capacity, TextId::Off);
        else if (seconds < 60) std::snprintf(output, capacity, "%u s", seconds);
        else std::snprintf(output, capacity, "%u min", seconds / 60);
        return;
    }
    case Row::Every: {
        const unsigned seconds = Settings::EverySeconds[option % Settings::EveryCount];
        if (!seconds) i18n::copy(output, capacity, TextId::ScopeQcEveryCapture);
        else if (seconds < 60) std::snprintf(output, capacity, "%u s", seconds);
        else std::snprintf(output, capacity, "%u min", seconds / 60);
        return;
    }
    case Row::NoSignal: {
        static constexpr TextId names[] = {TextId::Off, TextId::ScopeQcNoSignalCount, TextId::ScopeQcNoSignalFail};
        i18n::copy(output, capacity, names[option % Settings::NoSignalCount]);
        return;
    }
    case Row::StopAfter: {
        // With Check every N s, each choice also says what it means in the other unit: "100 (17 min)",
        // "8 h (960)": the checks come one an interval.
        uint8_t list[Settings::StopCount + Settings::SaveGapCount];
        const unsigned n = choices(settings_, Row::StopAfter, list);
        const unsigned k = option < n ? list[option] : 0;
        const uint32_t seconds = Settings::StopSeconds[k], checks = Settings::StopChecks[k], every = settings_.everySeconds();
        char other[24] = "";
        if (checks) {
            if (every) duration(checks * every, other, sizeof other);
            if (*other) std::snprintf(output, capacity, "%lu (%s)", (unsigned long)checks, other);
            else i18n::format<TextId::ScopeQcChecks>(output, capacity, i18n::Integer(long(checks)));
        } else if (!seconds) {
            i18n::copy(output, capacity, TextId::Off);
        } else {
            duration(seconds, output, capacity);
            if (every) {
                const size_t used = std::strlen(output);
                std::snprintf(output + used, capacity - used, " (%lu)", (unsigned long)(seconds / every));
            }
        }
        return;
    }
    case Row::Vertical:
        if (percent) std::snprintf(output, capacity, "\xC2\xB1%u %%", unsigned(Settings::PercentV[option % 5]));
        else tenths(Settings::DivisionTenthsV[option % 5], output, capacity);
        return;
    case Row::Horizontal:
        if (percent) std::snprintf(output, capacity, "\xC2\xB1%u %%", unsigned(Settings::PercentH[option % 5]));
        else tenths(Settings::DivisionTenthsH[option % 5], output, capacity);
        return;
    default: PropertyList::optionName(index, option, output, capacity);
    }
}
bool ScopeQcProperties::choose(unsigned index, unsigned option) {
    if (option >= options(index)) return false;
    auto &s = settings_;
    const bool percent = s.tolerance == Settings::Tolerance::Percent;
    switch (row(index)) {
    case Row::Active: active_ = option; return true;
    case Row::Channel: s.channel = uint8_t(option); return true;
    case Row::Reference: s.source = Settings::Source(option); return true;
    case Row::Tolerance: s.tolerance = Settings::Tolerance(option); return true;
    case Row::Vertical: (percent ? s.percentV : s.divisionV) = uint8_t(option); return true;
    case Row::Horizontal: (percent ? s.percentH : s.divisionH) = uint8_t(option); return true;
    case Row::Stop: s.stop = option; return true;
    case Row::Save: s.save = Settings::Save(option); return true;
    case Row::SaveWorst: s.saveWorst = option; return true;
    case Row::SaveMost: s.saveMost = uint8_t(option); return true;
    case Row::SaveGap: { uint8_t list[Settings::StopCount + Settings::SaveGapCount]; const unsigned n = choices(s, Row::SaveGap, list); s.saveGap = option < n ? list[option] : 0; return true; }
    case Row::Every: s.every = uint8_t(option); s.normalize(); return true; // An End after or a gap it makes pointless: Off.
    case Row::NoSignal: s.noSignal = Settings::NoSignal(option); return true;
    case Row::StopAfter: { uint8_t list[Settings::StopCount + Settings::SaveGapCount]; const unsigned n = choices(s, Row::StopAfter, list); s.stopAfter = option < n ? list[option] : 0; return true; }
    case Row::LogPasses: s.logPasses = option; return true;
    case Row::Log: s.log = option; return true;
    case Row::Highlight: s.highlight = option; return true;
    default: return false;
    }
}
void ScopeQcProperties::adjust(unsigned index, int direction) {
    if (!values()) return;
    if (row(index) == Row::Vertical)
        settings_.millivolts = Settings::step125(settings_.millivolts, direction, Settings::MinimumMillivolts, Settings::MaximumMillivolts, allSteps_);
    else if (row(index) == Row::Horizontal)
        settings_.nanoseconds = Settings::step125(settings_.nanoseconds, direction, 0, Settings::MaximumNanoseconds, allSteps_);
}
int32_t ScopeQcProperties::number(unsigned index) const {
    if (row(index) == Row::Vertical) return int32_t(settings_.millivolts);
    if (row(index) == Row::Horizontal) return int32_t(settings_.nanoseconds);
    return 0;
}
void ScopeQcProperties::setNumber(unsigned index, int32_t value) {
    if (value < 0) return;
    if (row(index) == Row::Vertical) settings_.millivolts = uint32_t(value);
    else if (row(index) == Row::Horizontal) settings_.nanoseconds = uint32_t(value);
}
} // namespace openosc::ui
