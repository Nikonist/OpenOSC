// The f and T of a window too short to resolve them, from the hardware counter (Short window f/T > From the
// counter), as the readouts show them on successive records (GitHub #679): "~" for a window with less than a
// period, none from a whole one on, and neither the mark nor the gap after a tag comes and goes.
#include "openosc/acquisition/measurements.hpp"
#include "openosc/ui/components/elements.hpp"
#include "openosc/ui/components/readout_row.hpp"
#include <cstdio>
#include <string>
#include <unity.h>

using namespace openosc;
using namespace openosc::ui;
using scope::CounterFallback;
using scope::CounterQuality;
using scope::CounterReading;
using scope::Measurement;
using Use = CounterFallback::Use;
using Layout = ScopeFooterLayout;

void setUp() {}
void tearDown() {}

namespace {
constexpr double Half = .5, Whole = 1, Wide = 1.2; // Periods in the window.
CounterReading count(double hertz, uint32_t startMs, uint32_t endMs, CounterQuality quality = CounterQuality::Clean) {
    CounterReading r;
    r.hertz = hertz; r.valid = true; r.quality = quality; r.startMs = startMs; r.endMs = endMs;
    return r;
}
Use judge(const CounterReading &reading, uint32_t recordMs, double periods) {
    return CounterFallback::judge(reading, uint64_t(recordMs) * 1000, periods / reading.hertz);
}
// One channel's panel, painted again and again: two readings of a record, the second one's value given.
struct Panel {
    ReadoutRow::Held held[ReadoutRow::Items];
    std::string paint(const scope::Measurements &values, Measurement first, Measurement second, double beside) {
        ReadoutRow::Item items[ReadoutRow::Items];
        const auto shown = ReadoutText::presentation(values, first);
        items[0].kind = unsigned(first);
        items[0].valid = values.value(first, items[0].value);
        if (items[0].valid) { items[0].mark = shown.mark; items[0].limit = shown.limit; }
        items[1].kind = unsigned(second);
        items[1].valid = true;
        items[1].value = beside;
        for (unsigned i = 0; i < ReadoutRow::Items; ++i) if (held[i].kind == items[i].kind) items[i].prefer = held[i].prefix;
        ReadoutRow::Placed placed[ReadoutRow::Items];
        ReadoutRow::fit(items, Layout::TextWidth, Layout::CellWidth, placed, &held);
        const auto &parts = placed[0].parts;
        return std::string(parts.tag) + (parts.tagWidth > Elements::textWidth(parts.tag, parts.size) ? " " : "") + parts.value;
    }
};
scope::Measurements measured(const CounterReading &reading, uint32_t recordMs, double periods) {
    scope::Measurements values;
    CounterFallback::apply(values, reading, uint64_t(recordMs) * 1000, periods / 1000);
    return values;
}
} // namespace

