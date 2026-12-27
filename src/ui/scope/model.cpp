#include "openosc/ui/scope/model.hpp"
#include "openosc/ui/scope/display_scale.hpp"
#include "openosc/ui/scope/trigger_phase.hpp"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstring>
#include <optional>

namespace openosc::plot {
void Model::reset() {
    triggerFocus_ = false;
    valid_ = false;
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
    valid_ = false;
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
// A composite video signal's field, as a monochrome television draws it (docs/SCOPE_MAP.md). Pass 1
// finds the sync tip and the peak; pass 2 the syncs: the line period (the mean of the intervals near the
// standard's), the black level (the back porch) and the first line after a vertical sync; pass 3 draws
// each line's active part from its own sync edge, black level black and the peak white, so the picture
// stands straight whatever the source's line period. The field fills the rows: lines are skipped or
// repeated to fit.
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
    if (!width || (history.count() && last.timestampUs == metadata_.timestampUs && last.sequence == metadata_.sequence &&
                   (last.bins & 0xffU) == tag && history.width() == width))
        return; // This record's picture is drawn.
    const int32_t zeroQ8 = int32_t(std::lround(metadata_.channels[c].zeroCode * 256));
    int16_t code;
    // Pass 1: the sync tip and the peak, as the 0.1 % and 99.9 % points of the codes (every 7th sample:
    // ample for levels that last microseconds): a glitch at the ADC's limit does not stretch the scale.
    int32_t low = INT32_MAX, high = INT32_MIN;
    {
        uint32_t counts[256] = {};
        uint32_t n = 0;
        for (uint32_t i = 0; i < samples; i += 7)
            if (frame.signedCode(scope::Channel(c), i, code)) { ++counts[uint8_t(int16_t(std::clamp<int>(code, -128, 127) + 128))]; ++n; }
        const uint32_t tail = n / 1000;
        uint32_t below = 0, above = 0;
        for (int k = 0; k < 256 && low == INT32_MAX; ++k)
            if ((below += counts[k]) > tail) low = (k - 128) * 256 - zeroQ8;
        for (int k = 255; k >= 0 && high == INT32_MIN; --k)
            if ((above += counts[k]) > tail) high = (k - 128) * 256 - zeroQ8;
        if (low == INT32_MAX || high == INT32_MIN) return;
    }
    // Interlaced: the other field's rows of the picture drawn last can stay (woven in) when it is this view's,
    // whole and as wide (a row not woven is drawn again).
    const bool keepable = history.count() == capacity && history.width() == width && (last.bins & 0x7fU) == tag;
    const uint32_t lastColour = last.bins & 0x80U; // The kept rows' colour or grey.
    if (keepable) history.rewind();
    else history.clear();
    if (high - low < 4 * 256) { history.clear(); return; } // No signal: an empty Map.
    SyncScanner scan;
    scan.fall = low + (high - low) * 15 / 100;
    scan.rise = low + (high - low) * 20 / 100; // Black sits near 30 %: a white picture brings it down to 24 %.
    scan.minimum = std::max<uint32_t>(1, uint32_t(rate * 1.2e-6)); // Syncs last 2.3 us or more.
    // Pass 1b: the line period, the middle one of the sync edges' spacings over the record's first 4 ms:
    // 64 or 63.6 us (15 kHz: PAL, SECAM, NTSC and their 240p/288p), 32 or 31.8 us (31 kHz: 576p, 480p).
    double nominal = rate * (system == VideoSystem::Ntsc ? 1.0 / 15734.264 : 64e-6);
    {
        uint32_t gaps[96];
        unsigned n = 0;
        SyncScanner s = scan;
        uint32_t prior = UINT32_MAX;
        const uint32_t end = std::min<uint32_t>(samples, uint32_t(rate * 4e-3));
        auto cursor = frame.cursor(scope::Channel(c), 0);
        for (uint32_t i = 0; i < end && n < 96 && cursor.next(code); ++i)
            if (s.feed(i, int32_t(code) * 256 - zeroQ8) == SyncScanner::Edge) {
                if (prior != UINT32_MAX && double(s.edge - prior) > rate * 20e-6 && double(s.edge - prior) < rate * 80e-6) gaps[n++] = s.edge - prior;
                prior = s.edge;
            }
        if (n >= 8) {
            std::nth_element(gaps, gaps + n / 2, gaps + n);
            nominal = gaps[n / 2];
        }
    }
    const bool fast = nominal < rate * 45e-6; // 31 kHz lines: a progressive frame of 525 or 625 lines.
    if (double(samples) < 3 * nominal) return;
    // Pass 2: the syncs.
    const uint32_t narrow = uint32_t(nominal * .15), broad = uint32_t(nominal * .25);
    const uint32_t porchFrom = uint32_t(nominal * .095), porchTo = uint32_t(nominal * .14);
    double intervals = 0;
    uint32_t intervalCount = 0, previous = UINT32_MAX, first = UINT32_MAX, blackCount = 0;
    int64_t blackSum = 0;
    uint32_t porchStart = UINT32_MAX, porchEnd = 0;
    // The field's start, found in the same pass: the first sync edge a whole line after the previous one,
    // after a pulse that was not broad, that follows a vertical sync (half-line equalizing pulses and
    // 31 kHz broad pulses a line apart are skipped). vsyncAt: the vertical sync's first broad pulse; nextVsync: the
    // next field's, when the record holds it (the field's length in lines).
    uint32_t fieldStart = UINT32_MAX, vsyncAt = UINT32_MAX, nextVsync = UINT32_MAX;
    bool vertical = false, broadBefore = false; // broadBefore: the pulse before this edge was broad.
    {
        SyncScanner s = scan;
        auto cursor = frame.cursor(scope::Channel(c), 0);
        for (uint32_t i = 0; i < samples && cursor.next(code); ++i) {
            const int32_t v = int32_t(code) * 256 - zeroQ8;
            if (i >= porchStart && i < porchEnd) { blackSum += v; ++blackCount; }
            switch (s.feed(i, v)) {
            case SyncScanner::Edge:
                if (previous != UINT32_MAX) {
                    const double gap = double(s.edge - previous);
                    if (gap > nominal * .85 && gap < nominal * 1.15) { intervals += gap; ++intervalCount; }
                    if (vertical && !broadBefore && gap > nominal * .85) { // The first line after it.
                        if (fieldStart == UINT32_MAX) fieldStart = s.edge;
                        vertical = false;
                    }
                }
                previous = s.edge;
                break;
            case SyncScanner::End: // A line sync: its back porch gives the black level.
                broadBefore = i - s.edge >= broad;
                if (broadBefore && !vertical) { // A vertical sync's first broad pulse.
                    vertical = true;
                    if (vsyncAt == UINT32_MAX) vsyncAt = s.edge;
                    else if (nextVsync == UINT32_MAX) nextVsync = s.edge;
                }
                if (i - s.edge <= narrow) {
                    if (first == UINT32_MAX) first = s.edge;
                    porchStart = s.edge + porchFrom;
                    porchEnd = s.edge + porchTo;
                }
                break;
            default: break;
            }
        }
    }
    const double period = intervalCount >= 8 ? intervals / intervalCount : nominal;
    const bool locked = intervalCount >= 8;
    const int32_t black = blackCount ? int32_t(blackSum / int64_t(blackCount)) : scan.rise;
    const float span = float(std::max<int32_t>(high - black, 256));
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
    // Pass 2b: where the field starts: the first line sync, a whole period after the previous edge, that
    // follows a vertical sync's broad pulses; else the first line edge (or the record's start).
    const unsigned field = fast ? (pal ? 625 : 525) : pal ? 312 : 262;
    const bool vsync = locked && fieldStart != UINT32_MAX;
    uint32_t start = vsync ? fieldStart : first == UINT32_MAX ? 0 : first;
    // The field's lines: those after its start, then, when the record ends before the field does, its
    // last lines from before the vertical sync (the previous field's, the same picture for a still
    // image), from the sync edge nearest where they begin.
    const double lines = std::floor((double(samples) - start) / period) - 1;
    if (lines < 1) return;
    const unsigned after = unsigned(std::min<double>(lines, field));
    unsigned before = 0;
    uint32_t second = 0;
    if (vsync && after < field && first != UINT32_MAX && start > first) {
        before = unsigned(std::min<double>(field - after, std::floor((double(start) - first) / period)));
        const double estimate = double(start) - double(before) * period;
        second = uint32_t(std::max(0.0, estimate));
        SyncScanner s = scan;
        const uint32_t from = uint32_t(std::max(0.0, estimate - period / 4)), to = uint32_t(estimate + period / 4);
        auto cursor = frame.cursor(scope::Channel(c), from);
        for (uint32_t i = from; i < to && cursor.next(code); ++i)
            if (s.feed(i, int32_t(code) * 256 - zeroQ8) == SyncScanner::Edge && s.edge > from) { second = s.edge; break; }
    }
    const unsigned shown = after + before;
    // Interlaced (docs/SCOPE_MAP.md): the field's first line lies `h` half-lines after its vertical sync's
    // start, one half-line apart for the two fields of a picture. Rows sample the picture's 2 x field lines
    // from the first field's origin; a row whose picture line is this field's draws it, the others keep
    // the other field's (woven) while both fields come, else this field's nearest line.
    // The scan: set, or Auto: interlaced when a field lasts a whole number of lines and a half (from two
    // vertical syncs), or when fields of both half-lines came in the last 8 records; 31 kHz progressive.
    int half = 0;
    bool weave = false, both = false, parityKnown = false;
    unsigned parity = 0;
    if (!fast && vsync && vsyncAt != UINT32_MAX && fieldStart > vsyncAt) {
        const long h = std::lround(2.0 * double(fieldStart - vsyncAt) / period);
        if (videoOrigin_ == INT32_MIN || std::labs(h - long(videoOrigin_)) > 2) videoOrigin_ = int32_t(h);
        half = int(h - long(videoOrigin_));
        parity = unsigned(half) & 1U;
        parityKnown = true;
        videoSince_[parity] = 0;
        if (videoSince_[parity ^ 1U] < 255) ++videoSince_[parity ^ 1U];
        both = videoSince_[parity ^ 1U] < 8;
    }
    bool detected = both;
    if (fieldLines > 0) detected = std::fabs(fieldLines - std::floor(fieldLines) - .5) < .25;
    if (fast) detected = false;
    const bool interlaced = !fast && parityKnown &&
                            (scanSetting == VideoScan::Auto ? detected : scanSetting == VideoScan::Interlaced);
    weave = interlaced && keepable && both;
    // Pass 3: the lines, each from its own sync edge (or at the period when a sync is missing).
    // Colour (docs/SCOPE_MAP.md): the carrier needs four samples a cycle or more.
    constexpr double Pi = 3.14159265358979323846;
    const double carrier = pal ? 4433618.75 : 3579545.45, omega = 2 * Pi * carrier / rate;
    const bool colour = options_.mapColour() && !fast && rate >= 4 * carrier && rate <= 160e6;
    // The mean, and twice the means of the samples times the carrier's sine and cosine (its components),
    // over `count` samples from `first`: the phase is the record's, the same for every line. Weighted by a
    // Hann window two carrier cycles long, whose first null falls on the carrier: no carrier ripple in
    // the brightness.
    const auto demodulate = [&](double first, unsigned count, float &mean, std::complex<float> &component) {
        const uint32_t i0 = uint32_t(std::max(0.0, first));
        if (i0 >= samples) { mean = float(black); component = 0; return; }
        count = std::min<uint32_t>(count, samples - i0);
        const double phase = std::fmod(double(i0) * omega, 2 * Pi);
        float sine = float(std::sin(phase)), cosine = float(std::cos(phase));
        const float ds = float(std::sin(omega)), dc = float(std::cos(omega));
        auto cursor = frame.cursor(scope::Channel(c), i0);
        float sum = 0, ss = 0, sc = 0, weights = 0, ws = 0, wc = 0;
        unsigned n = 0;
        const float step = float(Pi) / float(count), hs = std::sin(step), hc = std::cos(step);
        float h = std::sin(step / 2), g = std::cos(step / 2); // sin and cos of the window's angle, rotated.
        for (; n < count && cursor.next(code); ++n) {
            const float weight = h * h;
            const float nh = h * hc + g * hs;
            g = g * hc - h * hs;
            h = nh;
            const float v = float(int32_t(code) * 256 - zeroQ8) * weight;
            weights += weight;
            ws += weight * sine;
            wc += weight * cosine;
            sum += v;
            ss += v * sine;
            sc += v * cosine;
            const float next = sine * dc + cosine * ds;
            cosine = cosine * dc - sine * ds;
            sine = next;
        }
        if (!n || weights <= 0) { mean = float(black); component = 0; return; }
        mean = sum / weights;
        component = {2 * (ss - mean * ws) / weights, 2 * (sc - mean * wc) / weights}; // Without the mean's leak.
    };
    const double cycle = rate / carrier;
    const unsigned burstCount = unsigned(std::lround(7 * cycle));
    const double burstAt = (pal ? 5.9e-6 : 5.6e-6) * rate;
    const double from = period * (fast ? .135 : pal ? .165 : .15), length = period * (fast ? .975 : pal ? .97 : .975) - from; // The active picture.
    // The carrier's frequency around `count` samples from `first` (from its phase's turn between two
    // windows `gap` whole samples apart), and its size; SECAM's colour is a frequency (docs/SCOPE_MAP.md).
    const unsigned gap = std::max(2U, unsigned(std::lround(rate / carrier / 2)));
    const auto frequency = [&](double first, unsigned count, float &size) {
        float ignored;
        std::complex<float> a, b;
        const double at = std::floor(first - gap / 2.0);
        demodulate(at, count, ignored, a);
        demodulate(at + gap, count, ignored, b);
        size = std::abs(a) / span;
        return carrier + double(std::arg(b * std::conj(a))) * rate / (2 * Pi * gap);
    };
    // SECAM (625 lines only): the carriers in the back porches take turns, 4.250 MHz (Db) and 4.406 MHz
    // (Dr), from line to line; PAL's burst stays at 4.434. Ten lines from the field's start decide.
    constexpr double SecamDb = 4250000, SecamDr = 4406250, SecamMiddle = (SecamDb + SecamDr) / 2;
    bool secam = false;
    if (colour && pal) {
        unsigned turns = 0, carriers = 0;
        double previous = 0;
        for (unsigned k = 0; k < 10; ++k) {
            float size;
            const double f = frequency(double(start) + (k + 2) * period + burstAt, burstCount, size);
            const bool present = size > .02F && f > 4.05e6 && f < 4.6e6;
            carriers += present;
            if (k && present && previous && std::abs(f - previous) > 80e3) ++turns;
            previous = present ? f : 0;
        }
        secam = carriers >= 8 && turns >= 6;
    }
    const WaterfallHistory::Key key{metadata_.timestampUs, metadata_.sequence,
                                    tag | (colour ? 0x80U : 0) | shown << 8 | (secam ? 1U << 24 : 0) | (pal ? 0 : 1U << 25) |
                                        (scanSetting == VideoScan::Auto ? detected && !fast : interlaced) << 26 | unsigned(fast) << 27,
                                    period};
    // A line's brightness and carrier components at the columns' centres, from one run of the filter
    // (CarrierFilter) along its samples, column by column from the left, the carrier's phase the record's.
    // Two of them run side by side (this line and the previous one): no line buffers.
    const unsigned w1 = std::max(1U, std::min(CarrierFilter::MaximumBox, unsigned(std::floor(cycle)))),
                   w2 = std::max(1U, std::min(CarrierFilter::MaximumBox, unsigned(std::ceil(cycle))));
    const float ds = float(std::sin(omega)), dc = float(std::cos(omega));
    struct LineReader {
        CarrierFilter filter;
        scope::FrameView::Cursor cursor;
        double centre0, step;
        uint32_t n, samples;
        int32_t zero;
        float sine = 0, cosine = 1, ds, dc, blackLevel, out[3];
        bool live, fresh = false;
        LineReader(const scope::FrameView &frame, unsigned c, uint32_t first, double centre, double columnStep, uint32_t count,
                   int32_t zeroQ8, double omega, float s, float k, float blackValue)
            : cursor(frame.cursor(scope::Channel(c), std::min(first, count ? count - 1 : 0))), centre0(centre),
              step(columnStep), n(first), samples(count), zero(zeroQ8), ds(s), dc(k), blackLevel(blackValue),
              out{blackValue, 0, 0}, live(first < count) {
            const double phase = std::fmod(double(first) * omega, 2 * 3.14159265358979323846);
            sine = float(std::sin(phase));
            cosine = float(std::cos(phase));
        }
        // Column `x`'s values (columns asked from the left): read when the sample at its centre is in.
        void column(unsigned x, float (&values)[3]) {
            const uint32_t at = uint32_t(std::max(0.0, std::ceil(centre0 + x * step - .5)));
            int16_t code;
            while (live && n <= at) {
                if (n >= samples || !cursor.next(code)) { live = false; break; }
                filter.feed(float(int32_t(code) * 256 - zero), sine, cosine);
                const float next = sine * dc + cosine * ds;
                cosine = cosine * dc - sine * ds;
                sine = next;
                ++n;
                fresh = true;
            }
            if (n <= at) { values[0] = blackLevel; values[1] = values[2] = 0; return; } // Past the record.
            if (fresh) { filter.read(out); fresh = false; }
            for (unsigned k = 0; k < 3; ++k) values[k] = out[k];
        }
    };
    const auto makeReader = [&](std::optional<LineReader> &place, double lineAt) {
        const double step = length / width;
        const double centre = lineAt + from + .5 * step + CarrierFilter::delay(w1, w2);
        const uint32_t first = uint32_t(std::max(0.0, std::floor(centre) - (w1 + w2)));
        place.emplace(frame, c, first, centre, step, samples, zeroQ8, omega, ds, dc, float(black));
        place->filter.boxes(w1, w2);
        return &*place;
    };
    // SECAM's colour differences along a line: the frequency against the line's own carrier (Db
    // +-230 kHz a unit of D'b = 1.505 (B-Y), Dr +-280 kHz a unit of D'r = -1.902 (R-Y)), from the turn of
    // the carrier's phase from column to column, through the receiver's de-emphasis (85 and 255 kHz, the
    // transmitter's boost undone). `blue`: a Db line.
    struct SecamReader {
        LineReader *line;
        bool blue;
        double carrier, f0, deviation, scale, perTurn, b0, b1, a0, a1;
        float span;
        unsigned width;
        double x1 = 0, y1 = 0;
        float here[3] = {}, ahead[3] = {};
        // Column `x`'s colour difference and brightness.
        float column(unsigned x, float &luma) {
            if (!x) line->column(0, here);
            else for (unsigned k = 0; k < 3; ++k) here[k] = ahead[k];
            if (x + 1 < width) line->column(x + 1, ahead);
            const std::complex<float> a(here[1], here[2]), b(ahead[1], ahead[2]);
            const float amplitude = std::abs(a) / span;
            const double d = (carrier + double(std::arg(b * std::conj(a))) * perTurn - f0) / deviation;
            const double clipped = amplitude > .01F ? std::max(-1.5, std::min(1.5, d)) : 0;
            if (!x) x1 = y1 = clipped;
            const double y = (b0 * clipped + b1 * x1 - a1 * y1) / a0;
            x1 = clipped;
            y1 = y;
            luma = here[0];
            return float(y * scale);
        }
    };
    const auto secamReader = [&](LineReader *line, double lineAt) {
        float size;
        const bool blue = frequency(lineAt + burstAt, burstCount, size) < SecamMiddle;
        const double dt = length / width / rate, k = 2 / dt, e1 = 2 * Pi * 85e3, e2 = 2 * Pi * 255e3;
        SecamReader r{line, blue, carrier, blue ? SecamDb : SecamDr, blue ? 230e3 : 280e3, blue ? 1 / 1.505 : -1 / 1.902,
                      1 / (2 * Pi * dt), 1 + k / e2, 1 - k / e2, 1 + k / e1, 1 - k / e1, span, width};
        return r;
    };
    double lineStart = start;
    unsigned line = 0, drawn = UINT32_MAX;
    const uint8_t *previousRow = nullptr;
    unsigned base = 0; // The field line the current stretch of the record starts at.
    for (unsigned row = 0; row < capacity; ++row) {
        // The rows hold a whole field: a record shorter than one fills only the rows of its lines (the
        // rest stay black), so the picture keeps its shape instead of stretching.
        unsigned target = unsigned(uint64_t(row) * field / capacity);
        bool other = false; // The other field's row: kept when weaving.
        if (interlaced) {
            const long n = long(std::floor((row + .5) * 2.0 * field / capacity)) - half; // The picture line from this field's first.
            other = n & 1;
            target = unsigned(std::max(0L, (n - (other ? 1 : 0)) / 2));
        }
        uint8_t *out = history.append(key, width, capacity);
        if (!out) break;
        if (other && weave && lastColour == (colour ? 0x80U : 0)) continue; // The other field's line, drawn by its own record.
        if (target >= shown) { std::memset(out, 0, width); previousRow = nullptr; drawn = UINT32_MAX; continue; }
        if (target == drawn && previousRow) { std::memcpy(out, previousRow, width); previousRow = out; continue; }
        if (target >= after && base == 0 && before) { // The field's last lines: from before its start.
            base = after;
            lineStart = second;
            line = 0;
        }
        // Advance to line `target`: the first sync edge from 3/4 to 5/4 of a period on, or one period on.
        while (base + line < target) {
            const uint32_t earliest = uint32_t(lineStart + period * .75);
            const double latest = std::min(double(samples), lineStart + period * 1.25);
            double next = lineStart + period; // A missing sync: one period on.
            if (locked) {
                SyncScanner s = scan; // An edge counts only after the level was above the sync's.
                auto finder = frame.cursor(scope::Channel(c), earliest);
                for (uint32_t i = earliest; double(i) < latest && finder.next(code); ++i) {
                    const auto event = s.feed(i, int32_t(code) * 256 - zeroQ8);
                    if (event == SyncScanner::Edge) { next = s.edge; break; }
                }
            }
            lineStart = next;
            ++line;
        }
        drawn = target;
        const double begin = double(lineStart) + from;
        if (colour && secam) {
            // This line's colour difference and the previous line's other one (a SECAM receiver's delay
            // line), the brightness between both carriers' nulls.
            std::optional<LineReader> thisPlace, abovePlace;
            LineReader *thisLine = makeReader(thisPlace, double(lineStart)), *aboveLine = makeReader(abovePlace, double(lineStart) - period);
            SecamReader here = secamReader(thisLine, double(lineStart)), above = secamReader(aboveLine, double(lineStart) - period);
            for (unsigned x = 0; x < width; ++x) {
                float luma, ignored;
                const float d = here.column(x, luma), da = above.column(x, ignored);
                const float y = (luma - float(black)) / span;
                const float bY = here.blue ? d : above.blue ? da : 0;
                const float rY = !here.blue ? d : !above.blue ? da : 0;
                const float r = y + rY, b = y + bY, g = (y - .299F * r - .114F * b) / .587F;
                const auto channel = [](float value, unsigned top) {
                    return unsigned(std::lround(std::min(1.F, std::max(0.F, value)) * float(top)));
                };
                out[x] = uint8_t(channel(r, 7) << 5 | channel(g, 7) << 2 | channel(b, 3));
            }
            previousRow = out;
            continue;
        }
        if (colour) {
            // The bursts of this line and its neighbours. The carrier drifts against the scope's clock by
            // `drift` a line (the source's crystal is not the scope's): the neighbours' mean, moved to this
            // line, is where this burst would be without PAL's switch. A burst away from it by more than 20
            // degrees switches (PAL, normally 45 each way): the +U axis is halfway between the two, and
            // `s` says this line's V sign. Else the burst is on -U (NTSC, or a fixed burst). ACC scales
            // the colours by the burst's size.
            float ignored;
            std::complex<float> burst, earlier, later;
            demodulate(double(lineStart) + burstAt, burstCount, ignored, burst);
            demodulate(double(lineStart) - period + burstAt, burstCount, ignored, earlier);
            demodulate(double(lineStart) + period + burstAt, burstCount, ignored, later);
            const auto unit = [](std::complex<float> z) { const float a = std::abs(z); return a > 1e-9F ? z / a : z; };
            const float size = std::abs(burst) / span;
            const bool neighbours = std::abs(earlier) / span > .02F && std::abs(later) / span > .02F;
            const auto twice = neighbours ? unit(later * std::conj(earlier)) : std::complex<float>(1, 0);
            const std::complex<float> drift = unit(std::sqrt(twice)); // Its square root is one line's turn.
            const auto here = unit(burst), mid = unit(unit(earlier) * drift + unit(later) * std::conj(drift));
            const auto swing = here * std::conj(mid);
            const bool alternating = neighbours && std::abs(swing.imag()) > .342F; // sin 20 degrees
            std::complex<float> r = -(alternating ? unit(here + mid) : here);
            const bool decoded = size > .02F;
            if (!decoded) r = 1;
            const float s = alternating && (burst * std::conj(r)).imag() < 0 ? -1.F : 1.F;
            const float acc = std::min(4.F, std::max(.25F, .214F / std::max(size, 1e-3F)));
            const double turn = std::arg(drift), centreOfBurst = double(lineStart) + burstAt + burstCount / 2.0;
            // A PAL receiver's delay line: the colour is the mean of this line's and the previous one's
            // (its reference one line's drift earlier, its V sign the other), which cancels phase errors
            // and much of the false colour a sharp edge makes.
            std::optional<LineReader> thisPlace, abovePlace;
            LineReader *thisLine = makeReader(thisPlace, double(lineStart));
            LineReader *aboveLine = alternating ? makeReader(abovePlace, double(lineStart) - period) : nullptr;
            // The reference along the line, with the drift since the burst: turned a column at a time.
            const double step = length / width;
            const float ahead0 = float(turn * (begin + .5 * step - centreOfBurst) / period), aheadStep = float(turn * step / period);
            auto ref = r * std::complex<float>(std::cos(ahead0), std::sin(ahead0));
            const std::complex<float> refStep(std::cos(aheadStep), std::sin(aheadStep));
            for (unsigned x = 0; x < width; ++x, ref *= refStep) {
                float values[3], aboveValues[3] = {0, 0, 0};
                thisLine->column(x, values);
                if (aboveLine) aboveLine->column(x, aboveValues);
                const std::complex<float> z(values[1], values[2]), above(aboveValues[1], aboveValues[2]);
                const float y = (values[0] - float(black)) / span;
                const auto w = z * std::conj(ref) * (acc / span), wa = above * std::conj(ref * std::conj(drift)) * (acc / span);
                const float u = !decoded ? 0 : alternating ? (w.real() + wa.real()) / 2 : w.real();
                const float v = !decoded ? 0 : alternating ? s * (w.imag() - wa.imag()) / 2 : s * w.imag();
                const auto channel = [](float value, unsigned top) {
                    return unsigned(std::lround(std::min(1.F, std::max(0.F, value)) * float(top)));
                };
                out[x] = uint8_t(channel(y + 1.140F * v, 7) << 5 | channel(y - .395F * u - .581F * v, 7) << 2 |
                                 channel(y + 2.032F * u, 3));
            }
            previousRow = out;
            continue;
        }
        auto cursor = frame.cursor(scope::Channel(c), uint32_t(begin));
        uint32_t at = uint32_t(begin);
        int32_t value = black;
        for (unsigned x = 0; x < width; ++x) {
            const uint32_t f = uint32_t(begin + double(x) * length / width);
            uint32_t l = uint32_t(begin + double(x + 1) * length / width);
            if (l <= f) l = f + 1;
            while (at < f && cursor.next(code)) { value = int32_t(code) * 256 - zeroQ8; ++at; }
            int64_t sum = 0;
            uint32_t n = 0;
            while (at < l && at < samples && cursor.next(code)) { value = int32_t(code) * 256 - zeroQ8; sum += value; ++n; ++at; }
            if (n) value = int32_t(sum / int64_t(n));
            out[x] = WaterfallHistory::level(float(value - black) / span);
        }
        previousRow = out;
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
        const uint32_t point = (metadata_.samples - 1) * trigger->position / 1000;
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
bool Model::triggerMarkersVisible() const {
    const unsigned source = unsigned(triggerChannel_);
    return valid_ && options_.showTrigger && !metadata_.rolling && options_.mode != Mode::XY && options_.mode != Mode::Eye && !options_.spectrumOnly() &&
           metadata_.channels[source].enabled && options_.channels[source].visible;
}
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
