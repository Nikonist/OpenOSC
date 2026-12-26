#include "openosc/ui/scope/model.hpp"
#include "openosc/ui/scope/display_scale.hpp"
#include "openosc/ui/scope/trigger_phase.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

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
    } else if (options_.mode == Mode::Map && options.mode == Mode::Map) {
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
    const bool waterfallView = options_.mode == Mode::Waterfall || options_.mode == Mode::Map;
    const unsigned rowsChannel = options_.mode == Mode::Map ? unsigned(m.channels[0].enabled ? 0 : 1) : unsigned(options_.spectrum.channel);
    bool waterfallContext = context || m.layout != metadata_.layout;
    for (unsigned c = 0; c < 2; ++c) {
        const auto &a = m.channels[c];
        const auto &b = metadata_.channels[c];
        const bool channelContext = a.enabled != b.enabled || a.calibrated != b.calibrated ||
                a.millivoltsPerDivision != b.millivoltsPerDivision || a.probeNumerator != b.probeNumerator ||
                a.probeDenominator != b.probeDenominator || a.voltsPerCode != b.voltsPerCode ||
                a.zeroCode != b.zeroCode || a.analogPosition != b.analogPosition || a.coupling != b.coupling;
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
    if (success && options_.mode == Mode::Map) projectMap(frame);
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
        !options_.spectrumOnly() && options_.mode != Mode::Eye && options_.mode != Mode::Map) accumulate(now);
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
    for (unsigned c = 0; c < 2; ++c)
        if (storage_.traces[c].enabled) return c;
    return 2;
}
double Model::mapRowSeconds() const {
    const double rate = metadata_.samplesPerSecond.value();
    switch (options_.mapRows()) {
    case MapRows::Slices: // One division of the window: the time/div (and the zoom) set a row's length.
        return valid_ && rate > 0 ? double(viewport_.spanQ16) / 65536.0 / rate / PlotFrame::HorizontalDivisions : 0;
    case MapRows::Pal: return 64e-6;
    case MapRows::Ntsc: return 1.0 / 15734.264;
    default: return 0;
    }
}
// Slices of one record, drawn together: the rows from the top down, a row per slice (a video field's lines
// every `step` lines so a field fits the plot), each column the mean of its samples.
void Model::projectSlices(const scope::FrameView &frame, unsigned c) {
    const auto mode = options_.mapRows();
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
    unsigned step = 1;
    if (mode == MapRows::Pal || mode == MapRows::Ntsc) {
        const unsigned field = mode == MapRows::Pal ? 312 : 262;
        step = std::max(1U, (field + capacity - 1) / capacity);
    }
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
