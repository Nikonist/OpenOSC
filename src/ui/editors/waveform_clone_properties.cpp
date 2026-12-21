#include "openosc/ui/editors/waveform_clone_properties.hpp"
#include "openosc/i18n/text.hpp"
#include "openosc/ui/scope/format.hpp"
#include <cstdio>

namespace openosc::ui {
namespace {
constexpr uint8_t Levels[] = {100, 75, 50, 25};
using Section = scope::CloneRequest::Section;
} // namespace
const uint16_t *WaveformCloneProperties::previewSamples(unsigned &points, uint32_t &revision) const {
    points = draft_ && draft_->result.ok() ? draft_->result.points : 0;
    revision = draft_ ? draft_->revision : 0;
    return points ? draft_->codes : nullptr;
}
PropertyKind WaveformCloneProperties::kind(unsigned row) const {
    switch (row) {
    case Invert: return PropertyKind::Toggle;
    case Result: return PropertyKind::Info;
    case Send: case Save: case Refresh: return PropertyKind::Action;
    default: return PropertyKind::Choice;
    }
}
TextId WaveformCloneProperties::nameId(unsigned row) const {
    static constexpr TextId names[] = {TextId::Count, TextId::CloneSource, TextId::ClonePart, TextId::CloneLevel, TextId::CloneInvert,
                                       TextId::CloneSend, TextId::CloneSave, TextId::CloneRefresh};
    return row < Count ? names[row] : TextId::Count;
}
void WaveformCloneProperties::describe(const scope::CloneResult &r, unsigned channelNumber, char *output, size_t capacity) {
    using S = scope::CloneResult::Status;
    switch (r.status) {
    case S::Ok: {
        char points[12], frequency[24];
        std::snprintf(points, sizeof points, "%u", r.points);
        plot::Format::quantity(r.repeatHz, "Hz", frequency, sizeof frequency, 4);
        i18n::format<TextId::CloneResult>(output, capacity, points, frequency);
        return;
    }
    case S::Rolling: i18n::copy(output, capacity, TextId::CloneRoll); return;
    case S::ChannelOff: i18n::format<TextId::CloneChannelOff>(output, capacity, i18n::Integer(long(channelNumber))); return;
    case S::Flat: i18n::copy(output, capacity, TextId::CloneFlat); return;
    case S::NoPeriod: i18n::copy(output, capacity, TextId::CloneNoPeriod); return;
    case S::TooShort: case S::TooFast: i18n::copy(output, capacity, TextId::CloneTooFast); return;
    case S::TooSlow: i18n::copy(output, capacity, TextId::CloneTooSlow); return;
    default: i18n::copy(output, capacity, TextId::CloneNoRecord); return;
    }
}
void WaveformCloneProperties::name(unsigned row, char *output, size_t capacity) const {
    if (row != Result || !draft_) { PropertyList::name(row, output, capacity); return; }
    describe(draft_->result, draft_->channelNumber[draft_->request.channel & 1], output, capacity);
}
// Source: CHn; Result: the generator's sample rate for the waveform; the others as their options.
void WaveformCloneProperties::value(unsigned row, char *output, size_t capacity) const {
    if (!capacity) return;
    output[0] = 0;
    if (!draft_) return;
    if (row == Result) {
        if (draft_->result.ok()) plot::Format::quantity(double(draft_->result.rate), "S/s", output, capacity, 4);
        return;
    }
    PropertyList::value(row, output, capacity);
}
unsigned WaveformCloneProperties::options(unsigned row) const {
    switch (row) {
    case Source: return 2;
    case Part: return unsigned(Section::Count);
    case Level: return sizeof Levels;
    case Invert: return 2;
    default: return 0;
    }
}
unsigned WaveformCloneProperties::option(unsigned row) const {
    if (!draft_) return 0;
    const auto &r = draft_->request;
    switch (row) {
    case Source: return r.channel & 1;
    case Part: return unsigned(r.section);
    case Level: for (unsigned i = 0; i < sizeof Levels; ++i) if (Levels[i] == r.levelPercent) return i; return 0;
    case Invert: return r.invert;
    default: return 0;
    }
}
void WaveformCloneProperties::optionName(unsigned row, unsigned index, char *output, size_t capacity) const {
    if (!capacity) return;
    switch (row) {
    case Source: std::snprintf(output, capacity, "CH%u", draft_ ? draft_->channelNumber[index & 1] : index + 1); return;
    case Part: {
        static constexpr TextId parts[] = {TextId::CloneOnePeriod, TextId::CloneScreen, TextId::CloneCursors};
        i18n::copy(output, capacity, index < 3 ? parts[index] : TextId::Count);
        return;
    }
    case Level: std::snprintf(output, capacity, "%u %%", index < sizeof Levels ? Levels[index] : 100U); return;
    default: PropertyList::optionName(row, index, output, capacity); return;
    }
}
bool WaveformCloneProperties::choose(unsigned row, unsigned index) {
    notice_ = nullptr;
    if (!draft_ || index >= options(row)) return false;
    auto &r = draft_->request;
    switch (row) {
    case Source: r.channel = uint8_t(index); return true;
    case Part:
        if (Section(index) == Section::Cursors && !draft_->cursors) { notice_ = tr(TextId::CloneNeedCursors); return false; }
        r.section = Section(index);
        return true;
    case Level: r.levelPercent = Levels[index]; return true;
    case Invert: r.invert = index != 0; return true;
    default: return false;
    }
}
} // namespace openosc::ui
