#pragma once
#include "openosc/ui/scope/options.hpp"
#include <cstddef>
#include <cstdint>

namespace openosc::plot {
// Scope QC check (docs/SCOPE_QC_CHECK.md): a mask test on screen columns. The mask is a band around a
// reference trace (the REF trace: taken from the channel, kept, or read from a saved CSV), widened by
// the vertical tolerance up and down and by the horizontal one left and right; every new capture of the
// channel passes while each of its columns stays inside, else it fails. All in the plot's pixels, as
// drawn (a trace's rows plus its position offset), so the band follows what is seen.
struct ScopeQcSettings {
    enum class Source : uint8_t { Capture, Reference, File };      // The channel now, the REF trace, a CSV.
    enum class Tolerance : uint8_t { Divisions, Percent, Values }; // In divisions, % of the reference, volts and time.
    static constexpr unsigned SourceCount = 3, ToleranceCount = 3;
    // Divisions: tenths of a division, up/down and left/right; Percent: of the reference's height
    // (up/down) and of the screen's width (left/right); Values: millivolts and nanoseconds (1-2-5).
    static constexpr uint16_t DivisionTenthsV[] = {1, 2, 3, 5, 10}, DivisionTenthsH[] = {0, 1, 2, 5, 10};
    static constexpr uint16_t PercentV[] = {1, 2, 5, 10, 20}, PercentH[] = {0, 1, 2, 5, 10};
    static constexpr unsigned Choices = 5;
    static constexpr uint32_t MinimumMillivolts = 1, MaximumMillivolts = 50000, MaximumNanoseconds = 1000000000u;
    // Save failing captures: off, the record as CSV.GZ or RAW.GZ (Analyze > Save waveform), or the screen as PNG.
    enum class Save : uint8_t { Off, CsvGz, RawGz, Screenshot };
    static constexpr unsigned SaveCount = 4;
    // Not hundreds of files: at most SaveMost[saveMost] a check (0: no limit), at least SaveGapSeconds
    // [saveGap] apart, or (saveWorst) one file a check, replaced by a capture further outside the band.
    static constexpr uint16_t SaveMost[] = {1, 5, 10, 25, 50, 0}, SaveGapSeconds[] = {0, 10, 60, 300};
    static constexpr unsigned SaveMostCount = 6, SaveGapCount = 4;
    // Check every: each new capture (0), or the first new capture after each tick of that many seconds.
    static constexpr uint16_t EverySeconds[] = {0, 1, 2, 5, 10, 15, 20, 30, 60, 120, 300, 600};
    static constexpr unsigned EveryCount = 12;
    // No signal: no new capture for the interval plus two screens plus 2 s (the trigger never came):
    // not looked for, counted, or counted as a FAIL too.
    enum class NoSignal : uint8_t { Off, Count, Fail };
    static constexpr unsigned NoSignalCount = 3;
    // End after: never, a time, or a number of checks (the check then ends as REL would end it). With Check
    // every N s a time shorter than two intervals is not offered (stopAllowed), and Time between saves only
    // offers gaps longer than the interval (gapAllowed): the checks are already that far apart.
    // Kept in settings by value (scope_qc.json end_after_s / end_after_checks), so the list can grow.
    static constexpr uint32_t StopSeconds[] = {0, 60, 120, 300, 600, 900, 1800, 3600, 7200, 10800, 14400, 28800, 86400,
                                               0, 0, 0, 0, 0, 0};
    static constexpr uint16_t StopChecks[] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 10, 50, 100, 500, 1000, 10000};
    static constexpr unsigned StopCount = 19;
    // The index of a time or a number of checks in the list (0, never, for one not in it).
    static uint8_t stopIndex(uint32_t seconds, uint32_t checks) {
        for (unsigned k = 1; k < StopCount; ++k)
            if ((seconds && StopSeconds[k] == seconds) || (checks && StopChecks[k] == checks)) return uint8_t(k);
        return 0;
    }
    uint8_t channel = 0;
    Source source = Source::Capture;
    Tolerance tolerance = Tolerance::Divisions;
    uint8_t divisionV = 1, divisionH = 1, percentV = 2, percentH = 1; // Indices into the tables above.
    uint32_t millivolts = 100, nanoseconds = 0;
    Save save = Save::Off;
    uint8_t saveMost = 1, saveGap = 1; // 5 files, 10 s apart.
    bool saveWorst = false;
    bool stop = false, log = false, highlight = true;
    uint8_t every = 0, stopAfter = 0;    // Indices into EverySeconds and StopSeconds / StopChecks.
    NoSignal noSignal = NoSignal::Off;
    bool logPasses = true;               // Check every N s with Log to CSV: PASS rows too, with their margin.
    uint32_t everySeconds() const { return EverySeconds[every % EveryCount]; }
    uint32_t everyMs() const { return everySeconds() * 1000; }
    bool stopAllowed(unsigned k) const {
        return k < StopCount && (!k || StopChecks[k] || !every || StopSeconds[k] >= 2 * everySeconds());
    }
    bool gapAllowed(unsigned k) const { return k < SaveGapCount && (!SaveGapSeconds[k] || SaveGapSeconds[k] > everySeconds()); }
    // A choice the interval made pointless goes back to Off (a new interval, a settings file).
    void normalize() {
        if (!stopAllowed(stopAfter)) stopAfter = 0;
        if (!gapAllowed(saveGap)) saveGap = 0;
    }
    uint32_t stopSeconds() const { return stopAllowed(stopAfter) ? StopSeconds[stopAfter] : 0; }
    uint32_t stopChecks() const { return stopAllowed(stopAfter) ? StopChecks[stopAfter] : 0; }
    bool valid() const {
        return channel < 2 && unsigned(source) < SourceCount && unsigned(tolerance) < ToleranceCount && divisionV < Choices &&
               divisionH < Choices && percentV < Choices && percentH < Choices && millivolts >= MinimumMillivolts &&
               millivolts <= MaximumMillivolts && nanoseconds <= MaximumNanoseconds && unsigned(save) < SaveCount && saveMost < SaveMostCount &&
               saveGap < SaveGapCount && every < EveryCount && stopAfter < StopCount && unsigned(noSignal) < NoSignalCount;
    }
    // The next step from `value` (direction > 0 up); values off the sequence go to the next one. 1-2-5,
    // or with `all` (Settings > V/div steps: All, as the V/div keys) also 2.5 and 4 of each decade where
    // they are whole units. Time also has 0 below 1 ns.
    static uint32_t step125(uint32_t value, int direction, uint32_t minimum, uint32_t maximum, bool all = false);
};
// How the plot shows a time and a volt now: for the tolerance in values and a CSV reference.
struct MaskGeometry {
    unsigned width = 0, height = 0, divisions = 8; // The plot, and its vertical divisions.
    double secondsPerColumn = 0, voltsPerRow = 0;  // 0: unknown (no frame, uncalibrated).
    int triggerX = 0, zeroRow = 0;                 // The trigger's column, the channel's 0 V row (as drawn).
};
// The band's half widths in pixels for `settings` on `geometry`, the reference `span` rows high; false
// when they cannot be known (Values with no calibrated scale or time).
bool maskTolerance(const ScopeQcSettings &settings, const MaskGeometry &geometry, int span, int &rows, int &columns);

