#include "openosc/measurement/dmm/session.hpp"
#include "openosc/measurement/dmm/function.hpp"
#include "openosc/measurement/dmm/ranges.hpp"
#include "openosc/data/decimal.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>

namespace openosc::dmm {
namespace {
Result asTemperature(const Result &packet, const TemperatureSettings &settings, bool thermocouple,
                     std::optional<int16_t> mcuJunction) {
    Result result;
    result.sequence = packet.sequence;
    result.timestampUs = packet.timestampUs;
    result.packetHold = packet.packetHold;
    result.currentInput = packet.currentInput;
    result.peerRelative = !thermocouple && packet.peerRelative;
    result.primary = {0, Quantity::Temperature, DataStatus::NoReading};
    const char *unit = TemperatureUnits::unit(settings.fahrenheit);
    std::strcpy(result.unit, unit);
    std::strcpy(result.rawUnit, unit);
    std::strcpy(result.mainText, "--");
    const bool source = !thermocouple || (Functions::identify(packet) == Function::MillivoltsDc && !packet.peerRelative);
    if (!source) return result;
    result.primary.status = packet.primary.status;
    if (!packet.primary.valid()) return result;
    double celsius = packet.primary.si;
    if (thermocouple) {
        const bool manual = settings.source == JunctionSource::Manual;
        if (!manual && !mcuJunction) {
            result.primary.status = DataStatus::NoReading;
            return result;
        }
        const double junction = manual ? settings.junctionCelsius() : *mcuJunction / 10.0;
        if (!Thermocouple::junctionInRange(settings.type, junction)) {
            result.primary.status = DataStatus::NoReading;
            return result;
        }
        if (!Thermocouple::convert(packet.primary.si, junction, settings.type, celsius)) {
            result.primary.status = DataStatus::Overload;
            return result;
        }
    }
    result.decimals = 1;
    result.primary.si = celsius;
    const double shown = TemperatureUnits::display(celsius, unit, result.peerRelative);
    result.rawMagnitude = unsigned(std::lround(std::fabs(shown) * 10));
    Decimal::fixed(shown, result.decimals, result.mainText, sizeof result.mainText);
    return result;
}
// A voltage packet as the current of the clamp that gives it: the meter's own digits, the decimal point
// and the unit moved, nothing rounded. Another function's packet is returned as it is.
Result asClampCurrent(const Result &packet, CurrentClamp::Scale scale) {
    const auto function = Functions::identify(packet);
    NumericValue volt;
    if (scale == CurrentClamp::Off || Functions::quantity(function) != Quantity::Voltage ||
        !UnitParser::parse("1", packet.unit, volt)) return packet;
    Result result = packet;
    unsigned range = ClampReading::NoRange;
    Ranges::current(packet, &range);
    result.clamp = {scale, uint8_t(function), uint8_t(range)};
    result.primary.quantity = Quantity::Current;
    // The last digit's power of ten in amperes, then the first unit that shows it with 0 to 4 decimals. An
    // OL or dashes without a point say nothing of it: amperes.
    const bool layout = packet.decimals != 255 || packet.primary.valid();
    const int digit = int(std::lround(std::log10(volt.si))) - int(layout ? Resolution::decimals(packet) : 0) + CurrentClamp::exponent(scale);
    static constexpr struct { const char *name; int exponent; } Units[] = {{"A", 0}, {"mA", -3}, {"kA", 3}};
    const auto *unit = std::find_if(std::begin(Units), std::end(Units), [&](const auto &u) { return u.exponent >= digit && u.exponent <= digit + 4; });
    if (!layout || unit == std::end(Units)) unit = Units;
    const unsigned decimals = unsigned(std::max(0, unit->exponent - digit));
    std::strcpy(result.unit, unit->name);
    std::strcpy(result.rawUnit, unit->name);
    if (layout) result.decimals = uint8_t(decimals);
    if (!packet.primary.valid()) return result; // OL and dashes keep their text.
    char digits[sizeof result.mainText];
    unsigned count = 0;
    for (const char *c = packet.mainText; *c; ++c) if (*c >= '0' && *c <= '9') digits[count++] = *c;
    // One digit before the point; more only where they count.
    unsigned first = 0;
    while (count - first > decimals + 1 && digits[first] == '0') ++first;
    char *out = result.mainText;
    if (packet.mainText[0] == '-') *out++ = '-';
    const unsigned kept = count - first, zeros = kept > decimals ? 0 : decimals + 1 - kept;
    for (unsigned i = 0; i < zeros + kept; ++i) {
        if (decimals && i + decimals == zeros + kept) *out++ = '.';
        *out++ = i < zeros ? '0' : digits[first + i - zeros];
    }
    *out = 0;
    UnitParser::parse(result.mainText, result.unit, result.primary);
    return result;
}
}

void Session::resetTemperatureReading(uint64_t nowUs) {
    userHold_ = frozen_ = false;
    relative_.clear();
    reselect();
    expire(nowUs);
    shown_ = (thermocouple_ || latest_.primary.quantity == Quantity::Temperature)
                 ? asTemperature(Result{}, temperatureSettings_, true, mcuJunction()) : Result{};
    shown_.primary.status = DataStatus::NoData;
}
void Session::configureTemperature(TemperatureSettings settings, uint64_t nowUs) {
    if (!settings.valid()) return;
    const bool compensationChanged = settings.source != temperatureSettings_.source || settings.type != temperatureSettings_.type ||
        (settings.source == JunctionSource::Manual && settings.junctionDeciC != temperatureSettings_.junctionDeciC);
    const bool changed = settings.fahrenheit != temperatureSettings_.fahrenheit || (thermocouple_ && compensationChanged);
    temperatureSettings_ = settings;
    if (thermocouple_ && !settings.configured()) thermocouple(false, nowUs);
    else if (changed && (thermocouple_ || shown_.primary.quantity == Quantity::Temperature)) resetTemperatureReading(nowUs);
}
void Session::thermocouple(bool enabled, uint64_t nowUs) {
    if (enabled == thermocouple_ || (enabled && !temperatureSettings_.configured())) return;
    if (enabled) currentLoop_ = false;
    thermocouple_ = enabled;
    resetTemperatureReading(nowUs);
}
Result Session::view(const Result &packet) const {
    if (thermocouple_ || packet.primary.quantity == Quantity::Temperature)
        return asTemperature(packet, temperatureSettings_, thermocouple_, mcuJunction());
    return asClampCurrent(packet, clamp_);
}
void Session::configureClamp(CurrentClamp::Scale scale) {
    if (scale >= CurrentClamp::Count || scale == clamp_) return;
    clamp_ = scale;
    if (thermocouple_ || Functions::quantity(Functions::identify(latest_)) != Quantity::Voltage) return;
    userHold_ = frozen_ = false;
    relative_.clear();
    reselect();
    shown_ = view(latest_);
}
Function Session::reported(const Result &reading) const { return Functions::reported(reading, functionOf(reading)); }
Function Session::functionOf(const Result &reading) const {
    if (thermocouple_) return Function::Temperature;
    const auto physical = Functions::identify(reading);
    return currentLoop_ && physical == Function::MilliampsDc ? Function::CurrentLoop : physical;
}
void Session::currentLoop(bool enabled, uint64_t nowUs) {
    if (enabled == currentLoop_) return;
    currentLoop_ = enabled;
    if (enabled && thermocouple_) {
        thermocouple_ = false;
        resetTemperatureReading(nowUs);
        return;
    }
    userHold_ = frozen_ = false;
    relative_.clear();
    reselect();
}

void History::merge(Range &into, const Range &from) {
    if (into.empty()) { into = from; return; }
    into.minimum = std::min(into.minimum, from.minimum);
    into.maximum = std::max(into.maximum, from.maximum);
}
unsigned History::advance(uint64_t timeUs) {
    const uint32_t slot = slotOf(timeUs), latest = slotOf(latestUs_);
    if (any_ && slot + Columns <= latest) return Columns; // Older than the window.
    // A newer slot: the slots passed since the newest reading have none of their own yet.
    if (any_ && slot > latest) {
        for (uint32_t k = 0; k < std::min<uint32_t>(slot - latest, Columns); ++k) {
            const unsigned index = (slot - k) % Columns;
            columns_[index] = Range{};
            overloads_[index] = false;
        }
    }
    if (!any_ || timeUs > latestUs_) latestUs_ = timeUs;
    any_ = true;
    return slot % Columns;
}
void History::push(double value, uint64_t timeUs) {
    if (!std::isfinite(value)) return;
    const auto index = advance(timeUs);
    if (index == Columns) return;
    const float reading = float(value);
    merge(columns_[index], {reading, reading});
}
void History::overload(uint64_t timeUs) {
    if (!any_) return; // Before the first reading there is no curve to break.
    const auto index = advance(timeUs);
    if (index != Columns) overloads_[index] = true;
}
bool History::span(unsigned index) {
    if (index >= SpanCount) index = SpanCount - 1;
    if (index == span_) return false;
    Range previous[Columns]; // About 2 KiB of stack, only for the key press: not kept in DTCM.
    std::copy(std::begin(columns_), std::end(columns_), std::begin(previous));
    const auto previousOverloads = overloads_;
    const uint64_t before = spanUs();
    const uint32_t oldLatest = slotOf(latestUs_);
    span_ = uint8_t(index); // Clamped above.
    for (auto &column : columns_) column = Range{};
    overloads_.reset();
    if (!any_) return true;
    const uint32_t latest = slotOf(latestUs_);
    const uint32_t first = latest + 1 >= Columns ? latest + 1 - Columns : 0;
    uint32_t oldest = UINT32_MAX; // The first new slot with readings.
    for (unsigned i = 0; i < Columns; ++i) {
        if (oldLatest + i < Columns - 1) continue; // Before time 0.
        const uint32_t old = oldLatest + i - (Columns - 1);
        const auto &column = previous[old % Columns];
        const bool overload = previousOverloads[old % Columns], valid = !column.empty();
        if (!valid && !overload) continue;
        // The old column's time [start, end), within the readings kept, in new slots.
        const uint64_t start = uint64_t(old) * before / Columns, end = (uint64_t(old) + 1) * before / Columns;
        // The original interval is the finest known time for both extrema (#583).
        uint32_t from = slotOf(start), to = slotOf((end > start ? end : start + 1) - 1);
        if (to > latest) to = latest;
        if (from < first) from = first;
        for (uint32_t slot = from; slot <= to; ++slot) {
            const unsigned index = slot % Columns;
            if (overload) overloads_[index] = true;
            if (valid) {
                merge(columns_[index], column);
                oldest = std::min(oldest, slot);
            }
        }
    }
    any_ = oldest != UINT32_MAX || overloads_.any();
    if (!any_) latestUs_ = 0;
    // A HOLD mark with no curve left before it is dropped too (it does not come back on a longer span).
    for (auto &mark : marks_)
        if (mark && slotOf(mark - 1) <= oldest) mark = 0;
    return true;
}
uint64_t TrendArchive::earliestEnd(uint64_t now, uint64_t span) const {
    if (history.empty()) return now;
    const uint32_t latest = history.slotOf(history.latestUs_);
    const uint32_t first = latest >= History::Columns ? latest - History::Columns + 1 : 0;
    for (uint32_t slot = first; slot <= latest; ++slot) {
        const auto at = slot % History::Columns;
        if (history.columns_[at].empty() && !history.overloads_[at]) continue;
        return std::min(now, uint64_t(slot) * history.spanUs() / History::Columns + span);
    }
    return now;
}
uint64_t TrendArchive::end(uint64_t now, uint64_t span) const {
    return browsing() ? std::clamp(endUs_, earliestEnd(now, span), now) : now;
}
bool TrendArchive::scroll(bool earlier, uint64_t now, uint64_t span) {
    if (!earlier && !browsing()) return false;
    const auto first = earliestEnd(now, span);
    if (!browsing() && first == now) return false;
    const auto current = browsing() ? std::clamp(endUs_, first, now) : now;
    const auto step = std::max(span / 2, history.spanUs() / History::Columns);
    if (earlier && current == first) return false;
    if (earlier) endUs_ = current - std::min(step, current - first);
    else endUs_ = now - current <= step ? 0 : current + step;
    return true;
}
void TrendArchive::zoom(uint64_t before, uint64_t after, uint64_t now) {
    if (!browsing()) return;
    const auto right = end(now, before);
    if (right < before) { endUs_ = 0; return; }
    const uint64_t middle = right - before / 2;
    endUs_ = middle + after / 2 >= now ? 0 : std::max(middle + after / 2, earliestEnd(now, after));
}
// A zoom cannot recover the original samples. Show the full min/max envelope of each
// retained time bucket across its width so a short glitch survives magnification.
bool TrendArchive::column(unsigned index, uint64_t end, uint64_t span, History::Column &out) const {
    if (index >= History::Columns || history.empty() || !span || span > history.spanUs()) return false;
    const auto right = end * History::Columns + uint64_t(index) * span;
    if (right < span * History::Columns) return false;
    const auto begin = right - span * History::Columns;
    const auto latest = history.slotOf(history.latestUs_);
    const auto width = history.spanUs();
    out = {};
    for (auto slot = begin / width; slot <= (begin + span - 1) / width; ++slot) {
        if (slot > latest || latest - slot >= History::Columns) continue;
        const auto at = slot % History::Columns;
        const auto &values = history.columns_[at];
        if (!values.empty()) History::merge(out, values);
        out.overload |= history.overloads_[at];
    }
    return !out.empty() || out.overload;
}
bool TrendArchive::markColumn(unsigned index, uint64_t end, uint64_t span, unsigned &column) const {
    if (index >= History::MaxMarks || !history.marks_[index]) return false;
    const auto mark = history.marks_[index] - 1;
    if (mark > end || end - mark >= span) return false;
    column = History::Columns - 1 - unsigned((end - mark) * History::Columns / span);
    return true;
}
bool Session::trendSpan(unsigned index, TrendArchive *spare, uint64_t nowUs) {
    if (spare && trendKeepWanted(index)) { spare->history = history_; kept_ = spare; }
    if (kept_ && index >= kept_->history.span()) { // Back to the kept window or longer: all of it again.
        history_ = kept_->history;
        released_ = kept_;
        kept_ = nullptr;
        history_.span(index);
        return true;
    }
    if (kept_ && index != history_.span()) kept_->zoom(history_.spanUs(), uint64_t(History::SpanSeconds[index]) * 1000000, trendTime(nowUs));
    const bool longer = kept_ && index > history_.span(), changed = history_.span(index);
    if (longer) { // Still shorter than the kept window: its older readings fill in.
        History older = kept_->history;
        older.span(index);
        history_.fillOlder(older);
    }
    return changed;
}
void History::fillOlder(const History &older) {
    if (!older.any_ || older.span_ != span_) return;
    if (!any_) { *this = older; return; }
    const uint32_t latest = slotOf(latestUs_), first = latest + 1 >= Columns ? latest + 1 - Columns : 0;
    uint32_t oldest = first;
    while (oldest <= latest && columns_[oldest % Columns].empty() && !overloads_[oldest % Columns]) ++oldest;
    for (uint32_t slot = first; slot < oldest; ++slot) {
        columns_[slot % Columns] = older.columns_[slot % Columns];
        overloads_[slot % Columns] = older.overloads_[slot % Columns];
    }
    if (oldest <= latest) { // The one column both fed: its earlier readings and OL too; the newer ones stay exact.
        const unsigned index = oldest % Columns;
        if (!older.columns_[index].empty()) merge(columns_[index], older.columns_[index]);
        if (older.overloads_[index]) overloads_[index] = true;
    }
    for (const auto mark : older.marks_)
        if (mark && slotOf(mark - 1) >= first && slotOf(mark - 1) < oldest) this->mark(mark - 1);
}
bool History::column(unsigned index, uint64_t endUs, Column &output) const {
    if (!any_ || index >= Columns) return false;
    const uint32_t latest = slotOf(latestUs_), end = slotOf(endUs > latestUs_ ? endUs : latestUs_);
    if (end + index < Columns - 1) return false; // Before time 0.
    const uint32_t slot = end + index - (Columns - 1);
    // Newer than the newest reading, or older than the slots kept.
    if (slot > latest || slot + Columns <= latest) return false;
    const unsigned at = slot % Columns;
    const auto &column = columns_[at];
    const bool overload = overloads_[at];
    if (column.empty() && !overload) return false;
    output = {column, overload};
    return true;
}
bool OverloadSettle::skip(const Result &result, bool held) {
    const bool resistance = result.kind == Kind::Resistance && result.primary.quantity == Quantity::Resistance;
    unsigned range = NoRange;
    if (!resistance || !Ranges::current(result, &range)) range = NoRange;
    const bool settled = range != NoRange && range == previous_;
    previous_ = range;
    if (!resistance || held) return false;
    if (result.primary.status == DataStatus::Overload) { left_ = Skipped; return false; }
    if (!left_) return false;
    // A manual range does not hunt, and the range the last packet settled on holds: shown at once.
    if (result.range == RangeMode::Manual || settled) { left_ = 0; return false; }
    --left_;
    return true;
}
bool VoltageSettle::shifted(const Result &packet, const Result &previous) {
    unsigned from = 0, to = 0;
    if (!previous.primary.valid() || previous.peerRelative || Functions::identify(previous) != Functions::identify(packet) ||
        !Ranges::current(previous, &from) || !Ranges::current(packet, &to)) return false;
    // Neighbours in a voltage table are one decimal apart.
    if ((from > to ? from - to : to - from) != 1 || std::signbit(previous.primary.si) != std::signbit(packet.primary.si)) return false;
    const uint32_t before = previous.rawMagnitude, now = packet.rawMagnitude;
    return before >= ShiftMinimumCounts && (before > now ? before - now : now - before) * ShiftTolerance <= before;
}
VoltageSettle::Verdict VoltageSettle::observe(const Result &packet, const Result &previous) {
    const bool waiting = deferred_;
    deferred_ = false;
    const auto function = Functions::identify(packet);
    if (function == Function::Unknown) return Verdict::Count;
    unsigned index = None;
    Ranges::current(packet, &index);
    const bool switched = function_ != None && unsigned(function) != function_;
    const bool ranged = !switched && index != None && range_ != None && index != range_;
    if (switched || index != None) range_ = uint8_t(index);
    function_ = uint8_t(function);
    if (Functions::quantity(function) != Quantity::Voltage) { left_ = 0; return Verdict::Count; }
    // Under the controller's REL a zero is the reference itself.
    const bool zero = packet.primary.valid() && packet.primary.si == 0 && !packet.peerRelative;
    const bool confirmed = waiting && zero && index != None && !switched && !ranged;
    if (switched || ranged || confirmed) left_ = Skipped;
    if (!left_ || !packet.primary.valid()) return Verdict::Count; // OL and dashes are no number: the zeros may follow.
    if (!zero) {
        left_ = 0;
        deferred_ = ranged && !packet.peerRelative && shifted(packet, previous);
        return deferred_ ? Verdict::Defer : Verdict::Count;
    }
    --left_;
    return confirmed ? Verdict::SkipBoth : Verdict::Skip;
}
bool Session::accumulate(const Result &reading) {
    return stats_.push(reading.primary, DisplayPrefix::exponent(Resolution::of(reading).quantum()));
}
void Session::reselect() {
    resetStatistics(); // The charge stays: only a confirmed packet of another function resets it.
    settle_.clear();
    detector_.reselect(); // The old function's snapshot and window go with the selection.
    awaiting_ = false;
}
Function Session::awaited() const { return awaiting_ ? awaited_ : Function::Unknown; }
void Session::restart(Function function, uint64_t untilUs) {
    reselect();
    if (!charge_.counting(function)) charge_.interrupt(); // Another function is awaited: no interval across the change.
    awaited_ = function;
    awaitUntilUs_ = untilUs;
    awaiting_ = true;
}
bool Session::accept(const uint8_t *packet, size_t bytes, uint64_t timestampUs, bool functionPending) {
    Result candidate;
    if (!Decoder::decode(packet, bytes, candidate)) {
        charge_.interrupt(); // A reading was lost: no interval across it.
        return false; // Nothing else changes.
    }
    candidate.timestampUs = timestampUs;
    candidate.sequence = ++sequence_;
    rawBytes_ = uint8_t(bytes < sizeof raw_ ? bytes : sizeof raw_);
    std::memcpy(raw_, packet, rawBytes_);
    auto verdict = voltageSettle_.observe(candidate, latest_);
    if (thermocouple_) verdict = VoltageSettle::Verdict::Count;
    latest_ = candidate;
    // The deferred reading was taken before this packet, so it joins the period before any change below.
    if (deferred_ && verdict != VoltageSettle::Verdict::SkipBoth) accumulate(shown_);
    deferred_ = false;
    trendClock(timestampUs); // The DMM's own HOLD starts or ends with this packet.
    // Keep the wire result for DMM command confirmation. The rest of the session works in the
    // displayed quantity: HOLD, REL, statistics and history see the temperature of a thermocouple and
    // the amperes of a current clamp.
    candidate = view(latest_);
    // The hold mode sees the packet in the context it settles (before HOLD's stop: a mode's cycle never
    // freezes with the display). While a function command is in flight the hold window cannot use
    // this reading. A local REL that this packet's function change clears does not apply to it.
    // Clear the software 4-20 mA overlay once a settled packet confirms the meter left mA DC.
    const auto function = functionOf(candidate);
    if (currentLoop_ && !awaiting_ && (!candidate.currentInput || (function != Function::Unknown && function != Function::CurrentLoop)))
        currentLoop_ = false;
    const bool known = function != Function::Unknown;
    const bool functionChanged = known && function_ != ~0U && (unsigned(function) != function_ || candidate.currentInput != functionCurrent_);
    const bool settles = (known && function == awaited_) || timestampUs >= awaitUntilUs_;
    // The charge reads the packet itself: the manual HOLD, the hold modes and the local REL only change
    // what is shown. A selection not yet confirmed is not integrated.
    charge_.observe(candidate, timestampUs, !awaiting_ || settles);
    // After a resistance overload, settling readings are skipped: nothing below sees them (display, hold
    // mode, statistics, trend). Under HOLD the settling waits, as the factory decodes nothing then.
    if (functionChanged) settle_.clear();
    if (settle_.skip(candidate, userHold_ || candidate.packetHold)) return true;
    shown_ = candidate;
    detector_.observe(candidate, {relative_.active() && !functionChanged, candidate.packetHold,
                                  functionPending || (awaiting_ && !settles)});
    if (held()) {
        if (!frozen_) {
            held_ = candidate;
            frozen_ = true;
        }
        return true;
    }
    frozen_ = false;
    // The context of the accumulated readings, compared only here: under HOLD nothing accumulates,
    // so a reading of another function or REL state that arrives then restarts the period on
    // resume, not while the held display still shows the old one. Function: V, mV, A, mA/uA (DC
    // or AC each), resistance, continuity, diode (kind 5 and 7 alike), capacitance.
    const bool changed = functionChanged || (contextKnown_ && candidate.peerRelative != contextPeerRelative_);
    if (changed) { relative_.clear(); resetStatistics(); }
    if (known) { function_ = unsigned(function); functionCurrent_ = candidate.currentInput; }
    contextPeerRelative_ = candidate.peerRelative; contextKnown_ = true;
    // After a selection, the first reading of the selected function (or the selector's deadline) seeds.
    if (awaiting_ && settles) awaiting_ = false;
    if (awaiting_) return true;
    // OL breaks the trend curve. The next valid reading in this context continues the statistics
    // (GitHub #218). Other invalid readings, including the "--." placeholder, are skipped.
    if (candidate.primary.status == DataStatus::Overload) {
        history_.overload(trendTime(timestampUs));
        if (kept_) kept_->history.overload(trendTime(timestampUs));
    }
    if (!candidate.primary.valid()) return true;
    if (trendQuantity_ != candidate.primary.quantity) { resetTrend(); trendQuantity_ = candidate.primary.quantity; }
    // What VoltageSettle keeps out of the statistics is shown and drawn like any reading.
    deferred_ = verdict == VoltageSettle::Verdict::Defer;
    if (verdict != VoltageSettle::Verdict::Count || accumulate(candidate)) {
        history_.push(candidate.primary.si, trendTime(timestampUs));
        if (kept_) kept_->history.push(candidate.primary.si, trendTime(timestampUs));
    }
    return true;
}
bool Session::hold(bool enabled) {
    if (enabled && !shown_.primary.valid())
        return false;
    if (enabled) detector_.cancel(); // One HOLD at a time: the manual one ends a mode's cycle.
    userHold_ = enabled;
    trendHoldSeen_ = trendHoldSeen_ || enabled;
    if (enabled && !frozen_) {
        held_ = shown_;
        frozen_ = true;
    }
    if (!held())
        frozen_ = false;
    return true;
}
DataStatus Session::status(uint64_t nowUs, uint64_t staleAfterUs) const {
    if (!sequence_)
        return DataStatus::NoData;
    if (nowUs < latest_.timestampUs || nowUs - latest_.timestampUs > staleAfterUs || latest_.timestampUs < freshFromUs_)
        return DataStatus::Stale;
    return displayed().primary.status;
}
bool Command::encode(CommandGroup group, uint8_t (&bytes)[2]) {
    static constexpr uint8_t codes[] = {0x50, 0x40, 0x80, 0x60, 0x90, 0x10, 0x22, 0x20, 0x30, 0x21};
    const unsigned index = static_cast<unsigned>(group);
    if (index >= sizeof codes)
        return false;
    bytes[0] = bytes[1] = codes[index];
    return true;
}
} // namespace openosc::dmm
