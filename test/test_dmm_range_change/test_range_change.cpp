// The false readings of a range change (GitHub #181, dmm::SwitchSettle) on their way through dmm::Session.
// The screen has every reading with its own packet, false or not. MIN/MAX/AVG, the trend, the ampere-hours
// and those who take the settled readings (the session log) never have a false one, and get a real jump or
// zero that looks like one a packet or a few later.
#include "openosc/measurement/dmm/ranges.hpp"
#include "openosc/measurement/dmm/session.hpp"
#include "../support/dmm_wire.hpp"
#include <cmath>
#include <random>
#include <unity.h>

using namespace openosc;
using namespace openosc::dmm;
using namespace dmm_test;

void setUp() {}
void tearDown() {}

namespace {
constexpr bool Counts66000 = board::Current::Features.dmmCounts == board::DmmCounts::Counts66000;
constexpr unsigned Manual = 0;
struct Meter {
    Session session;
    uint64_t now = 0, step = Counts66000 ? 164000 : 328000;
    unsigned taken = 0; // Settled readings.
    void feed(const Wire &wire) {
        const auto previous = session.live().sequence;
        TEST_ASSERT_TRUE(session.accept(wire.bytes, sizeof wire.bytes, now += step));
        session.service(now);
        const uint8_t *raw = nullptr; // The raw stream has the packet as it came.
        TEST_ASSERT_EQUAL_UINT(sizeof wire.bytes, session.packet(raw));
        TEST_ASSERT_EQUAL_MEMORY(wire.bytes, raw, sizeof wire.bytes);
        const auto &latest = session.latest(); // And the screen has its reading at once.
        TEST_ASSERT_TRUE(latest.sequence == previous + 1 && latest.timestampUs == now);
        TEST_ASSERT_TRUE(session.live().sequence == latest.sequence && session.recorded().sequence == latest.sequence);
        if (!session.held()) TEST_ASSERT_TRUE(session.displayed().sequence == latest.sequence && session.gaugeReading().sequence == latest.sequence);
        taken += session.released() + session.settled();
    }
    double shown() const { return session.displayed().primary.si; }
    void read(const Wire &wire, double expected) { feed(wire); TEST_ASSERT_DOUBLE_WITHIN(1e-9, expected, shown()); }
    double charge() const { return session.charge().coulombs(); }
    // MIN/MAX/AVG and the trend, which has the same readings but for a function's starting zeros (drawn false).
    void period(unsigned count, double minimum, double maximum, bool drawn = true) const {
        const auto &s = session.statistics();
        TEST_ASSERT_EQUAL_UINT(count, s.count());
        TEST_ASSERT_DOUBLE_WITHIN(1e-9, minimum, s.minimum());
        TEST_ASSERT_DOUBLE_WITHIN(1e-9, maximum, s.maximum());
        if (!drawn) return;
        double low = INFINITY, high = -INFINITY;
        for (unsigned i = 0; i < History::Columns; ++i) {
            History::Column column;
            if (!session.history().column(i, session.trendTime(now), column) || column.empty()) continue;
            low = std::fmin(low, column.minimum);
            high = std::fmax(high, column.maximum);
        }
        TEST_ASSERT_DOUBLE_WITHIN(1e-6, minimum, low);
        TEST_ASSERT_DOUBLE_WITHIN(1e-6, maximum, high);
    }
};
Wire volts(const char *text, unsigned flags = Automatic) { return {text, "V", Kind::Dc, flags}; }
Wire amps(const char *text, unsigned flags = Automatic) { return {text, "A", Kind::Dc, flags}; }
// A rising input at the end of the first range, the same digits a range higher, and the input there.
struct Step { const char *before; double from; const char *digits; double sent; const char *after; double to; };
constexpr Step Up = Counts66000 ? Step{"6.1000", 6.1, "63.450", 63.45, "09.100", 9.1}
                                : Step{"2.2000", 2.2, "23.030", 23.03, "04.500", 4.5};
} // namespace

