#include "openosc/ui/editors/scope_qc_properties.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/ui/scope/format.hpp"
#include <cstdio>

namespace openosc::ui {
namespace {
using Settings = plot::ScopeQcSettings;
constexpr ScopeQcProperties::Row Order[] = {
    ScopeQcProperties::Row::Active, ScopeQcProperties::Row::Channel, ScopeQcProperties::Row::Reference, ScopeQcProperties::Row::File,
    ScopeQcProperties::Row::Tolerance, ScopeQcProperties::Row::Vertical, ScopeQcProperties::Row::Horizontal, ScopeQcProperties::Row::Stop, ScopeQcProperties::Row::Save, ScopeQcProperties::Row::SaveWorst, ScopeQcProperties::Row::SaveMost,
    ScopeQcProperties::Row::SaveGap, ScopeQcProperties::Row::Log, ScopeQcProperties::Row::Highlight,
    ScopeQcProperties::Row::Results, ScopeQcProperties::Row::Reset, ScopeQcProperties::Row::Again};
static_assert(sizeof Order / sizeof *Order == unsigned(ScopeQcProperties::Row::Count));
void tenths(unsigned value, char *output, size_t capacity) { std::snprintf(output, capacity, "\xC2\xB1%u.%u div", value / 10, value % 10); }
} // namespace

const char *ScopeQcProperties::title() const { return tr(TextId::AnalyzeQcCheck); }
ScopeQcProperties::Row ScopeQcProperties::row(unsigned index) const {
    for (const Row r : Order) {
        const bool saving = settings_.save != Settings::Save::Off;
        const bool shown = (r != Row::File || settings_.source == Settings::Source::File) &&
                           (r != Row::Again || active_) && (r != Row::SaveWorst || saving) &&
                           ((r != Row::SaveMost && r != Row::SaveGap) || (saving && !settings_.saveWorst));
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
    return r == Row::Tolerance || r == Row::Stop || r == Row::Results;
}
PropertyKind ScopeQcProperties::kind(unsigned index) const {
    switch (row(index)) {
    case Row::Active: case Row::Stop: case Row::Log: case Row::Highlight: case Row::SaveWorst: return PropertyKind::Toggle;
    case Row::Channel: case Row::Reference: case Row::Tolerance: case Row::Save: case Row::SaveMost: case Row::SaveGap: return PropertyKind::Choice;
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
        if (saved_) std::snprintf(output, capacity, "%s %lu  %s %lu  (%lu)", tr(TextId::QcPass), (unsigned long)passes_, tr(TextId::QcFail),
                                  (unsigned long)fails_, (unsigned long)saved_);
        else std::snprintf(output, capacity, "%s %lu  %s %lu", tr(TextId::QcPass), (unsigned long)passes_, tr(TextId::QcFail), (unsigned long)fails_);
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
    case Row::SaveGap: return Settings::SaveGapCount;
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
    case Row::SaveGap: return s.saveGap;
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
        const unsigned seconds = Settings::SaveGapSeconds[option % Settings::SaveGapCount];
        if (!seconds) i18n::copy(output, capacity, TextId::Off);
        else if (seconds < 60) std::snprintf(output, capacity, "%u s", seconds);
        else std::snprintf(output, capacity, "%u min", seconds / 60);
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
    case Row::SaveGap: s.saveGap = uint8_t(option); return true;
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