class MaskTest {
public:
    static constexpr int16_t None = Missing; // A column with no reference: nothing to check there.
    struct Result {
        bool checked = false, pass = true;
        uint16_t outside = 0;  // Columns outside the band.
        int16_t first = None;  // The first of them.
        int16_t margin = None; // Rows from the trace to the band's nearest edge where it came closest (0: outside).
    };
    // The band around `reference` (its rows plus `offset`), `rows` up and down and `columns` left and
    // right; false (no band) when the reference has no column.
    bool build(const Trace &reference, int offset, unsigned width, int rows, int columns);
    void clear() { built_ = false; marks(false); }
    bool built() const { return built_; }
    unsigned width() const { return width_; }
    // The reference's height in rows (its lowest to highest point), for the tolerance in percent.
    static int span(const Trace &reference, unsigned width);
    // `trace` (its rows plus `offset`) against the band; the columns outside are marked (marked()).
    Result check(const Trace &trace, int offset, unsigned width);
    int16_t low(unsigned x) const { return x < width_ ? low_[x] : None; }   // The band's top row (smaller y).
    int16_t high(unsigned x) const { return x < width_ ? high_[x] : None; } // Its bottom row.
    bool marked(unsigned x) const { return x < width_ && (marks_[x >> 3] >> (x & 7) & 1); }
    void marks(bool keep) { if (!keep) for (auto &m : marks_) m = 0; }

private:
    int16_t low_[MaximumWidth]{}, high_[MaximumWidth]{};
    uint8_t marks_[MaximumWidth / 8]{};
    uint16_t width_ = 0;
    bool built_ = false;
};
// A saved CSV (# OpenOSC CSV 1: its sample rate and trigger index, then index,time,codes,volts rows)
// drawn as the plot would draw it now: each sample's time from the trigger to a column, its volts to a
// row. feedLine() takes one line at a time (without its end), finish() fills the trace.
class CsvReference {
public:
    void begin(unsigned channel, const MaskGeometry &geometry);
    void feedLine(const char *line, size_t length);
    // The trace (enabled, its zero row); false when no point of the channel fell on the screen, or the
    // file was not an OpenOSC scope CSV, or it had no volts (uncalibrated).
    bool finish(Trace &trace);
    bool header() const { return header_; }
    uint32_t points() const { return points_; }
    enum class Issue : uint8_t { None, NotScopeCsv, NoVolts, OffScreen };
    Issue issue() const { return issue_; }

private:
    MaskGeometry geometry_;
    Column columns_[MaximumWidth];
    double rate_ = 0;
    uint32_t trigger_ = 0, points_ = 0, onScreen_ = 0, rows_ = 0;
    unsigned channel_ = 0;
    bool header_ = false, rateKnown_ = false;
    Issue issue_ = Issue::None;
};
} // namespace openosc::plot