void test_the_screen_never_waits() {
    Meter jump; // A real one of exactly ten times.
    jump.read(volts("2.0000"), 2);
    jump.read(volts("20.000"), 20);
    Meter zero; // An input cut at the step.
    zero.read(volts("12.000"), 12);
    zero.read(volts("0.0000"), 0);
    Meter hold; // HOLD and REL take the reading on the screen.
    hold.read(volts("2.0000"), 2);
    hold.read(volts("20.000"), 20);
    TEST_ASSERT_TRUE(hold.session.hold(true));
    hold.read(volts("21.000"), 20);
    TEST_ASSERT_TRUE(hold.session.hold(false));
    hold.read(volts("2.1000"), 2.1);
    TEST_ASSERT_TRUE(hold.session.relative(true));
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, 0, hold.session.relative().apply(hold.session.displayed()).si);
    Meter clamp; // 100 mV/A.
    clamp.session.configureClamp(CurrentClamp::MillivoltsPerAmpere100);
    clamp.read(volts("1.8000"), 18);
    clamp.read(volts("00.000"), 0);
    clamp.session.configureClamp(CurrentClamp::Off);
    TEST_ASSERT_TRUE(clamp.session.displayed().primary.valid() && clamp.shown() == 0);
}
void test_an_automatic_step_of_a_moving_input() { // The report: 23.03 V while stepping 2.2 -> 4.5 V.
    for (const unsigned flags : {unsigned(Automatic), Manual}) { // The switching reading can come flagged manual.
        for (const bool zero : {false, true}) {
            Meter meter;
            meter.read(volts(Up.before), Up.from);
            meter.read(volts(Up.digits, flags), Up.sent);
            if (zero) for (unsigned i = 0; i < SwitchSettle::Skipped; ++i) meter.read(volts("00.000", flags), 0);
            meter.read(volts(Up.after), Up.to);
            meter.period(2, Up.from, Up.to);
            TEST_ASSERT_EQUAL_UINT(2, meter.taken);
        }
    }
    Meter down; // Falling: 05.000, the digits of 2.100 V, the input.
    down.read(volts("05.000"), 5);
    down.read(volts("0.2100"), .21);
    down.read(volts("1.9000"), 1.9);
    down.period(2, 1.9, 5);
}
void test_the_zeros_of_a_step() { // AUTO, manual, volts and amperes.
    for (const unsigned flags : {unsigned(Automatic), Manual}) {
        for (const char *unit : {"V", "A"}) {
            Meter meter;
            meter.read({"1.8000", unit, Kind::Dc, flags}, 1.8);
            for (unsigned i = 0; i < SwitchSettle::Skipped; ++i) meter.read({"00.000", unit, Kind::Dc, flags}, 0);
            meter.read({"01.801", unit, Kind::Dc, flags}, 1.801);
            meter.period(2, 1.8, 1.801);
        }
    }
}
void test_a_real_zero_counts() {
    Meter meter; // The input was cut at the step: from the first one that cannot be false.
    meter.read(volts("12.000"), 12);
    for (unsigned i = 0; i < SwitchSettle::Skipped; ++i) meter.read(volts("0.0000"), 0);
    meter.period(1, 12, 12);
    for (unsigned i = 0; i < 3; ++i) meter.read(volts("0.0000"), 0);
    meter.period(4, 0, 12);
    meter.read(volts("00.000"), 0); // It agrees with the reading before the step: at once.
    meter.period(5, 0, 12);
    Meter small; // So does one that the coarser range cannot tell from the input.
    small.read(volts("0.0004"), .0004);
    small.read(volts("00.000"), 0);
    small.period(2, 0, .0004);
    Meter same; // Without a step no zero waits.
    same.read(volts("1.0000"), 1);
    same.read(volts("0.0000"), 0);
    same.period(2, 0, 1);
    Meter ranges; // One limit for all the zeros of a stepping range.
    ranges.read(volts("1.8000"), 1.8);
    for (unsigned i = 0; i < SwitchSettle::Skipped; ++i) ranges.read(volts(i % 2 ? "0.0000" : "00.000"), 0);
    ranges.period(1, 1.8, 1.8);
    ranges.read(volts("0.0000"), 0);
    ranges.period(2, 0, 1.8);
}
void test_real_jumps_count() {
    Meter ten; // Exactly ten times: the next reading proves it, and both are taken.
    ten.read(volts("2.0000"), 2);
    ten.read(volts("20.000"), 20);
    ten.period(1, 2, 2);
    ten.read(volts("20.100"), 20.1);
    TEST_ASSERT_TRUE(ten.session.released() && ten.session.settled());
    ten.period(3, 2, 20.1);
    TEST_ASSERT_EQUAL_UINT(3, ten.taken);
    // Any other jump counts at once: other digits, digits AUTO would not have left the range at, the other
    // sign, two ranges and too few counts.
    static constexpr struct { const char *before; double from; const char *after; double to; unsigned flags; } cases[] = {
        {"1.0000", 1, "12.345", 12.345, Automatic}, {"1.0000", 1, "05.000", 5, Automatic}, {"2.0000", 2, "24.000", 24, Manual},
        {"2.0000", 2, "-20.000", -20, Automatic}, {"2.0000", 2, "200.00", 200, Automatic}, {"0.0042", .0042, "00.042", .042, Automatic}};
    for (const auto &c : cases) {
        Meter meter;
        meter.read(volts(c.before, c.flags), c.from);
        meter.read(volts(c.after, c.flags), c.to);
        meter.period(2, std::fmin(c.from, c.to), std::fmax(c.from, c.to));
    }
    Meter overload; // Nothing in its range has spoken against the reading before an overload.
    overload.read(volts("2.0000"), 2);
    overload.read(volts("20.000"), 20);
    overload.feed(volts("0L"));
    TEST_ASSERT_TRUE(overload.session.displayed().primary.status == DataStatus::Overload);
    overload.period(2, 2, 20);
    Meter hunting; // An input that keeps the ranges stepping: every reading counts, one packet late.
    for (unsigned i = 0; i < 40; ++i) hunting.read(volts(i % 2 ? "20.000" : "2.0000"), i % 2 ? 20 : 2);
    TEST_ASSERT_EQUAL_UINT(39, hunting.taken);
    hunting.period(39, 2, 20);
}
void test_the_ampere_hours() {
    for (const bool hold : {false, true}) {
        Meter meter;
        meter.step = 500000;
        meter.feed(amps("1.0000"));
        if (hold) TEST_ASSERT_TRUE(meter.session.hold(true));
        meter.feed(amps("09.900")); // Its digits are the 0.99 A of the range before.
        meter.feed(amps("00.000"));
        meter.feed(amps("01.000"));
        TEST_ASSERT_EQUAL_DOUBLE(0, meter.charge()); // Nothing is estimated for the readings lost.
        meter.feed(amps("01.000"));
        TEST_ASSERT_DOUBLE_WITHIN(1e-9, .5, meter.charge());
        Meter jump; // A real one: nothing of it is lost.
        jump.step = 500000;
        jump.feed(amps("0.9000"));
        if (hold) TEST_ASSERT_TRUE(jump.session.hold(true));
        jump.feed(amps("09.000"));
        TEST_ASSERT_EQUAL_DOUBLE(0, jump.charge());
        jump.session.resetStatistics(); // The period's reset leaves the charge and its run alone.
        jump.feed(amps("09.000"));
        TEST_ASSERT_DOUBLE_WITHIN(1e-9, (.9 + 9) / 2 * .5 + 9 * .5, jump.charge());
        if (!hold) jump.period(1, 9, 9);
    }
    enum Gap { Reset, Interrupt, Undecoded, Expire, ResetUnderHold, Selection, Gaps };
    for (unsigned gap = 0; gap < Gaps; ++gap) { // The run ended while the jump was deferred: it starts none after that.
        Meter cut;
        cut.step = 500000;
        cut.feed(amps("0.9000"));
        cut.feed(amps("09.000"));
        if (gap == ResetUnderHold) TEST_ASSERT_TRUE(cut.session.hold(true));
        if (gap == Reset || gap == ResetUnderHold) cut.session.resetCharge();
        if (gap == Interrupt) cut.session.interruptCharge();
        if (gap == Undecoded) TEST_ASSERT_FALSE(cut.session.accept(nullptr, 0, cut.now + 1));
        if (gap == Expire) cut.session.expire(cut.now + 1);
        if (gap == Selection) cut.session.restart(Function::VoltageDc, cut.now + 5000000);
        cut.feed(amps("09.000"));
        TEST_ASSERT_EQUAL_DOUBLE(0, cut.charge());
        cut.feed(amps("09.000")); // The packets of a function being left count nothing.
        TEST_ASSERT_DOUBLE_WITHIN(1e-9, gap == Selection ? 0 : 4.5, cut.charge());
        TEST_ASSERT_TRUE(cut.session.awaitingFunction() == (gap == Selection));
    }
    Meter zeros; // Nor is anything estimated across zeros.
    zeros.step = 500000;
    for (const char *text : {"0.9000", "00.000", "0.0000", "09.000", "09.000"}) zeros.feed(amps(text));
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, 4.5, zeros.charge());
}
void test_a_thermocouple() { // Its millivolts step too: a zero would be the junction's temperature.
    Meter meter;
    TemperatureSettings settings;
    settings.junctionDeciC = 250;
    meter.session.configureTemperature(settings, 0);
    meter.session.thermocouple(true, 0);
    meter.feed({"24.000", "mV", Kind::Dc});
    const double hot = meter.shown();
    TEST_ASSERT_TRUE(hot > 500);
    meter.feed({"000.00", "mV", Kind::Dc});
    TEST_ASSERT_DOUBLE_WITHIN(.2, 25, meter.shown());
    meter.feed({"024.00", "mV", Kind::Dc});
    TEST_ASSERT_DOUBLE_WITHIN(.2, hot, meter.session.statistics().minimum());
    TEST_ASSERT_EQUAL_UINT(2, meter.session.statistics().count());
}
void test_a_period_under_hold() { // The step under HOLD, the resume behind it: no wait starts again.
    Meter meter;
    meter.read(volts("1.8000"), 1.8);
    TEST_ASSERT_TRUE(meter.session.hold(true));
    for (unsigned i = 0; i < SwitchSettle::Skipped; ++i) meter.read(volts("00.000"), 1.8);
    TEST_ASSERT_TRUE(meter.session.hold(false));
    meter.read(volts("00.000"), 0);
    meter.period(2, 0, 1.8);
}
void test_a_function_change() { // Its zeros are drawn, and stay out of the statistics.
    Meter meter;
    meter.read(volts("1.8000"), 1.8);
    for (unsigned i = 0; i < 2; ++i) meter.read({"0.0000", "V", Kind::Ac}, 0);
    TEST_ASSERT_TRUE(!meter.session.statistics().count() && !meter.session.history().empty());
    meter.read({"0.7070", "V", Kind::Ac}, .707);
    meter.period(1, .707, .707, false);
}
void test_nothing_stops_the_accumulation() { // Whatever the controller sends, on both sides of any step.
    static constexpr const char *texts[] = {"0.0000", "00.000", "000.00", "2.2000", "22.000", "220.00", "23.030", "6.1000", "61.000",
                                            "-2.2000", "-22.000", "0.2200", "1.9000", "04.500", "--.--", "0L", "0L.", "12345", "00000"};
    std::mt19937 random(181);
    Meter meter;
    unsigned waiting = 0;
    for (unsigned i = 0; i < 100000; ++i) {
        const unsigned pick = random();
        const char *unit = pick >> 13 & 63 ? "V" : "A";
        const unsigned flags = (pick >> 20 & 1 ? unsigned(Automatic) : 0) | (pick >> 21 & 63 ? 0 : unsigned(Relative));
        meter.feed({texts[pick % (sizeof texts / sizeof *texts)], unit, pick >> 8 & 31 ? Kind::Dc : Kind::Ac, flags});
        waiting = meter.session.settled() || meter.session.released() ? 0 : waiting + 1;
        TEST_ASSERT_TRUE(waiting <= 2 * SwitchSettle::Skipped + 1); // Each zero can have the digits of a step before it.
    }
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_the_screen_never_waits);
    RUN_TEST(test_an_automatic_step_of_a_moving_input);
    RUN_TEST(test_the_zeros_of_a_step);
    RUN_TEST(test_a_real_zero_counts);
    RUN_TEST(test_real_jumps_count);
    RUN_TEST(test_the_ampere_hours);
    RUN_TEST(test_a_thermocouple);
    RUN_TEST(test_a_period_under_hold);
    RUN_TEST(test_a_function_change);
    RUN_TEST(test_nothing_stops_the_accumulation);
    return UNITY_END();
}
