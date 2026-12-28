#include "openosc/ui/scope/model.hpp"
#include "openosc/ui/scope/display_scale.hpp"
#include "openosc/ui/scope/trigger_phase.hpp"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstring>
#include <optional>

namespace openosc::plot {
namespace {
// The record point a trigger position asks for, as TriggerRecord::select places it.
uint32_t pretriggerPoint(const scope::FrameMetadata &m, const scope::TriggerSettings &trigger) {
    return (m.samples - 1) * trigger.position / 1000;
}
} // namespace
void Model::reset() {
    triggerFocus_ = false;
    valid_ = triggerAwaited_ = false;
    previewPositions(nullptr);
    dirty_ = true;
    reference_ = false;
    for (auto &t : storage_.traces)
        t.enabled = false;
    clearHistory();
    densityEdge_ = {};
    held_ = false;
    xyCount_ = 0;
    spectrumDirty_ = true;
    statistics_ = {};
    spectrum_.result={};
    spectrum_.windowCount=0;
}
void Model::clearHistory() {
    if (storage_.persistence.phosphor()) dirty_ = true; // Redraw a held distribution after clearing trails.
    storage_.persistence.clear();
    std::memset(storage_.averageValid, 0, sizeof storage_.averageValid);
    for (auto &trace : storage_.peaks)
        trace.enabled = false;
    resetAdaptive();
}
void Model::clear() {
    spectrum_.result={};
    valid_ = triggerAwaited_ = false;
    previewPositions(nullptr);
    dirty_ = true;
    xyCount_ = 0;
    reference_ = false;
    clearHistory();
    for (auto &t : storage_.traces)
        t.enabled = false;
}
bool Model::configure(const Options &options) {
    if (!options.valid())
        return false;
    // The waterfall's rows follow its own settings alone: a trace's scale, the held time/div or the
    // persistence leave them (GitHub #571). Another view clears them with the trails.
    if (options_.mode == Mode::Waterfall && options.mode == Mode::Waterfall) {
        if (!options_.sameWaterfall(options)) clearHistory();
    } else if (options_.mapView() && options.mode == options_.mode) {
        if (!options_.sameMap(options)) clearHistory(); // Persistence, FFT or trace looks keep the rows.
    } else if (options_.mode == Mode::Eye && options.mode == Mode::Eye) {
        if (!options_.sameEye(options)) clearHistory(); // Panning or another FFT keeps what the eye has counted.
    } else {
        if (!options_.sameTransform(options)) {
            clearHistory();
            reference_ = false;
        } else if (options_.persistenceMs != options.persistenceMs ||
                   (valid_ && !viewport_.aggregates() && (options.mode == Mode::Time || options.mode == Mode::SpectrumOverlay) &&
                    (options_.style == Style::Points) != (options.style == Style::Points))) {
            // Interpolated columns and isolated samples cannot share trails, peaks or averages.
            clearHistory();
        }
    }
    if (options_.mode == Mode::Eye && options.mode == Mode::Eye && options_.eye().mask != options.eye().mask)
        eye().changeMask(options.eye().mask, axes_[options.eye().channel]);
    if (options_.peakHold != options.peakHold)
        for (auto &trace : storage_.peaks)
            trace.enabled = false;
    for (unsigned c = 0; c < 2; ++c) {
        if (options_.style != options.style || options_.channels[c].grade != options.channels[c].grade)
            storage_.persistence.clearPhosphor(c);
        if (options_.densityHistoryMs(c) != options.densityHistoryMs(c))
            storage_.persistence.restartDensityClock(c); // The new rate starts with the next fade or record.
    }
    const bool spectrumChanged = options_.spectrum.channel != options.spectrum.channel ||
        options_.spectrum.window != options.spectrum.window || options_.spectrum.removeDc != options.spectrum.removeDc ||
        options_.spectrum.fullRate != options.spectrum.fullRate;
    // FFT averages (GitHub #335): another count, or another view showing the FFT (FFT, Y-T+FFT, or
    // either after a view without it), shows its own mean from the current frame.
    const bool restart = spectrumChanged || options_.spectrum.averages != options.spectrum.averages ||
        (options.showsSpectrum() && options_.mode != options.mode);
    spectrumDirty_ = spectrumDirty_ || restart;
    spectrumRestart_ = spectrumRestart_ || restart;
    options_ = options;
    // Graded channels in a time view only (X-Y and the FFT keep their own drawing): a change clears.
    const bool time = options.mode == Mode::Time || options.mode == Mode::SpectrumOverlay;
    storage_.persistence.grade(time ? uint8_t(options.channels[0].graded() | options.channels[1].graded() << 1) : 0,
                               uint8_t(options.channels[0].phosphor() | options.channels[1].phosphor() << 1));
    dirty_ = true;
    return true;
}
bool Model::filters(const ChannelFilters &filters) {
    if (filters == filters_) return false;
    const bool refilter = !filters.sameFiltering(filters_);
    for (unsigned c = 0; c < 2; ++c) // The trace on show is still the earlier filter's: no tag until it is projected.
        if (filters.channels[c] != filters_.channels[c]) { filtered_[c] = false; filterIssues_[c] = MathIssue::None; }
    filters_ = filters;
    if (!refilter) return true; // Only the tags: a repaint.
    // The traces' trails and averages were of the other values (the waterfall and the eye keep theirs).
    if (options_.mode == Mode::Time || options_.mode == Mode::SpectrumOverlay) clearHistory();
    dirty_ = true;
    return true;
}
bool Model::project(const scope::FrameView &frame, unsigned width, unsigned height, uint32_t now,
                    const ColumnCache *cache) {
    if (!frame.valid() || width > MaximumWidth || height > MaximumHeight) {
        clear();
        return false;
    }
    const bool square = options_.usesSquareGrid();
    const auto area = PlotFrame::fit(int(width), int(height), square);
    width = unsigned(area.width); height = unsigned(area.height);
    Viewport next;
    if (!next.calculate(frame.metadata(), options_, width, height)) {
        clear();
        return false;
    }
    const auto &m = frame.metadata();
    const bool fresh = !valid_ || m.sequence != metadata_.sequence || m.timestampUs != metadata_.timestampUs;
    // The record's context (what its samples mean); reset adds the plot geometry, which the FFT does not use.
    bool context = m.samples != metadata_.samples || m.ring != metadata_.ring ||
                 m.timebaseNs != metadata_.timebaseNs || m.rolling!=metadata_.rolling ||
                 m.interleaveOffset != metadata_.interleaveOffset || m.interleaveMatch != metadata_.interleaveMatch ||
                 m.samplesPerSecond.numerator != metadata_.samplesPerSecond.numerator ||
                 m.samplesPerSecond.denominator != metadata_.samplesPerSecond.denominator;
    // The waterfall and the Map keep rows of earlier records: a change of what a colour means clears them.
    const bool waterfallView = options_.mode == Mode::Waterfall || options_.mapView();
    const unsigned rowsChannel = options_.mapView() ? unsigned(m.channels[0].enabled ? 0 : 1) : unsigned(options_.spectrum.channel);
    bool waterfallContext = context || m.layout != metadata_.layout;
    for (unsigned c = 0; c < 2; ++c) {
        const auto &a = m.channels[c];
        const auto &b = metadata_.channels[c];
        const bool channelContext = a.enabled != b.enabled || a.calibrated != b.calibrated ||
                a.millivoltsPerDivision != b.millivoltsPerDivision || a.probeNumerator != b.probeNumerator ||
                a.probeDenominator != b.probeDenominator || a.voltsPerCode != b.voltsPerCode ||
                a.zeroCode != b.zeroCode || a.analogPosition != b.analogPosition || a.coupling != b.coupling ||
                a.probeKind != b.probeKind;
        context |= channelContext;
        if (c == rowsChannel) waterfallContext |= channelContext || a.calibrationCrc != b.calibrationCrc;
    }
    waterfallContext &= waterfallView;
    bool reset = context || width != viewport_.width || height != viewport_.height;
    const auto &edge = m.triggerEdge, &before = metadata_.triggerEdge; // What the crossing is found for (#34).
    if (storage_.persistence.phosphor()) {
        // Trigger shifts move the record origin but keep the crossing fixed on screen.
        const bool moved = int64_t(m.triggerIndex) - m.triggerShift != int64_t(metadata_.triggerIndex) - metadata_.triggerShift;
        for (unsigned c = 0; c < 2; ++c) {
            if (m.layout != metadata_.layout || moved || edge.known != before.known ||
                m.channels[c].calibrationCrc != metadata_.channels[c].calibrationCrc) {
                storage_.persistence.clearPhosphor(c);
                dirty_ = true;
            }
        }
    }
    const bool alignment = m.origin != metadata_.origin || m.layout != metadata_.layout ||
                           m.triggered != metadata_.triggered || m.triggerIndex != metadata_.triggerIndex ||
                           edge.known != before.known || edge.level != before.level || edge.rising != before.rising ||
                           edge.channel != before.channel;
    const bool fftMarkerChanged = options_.spectrum.fullRate && !m.triggered && !m.rolling &&
        (m.pretriggerKnown != metadata_.pretriggerKnown || (m.pretriggerKnown && m.pretrigger != metadata_.pretrigger));
    // The same frame re-read (origin, layout) or a full-rate window placed anew (its trigger) changes
    // the FFT's input: one calculation replaces the shown result. A plot geometry change does not.
    const bool spectrumInput = fresh || context || waterfallContext || fftMarkerChanged || m.origin != metadata_.origin || m.layout != metadata_.layout ||
        (options_.spectrum.fullRate && (m.triggered != metadata_.triggered || m.triggerIndex != metadata_.triggerIndex));
    if (!fresh && !dirty_ && !reset && !alignment && !waterfallContext && !fftMarkerChanged)
        return true;
    if (!fresh && alignment)
        reset = true;
    if (fresh && !held_ && edge.known) { // Another trigger level, slope or source: other paths (GitHub #85).
        if (densityEdge_.known && (edge.level != densityEdge_.level || edge.rising != densityEdge_.rising ||
                                   edge.channel != densityEdge_.channel))
            storage_.persistence.clearDensity();
        densityEdge_ = edge;
    }
    if (waterfallView) {
        if (waterfallContext) waterfall().clear();
        else if (reset) waterfall().redraw();
    } else if (reset) {
        clearHistory();
        reference_ = false;
    } else if (fresh && m.rolling) // Each Roll snapshot moves the samples under the columns: no frame average.
        std::memset(storage_.averageValid, 0, sizeof storage_.averageValid);
    // Only for a projection that runs (a new frame, a change): the drawn curve's crossing (GitHub #34).
    // A new frame's own crossing keeps its averages (they are aligned by it); the same frame with
    // another trigger tag was reset above as any re-annotated frame.
    if (next.phased(m, options_))
        if (const uint32_t phase = TriggerPhase::before(frame, options_)) next.calculate(m, options_, width, height, phase);
    // Records a few points apart move a panned window by a fraction of a pixel: the same view keeps
    // the trigger marker's column through that (issue #526). Only the record's length may differ.
    const bool keepMarker = valid_ && !dirty_ && next.width == viewport_.width && next.spanQ16 == viewport_.spanQ16 &&
                            m.timebaseNs == metadata_.timebaseNs && m.samplesPerSecond.numerator == metadata_.samplesPerSecond.numerator &&
                            m.samplesPerSecond.denominator == metadata_.samplesPerSecond.denominator;
    viewport_ = next;
    storage_.drawn = options_.timeView() ? DrawnWindow{next.startQ16, next.spanQ16} : DrawnWindow{};
    metadata_ = m;
    storage_.drawn.zeroQ16 = m.rolling ? viewport_.rollZero(m, options_) : triggerPosition();
    projectedTriggerX_ = int16_t(keepMarker ? viewport_.keptX(triggerPosition(), projectedTriggerX_) : viewport_.positionX(triggerPosition()));
    triggerX_ = projectedTriggerX_;
    statistics_.sourceReads = statistics_.columns = 0;
    projectedDivisions_ = PlotFrame::verticalDivisions(square);
    for (unsigned c = 0; c < 2; ++c)
        if (!axes_[c].configure(m.channels[c], options_.channels[c], height, projectedDivisions_)) {
            clear();
            return false;
        }
    spectrumDirty_ = spectrumDirty_ || spectrumInput;
    storage_.persistence.resize(width,height); // Before any projection: a new size clears the waterfall too.
    storage_.persistence.advance(now, options_.persistenceMs);
    if (fresh && held_) prepareSingle(); // A record taken while held (Single) has no stream behind it.
    bool success = true;
    if (options_.mode == Mode::XY) success = projectXY(frame);
    else if (options_.mode == Mode::Eye) success = projectEye(frame, fresh, now);
    else if (options_.mode == Mode::Video) {} // The picture fills the plot: no trace to project (a 512K record each refresh).
    else if (storage_.persistence.phosphor()) success = projectPhosphor(frame, fresh, now, cache);
    else if (!options_.spectrumOnly()) success = projectTime(frame, fresh, now, cache);
    if (success && options_.mapView()) projectMap(frame);
    if (options_.showsSpectrum())
        success = success && projectSpectrum(frame, spectrumDirty_, fresh && !context && !waterfallContext);
    if (!success) {
        clear();
        return false;
    }
    positionOffsets_[0] = positionOffsets_[1] = 0;
    // Fresh records only: a repaint or a held view never counts again (GitHub #85). The eye diagram's
    // counts fill the persistence bitmap: a Y-T trail kept in the settings must not draw into them.
    if ((options_.persistenceMs || storage_.persistence.accumulates()) && fresh &&
        !options_.spectrumOnly() && options_.mode != Mode::Eye && !options_.mapView()) accumulate(now);
    if (fresh) ++statistics_.frames;
    dirty_ = false;
    ++statistics_.projections;
    valid_ = true;
    return true;
}
bool Model::projectEye(const scope::FrameView &frame, bool fresh, uint32_t now) {
    // A record is folded once: a repaint, a held record or another projection of it adds nothing, except
    // into an empty eye (cleared by a change while the record is shown). The FFT's input buffer is the
    // rate estimate's scratch: this view has no FFT.
    auto history = eye();
    const auto &m = frame.metadata();
    const bool empty = history.empty();
    bool fold = fresh || empty;
    // Roll: each snapshot holds the newest points and most of the one before, so folding every snapshot
    // would count the same bits many times. Fold one only once it starts past the last folded snapshot's
    // end (or before its start: a new Roll history); a slow Roll then fills the eye a screen at a time.
    // Without a phase only an empty eye takes one.
    if (fold && !empty && m.rolling)
        fold = m.hasRollPhase() && (m.rollPhase >= eyeRoll_.end || m.rollPhase < eyeRoll_.start);
    if (!fold) return true;
    history.add(frame, options_.eye(), axes_, viewport_.width, viewport_.height, spectrum_.real, now);
    eyeRoll_ = m.hasRollPhase() ? EyeRoll{m.rollPhase, m.rollPhase + m.samples} : EyeRoll{};
    return true;
}
unsigned Model::mapChannel() const {
    if (options_.mapView()) { // Map or Video settings > Channel, else the other input when it is off.
        const unsigned chosen = options_.mode == Mode::Video ? options_.videoChannel() : options_.mapInput();
        if (storage_.traces[chosen].enabled) return chosen;
        if (storage_.traces[chosen ^ 1U].enabled) return chosen ^ 1U;
        // The Video view projects no trace: started in it (after a power cycle), no trace was ever
        // enabled; the record's own channels then.
        if (options_.mode == Mode::Video) {
            if (metadata_.channels[chosen].enabled) return chosen;
            if (metadata_.channels[chosen ^ 1U].enabled) return chosen ^ 1U;
        }
        return 2;
    }
    for (unsigned c = 0; c < 2; ++c)
        if (storage_.traces[c].enabled) return c;
    return 2;
}
double Model::mapRowSeconds() const {
    const double rate = metadata_.samplesPerSecond.value();
    switch (options_.mapRows()) {
    case MapRows::Slices: // One division of the window: the time/div (and the zoom) set a row's length.
        return valid_ && rate > 0 ? double(viewport_.spanQ16) / 65536.0 / rate / PlotFrame::HorizontalDivisions : 0;
    case MapRows::Pal: case MapRows::Ntsc: {
        const auto key = waterfall().key();
        if (mapVideoLines() && rate > 0 && key.binHz > 0) return key.binHz / rate;
        return options_.mapRows() == MapRows::Pal ? 64e-6 : 1.0 / 15734.264;
    }
    default: return 0;
    }
}
unsigned Model::mapVideoLines() const {
    const auto rows = options_.mapRows();
    if (options_.mode != Mode::Video || (rows != MapRows::Pal && rows != MapRows::Ntsc)) return 0;
    const auto history = waterfall();
    const auto key = history.key();
    return history.count() && (key.bins >> 4 & 3U) == unsigned(rows) ? key.bins >> 8 & 0xffffU : 0; // Bit 24: SECAM.
}
unsigned Model::mapVideoField() const {
    if (!mapVideoLines()) return 0;
    const uint32_t bins = waterfall().key().bins;
    return bins & 1U << 27 ? (bins & 1U << 25 ? 525 : 625) : bins & 1U << 25 ? 262 : 312;
}
bool Model::mapVideoNtsc() const { return mapVideoLines() && (waterfall().key().bins & 1U << 25); }
bool Model::mapVideoInterlaced() const { return mapVideoLines() && (waterfall().key().bins & 1U << 26); }
bool Model::mapVideoSecam() const { return mapVideoLines() && (waterfall().key().bins & 1U << 24); }
namespace {
// Falling crossings of a sync threshold, armed above a higher one (hysteresis), with each pulse's width.
// A sync stays below `fall` for `minimum` samples: a colour carrier's troughs below black do not.
struct SyncScanner {
    int32_t fall = 0, rise = 0;
    uint32_t minimum = 1;
    bool low = true; // Until the signal rises above `rise` once: a record starting inside a sync gives no edge.
    uint32_t edge = UINT32_MAX; // None yet: a pulse the record starts inside has no width.
    uint32_t candidate = UINT32_MAX;
    enum Event { None, Edge, End };
    // Edge: a sync confirmed, `edge` where it began. End: the sync's end, its width `i - edge`.
    Event feed(uint32_t i, int32_t v) {
        if (!low) {
            if (v >= fall) { candidate = UINT32_MAX; return None; }
            if (candidate == UINT32_MAX) candidate = i;
            if (i - candidate + 1 < minimum) return None;
            low = true;
            edge = candidate;
            candidate = UINT32_MAX;
            return Edge;
        }
        if (v > rise) { low = false; return edge == UINT32_MAX ? None : End; }
        return None;
    }
};
// The Video view's colour low-pass, sample by sample: two running sums in a row (boxes of w1 and w2
// samples, the floor and the ceiling of one carrier cycle) of the samples and of the samples times the
// carrier's sine and cosine. Its nulls fall either side of the carrier: no carrier ripple in the
// brightness, the colour's mixing products at twice the carrier gone. O(1) a sample, so a line costs
// its samples once instead of a window for every column.
struct CarrierFilter {
    static constexpr unsigned MaximumBox = 40; // A carrier cycle at 160 MS/s.
    unsigned w1 = 1, w2 = 1, i1 = 0, i2 = 0;
    float s1[3]{}, s2[3]{}, r1[3][MaximumBox]{}, r2[3][MaximumBox]{};
    // The boxes' lengths, on a new (zeroed) filter.
    void boxes(unsigned a, unsigned b) { w1 = a; w2 = b; }
    static float delay(unsigned a, unsigned b) { return (float(a) - 1) / 2 + (float(b) - 1) / 2; } // Samples behind the input.
    // A sample in (its carrier components' mixing done here): only sums and differences, no division.
    void feed(float v, float sine, float cosine) {
        const float x[3] = {v, v * sine, v * cosine};
        float y[3];
        for (unsigned k = 0; k < 3; ++k) { s1[k] += x[k] - r1[k][i1]; r1[k][i1] = x[k]; y[k] = s1[k]; }
        if (++i1 == w1) i1 = 0;
        for (unsigned k = 0; k < 3; ++k) { s2[k] += y[k] - r2[k][i2]; r2[k][i2] = y[k]; }
        if (++i2 == w2) i2 = 0;
    }
    // The filtered sample (out[0]) and carrier components (out[1] sine, out[2] cosine, both twice their mean).
    void read(float (&out)[3]) const {
        const float scale = 1 / float(w1 * w2);
        out[0] = s2[0] * scale;
        out[1] = 2 * s2[1] * scale;
        out[2] = 2 * s2[2] * scale;
    }
};
} // namespace
// A composite video signal's field, as a television draws it (docs/SCOPE_MAP.md), in passes that read the
// record as few times as they can (a 512K record each refresh): pass 1 finds the sync tip and the peak
// from a sparse histogram; pass 2 reads every sample once for the sync pulses (edge and width, kept in
// VideoScratch); the line period, the vertical syncs, the field's first line and the black level (the
// back porches) come from those. Pass 3 decodes each field line once, in order, from its own sync edge
// (found to a fraction of a sample at the sync's half level), and draws the rows between two decoded
// lines by interpolation: the picture stands straight and keeps its shape whatever the source's period,
// and an interlaced field takes its own place, half a line from the other's, one field a record.
void Model::projectVideo(const scope::FrameView &frame, unsigned c) {
    const auto mode = options_.mapRows(); // Pal or Ntsc: the Video view's rows.
    const auto system = options_.videoSystem();
    const auto scanSetting = options_.videoScan();
    const double rate = metadata_.samplesPerSecond.value();
    const uint32_t samples = metadata_.samples;
    if (!(rate > 0) || !(rate * 31e-6 >= 16) || double(samples) < rate * 200e-6) return;
    auto history = waterfall();
    const unsigned width = viewport_.width, capacity = WaterfallHistory::rows(viewport_.height);
    const auto last = history.key();
    // The settings: the record's channel, the scan (bits 2-3), the rows (4-5), the system's Auto (6).
    const unsigned tag = (c + 1) | unsigned(scanSetting) << 2 | unsigned(mode) << 4 | (system == VideoSystem::Auto ? 0x40U : 0);
    if (!width || width > MaximumWidth || (history.count() && last.timestampUs == metadata_.timestampUs && last.sequence == metadata_.sequence &&
                   (last.bins & 0xffU) == tag && history.width() == width))
        return; // This record's picture is drawn.
    const auto channel = scope::Channel(c);
    int16_t code;
    // Pass 1: the sync tip and the peak, as the 0.1 % and 99.9 % points of 16K codes spread over the
    // record: a glitch at the ADC's limit does not stretch the scale.
    int low = INT32_MAX, high = INT32_MIN;
    {
        uint32_t counts[256] = {};
        uint32_t n = 0;
        const uint32_t stride = std::max<uint32_t>(1, samples / 16384);
        for (uint32_t i = 0; i < samples; i += stride)
            if (frame.signedCode(channel, i, code)) { ++counts[uint8_t(std::clamp<int>(code, -128, 127) + 128)]; ++n; }
        const uint32_t tail = n / 1000;
        uint32_t below = 0, above = 0;
        for (int k = 0; k < 256 && low == INT32_MAX; ++k)
            if ((below += counts[k]) > tail) low = k - 128;
        for (int k = 255; k >= 0 && high == INT32_MIN; --k)
            if ((above += counts[k]) > tail) high = k - 128;
        if (low == INT32_MAX || high == INT32_MIN) return;
    }
    history.clear();
    if (high - low < 4) return; // No signal: an empty Map.
    const int fall = low + (high - low) * 15 / 100, rise = low + (high - low) * 20 / 100; // Black near 30 %.
    const uint32_t minimum = std::max<uint32_t>(1, uint32_t(rate * 1.2e-6)); // Syncs last 2.3 us or more.
    // Pass 2: every sync pulse of the record, its edge (the first sample below `fall`, the pulse lasting
    // `minimum` samples: a colour carrier's troughs below black do not) and its width (to above `rise`).
    // Probes `minimum` samples apart find every pulse; only the samples around its two edges are read
    // one by one: a 512K record costs a few thousand reads instead of all of its samples.
    auto &scratch = storage_.video;
    unsigned pulses = 0;
    {
        // The first sample from `from` (to before `to`) that `test` accepts, else `to`.
        const auto find = [&](uint32_t from, uint32_t to, auto test) {
            if (from >= to) return to;
            auto cursor = frame.cursor(channel, from);
            uint32_t i = from, found = to;
            cursor.run(to - from, [&](int16_t v) { if (found == to && test(v)) found = i; ++i; });
            return found;
        };
        const auto at = [&](uint32_t i) { int16_t v = 0; frame.signedCode(channel, i, v); return int(v); };
        const uint32_t step = minimum;
        // A record that starts inside a pulse: from where the signal first rises above `rise`.
        uint32_t i = find(0, std::min(samples, uint32_t(rate * 100e-6)), [&](int16_t v) { return v > rise; });
        uint32_t above = i; // A sample known at or above `fall`.
        for (i += step; i < samples && pulses < VideoScratch::MaximumPulses; i += step) {
            if (at(i) >= fall) { above = i; continue; }
            // Below: its run starts after `above` (at or above `fall`).
            uint32_t edge = above + 1;
            {
                auto cursor = frame.cursor(channel, above + 1);
                uint32_t j = above + 1;
                cursor.run(i - above, [&](int16_t v) { if (v >= fall) edge = j + 1; ++j; });
            }
            // It must stay below for `minimum` samples.
            const uint32_t broken = find(i + 1, std::min(samples, edge + minimum), [&](int16_t v) { return v >= fall; });
            if (broken < std::min(samples, edge + minimum)) { above = broken; i = broken; continue; }
            if (edge + minimum > samples) break;
            // Its end: probes on to a sample above `rise`, then the samples since the last probe.
            uint32_t j = edge + minimum;
            while (j < samples && at(j) <= rise) j += step;
            if (j >= samples) break; // The record ends inside it.
            const uint32_t end = find(j > step ? std::max(j - step + 1, edge + minimum) : edge + minimum, j + 1, [&](int16_t v) { return v > rise; });
            scratch.edges[pulses] = edge;
            scratch.widths[pulses++] = uint16_t(std::min<uint32_t>(end - edge, UINT16_MAX));
            above = end;
            i = end;
        }
    }
    if (pulses < 4) return;
    // The line period: the middle one of the first 96 spacings from 20 to 80 us: 64 or 63.6 us (15 kHz:
    // PAL, SECAM, NTSC and their 240p/288p), 32 or 31.8 us (31 kHz: 576p, 480p).
    double nominal = rate * (system == VideoSystem::Ntsc ? 1.0 / 15734.264 : 64e-6);
    {
        uint32_t gaps[96];
        unsigned n = 0;
        for (unsigned k = 1; k < pulses && n < 96; ++k) {
            const uint32_t gap = scratch.edges[k] - scratch.edges[k - 1];
            if (double(gap) > rate * 20e-6 && double(gap) < rate * 80e-6) gaps[n++] = gap;
        }
        if (n >= 8) {
            std::nth_element(gaps, gaps + n / 2, gaps + n);
            nominal = gaps[n / 2];
        }
    }
    const bool fast = nominal < rate * 45e-6; // 31 kHz lines: a progressive frame of 525 or 625 lines.
    if (double(samples) < 3 * nominal) return;
    // The syncs: the period (the mean of the spacings near the nominal one), the first line sync, the
    // vertical syncs (vsyncAt the first broad pulse, nextVsync the next field's) and the field's start: the
    // first edge a whole line after the one before, after a pulse that was not broad, that follows a
    // vertical sync (half-line equalizing pulses and 31 kHz broad pulses a line apart are skipped).
    const uint32_t narrow = uint32_t(nominal * .15), broad = uint32_t(nominal * .25);
    double intervals = 0;
    uint32_t intervalCount = 0, first = UINT32_MAX, fieldStart = UINT32_MAX, vsyncAt = UINT32_MAX, nextVsync = UINT32_MAX;
    unsigned firstPulse = 0, fieldPulse = 0;
    {
        bool vertical = false, broadBefore = false;
        for (unsigned k = 0; k < pulses; ++k) {
            const uint32_t edge = scratch.edges[k];
            if (k) {
                const double gap = double(edge - scratch.edges[k - 1]);
                if (gap > nominal * .85 && gap < nominal * 1.15) { intervals += gap; ++intervalCount; }
                if (vertical && !broadBefore && gap > nominal * .85) {
                    if (fieldStart == UINT32_MAX) { fieldStart = edge; fieldPulse = k; }
                    vertical = false;
                }
            }
            const uint32_t w = scratch.widths[k];
            broadBefore = w >= broad;
            if (broadBefore && !vertical) {
                vertical = true;
                if (vsyncAt == UINT32_MAX) vsyncAt = edge;
                else if (nextVsync == UINT32_MAX) nextVsync = edge;
            }
            if (w <= narrow && first == UINT32_MAX) { first = edge; firstPulse = k; }
        }
    }
    const double period = intervalCount >= 8 ? intervals / intervalCount : nominal;
    const bool locked = intervalCount >= 8;
    // The black level: the back porches (9.5 to 14 % of a line after the edge) of up to 32 line syncs.
    int32_t black;
    {
        int64_t sum = 0;
        uint32_t count = 0;
        const uint32_t from = uint32_t(nominal * .095), to = uint32_t(nominal * .14);
        for (unsigned k = 0, used = 0; k < pulses && used < 32; ++k) {
            if (scratch.widths[k] > narrow || scratch.edges[k] + to >= samples) continue;
            auto cursor = frame.cursor(channel, scratch.edges[k] + from);
            cursor.run(to - from, [&](int16_t v) { sum += v; ++count; });
            ++used;
        }
        black = count ? int32_t(sum / int64_t(count)) : rise;
    }
    const float span = float(std::max<int32_t>(high - black, 1)), blackLevel = float(black);
    // The system (docs/SCOPE_MAP.md): set, or Auto: from the field's length when the record holds two
    // vertical syncs (312.5 or 262.5 lines; 625 or 525 at 31 kHz), from the part longer than an NTSC
    // field it holds on one side of its sync (625-line), or from a standard line period (64 or 63.56 us,
    // within 0.1 us), remembered while the line rate and period stay; else (an off-standard period, as a game's)
    // the nearer one, 63.65 us between them.
    const double fieldLines = vsyncAt != UINT32_MAX && nextVsync != UINT32_MAX ? double(nextVsync - vsyncAt) / period : 0;
    bool pal = system == VideoSystem::Pal;
    if (system == VideoSystem::Auto) {
        int evidence = -1;
        const double us = period / rate * (fast ? 2 : 1) * 1e6; // As a 15 kHz line.
        if (fieldLines > 0) evidence = fieldLines > (fast ? 575 : 287.5);
        else if (vsyncAt != UINT32_MAX && std::max<double>(vsyncAt, samples - vsyncAt) / period > (fast ? 530 : 266)) evidence = 1;
        else if (locked && std::fabs(us - 64) < .1) evidence = 1; // A standard line period.
        else if (locked && std::fabs(us - 1e6 / 15734.264) < .1) evidence = 0;
        if (videoPalFast_ != int8_t(fast) || std::fabs(us - videoPalPeriod_) > .05) videoPal_ = -1; // Another signal.
        videoPalFast_ = int8_t(fast);
        if (evidence >= 0) { videoPal_ = int8_t(evidence); videoPalPeriod_ = float(us); }
        pal = videoPal_ >= 0 ? videoPal_ != 0 : us >= 63.65;
    }
    // Where the field starts: the first line sync, a whole period after the previous edge, that follows a
    // vertical sync's broad pulses; else the first line sync (or the record's start). The field's lines:
    // those after its start, then, when the record ends before the field does, its last lines from
    // before the vertical sync (the previous field's, the same picture for a still image).
    const unsigned field = fast ? (pal ? 625 : 525) : pal ? 312 : 262;
    const bool vsync = locked && fieldStart != UINT32_MAX;
    const uint32_t start = vsync ? fieldStart : first == UINT32_MAX ? 0 : first;
    const unsigned startPulse = vsync ? fieldPulse : first == UINT32_MAX ? pulses : firstPulse;
    const double lines = std::floor((double(samples) - start) / period) - 1;
    if (lines < 1) return;
    const unsigned after = unsigned(std::min<double>(lines, field));
    unsigned before = 0;
    double second = 0;
    if (vsync && after < field && first != UINT32_MAX && start > first)
        before = unsigned(std::min<double>(field - after, std::floor((double(start) - first) / period)));
    if (before) second = std::max(0.0, double(start) - double(before) * period);
    const unsigned shown = after + before;
    // Interlaced (docs/SCOPE_MAP.md): the field's first line lies `h` half-lines after its vertical sync's
    // start, one half-line apart for the two fields of a picture; each field is drawn where its lines
    // belong in the picture, half a line from the other field's, so the picture stands still from field
    // to field. A field is drawn alone from its own record: no rows of an earlier record are woven in.
    // The scan: set, or Auto: interlaced when a field lasts a whole number of lines and a half (from two
    // vertical syncs), or when fields of both half-lines came in the last 8 records; 31 kHz progressive.
    int half = 0;
    bool both = false, parityKnown = false;
    if (!fast && vsync && vsyncAt != UINT32_MAX && fieldStart > vsyncAt) {
        const long h = std::lround(2.0 * double(fieldStart - vsyncAt) / period);
        if (videoOrigin_ == INT32_MIN || std::labs(h - long(videoOrigin_)) > 2) videoOrigin_ = int32_t(h);
        half = int(h - long(videoOrigin_));
        const unsigned parity = unsigned(half) & 1U;
        parityKnown = true;
        videoSince_[parity] = 0;
        if (videoSince_[parity ^ 1U] < 255) ++videoSince_[parity ^ 1U];
        both = videoSince_[parity ^ 1U] < 8;
    }
    // Auto's answer holds while the signal stays (the same line rate and period): this record's evidence,
    // when it has some, changes it only after three records in a row say otherwise. A record without a
    // vertical sync, or one whose two fields came with the same half-line by chance, says nothing.
    int evidence = -1;
    if (fieldLines > 0) evidence = std::fabs(fieldLines - std::floor(fieldLines) - .5) < .25;
    else if (both) evidence = 1;
    else if (parityKnown && videoSince_[(unsigned(half) & 1U) ^ 1U] >= 32) evidence = 0; // One half-line for 32 records.
    {
        const float us = float(period / rate * 1e6);
        if (videoScanFast_ != int8_t(fast) || std::fabs(us - videoScanPeriod_) > .05F) { videoScan_ = -1; videoScanAgainst_ = 0; }
        videoScanFast_ = int8_t(fast); videoScanPeriod_ = us;
    }
    if (evidence >= 0) {
        if (videoScan_ < 0 || evidence == videoScan_) { videoScan_ = int8_t(evidence); videoScanAgainst_ = 0; }
        else if (++videoScanAgainst_ >= 3) { videoScan_ = int8_t(evidence); videoScanAgainst_ = 0; }
    }
    bool detected = videoScan_ > 0;
    if (fast) detected = false;
    const bool interlaced = !fast && parityKnown &&
                            (scanSetting == VideoScan::Auto ? detected : scanSetting == VideoScan::Interlaced);
    // Colour (docs/SCOPE_MAP.md): the carrier needs four samples a cycle or more. A field whose bursts are
    // missing (a monochrome source) is drawn from plain column means, its colour carrier ignored.
    constexpr double Pi = 3.14159265358979323846;
    const double carrier = pal ? 4433618.75 : 3579545.45, omega = 2 * Pi * carrier / rate;
    const bool carrierReadable = !fast && rate >= 2.2 * carrier && rate <= 160e6; // Below Nyquist: its bursts are found.
    const double cycle = rate / carrier;
    const unsigned burstCount = unsigned(std::lround(7 * cycle));
    const double burstAt = (pal ? 5.9e-6 : 5.6e-6) * rate;
    const double from = period * (fast ? .135 : pal ? .165 : .15), length = period * (fast ? .975 : pal ? .97 : .975) - from; // The active picture.
    // The mean and twice the means of the samples times the carrier's sine and cosine (its components,
    // without the mean's leak) over `count` samples from `at`: the phase is the record's, the same for every
    // line. Weighted by a Hann window, whose first null falls on the carrier.
    const auto demodulate = [&](double at, unsigned count, std::complex<float> &component) {
        const uint32_t i0 = uint32_t(std::max(0.0, at));
        component = 0;
        if (i0 >= samples || !count) return;
        count = std::min<uint32_t>(count, samples - i0);
        const double phase = std::fmod(double(i0) * omega, 2 * Pi);
        float sine = float(std::sin(phase)), cosine = float(std::cos(phase));
        const float ds = float(std::sin(omega)), dc = float(std::cos(omega));
        const float step = float(Pi) / float(count), hs = std::sin(step), hc = std::cos(step);
        float h = std::sin(step / 2), g = std::cos(step / 2);
        float sum = 0, ss = 0, sc = 0, weights = 0, ws = 0, wc = 0;
        auto cursor = frame.cursor(channel, i0);
        cursor.run(count, [&](int16_t value) {
            const float weight = h * h;
            const float nh = h * hc + g * hs;
            g = g * hc - h * hs;
            h = nh;
            const float v = float(value) * weight;
            weights += weight; ws += weight * sine; wc += weight * cosine;
            sum += v; ss += v * sine; sc += v * cosine;
            const float next = sine * dc + cosine * ds;
            cosine = cosine * dc - sine * ds;
            sine = next;
        });
        if (weights <= 0) return;
        const float mean = sum / weights;
        component = {2 * (ss - mean * ws) / weights, 2 * (sc - mean * wc) / weights};
    };
    // The bursts of a few lines decide whether the field has colour and whether it is SECAM (625 lines
    // only: the carriers in the back porches take turns, 4.250 MHz (Db) and 4.406 MHz (Dr), from line to
    // line; PAL's burst stays at 4.434).
    constexpr double SecamDb = 4250000, SecamDr = 4406250, SecamMiddle = (SecamDb + SecamDr) / 2;
    const unsigned gap = std::max(2U, unsigned(std::lround(rate / carrier / 2)));
    const auto frequency = [&](double at, unsigned count, float &size) {
        std::complex<float> a, b;
        const double at0 = std::floor(at - gap / 2.0);
        demodulate(at0, count, a);
        demodulate(at0 + gap, count, b);
        size = std::abs(a) / span;
        return carrier + double(std::arg(b * std::conj(a))) * rate / (2 * Pi * gap);
    };
    bool bursts = false, secam = false;
    if (carrierReadable) {
        unsigned present = 0, turns = 0, carriers = 0;
        double previous = 0;
        for (unsigned k = 0; k < 10; ++k) {
            float size;
            const double f = frequency(double(start) + (k + 30) * period + burstAt, burstCount, size);
            present += size > .02F;
            const bool secamCarrier = size > .02F && f > 4.05e6 && f < 4.6e6;
            carriers += secamCarrier;
            if (k && secamCarrier && previous && std::abs(f - previous) > 80e3) ++turns;
            previous = secamCarrier ? f : 0;
        }
        bursts = present >= 6;
        secam = pal && carriers >= 8 && turns >= 6;
    }
    const bool colour = options_.mapColour() && carrierReadable && bursts && rate >= 4 * carrier;
    // Grey: a field with bursts has its carrier taken out of the brightness by a moving mean one carrier
    // cycle long (its null on the carrier) before the column means.
    const unsigned prefilter = bursts && !colour ? std::clamp(unsigned(std::lround(rate / carrier)), 2U, 40U) : 1U;
    const WaterfallHistory::Key key{metadata_.timestampUs, metadata_.sequence,
                                    tag | (colour ? 0x80U : 0) | shown << 8 | (secam && colour ? 1U << 24 : 0) | (pal ? 0 : 1U << 25) |
                                        (scanSetting == VideoScan::Auto ? detected && !fast : interlaced) << 26 | unsigned(fast) << 27,
                                    period};
    // The field's line syncs, line by line: the first pulse from 3/4 to 5/4 of a period after the line
    // before (half-line equalizing pulses skipped), else one period on; each edge then placed where the
    // signal crosses the sync's half level, to a fraction of a sample (no jitter of a whole sample from
    // line to line, which would show as ragged verticals).
    const float half50 = (float(low) + blackLevel) / 2;
    const auto refine = [&](uint32_t edge) {
        const uint32_t a = edge > 8 ? edge - 8 : 0;
        int16_t previous;
        if (!frame.signedCode(channel, a, previous)) return double(edge);
        auto cursor = frame.cursor(channel, a + 1);
        double crossing = double(edge);
        bool found = false;
        uint32_t i = a + 1;
        cursor.run(std::min<uint32_t>(edge + 4 + minimum / 2, samples) - a - 1, [&](int16_t v) {
            if (!found && float(previous) >= half50 && float(v) < half50) {
                crossing = double(i - 1) + (float(previous) - half50) / float(previous - v);
                found = true;
            }
            previous = v;
            ++i;
        });
        return crossing;
    };
    struct Walker {
        double at;        // This line's sync edge (refined).
        unsigned pulse;   // The next pulse to look at.
    };
    const auto nextLine = [&](Walker &w) {
        const double earliest = w.at + period * .75, latest = w.at + period * 1.25;
        while (w.pulse < pulses && double(scratch.edges[w.pulse]) < earliest) ++w.pulse;
        if (locked && w.pulse < pulses && double(scratch.edges[w.pulse]) <= latest && scratch.widths[w.pulse] <= broad)
            w.at = refine(scratch.edges[w.pulse++]);
        else w.at += period; // A missing sync: one period on.
    };
    Walker walker{start ? refine(start) : 0.0, startPulse < pulses ? startPulse + 1 : pulses};
    unsigned walkerLine = 0; // The field line `walker` is at.
    bool fromBefore = false;
    // Line `k`'s sync edge, the lines asked in order (the field's lines after its start, then those from
    // before it).
    const auto lineAt = [&](unsigned k) {
        if (k >= after && !fromBefore) {
            fromBefore = true;
            unsigned p = 0;
            while (p < pulses && double(scratch.edges[p]) < second - period / 4) ++p;
            const bool found = p < pulses && double(scratch.edges[p]) <= second + period / 4 && scratch.widths[p] <= broad;
            walker = Walker{found ? refine(scratch.edges[p]) : second, found ? p + 1 : p};
            walkerLine = after;
        }
        while (walkerLine < k) { nextLine(walker); ++walkerLine; }
        return walker.at;
    };
    // A line's columns: Y, U and V (in 1/4096 of the span), from its samples once. Without the carrier,
    // each column is the mean of its samples. With it, each column's sums (the samples, the samples times
    // the carrier's sine and cosine, and those two alone) give, over the column and its two neighbours
    // (about two carrier cycles), the carrier's components there; the brightness is the column's mean
    // with that carrier taken out. Colour: the components turned to the line's burst reference.
    struct ColumnSums { float n, v, s, c, vs, vc; };
    const float ds = float(std::sin(omega)), dc = float(std::cos(omega));
    const auto unit = [](std::complex<float> z) { const float a = std::abs(z); return a > 1e-9F ? z / a : z; };
    const auto decodeLine = [&](double edge, int16_t (*out)[3]) {
        const double begin = edge + from, step = length / width;
        const uint32_t i0 = uint32_t(std::max(0.0, std::floor(begin))), i1 = uint32_t(std::min(double(samples), std::ceil(begin + length)));
        if (i0 >= i1) { for (unsigned x = 0; x < width; ++x) out[x][0] = out[x][1] = out[x][2] = 0; return; }
        const float scale = 4096 / span;
        // The samples from `s0` a chunk at a time into `scratch.codes`, then `consume(codes, count, first index)`.
        const auto read = [&](uint32_t s0, auto &&consume) {
            auto cursor = frame.cursor(channel, s0);
            for (uint32_t i = s0; i < i1;) {
                const uint32_t n = std::min<uint32_t>(VideoScratch::Chunk, i1 - i);
                int16_t *codes = scratch.codes;
                cursor.run(n, [&codes](int16_t v) { *codes++ = v; });
                consume(scratch.codes, n, i);
                i += n;
            }
        };
        // Column x's samples: those whose centre lies in it (its right boundary in `boundary`, as a
        // sample index).
        if (!colour) {
            // The moving mean of `prefilter` samples (1: none) stands for the sample at its middle.
            const unsigned taps = prefilter;
            const uint32_t s0 = i0 >= taps - 1 ? i0 - (taps - 1) : 0;
            const float middle = float(taps - 1) / 2;
            unsigned x = 0;
            float boundary = float(begin + step - i0) - .5F;
            const float columnStep = float(step), mean = 1.F / float(taps);
            float sum = 0;
            int32_t n = 0, running = 0, filled = 0;
            int16_t history[40];
            unsigned head = 0;
            const auto flush = [&] {
                out[x][0] = int16_t(n ? std::clamp((sum / float(n) - blackLevel) * scale, -8192.F, 8191.F) : 0);
                out[x][1] = out[x][2] = 0;
                sum = 0; n = 0;
            };
            read(s0, [&](const int16_t *codes, uint32_t count, uint32_t first) {
                float position = float(int64_t(first) - int64_t(i0)) - middle; // The filtered sample's own place.
                for (uint32_t k = 0; k < count; ++k, position += 1) {
                    if (taps > 1) {
                        running += codes[k] - (filled == int32_t(taps) ? history[head] : 0);
                        history[head] = codes[k];
                        if (++head == taps) head = 0;
                        if (filled < int32_t(taps)) { ++filled; if (filled < int32_t(taps)) continue; }
                    }
                    if (position < -.5F) continue;
                    if (position >= boundary && x + 1 < width) { flush(); ++x; boundary += columnStep; }
                    sum += taps > 1 ? float(running) * mean : float(codes[k]); ++n;
                }
            });
            flush();
            for (unsigned k = x + 1; k < width; ++k) out[k][0] = out[x][0], out[k][1] = out[k][2] = 0;
            return;
        }
        // The burst (PAL: +-45 degrees from line to line about -U; NTSC: -U), this line's reference. The
        // bursts of the two lines before it (a period apart: the window only has to lie in the burst, the
        // phase is the record's) give the carrier's turn a line against the record's clock (lines two apart
        // have the same PAL phase) and the other PAL phase: +U lies opposite their mean, and this line's
        // V sign is the side of it its burst is on.
        std::complex<float> burst, reference = 1;
        float vSign = 1, acc = 1;
        bool decoded = false;
        if (colour) {
            demodulate(edge + burstAt, burstCount, burst);
            const float burstSize = std::abs(burst) / span;
            decoded = burstSize > .02F;
            if (decoded) {
                const auto here = unit(burst);
                reference = -here;
                if (pal) {
                    std::complex<float> one, two;
                    demodulate(edge - period + burstAt, burstCount, one);
                    demodulate(edge - 2 * period + burstAt, burstCount, two);
                    if (std::abs(one) / span > .02F && std::abs(two) / span > .02F) {
                        const auto drift = unit(std::sqrt(here * std::conj(unit(two))));
                        const auto other = unit(one) * drift;
                        if (std::abs((here * std::conj(other)).imag()) > .342F) { // sin 20 degrees: PAL's switch.
                            reference = -unit(here + other);
                            vSign = (burst * std::conj(reference)).imag() < 0 ? -1.F : 1.F;
                        }
                    }
                }
                acc = std::min(4.F, std::max(.25F, .214F / std::max(burstSize, 1e-3F)));
            }
        }
        const std::complex<float> turn = std::conj(reference) * (acc * scale);
        // The columns, three at a time: column x - 1 is drawn once column x is summed.
        const double phase = std::fmod(double(i0) * omega, 2 * Pi);
        float sine = float(std::sin(phase)), cosine = float(std::cos(phase));
        ColumnSums ring[3] = {};
        unsigned x = 0;
        float boundary = float(begin + step - i0) - .5F;
        const float columnStep = float(step);
        float n = 0, sv = 0, ss = 0, sc = 0, svs = 0, svc = 0;
        const auto emit = [&](unsigned column) { // Column `column` (= x - 1): its neighbours are in the ring.
            const ColumnSums &a = ring[(column + 2) % 3], &b = ring[column % 3], &d = ring[(column + 1) % 3];
            const float total = a.n + b.n + d.n;
            int16_t *o = out[column];
            if (total < 1 || b.n < 1) { o[0] = o[1] = o[2] = 0; return; }
            const float inverse = 1 / total;
            const float mean = (a.v + b.v + d.v) * inverse, ms = (a.s + b.s + d.s) * inverse, mc = (a.c + b.c + d.c) * inverse;
            const float re = 2 * ((a.vs + b.vs + d.vs) * inverse - mean * ms), im = 2 * ((a.vc + b.vc + d.vc) * inverse - mean * mc);
            const float y = (b.v - (re * b.s + im * b.c)) / b.n; // The column's mean, the carrier out.
            o[0] = int16_t(std::clamp((y - blackLevel) * scale, -8192.F, 8191.F));
            if (!decoded) { o[1] = o[2] = 0; return; }
            const auto w = std::complex<float>(re, im) * turn;
            o[1] = int16_t(std::clamp(w.real(), -8192.F, 8191.F));
            o[2] = int16_t(std::clamp(vSign * w.imag(), -8192.F, 8191.F));
        };
        const auto close = [&] {
            ring[x % 3] = ColumnSums{n, sv, ss, sc, svs, svc};
            if (x) emit(x - 1);
            n = sv = ss = sc = svs = svc = 0;
        };
        read(i0, [&](const int16_t *codes, uint32_t count, uint32_t first) {
            float position = float(first - i0);
            for (uint32_t k = 0; k < count; ++k, position += 1) {
                if (position >= boundary && x + 1 < width) { close(); ++x; boundary += columnStep; }
                const float v = float(codes[k]);
                n += 1; sv += v; ss += sine; sc += cosine; svs += v * sine; svc += v * cosine;
                const float next = sine * dc + cosine * ds;
                cosine = cosine * dc - sine * ds;
                sine = next;
            }
            // Against the rotation's rounding over a long line: back on the unit circle.
            const float r = 1.5F - .5F * (sine * sine + cosine * cosine);
            sine *= r; cosine *= r;
        });
        close();
        // The last column has no right neighbour: its own and its left one's sums.
        ring[(x + 1) % 3] = ColumnSums{};
        emit(x);
        for (unsigned k = x + 1; k < width; ++k) { out[k][0] = out[x][0]; out[k][1] = out[x][1]; out[k][2] = out[x][2]; }
    };
    // SECAM: this line's colour difference and the previous line's other one (a SECAM receiver's delay
    // line), from the frequency of the carrier along each, the brightness between both carriers' nulls.
    const unsigned w1 = std::max(1U, std::min(CarrierFilter::MaximumBox, unsigned(std::floor(cycle)))),
                   w2 = std::max(1U, std::min(CarrierFilter::MaximumBox, unsigned(std::ceil(cycle))));
    struct LineReader {
        CarrierFilter filter;
        scope::FrameView::Cursor cursor;
        double centre0, step;
        uint32_t n, samples;
        float sine = 0, cosine = 1, ds, dc, blackLevel, out[3];
        bool live, fresh = false;
        LineReader(const scope::FrameView &frame, unsigned c, uint32_t first, double centre, double columnStep, uint32_t count,
                   double omega, float s, float k, float blackValue)
            : cursor(frame.cursor(scope::Channel(c), std::min(first, count ? count - 1 : 0))), centre0(centre),
              step(columnStep), n(first), samples(count), ds(s), dc(k), blackLevel(blackValue),
              out{blackValue, 0, 0}, live(first < count) {
            const double phase = std::fmod(double(first) * omega, 2 * 3.14159265358979323846);
            sine = float(std::sin(phase));
            cosine = float(std::cos(phase));
        }
        void column(unsigned x, float (&values)[3]) {
            const uint32_t at = uint32_t(std::max(0.0, std::ceil(centre0 + x * step - .5)));
            int16_t code;
            while (live && n <= at) {
                if (n >= samples || !cursor.next(code)) { live = false; break; }
                filter.feed(float(code), sine, cosine);
                const float next = sine * dc + cosine * ds;
                cosine = cosine * dc - sine * ds;
                sine = next;
                ++n;
                fresh = true;
            }
            if (n <= at) { values[0] = blackLevel; values[1] = values[2] = 0; return; }
            if (fresh) { filter.read(out); fresh = false; }
            for (unsigned k = 0; k < 3; ++k) values[k] = out[k];
        }
    };
    const auto decodeSecam = [&](double edge, int16_t (*out)[3]) {
        const double step = length / width;
        const double dt = step / rate, kk = 2 / dt, e1 = 2 * Pi * 85e3, e2 = 2 * Pi * 255e3;
        const double b0 = 1 + kk / e2, b1 = 1 - kk / e2, a0 = 1 + kk / e1, a1 = 1 - kk / e1;
        const float scale = 4096 / span;
        bool blue[2];
        for (unsigned which = 2; which-- > 0;) { // The line before (its colour kept in out[x][1]), then this one.
            const double at = edge - which * period;
            float size;
            blue[which] = frequency(at + burstAt, burstCount, size) < SecamMiddle;
            const double f0 = blue[which] ? SecamDb : SecamDr, deviation = blue[which] ? 230e3 : 280e3;
            const double centre = at + from + .5 * step + CarrierFilter::delay(w1, w2);
            const uint32_t firstSample = uint32_t(std::max(0.0, std::floor(centre) - (w1 + w2)));
            LineReader line(frame, c, firstSample, centre, step, samples, omega, ds, dc, blackLevel);
            line.filter.boxes(w1, w2);
            float here[3], ahead[3];
            double x1 = 0, y1 = 0;
            line.column(0, here);
            for (unsigned x = 0; x < width; ++x) {
                if (x + 1 < width) line.column(x + 1, ahead);
                else for (unsigned k = 0; k < 3; ++k) ahead[k] = here[k];
                const std::complex<float> a(here[1], here[2]), b(ahead[1], ahead[2]);
                const float amplitude = std::abs(a) / span;
                const double d = (carrier + double(std::arg(b * std::conj(a))) / (2 * Pi * dt) - f0) / deviation;
                const double clipped = amplitude > .01F ? std::max(-1.5, std::min(1.5, d)) : 0;
                if (!x) x1 = y1 = clipped;
                const double y = (b0 * clipped + b1 * x1 - a1 * y1) / a0;
                x1 = clipped;
                y1 = y;
                const float difference = float(y * (blue[which] ? 1 / 1.505 : -1 / 1.902));
                if (which) out[x][1] = int16_t(std::clamp(difference * 4096, -8192.F, 8191.F));
                else {
                    const float before = float(out[x][1]) / 4096;
                    const float bY = blue[0] ? difference : blue[1] ? before : 0, rY = !blue[0] ? difference : !blue[1] ? before : 0;
                    out[x][0] = int16_t(std::clamp((here[0] - blackLevel) * scale, -8192.F, 8191.F));
                    out[x][1] = int16_t(std::clamp(bY / 2.032F * 4096, -8192.F, 8191.F)); // As U and V: the rows' conversion.
                    out[x][2] = int16_t(std::clamp(rY / 1.140F * 4096, -8192.F, 8191.F));
                }
                for (unsigned k = 0; k < 3; ++k) here[k] = ahead[k];
            }
        }
    };
    // The rows: row r covers the field's lines from rowEdge(r) to rowEdge(r + 1) (a line coordinate: line
    // k from k - 1/2 to k + 1/2, 0 the field's first line). Interlaced: the picture's 2 x field lines from
    // the first field's origin, this field's at its own half-line. With fewer rows than lines (the
    // instrument's plot), a row is the mean of the lines it covers, each weighted by its share: no line is
    // dropped and fine detail does not alias; their colours averaged as a PAL receiver's delay line does
    // (which cancels phase errors and much of the false colour of an edge). With more rows than lines, a
    // row interpolates the two lines around its middle.
    // The rows show the picture's active lines, as a television does: not the lines of the vertical
    // blanking (its syncs, teletext, test lines) when the field's start is known from its vertical sync:
    // from the 23rd line of a 625-line field (the 17th after its first whole line), the 21st of a 525-line
    // one, the 45th (576p) and 43rd (480p) at 31 kHz.
    const unsigned skip = !vsync ? 0 : fast ? (pal ? 39 : 30) : pal ? 17 : 11;
    const unsigned active = !vsync ? field : fast ? (pal ? 576 : 480) : pal ? 288 : 242;
    const auto rowEdge = [&](double r) {
        return skip + (interlaced ? (r * 2.0 * active / capacity - .5 - half) / 2 : r * double(active) / capacity - .5);
    };
    // Colour rows as pixel pairs (VideoColour): each pixel's brightness, the pair's mean U and V, the colour
    // differences through a 4x4 ordered dither (no bands where a colour changes slowly).
    static constexpr int8_t Bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    const auto chromaCode = [](float value, float dither) { // VideoColour::chroma's inverse, the nearest code.
        const float q = std::sqrt(std::min(1.F, std::fabs(value) / .45F)) * 3;
        const int code = std::clamp(int(std::floor(q + .5F + dither)), 0, 3);
        return unsigned(3 + (value < 0 ? -code : code));
    };
    // Row `row` from Y, U and V (in units of the span) as `value(x, y, u, v)` gives them.
    const auto draw = [&](uint8_t *out, unsigned row, const auto &value) {
        if (!colour) {
            constexpr float Top = float(WaterfallHistory::Levels - 1);
            for (unsigned x = 0; x < width; ++x) {
                float y, u, v;
                value(x, y, u, v);
                out[x] = uint8_t(y > 0 ? (y < 1 ? y * Top + .5F : Top) : 0); // WaterfallHistory::level, inline.
            }
            return;
        }
        const int8_t *dither = Bayer[row & 3];
        for (unsigned x = 0; x < width; x += 2) {
            float y0, u0, v0, y1 = 0, u1, v1;
            value(x, y0, u0, v0);
            const bool pair = x + 1 < width;
            if (pair) value(x + 1, y1, u1, v1); else { u1 = u0; v1 = v0; }
            const float d = (float(dither[x & 3]) + .5F) / 16 - .5F, e = (float(dither[(x + 1) & 3]) + .5F) / 16 - .5F;
            const auto luma = [](float y) { return unsigned(std::clamp(int(std::floor(y * float(VideoColour::LumaLevels - 1) + .5F)), 0, int(VideoColour::LumaLevels - 1))); };
            out[x] = uint8_t(luma(y0) << 3 | chromaCode((u0 + u1) / 2, d));
            if (pair) out[x + 1] = uint8_t(luma(y1) << 3 | chromaCode((v0 + v1) / 2, e));
        }
    };
    const auto decode = [&](unsigned k, int16_t (*out)[3]) {
        const double edge = lineAt(k);
        if (colour && secam) decodeSecam(edge, out);
        else decodeLine(edge, out);
    };
    constexpr float Unit = 1.F / 4096;
    const uint8_t blank = colour ? 3 : 0; // Black: no brightness (and, in colour, no colour: chroma code 3).
    if (rowEdge(1) - rowEdge(0) >= 1) {
        float (*sum)[3] = scratch.row;
        int16_t (*line)[3] = scratch.lines[0];
        std::memset(sum, 0, sizeof scratch.row);
        double weight = 0;
        unsigned row = 0;
        const auto emit = [&] {
            uint8_t *out = history.append(key, width, capacity);
            if (out && weight <= 0) std::memset(out, blank, width);
            else if (out) {
                const float inverse = float(1 / weight) * Unit;
                draw(out, row, [&](unsigned x, float &y, float &u, float &v) { y = sum[x][0] * inverse; u = sum[x][1] * inverse; v = sum[x][2] * inverse; });
            }
            std::memset(sum, 0, sizeof scratch.row);
            weight = 0;
            ++row;
            return out != nullptr;
        };
        bool room = true;
        for (unsigned k = unsigned(std::max(0.0, std::floor(rowEdge(0) + .5))); room && k < shown && row < capacity; ++k) {
            double low = k - .5;
            const double high = k + .5;
            while (room && row < capacity && rowEdge(row + 1) <= low) room = emit(); // Rows above the field's lines.
            if (!room || row >= capacity) break;
            decode(k, line);
            while (row < capacity && low < high) {
                const double end = std::min(high, rowEdge(row + 1)), share = end - std::max(low, rowEdge(row));
                if (share > 0) {
                    const float w = float(share);
                    if (colour)
                        for (unsigned x = 0; x < width; ++x)
                            for (unsigned j = 0; j < 3; ++j) sum[x][j] += w * float(line[x][j]);
                    else
                        for (unsigned x = 0; x < width; ++x) sum[x][0] += w * float(line[x][0]);
                    weight += share;
                }
                if (rowEdge(row + 1) > high) break;
                room = emit();
                if (!room) break;
                low = end;
            }
        }
        while (room && row < capacity) room = emit(); // The rows below (and a last part-covered one).
        return;
    }
    int16_t (*decoded[2])[3] = {scratch.lines[0], scratch.lines[1]};
    int held[2] = {-1, -1}; // The field lines in `decoded`.
    const auto lineData = [&](unsigned k) -> int16_t (*)[3] {
        for (unsigned s = 0; s < 2; ++s)
            if (held[s] == int(k)) return decoded[s];
        const unsigned s = held[0] < held[1] ? 0 : 1; // The older one: the lines come in order.
        decode(k, decoded[s]);
        held[s] = int(k);
        return decoded[s];
    };
    for (unsigned row = 0; row < capacity; ++row) {
        uint8_t *out = history.append(key, width, capacity);
        if (!out) break;
        double p = (rowEdge(row) + rowEdge(row + 1)) / 2;
        if (p < -.5 || p > double(shown) - .5) { std::memset(out, blank, width); continue; }
        p = std::clamp(p, 0.0, double(shown - 1));
        const unsigned k0 = unsigned(p), k1 = std::min(k0 + 1, shown - 1);
        const float t = float(p - k0);
        const int16_t(*a)[3] = lineData(k0);
        const int16_t(*b)[3] = k1 == k0 ? a : lineData(k1);
        draw(out, row, [&](unsigned x, float &y, float &u, float &v) {
            y = (float(a[x][0]) + t * float(b[x][0] - a[x][0])) * Unit;
            u = float(a[x][1] + b[x][1]) * (.5F * Unit);
            v = float(a[x][2] + b[x][2]) * (.5F * Unit);
        });
    }
}
// Slices of one record, drawn together: the rows from the top down, a row per slice (a video field's lines
// every `step` lines so a field fits the plot), each column the mean of its samples.
void Model::projectSlices(const scope::FrameView &frame, unsigned c) {
    const auto mode = options_.mapRows();
    if (mode == MapRows::Pal || mode == MapRows::Ntsc) { projectVideo(frame, c); return; }
    const double rate = metadata_.samplesPerSecond.value(), length = mapRowSeconds() * rate;
    const uint32_t samples = metadata_.samples;
    if (!(rate > 0) || !(length >= 2) || samples < 2 || length > double(samples)) return;
    const bool align = options_.mapAlign();
    auto history = waterfall();
    const unsigned width = viewport_.width, capacity = WaterfallHistory::rows(viewport_.height);
    const WaterfallHistory::Key key{metadata_.timestampUs, metadata_.sequence,
                                    (c + 1) | unsigned(mode) << 4 | unsigned(align) << 7, length};
    if (!width || !history.wants(key, width, capacity)) return;
    history.clear(); // A new picture: every row is this record's.
    const auto zero = [&](unsigned channel) { return int32_t(std::lround(metadata_.channels[channel].zeroCode * 256)); };
    const int32_t zeroQ8 = zero(c);
    const unsigned step = 1;
    // Alignment: the trigger channel's crossings of the trigger level, on the trigger's edge, armed past a
    // two-code hysteresis.
    const unsigned t = unsigned(triggerChannel_);
    const bool aligned = align && t < 2 && metadata_.channels[t].enabled;
    const int32_t level = int32_t(triggerLevel_ * 256), zeroT = aligned ? zero(t) : 0, hysteresis = 512;
    const bool rising = !metadata_.triggerEdge.known || metadata_.triggerEdge.rising;
    const auto crossing = [&](uint32_t from, uint32_t to, uint32_t &found) {
        if (!aligned || from >= samples) return false;
        auto cursor = frame.cursor(scope::Channel(t), from);
        bool armed = false;
        int16_t code;
        for (uint32_t i = from; i < to && cursor.next(code); ++i) {
            const int32_t v = int32_t(code) * 256 - zeroT;
            if (rising ? v < level - hysteresis : v > level + hysteresis) armed = true;
            else if (armed && (rising ? v >= level : v <= level)) { found = i; return true; }
        }
        return false;
    };
    const double first = std::max(0.0, double(Viewport::floorSample(viewport_.startQ16)));
    double start = first;
    uint32_t found = 0;
    if (crossing(uint32_t(first), uint32_t(std::min(double(samples), first + 2 * length)), found)) start = found;
    const auto &axis = axes_[c];
    const float bottom = float(viewport_.height - 1);
    for (unsigned row = 0; start + length <= double(samples); ++row) {
        if (row && row >= history.height()) break;
        uint8_t *out = history.append(key, width, capacity);
        if (!out) break;
        const uint32_t begin = uint32_t(start);
        auto cursor = frame.cursor(scope::Channel(c), begin);
        uint32_t index = begin;
        int32_t last = 0;
        bool any = false;
        int16_t code;
        for (unsigned x = 0; x < width; ++x) {
            const uint32_t f = begin + uint32_t(double(x) * length / width);
            uint32_t l = begin + uint32_t(double(x + 1) * length / width);
            if (l <= f) l = f + 1;
            while (index < f && cursor.next(code)) { last = int32_t(code) * 256 - zeroQ8; any = true; ++index; }
            int64_t sum = 0;
            uint32_t n = 0;
            while (index < l && cursor.next(code)) { last = int32_t(code) * 256 - zeroQ8; any = true; sum += last; ++n; ++index; }
            const int32_t value = n ? int32_t(sum / int64_t(n)) : last;
            out[x] = any && bottom > 0 ? WaterfallHistory::level(1 - float(axis.pixel(value)) / bottom) : 0;
        }
        // The next slice: `step` lines on, at the first crossing from just before there when aligned (a
        // video line's sync; for a faster signal, the first period that does not overlap this slice much).
        const double next = start + step * length;
        if (crossing(uint32_t(next - length / 8), uint32_t(std::min(double(samples), next + length / 2)), found)) start = found;
        else start = next;
    }
}
void Model::projectMap(const scope::FrameView &frame) {
    // One row a record: the shown record's into an empty Map, a new record's after it. Each column's
    // level is where the trace stands in it, between its extremes, as a height of the plot from the
    // bottom (0) to the top (1): the colours follow the trace's own position and scale.
    const unsigned c = mapChannel();
    if (c > 1) return;
    if (options_.mapSlices()) { projectSlices(frame, c); return; }
    auto history = waterfall();
    const WaterfallHistory::Key key{metadata_.timestampUs, metadata_.sequence, c + 1, double(viewport_.spanQ16)};
    const unsigned rows = WaterfallHistory::rows(viewport_.height);
    uint8_t *row = nullptr;
    if (!history.wants(key, viewport_.width, rows) || !(row = history.append(key, viewport_.width, rows))) return;
    const auto &trace = storage_.traces[c];
    const float bottom = float(viewport_.height - 1);
    for (unsigned x = 0; x < viewport_.width; ++x) {
        const Column &column = trace.columns[x];
        int low = Missing, high = Missing;
        for (const int16_t y : {column.first, column.a, column.b, column.last}) {
            if (y == Missing) continue;
            low = low == Missing ? y : std::min<int>(low, y);
            high = high == Missing ? y : std::max<int>(high, y);
        }
        row[x] = low == Missing || bottom <= 0 ? 0 : WaterfallHistory::level(1 - (float(low + high) / 2) / bottom);
    }
}
bool Model::agePersistence(uint32_t now) {
    if (options_.mode == Mode::Eye) return !held_ && eye().age(now, options_.eye().history);
    auto &p = storage_.persistence;
    bool changed = p.advance(now, options_.persistenceMs);
    if (!held_) {
        for (unsigned c = 0; c < 2; ++c)
            if (options_.channels[c].hasDensityDuration() && p.graded(c) && p.hasPixels(c))
                changed |= p.advanceDensity(c, now, options_.densityHistoryMs(c));
    }
    return changed;
}
void Model::prepareSingle() {
    resetAdaptive();
    if (storage_.persistence.phosphor()) dirty_ = true;
    for (unsigned c = 0; c < 2; ++c) storage_.persistence.clearPhosphor(c);
}
void Model::hold(bool held, uint32_t now) {
    if (held && !held_) heldAt_ = now;
    if (!held && held_) {
        auto &plane = storage_.persistence;
        plane.delayDensity(now - heldAt_);
        // Keep the frozen image until RUN delivers its first new record.
        for (unsigned c = 0; c < 2; ++c) if (plane.phosphor(c)) plane.restartDensityClock(c);
    }
    held_ = held;
}
void Model::trigger(scope::Channel channel, double codes) {
    if (unsigned(channel) < 2 && std::isfinite(codes) && std::abs(codes) < 32768) {
        triggerChannel_ = channel;
        triggerLevel_ = codes;
    }
}
bool Model::followSensitivity(const scope::FrameMetadata &next) {
    if (!valid_ || !metadata_.followSensitivity(next)) return false;
    if (options_.showsMath()) {
        clearHistory();
        dirty_ = true;
    }
    return true;
}
bool Model::previewWindow() {
    if (!dirty_ || !windowFollows()) return false;
    // The crossing found in the samples stays the trigger's place in every window of this record. An
    // aggregating window does not use it; keep it there for the next one that does.
    const uint16_t phase = viewport_.phaseQ16;
    Viewport next;
    if (!next.calculate(metadata_, options_, viewport_.width, viewport_.height, phase)) return false;
    next.phaseQ16 = phase;
    if (next == viewport_) return false;
    viewport_ = next;
    const int x = viewport_.positionX(triggerPosition());
    triggerX_ = int16_t(triggerX_ + x - projectedTriggerX_); // A previewed pretrigger moves along.
    projectedTriggerX_ = int16_t(x);
    return true;
}
Axis Model::shownAxis(unsigned channel) const {
    Axis axis = axes_[channel];
    if (dirty_ && windowFollows() &&
        !axis.configure(metadata_.channels[channel], options_.channels[channel], viewport_.height, projectedDivisions_))
        axis = axes_[channel];
    axis.origin = int16_t(axes_[channel].origin + positionOffsets_[channel]);
    return axis;
}
bool Model::previewPositions(const scope::FrameMetadata *next, const scope::TriggerSettings *trigger) {
    const bool time = options_.timeView();
    // Repeated edits can rearm capture faster than a record completes. Move only the
    // marker and guide until a matching record supplies their actual position.
    int x = projectedTriggerX_;
    if (windowFollows() && next && trigger && !held_ && metadata_.pretriggerKnown) {
        const uint32_t point = pretriggerPoint(metadata_, *trigger);
        if (point != metadata_.pretrigger) x = viewport_.pretriggerX(metadata_, options_, point);
    }
    bool changed = x != triggerX_;
    triggerX_ = int16_t(x);
    for (unsigned c = 0; c < 2; ++c) {
        int16_t offset = 0;
        if (valid_ && time && next) {
            const auto &shown = metadata_.channels[c];
            const auto &target = next->channels[c];
            if (shown.enabled && target.enabled && shown.calibrated && target.calibrated &&
                shown.calibrationCrc == target.calibrationCrc && shown.coupling == target.coupling &&
                (Axis::held(shown, options_.channels[c]) || shown.voltsPerCode == target.voltsPerCode) &&
                !DisplayScale::voltsPending(metadata_, options_, *next, c)) { // On show at the next V/div.
                const int position = Axis::base(target) + options_.channels[c].positionPermille - 500;
                offset = Axis::positionOrigin(position, viewport_.height, projectedDivisions_) - axes_[c].origin;
            }
        }
        changed |= offset != positionOffsets_[c];
        positionOffsets_[c] = offset;
    }
    return changed;
}
bool Model::previewTrigger(const scope::FrameMetadata *next, const scope::TriggerSettings *trigger, unsigned width, unsigned height) {
    if (valid_) return false;
    const bool before = triggerAwaited_;
    const int x = triggerX_, y = triggerY();
    const unsigned source = unsigned(triggerChannel_);
    Viewport window;
    triggerAwaited_ = next && trigger && showsTrigger(*next) && window.calculate(*next, options_, width, height) &&
                      axes_[source].configure(next->channels[source], options_.channels[source], height,
                                              PlotFrame::verticalDivisions(options_.usesSquareGrid()));
    if (!triggerAwaited_) return before;
    triggerX_ = int16_t(window.pretriggerX(*next, options_, pretriggerPoint(*next, *trigger)));
    return !before || triggerX_ != x || triggerY() != y;
}
bool Model::showsTrigger(const scope::FrameMetadata &m) const {
    const unsigned source = unsigned(triggerChannel_);
    return options_.showTrigger && options_.timeView() && !m.rolling && m.channels[source].enabled && options_.channels[source].visible;
}
bool Model::triggerMarkersVisible() const { return valid_ ? showsTrigger(metadata_) : triggerAwaited_; }
bool Model::triggerFocus(bool focused) {
    if (triggerFocus_ == focused) return false;
    triggerFocus_ = focused;
    return options_.triggerLinesOnFocus && triggerMarkersVisible();
}
bool Model::cursorLines(const CursorOptions &cursors) {
    auto candidate = options_;
    candidate.cursors = cursors;
    if (!candidate.valid()) return false;
    options_.cursors = cursors;
    return true;
}
bool Model::captureReference(unsigned channel) {
    if (!valid_ || (options_.mode != Mode::Time && options_.mode != Mode::SpectrumOverlay) || channel > 1 || !storage_.traces[channel].enabled)
        return false;
    storage_.reference = storage_.traces[channel];
    referenceOffset_ = positionOffset(channel);
    reference_ = true;
    return true;
}
} // namespace openosc::plot