void test_the_calibration_signal() { // 1 kHz on CH1, nothing on CH2: the counter states one count a second.
    static constexpr struct { double periods; const char *frequency, *period; } cases[] = {
        {Half, "f ~1kHz", "T ~1ms"}, {Whole, "f 1kHz", "T 1ms"}, {Wide, "f 1kHz", "T 1ms"}};
    for (const auto &c : cases) {
        scope::CounterWindow counter;
        uint32_t counts[2]{};
        counter.begin(counts, 0, 0, 1000000, 280000000);
        Panel frequency, period;
        unsigned results = 0, cycles = 0;
        uint32_t sequence = counter.snapshot().sequence;
        for (uint32_t now = 10; now < 12000; now += 10) {
            counts[0] = now;
            counter.observe(counts, now * 1000, now);
            cycles += counter.snapshot().sequence != sequence;
            sequence = counter.snapshot().sequence;
            if (!cycles || now % 250) continue; // The readouts' period.
            const auto values = measured(counter.snapshot().channels[0], now - 20, c.periods);
            TEST_ASSERT_EQUAL_STRING(c.frequency, frequency.paint(values, Measurement::Frequency, Measurement::PeakToPeak, 3.28).c_str());
            TEST_ASSERT_EQUAL_STRING(c.period, period.paint(values, Measurement::Period, Measurement::PeakToPeak, 3.28).c_str());
            ++results;
        }
        TEST_ASSERT_TRUE(cycles >= 10 && results >= 40);
    }
}
void test_what_a_window_and_a_count_allow() {
    const auto fresh = count(1000, 9000, 10000);
    TEST_ASSERT_TRUE(judge(fresh, 10000, Half) == Use::Approximate && judge(fresh, 10000, .98) == Use::Approximate);
    TEST_ASSERT_TRUE(judge(fresh, 10000, .999) == Use::Clean && judge(fresh, 10000, 3.99) == Use::Clean); // A point short of one period.
    TEST_ASSERT_TRUE(judge(fresh, 10000, 4) == Use::None); // The record's own business.
    // Current until the next count is due, then approximate, then stale.
    TEST_ASSERT_TRUE(judge(fresh, 11500, Wide) == Use::Clean && judge(fresh, 11501, Wide) == Use::Approximate);
    TEST_ASSERT_TRUE(judge(fresh, 13000, Wide) == Use::Approximate && judge(fresh, 13001, Wide) == Use::None);
    const auto fast = count(1e6, 9900, 10000); // A cycle of 0.1 s.
    TEST_ASSERT_TRUE(judge(fast, 10600, Wide) == Use::Clean && judge(fast, 10601, Wide) == Use::Approximate);
    const auto slow = count(.2, 5000, 10000); // One timed period of 5 s: the value stays until the next edge.
    TEST_ASSERT_TRUE(judge(slow, 14900, Wide) == Use::Clean && judge(slow, 14900, Half) == Use::Approximate);
    TEST_ASSERT_TRUE(judge(slow, 15501, Wide) == Use::None);
    TEST_ASSERT_TRUE(judge(fresh, 8500, Wide) == Use::Clean && judge(fresh, 8499, Wide) == Use::None); // A held record of an earlier moment.
    TEST_ASSERT_TRUE(judge(count(1000, 0xfffffe00U, 0x100U), 0x400U, Wide) == Use::Clean); // Across the clock's wrap.
    for (const auto quality : {CounterQuality::Filtered, CounterQuality::Unverified})
        TEST_ASSERT_TRUE(judge(count(1000, 9000, 10000, quality), 10000, Wide) == Use::Approximate);
    for (const auto quality : {CounterQuality::Uncertain, CounterQuality::Changing})
        TEST_ASSERT_TRUE(judge(count(1000, 9000, 10000, quality), 10000, Wide) == Use::None);
    auto absent = fresh;
    absent.valid = false;
    TEST_ASSERT_TRUE(judge(absent, 10000, Wide) == Use::None);
    TEST_ASSERT_TRUE(CounterFallback::judge(count(0, 9000, 10000), 10000000, 1) == Use::None);
}
void test_a_change_of_source() { // The record's own f, the count, none, and the count again.
    scope::SignalSummary summary;
    summary.valid = summary.hasFrequency = true;
    summary.frequencyHz = 1010;
    summary.frequencySource = scope::FrequencySource::Edges;
    summary.frequencySpan = 280;
    auto own = scope::Measurements::calculate(summary, {});
    TEST_ASSERT_FALSE(CounterFallback::apply(own, count(1000, 9000, 10000), 10000000, 1e-3)); // It wins.
    TEST_ASSERT_TRUE(own.frequencySource() == scope::FrequencySource::Edges);
    Panel panel;
    const auto paint = [&](const scope::Measurements &values) { return panel.paint(values, Measurement::Frequency, Measurement::PeakToPeak, 3.28); };
    const auto reading = count(1000, 9000, 10000);
    TEST_ASSERT_EQUAL_STRING("f 1.01kHz", paint(own).c_str());
    TEST_ASSERT_EQUAL_STRING("f 1kHz", paint(measured(reading, 10000, Whole)).c_str());
    TEST_ASSERT_EQUAL_STRING("f --", paint(measured(reading, 14000, Whole)).c_str());
    TEST_ASSERT_EQUAL_STRING("f ~1kHz", paint(measured(reading, 10000, Half)).c_str());
}
void test_the_gap_after_the_tag_stays() { // A duty that turns between 0.05 and 0.0502 % beside a steady f.
    for (const double periods : {Half, Whole}) {
        const auto values = measured(count(1000, 9000, 10000), 10000, periods);
        const std::string value = periods < 1 ? "~1kHz" : "1kHz";
        Panel panel;
        const auto paint = [&](Measurement second, double beside) { return panel.paint(values, Measurement::Frequency, second, beside); };
        TEST_ASSERT_EQUAL_STRING(("f " + value).c_str(), paint(Measurement::Duty, .05).c_str());
        for (unsigned i = 0; i < 6; ++i) // The wider value takes the gap once, for as long as the row has these readings.
            TEST_ASSERT_EQUAL_STRING(("f" + value).c_str(), paint(Measurement::Duty, i % 2 ? .05 : .0502).c_str());
        TEST_ASSERT_EQUAL_STRING(("f " + value).c_str(), paint(Measurement::PeakToPeak, 3.28).c_str()); // Others start afresh.
    }
}

int main() {
    lv_init();
    UNITY_BEGIN();
    RUN_TEST(test_the_calibration_signal);
    RUN_TEST(test_what_a_window_and_a_count_allow);
    RUN_TEST(test_a_change_of_source);
    RUN_TEST(test_the_gap_after_the_tag_stays);
    return UNITY_END();
}
