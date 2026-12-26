#pragma once
#include "openosc/measurement/dmm/charge.hpp"
#include "openosc/measurement/dmm/current_loop.hpp"
#include "openosc/measurement/dmm/display_prefix.hpp"
#include "openosc/measurement/dmm/hold.hpp"
#include "openosc/measurement/dmm/result.hpp"
#include "openosc/measurement/dmm/relative.hpp"
#include "openosc/measurement/dmm/temperature.hpp"
#include <bitset>
#include <optional>
#include <cstddef>
#include <cstring>

namespace openosc::dmm {
enum class Function : unsigned; // function.hpp
// Running statistics over valid readings since the last reset. Values are SI, so a range change
// keeps the period. Overload and other readings without a number pause it (GitHub #218).
// The trend's History is separate.
// Each value also keeps the quantum it is known to (GitHub #168: DisplayPrefix::exponent of the
// readings' Resolution): MIN and MAX their own reading's, AVG the coarsest of the period's (Unknown
// when any reading had none), so the screen never shows them finer than the readings across a range
// change. The sums stay exact.
class Statistics {
public:
    bool push(const NumericValue &value, int8_t exponent = DisplayPrefix::Unknown);
    void reset() {
        count_ = 0;
        min_ = max_ = sum_ = correction_ = 0;
        quantity_ = Quantity::Unknown;
        minimumExponent_ = maximumExponent_ = averageExponent_ = DisplayPrefix::Unknown;
    }
    uint64_t count() const { return count_; }
    double minimum() const { return min_; }
    double maximum() const { return max_; }
    double average() const { return count_ ? sum_ / count_ : 0; }
    Quantity quantity() const { return quantity_; }
    int8_t minimumExponent() const { return minimumExponent_; }
    int8_t maximumExponent() const { return maximumExponent_; }
    int8_t averageExponent() const { return averageExponent_; }

private:
    uint64_t count_ = 0;
    double min_ = 0, max_ = 0, sum_ = 0, correction_ = 0;
    Quantity quantity_ = Quantity::Unknown;
    int8_t minimumExponent_ = DisplayPrefix::Unknown, maximumExponent_ = DisplayPrefix::Unknown,
           averageExponent_ = DisplayPrefix::Unknown;
};
// MIN/MAX/AVG as the DMM screen shows them: the period's values when they are of the shown
// reading's quantity (else none), less the local REL offset (RelativeReading::offset; a controller
// REL is already in the values). One view for the screen and SCPI, no second accumulator.
struct StatisticsView {
    bool valid = false;
    uint64_t count = 0;
    double minimum = 0, maximum = 0, average = 0;
    Quantity quantity = Quantity::Unknown;
    int8_t minimumExponent = DisplayPrefix::Unknown, maximumExponent = DisplayPrefix::Unknown,
           averageExponent = DisplayPrefix::Unknown; // Statistics' quanta.
    static StatisticsView of(const Statistics &statistics, Quantity shown, double offset);
};
// The live trend (ui::MeterTrend): the last span() reduced to Columns time columns, the newest
// at the right. Each keeps the min/max envelope of its readings and whether an overload occurred. The
// columns are slots of absolute time (us * Columns / span), so the plot starts empty and fills from
// the right at a fixed time per column. Two floats and one bit per column keep the DTCM cost low.
// Advancing empties the slots passed, so the array holds the Columns slots ending at the newest.
// A new span (Up/Down on the trend) re-buckets what is kept:
// Preserve each interval's extrema, including when a shorter window expands it into several columns.
class History {
    struct Range {
        float minimum = 1, maximum = 0;
        bool empty() const { return minimum > maximum; }
    };

public:
    static constexpr unsigned Columns = 240;
    static constexpr unsigned SpanCount = 12, DefaultSpan = 2;
    static constexpr uint32_t SpanSeconds[SpanCount] = {10, 30, 60, 120, 300, 600, 1800, 3600, 10800, 21600, 43200, 86400};
    struct Column : Range {
        bool overload = false;
    };
    void push(double value, uint64_t timeUs);
    void overload(uint64_t timeUs);
    bool span(unsigned index); // Clamped to SpanCount; true when it changed (the columns re-bucketed).
    unsigned span() const { return span_; }
    uint64_t spanUs() const { return uint64_t(SpanSeconds[span_]) * 1000000; }
    // Column `index` (0 oldest .. Columns-1 newest) of the window ending at endUs (or at the newest
    // reading, when that is later); false without readings or OL in it.
    bool column(unsigned index, uint64_t endUs, Column &output) const;
    bool empty() const { return !any_; }
    void reset() {
        any_ = false; latestUs_ = 0; for (auto &column : columns_) column = Range{};
        overloads_.reset();
        for (auto &mark : marks_) mark = 0;
    }
    // A HOLD's marks: after one the trend's clock goes on MarkGapColumns later (gapUs) and marks the
    // gap's middle; the trend draws the mark and breaks its curve there. The last MaxMarks are kept.
    static constexpr unsigned MaxMarks = 8, MarkGapColumns = 6;
    uint64_t gapUs() const { return spanUs() * MarkGapColumns / Columns; }
    void mark(uint64_t timeUs) { marks_[nextMark_++ % MaxMarks] = timeUs + 1; }
    // Slots before this window's oldest reading take `older`'s: the same span, fed alike (GitHub #515).
    void fillOlder(const History &older);
    // Mark `index` (0..MaxMarks-1) as a column of the window ending at endUs (as column()); false: none there.
    bool markColumn(unsigned index, uint64_t endUs, unsigned &column) const {
        if (index >= MaxMarks || !marks_[index]) return false;
        const uint32_t end = slotOf(endUs > latestUs_ ? endUs : latestUs_), slot = slotOf(marks_[index] - 1);
        if (slot > end || end - slot >= Columns) return false;
        column = Columns - 1 - (end - slot);
        return true;
    }

private:
    friend class TrendArchive;
    uint32_t slotOf(uint64_t us) const { return uint32_t(us * Columns / spanUs()); }
    unsigned advance(uint64_t timeUs); // Ring index, or Columns for a reading older than the window.
    static void merge(Range &into, const Range &from);
    Range columns_[Columns]; // By slot % Columns.
    std::bitset<Columns> overloads_;
    uint64_t marks_[MaxMarks]{}; // Trend times + 1 (0: none), a ring from nextMark_.
    // The 64-bit member first and a byte-wide span: no padding between these on the device.
    uint64_t latestUs_ = 0;
    unsigned nextMark_ = 0;
    uint8_t span_ = DefaultSpan; // A SpanSeconds index (span() clamps it).
    bool any_ = false;
    static_assert(SpanCount <= 256, "span_ is one byte");
};
// Allocated only when shortening a non-empty trend. The wider ring keeps recording
// while the user looks at a fixed interval. A zero end follows the live window.
class TrendArchive {
public:
    History history;
    bool browsing() const { return endUs_ != 0; }
    bool scroll(bool earlier, uint64_t now, uint64_t span);
    void zoom(uint64_t before, uint64_t after, uint64_t now);
    uint64_t end(uint64_t now, uint64_t span) const;
    bool column(unsigned index, uint64_t end, uint64_t span, History::Column &out) const;
    bool markColumn(unsigned index, uint64_t end, uint64_t span, unsigned &column) const;

private:
    uint64_t earliestEnd(uint64_t now, uint64_t span) const;
    uint64_t endUs_ = 0;
};
// Resistance settling after an overload, bounded by the factory's (dmm_update_display 703S 0803C514 /
// 706S 0803CDB0, flag 0x20001026 / 0x20001056, counter 0x20001027 / 0x20001057: two readings after
// any OL in an Ohm unit). An overload in resistance arms it. A reading in the range of the packet
// before it is shown at once (GitHub #417): the controller hunts the range on its OL packets, so the
// first number in the range they settled on is final. A reading that arrives on a range change, or
// in no known range, is not shown, at most Skipped in a row. Continuity has no range to settle and a
// manual range does not hunt. Each overload re-arms it in full. Session clears it on a function change
// or selection, forgets the previous range when its readings go stale, and only tracks the range
// under HOLD.
class OverloadSettle {
public:
    static constexpr unsigned Skipped = 2;
    bool skip(const Result &result, bool held); // True: this reading is not shown.
    void clear() { left_ = 0; forget(); }
    void forget() { previous_ = NoRange; }
private:
    static constexpr unsigned NoRange = ~0U;
    unsigned left_ = 0, previous_ = NoRange; // previous_: the last packet's resistance range index.
};
// The zeros a voltage function starts with: after a switch to it, or of its range, the controller sends
// up to three readings of exactly 0 before it has measured the input (seen on a ZT703S and a ZT706S).
// They are ordinary numeric packets, so only their place tells them apart: at most Skipped exact zeros
// that open the new function or range stay out of the statistics. The first other number ends it, and a
// zero that lasts counts from the next reading on. It follows the packets themselves, HOLD or not, so
// neither a resume nor a reset, REL or a view of the same input (clamp, thermocouple) starts it.
// After a step to the next range one number can come before these zeros: the old range's digits with the
// new range's point, ten times off (014.84 mV, 01.481, 00.000, 14.779). Its digits only make it suspect,
// so it is deferred for one packet: a zero right behind it in the same range drops it, anything else
// counts it.
class VoltageSettle {
public:
    static constexpr unsigned Skipped = 3;
    // What the statistics do with this packet's reading. SkipBoth: neither it nor the deferred one counts.
    enum class Verdict : uint8_t { Count, Skip, Defer, SkipBoth };
    Verdict observe(const Result &packet, const Result &previous); // previous: the packet decoded before it.
    void forget() { left_ = 0; function_ = range_ = None; deferred_ = false; }
private:
    // The digits agree within 1/ShiftTolerance (1.3 % at most in the records) and are enough to compare.
    static constexpr unsigned ShiftTolerance = 50, ShiftMinimumCounts = 100;
    static bool shifted(const Result &packet, const Result &previous);
    static constexpr uint8_t None = 255;
    uint8_t left_ = 0, function_ = None, range_ = None; // The last known Function and its range index.
    bool deferred_ = false; // The last packet's verdict was Defer.
};
class Session {
public:
    bool accept(const uint8_t *packet, size_t bytes, uint64_t timestampUs, bool functionPending = false);
    bool hold(bool enabled);
    bool held() const { return userHold_ || latest_.packetHold; }
    bool userHeld() const { return userHold_; }
    DataStatus status(uint64_t nowUs, uint64_t staleAfterUs) const;
    // Readings before nowUs are stale (an activation, a resume): the charge's run ends there too.
    void expire(uint64_t nowUs) { freshFromUs_ = nowUs; charge_.interrupt(); settle_.forget(); voltageSettle_.forget(); }
    // The last packet as decoded: its function, range, HOLD and REL flags for the commands, and the
    // raw stream (log, serial output). Settling readings (OverloadSettle) are here too.
    const Result &latest() const { return latest_; }
    const Result &live() const { return shown_; }
    const TemperatureSettings &temperatureSettings() const { return temperatureSettings_; }
    bool thermocouple() const { return thermocouple_; }
    void startupJunction(std::optional<int16_t> reading) { startupJunction_ = reading; }
    bool liveJunction(std::optional<int16_t> reading) {
        if (liveJunction_ == reading) return false;
        liveJunction_ = reading;
        return true;
    }
    std::optional<int16_t> mcuJunction() const {
        switch (temperatureSettings_.source) {
        case JunctionSource::McuStartup: return startupJunction_;
        case JunctionSource::McuLive: return liveJunction_;
        default: return {};
        }
    }
    void configureTemperature(TemperatureSettings settings, uint64_t nowUs);
    void thermocouple(bool enabled, uint64_t nowUs);
    // The selected view of the packet. Hardware commands always use Functions::identify directly.
    Function functionOf(const Result &reading) const;
    bool currentLoop() const { return currentLoop_; }
    void currentLoop(bool enabled, uint64_t nowUs);
    // The 4-20 mA loop's mapping (GitHub #276), for those that record the mapped value (the CSV log).
    const CurrentLoopSettings &currentLoopSettings() const { return currentLoopSettings_; }
    void configureCurrentLoop(const CurrentLoopSettings &settings) { if (settings.valid()) currentLoopSettings_ = settings; }
    // The clamp on the V jack (GitHub #741): readings of the voltage functions are its amperes from here
    // on. In one of them the last reading is converted at once, and what was kept in the old quantity
    // (HOLD, REL, the statistics and the trend) restarts.
    void configureClamp(CurrentClamp::Scale scale);
    // functionOf(), as the function of the reading's own quantity (Functions::reported).
    Function reported(const Result &reading) const;
    // What the logs record: a temperature or a clamp's current as shown, else the packet as decoded
    // (settling readings too).
    const Result &recorded() const {
        return shown_.primary.quantity == Quantity::Temperature || shown_.clamp.active() ? shown_ : latest_;
    }
    // The newest packet that decoded, as received (SYST:DMM:PACK?); 0 bytes before the first.
    size_t packet(const uint8_t *&data) const { data = raw_; return rawBytes_; }
    // Main digits and SCPI: the manual HOLD's reading, else the Delayed/Stable/
    // Auto snapshot, else the last reading shown (the latest but for settling ones). held() stays the
    // manual and the DMM's own HOLD only: the statistics, the trend and the log go on under a mode's
    // snapshot (docs/DMM_AUTO_HOLD.md).
    const Result &displayed() const {
        if (frozen_) return held_;
        const Result *snapshot = detector_.captured();
        return snapshot ? *snapshot : shown_;
    }
    // What the bar, the needle and the range indicator follow (GitHub #341): the live reading while
    // only an Auto snapshot holds the digits, so a new plateau shows as it forms. The manual HOLD and
    // the DMM's own HOLD freeze them with the digits; Delayed and Stable keep their snapshot.
    const Result &gaugeReading() const {
        const bool autoSnapshot = detector_.captured() && detector_.settings().mode == HoldMode::Auto;
        return autoSnapshot && !frozen_ ? shown_ : displayed();
    }
    // The hold mode's cycle (HoldDetector): configure (cancels it), arm, cancel, service.
    void configureHold(const HoldSettings &settings) { detector_.configure(settings); }
    bool armHold(uint64_t nowUs) { return detector_.arm(nowUs); }
    void cancelHold() { detector_.cancel(); }
    void service(uint64_t nowUs) { detector_.service(nowUs); trendClock(nowUs); }
    // An accepted range command (RANGE, AUTO): a new scale, the mode's window starts again; a
    // snapshot stays (Stable/Delayed keep it, Auto compares it in SI).
    void rangeCommand() { detector_.restartWindow(); }
    const HoldDetector &holdCycle() const { return detector_; }
    bool holding() const { return frozen_ || detector_.captured(); } // Something other than the latest is shown.
    bool functionLockedByHold() const { return held() || holding(); }
    const Statistics &statistics() const { return stats_; }
    const History &history() const { return history_; }
    const RelativeReading &relative() const { return relative_; }
    // The DC current's ampere-hour counter (ChargeCounter): fed by every decoded packet, HOLD or not;
    // reset by a confirmed packet of another function and by entering or leaving the DMM (resetCharge,
    // DataAccess and the controller); interruptCharge: readings were lost (UART, framing), the charge stays.
    const ChargeCounter &charge() const { return charge_; }
    void resetCharge() { charge_.reset(); }
    void interruptCharge() { charge_.interrupt(); }
    // An accepted REL command restarts the statistics, as the factory's, even when REL was already so.
    // A hold mode's cycle ends first, so REL takes the live reading as its reference, never the mode's
    // snapshot: with the live reading not valid (OL, "--.") REL is refused and the cycle, its snapshot
    // and the statistics stay as they were. Under the manual or the DMM's own HOLD, as before, the held
    // reading; REL already on needs no new reference (the statistics restart, as always).
    bool relative(bool enabled) {
        if (enabled && !relative_.active() && !frozen_ && detector_.active() && !shown_.primary.valid()) return false;
        detector_.cancel();
        if (enabled != relative_.active()) {
            if (enabled) { if (!relative_.capture(displayed())) return false; }
            else relative_.clear();
        }
        resetStatistics(); return true;
    }
    // History::SpanSeconds index. Going shorter, `spare` (lent by the caller) keeps the longer window,
    // fed on, so a longer one again shows it all (GitHub #515); released by releasedTrend.
    bool trendSpan(unsigned index, TrendArchive *spare = nullptr, uint64_t nowUs = 0);
    bool scrollTrend(bool earlier, uint64_t nowUs) {
        return kept_ && kept_->scroll(earlier, trendTime(nowUs), history_.spanUs());
    }
    bool hasKeptTrend() const { return kept_ != nullptr; }
    const TrendArchive *trendArchive() const { return kept_ && kept_->browsing() ? kept_ : nullptr; }
    bool trendKeepWanted(unsigned index) const { return index < history_.span() && !kept_ && !history_.empty(); }
    TrendArchive *releasedTrend() { TrendArchive *released = released_; released_ = nullptr; return released; }
    void dropKeptTrend() { if (kept_) { released_ = kept_; kept_ = nullptr; } } // Its memory is needed elsewhere.
    // The trend's clock: it stops under HOLD (the manual or the DMM's own) and resumes where it
    // stopped, a mark's gap later whatever the HOLD lasted, so the plot neither scrolls while held
    // nor jumps by the held time. Between HOLDs it runs with real time from its anchors (the live and
    // the trend time of the last resume); a time before the anchor (a packet stamped before the
    // resume's pass) reads the anchor, so the clock never goes back.
    uint64_t trendTime(uint64_t nowUs) const {
        if (trendPaused_) return trendAnchorUs_;
        return trendAnchorUs_ + (nowUs > liveAnchorUs_ ? nowUs - liveAnchorUs_ : 0);
    }
    void resetStatistics() {
        stats_.reset();
        deferred_ = false;
        resetTrend();
    }
    // An accepted function selection: the statistics restart, and only readings of `function`
    // (or any, once the packet time passes `untilUs`, when the selection did not take) seed them;
    // packets of the old function still in flight do not.
    void restart(Function function, uint64_t untilUs);
    // An accepted group key (a physical F1-F4): the statistics, the overload settling and a hold mode's
    // snapshot restart (the ampere-hour counter waits for the packets' function); no function is awaited (the readings of the old one still in flight count until
    // the controller's function change restarts the statistics again, as the factory's).
    void reselect();
    Function awaited() const; // The selection's target while awaited, else Unknown.
    bool awaitingFunction() const { return awaiting_; }

private:
    void resetTemperatureReading(uint64_t nowUs);
    Result view(const Result &packet) const; // The packet in the quantity the screen shows.
    bool accumulate(const Result &reading);
    void trendClock(uint64_t nowUs) {
        // A manual HOLD that ended before this pass (both in one SCPI line) still breaks the trend.
        if (trendHoldSeen_ && !trendPaused_) trendPause(true, nowUs);
        trendHoldSeen_ = false;
        if (held() != trendPaused_) trendPause(held(), nowUs);
    }
    void trendPause(bool paused, uint64_t nowUs) {
        if (paused) trendAnchorUs_ = trendTime(nowUs); // Frozen at the HOLD's trend time.
        else { // Resumed a gap later (whole columns: the slots before and after differ), marked in its middle.
            const uint64_t gap = history_.gapUs();
            if (!history_.empty()) history_.mark(trendAnchorUs_ + gap / 2);
            if (kept_ && !kept_->history.empty()) kept_->history.mark(trendAnchorUs_ + gap / 2);
            trendAnchorUs_ += gap;
        }
        liveAnchorUs_ = nowUs;
        trendPaused_ = paused;
    }
    Result latest_, shown_, held_;
    uint8_t raw_[18]{}, rawBytes_ = 0; // Packet::Bytes.
    OverloadSettle settle_;
    VoltageSettle voltageSettle_;
    HoldDetector detector_;
    Statistics stats_;
    void resetTrend() {
        history_.reset();
        dropKeptTrend();
    }
    History history_;
    ChargeCounter charge_;
    RelativeReading relative_;
    TemperatureSettings temperatureSettings_;
    std::optional<int16_t> startupJunction_, liveJunction_;
    // The context of the accumulated period: the last reading taken outside HOLD.
    unsigned function_ = ~0U;        // Its decoded Function (~0: none yet).
    bool functionCurrent_ = false, contextPeerRelative_ = false, contextKnown_ = false;
    Function awaited_{};
    // The longest window shown since (trendSpan); beside awaited_ and thermocouple_, each in an
    // alignment gap the 64-bit members below leave on the device.
    TrendArchive *kept_ = nullptr;
    uint64_t awaitUntilUs_ = 0, freshFromUs_ = 0;
    Quantity trendQuantity_ = Quantity::Unknown; // The trend restarts on a quantity of its own.
    uint32_t sequence_ = 0;
    bool userHold_ = false, frozen_ = false, awaiting_ = false;
    bool thermocouple_ = false, currentLoop_ = false;
    CurrentClamp::Scale clamp_ = CurrentClamp::Off;
    CurrentLoopSettings currentLoopSettings_;
    TrendArchive *released_ = nullptr; // Lent memory to give back (releasedTrend).
    uint64_t liveAnchorUs_ = 0, trendAnchorUs_ = 0; // trendClock: the live and trend time of the last change.
    bool trendPaused_ = false, trendHoldSeen_ = false; // trendHoldSeen_: a manual HOLD since the last trendClock.
    bool deferred_ = false; // shown_ is not in stats_ yet: the next packet decides (VoltageSettle).
};
// The controller's two-byte commands. AUTO/RANGE is the factory's KEY5 stroke (RangeStroke): NextRange
// 20 20 (press), RangeRelease 21 21 (short release), AutoRange 22 22 (hold).
enum class CommandGroup : uint8_t { Voltage, ResistanceGroup, Current, Millivolts, Milliamps,
                                  PeerHold, AutoRange, NextRange, PeerRelative, RangeRelease };
class Command {
public:
    static bool encode(CommandGroup group, uint8_t (&bytes)[2]);
};
} // namespace openosc::dmm
