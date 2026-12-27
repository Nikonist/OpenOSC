#include "openosc/ui/scope/controls.hpp"
#include "openosc/i18n/text.hpp"

namespace openosc::plot {
namespace {
constexpr uint8_t rows[][9] = {
    {Controls::View, Controls::Channel, Controls::Visible, Controls::Invert, Controls::Gain, Controls::Position},
    {Controls::TraceStyle, Controls::SampleReduction, Controls::TraceInterpolation, Controls::Average, Controls::PeakHold,
     Controls::Glow},
    {Controls::GridStyle, Controls::SquareGrid, Controls::GridBrightness, Controls::TriggerLines},
    {Controls::MathTrace, Controls::MathCoupling, Controls::MathInput, Controls::MathCutoff, Controls::MathPoints},
    {Controls::Zoom, Controls::Pan, Controls::CenterTrigger, Controls::ResetPan, Controls::DelayReadout},
    {Controls::FftSource, Controls::FftWindow, Controls::FftScale, Controls::FftDc, Controls::FftFullRate,
     Controls::FftAverages, Controls::FftThd},
    {Controls::Channel, Controls::TimeCursors, Controls::VoltageCursors, Controls::CursorAX,
     Controls::CursorBX, Controls::CursorAY, Controls::CursorBY, Controls::PairedCursors},
    {Controls::Persistence, Controls::Channel, Controls::Reference, Controls::Clear},
    {Controls::CounterSource, Controls::CounterAverage, Controls::CounterDecimals, Controls::CounterPpm, Controls::CounterEstimate,
     Controls::CounterTimed},
    {Controls::EyeChannel, Controls::EyeClockSource, Controls::EyeBitRate, Controls::EyeThreshold, Controls::EyeWindow,
     Controls::EyeMask, Controls::EyeFrame, Controls::EyeHistory, Controls::Clear},
    {Controls::MapChannel, Controls::MapKind}, // Map settings (mapPage: Align for slices).
    {Controls::VideoChannel, Controls::VideoLines, Controls::VideoScan, Controls::MapColour}
};
constexpr unsigned counts[] = {6, 6, 4, 5, 5, 7, 8, 4, 6, 9, 2, 4}; // MATH and Map: their rows by setting (mathRows, mapPage).
constexpr TextId names[] = {TextId::ControlsView, TextId::ControlsTrace, TextId::ControlsGrid, TextId::Count, TextId::ScopeZoomAndPan,
                            TextId::AnalyzeSpectrumSettings, TextId::ShortcutCursorSettings, TextId::ControlsHistory, TextId::ControlsCounter,
                            TextId::EyeSettings, TextId::ControlsMapSettings, TextId::ControlsVideoSettings};
static_assert(sizeof counts / sizeof *counts == unsigned(Controls::Group::Count) && sizeof names / sizeof *names == unsigned(Controls::Group::Count));
}
TextId Controls::groupId(unsigned g) { return g < unsigned(Group::Count) ? names[g] : TextId::Count; }
const char *Controls::groupName(unsigned g) { return g == unsigned(Group::Math) ? "MATH" : tr(groupId(g)); }
const char *Controls::section() const { return groupName(unsigned(group)); }
// MATH's page: the operation, its input for the one-input operations, the filters' cutoff or the average's
// points, then the coupling; the rows another operation would use are not shown.
namespace {
unsigned mathRows(const Options &o, uint8_t (&out)[5]) {
    unsigned n = 0;
    out[n++] = Controls::MathTrace;
    if (mathOfOne(o.math)) out[n++] = Controls::MathInput;
    if (o.math == Math::LowPass || o.math == Math::HighPass) out[n++] = Controls::MathCutoff;
    if (o.math == Math::Average) out[n++] = Controls::MathPoints;
    out[n++] = Controls::MathCoupling;
    return n;
}
// Map settings: Records or Slices, Align only for slices.
unsigned mapPage(const Options &o, uint8_t (&out)[5]) {
    unsigned n = 0;
    out[n++] = Controls::MapChannel;
    out[n++] = Controls::MapKind;
    if (o.mapKind() == MapRows::Slices) out[n++] = Controls::MapAlign;
    return n;
}
} // namespace
unsigned Controls::count() const {
    if (group == Group::Math) { uint8_t r[5]; return mathRows(options, r); }
    if (group == Group::MapSettings) { uint8_t r[5]; return mapPage(options, r); }
    return counts[unsigned(group)];
}
unsigned Controls::row(unsigned index) const {
    if (group == Group::Math) { uint8_t r[5]; const unsigned n = mathRows(options, r); return index < n ? r[index] : unsigned(Section); }
    if (group == Group::MapSettings) { uint8_t r[5]; const unsigned n = mapPage(options, r); return index < n ? r[index] : unsigned(Section); }
    return index < count() ? rows[unsigned(group)][index] : unsigned(Section);
}
unsigned Controls::index(unsigned selected) const {
    for (unsigned i=0; i<count(); ++i) if (row(i)==selected) return i;
    return 0;
}
// The first group holding `selected` (Channel: the Channel group, also the Cursors' and History's row).
void Controls::open(unsigned selected) {
    if (selected==Section) return;
    listing = false;
    if (selected==MapAlign) { group=Group::MapSettings; return; } // Not in the static rows (slices only).
    for (unsigned g=0; g<unsigned(Group::Count); ++g)
        for (unsigned i=0; i<counts[g]; ++i) if (rows[g][i]==selected) { group=Group(g); return; }
}
} // namespace openosc::plot
