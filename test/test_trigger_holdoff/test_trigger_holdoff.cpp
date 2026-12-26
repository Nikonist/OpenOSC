// The trigger's holdoff (TriggerSettings::holdoffUs, GitHub #377): its time from one accepted trigger to
// the next (TriggerHoldoff), and the records TriggerRecord cuts out of repeating pulse trains with it.
#include "openosc/acquisition/trigger_holdoff.hpp"
#include "openosc/acquisition/trigger_record.hpp"
#include <vector>
#include <unity.h>

using namespace openosc;
using namespace openosc::scope;

namespace {
using Stamp = TriggerHoldoff::Stamp;
constexpr uint32_t Core = 280000000;
// The stamp `us` microseconds after boot, both counters wrapped as the hardware's are.
Stamp at(uint64_t us, uint32_t hz = Core, uint32_t cycles0 = 0, uint32_t milliseconds0 = 0) {
    return {uint32_t(cycles0 + us * (hz / 1000000)), uint32_t(milliseconds0 + us / 1000), hz};
}

// Pulse trains sampled at one point a microsecond: `Pulses` pulses of 50 us, one a millisecond, the
// trains 40 ms apart. The record is far shorter than a train, so a capture re-arms inside it.
constexpr uint32_t Period = 40000, Pulses = 12, Spacing = 1000, Width = 50;
constexpr uint32_t Train = Pulses * Spacing;
bool high(uint64_t t) { return t % Period < Train && t % Period % Spacing < Width; }
bool rises(uint64_t t) { return high(t) && !high(t - 1); }

// The scope over that signal as CaptureDma and TriggerGate run it: the pre-trigger fill, what is left of
// the holdoff, the comparator's first edge after the arming (or Auto's timeout), then TriggerRecord.
class Bench {
public:
    explicit Bench(const TriggerSettings &settings) : settings_(settings) {}
    enum class Result { Triggered, Untriggered, None };
    // One capture from now on; `at` is the trigger point of its record.
    Result capture(uint64_t &trigger) {
        const uint64_t start = now_, left = holdoff_.remaining(settings_.holdoffUs, at(start));
        const uint64_t armed = std::max(start + Pre + Slack, start + (left + 999) / 1000);
        const uint64_t timeout = settings_.mode == TriggerMode::Auto ? armed + 20000 : UINT64_MAX;
        uint64_t event = armed + 1;
        while (event < timeout && !rises(event)) ++event;
        const bool comparator = event < timeout;
        const uint64_t cursor = event + Lag, end = cursor + Count - 1 - Pre + Slack; // The interrupt runs a little later.
        now_ = end + Rearm;
        const uint64_t first = std::max(start, end - Ring);
        std::vector<uint16_t> words(size_t(end - first));
        for (size_t i = 0; i < words.size(); ++i) words[i] = high(first + i) ? 20 : uint8_t(-20);
        FrameMetadata m;
        m.samples = m.ring = uint32_t(words.size()); m.layout = Layout::Linear; m.samplesPerSecond = {1000000, 1};
        m.channels[1].enabled = false;
        const uint16_t *banks[4] = {words.data()};
        const FrameView ring(m, banks, words.size());
        const uint32_t target = uint32_t(cursor - first), arm = armed <= first ? 0 : uint32_t(armed - first);
        const auto record = TriggerRecord::select(ring, settings_, Count, target, false, comparator, true, arm);
        if (!record.valid()) return Result::None;
        TEST_ASSERT_EQUAL(Count, record.metadata().samples);
        if (!record.metadata().triggered) return Result::Untriggered;
        trigger = first + record.metadata().origin + record.metadata().triggerIndex;
        TEST_ASSERT_TRUE(rises(trigger));
        holdoff_.accept(at(cursor), (int64_t(cursor) - int64_t(trigger)) * 1000);
        return Result::Triggered;
    }
    void run() { holdoff_.restart(); }
    void skipTo(uint64_t t) { now_ = t; }
    static constexpr uint32_t Count = 2048, Pre = (Count - 1) * 250 / 1000, Slack = Count / 32, Ring = 8192;

private:
    static constexpr uint32_t Lag = 3, Rearm = 700;
    TriggerSettings settings_;
    TriggerHoldoff holdoff_;
    uint64_t now_ = 1000000 * Period; // Far from zero: a second trip of the counters lies behind.
};
TriggerSettings edge(TriggerMode mode, uint32_t holdoffUs) {
    TriggerSettings s;
    s.mode = mode; s.holdoffUs = holdoffUs; s.position = 250; s.level = 0; s.reject = true;
    return s;
}
} // namespace

void setUp() {}
void tearDown() {}

void test_limits() {
    TriggerSettings s;
    TEST_ASSERT_EQUAL_UINT32(0, s.holdoffUs); // Off unless it is set.
    for (const uint32_t us : {0U, TriggerSettings::MinimumHoldoffUs, 25000U, TriggerSettings::MaximumHoldoffUs}) {
        s.holdoffUs = us; TEST_ASSERT_TRUE(s.valid());
    }
    for (const uint32_t us : {1U, TriggerSettings::MinimumHoldoffUs - 1, TriggerSettings::MaximumHoldoffUs + 1, UINT32_MAX}) {
        s.holdoffUs = us; TEST_ASSERT_FALSE(s.valid());
    }
    auto changed = TriggerSettings{};
    changed.holdoffUs = 1000;
    TEST_ASSERT_TRUE(changed != TriggerSettings{});          // A change of it starts a new acquisition,
    TEST_ASSERT_TRUE(changed.sameSearch(TriggerSettings{})); // and leaves a record's own edge where it is.
}
void test_remaining_time() {
    TriggerHoldoff h;
    TEST_ASSERT_EQUAL_UINT64(0, h.remaining(1000, at(0))); // Nothing accepted yet.
    h.accept(at(500), 0);
    TEST_ASSERT_EQUAL_UINT64(1000000, h.remaining(1000, at(500)));
    TEST_ASSERT_EQUAL_UINT64(400000, h.remaining(1000, at(1100)));
    TEST_ASSERT_EQUAL_UINT64(1000, h.remaining(1000, at(1499)));
    TEST_ASSERT_EQUAL_UINT64(0, h.remaining(1000, at(1500)));
    TEST_ASSERT_EQUAL_UINT64(0, h.remaining(1000, at(600))); // Over: no later clock value brings it back.
    // From the trigger point: the event 200 us after it, or 50 us before it.
    h.accept(at(500), 200000);
    TEST_ASSERT_EQUAL_UINT64(800000, h.remaining(1000, at(500)));
    h.accept(at(500), -50000);
    TEST_ASSERT_EQUAL_UINT64(1000000, h.remaining(1000, at(500))); // Never more than the holdoff itself.
    TEST_ASSERT_EQUAL_UINT64(950000, h.remaining(1000, at(600)));
    h.restart();
    TEST_ASSERT_EQUAL_UINT64(0, h.remaining(1000, at(600)));
    h.accept(at(0), 0);
    TEST_ASSERT_EQUAL_UINT64(0, h.remaining(0, at(0))); // Switched off.
}
// The cycle counter wraps every few seconds and the millisecond count after 49 days: the longest holdoff
// crosses both, at each core clock, to the nanosecond the cycles resolve.
void test_counter_wraps() {
    for (const uint32_t hz : {200000000U, 280000000U, 360000000U, 600000000U})
        for (const uint32_t cycles0 : {0U, 0x7fffffffU, 0xfffffff0U})
            for (const uint32_t milliseconds0 : {0U, 0xffffffffU, 0xfffff000U})
                for (const uint64_t us : {0ULL, 999ULL, 1000ULL, 7158278ULL, 7158279ULL, 9999999ULL}) {
                    TriggerHoldoff h;
                    h.accept(at(123, hz, cycles0, milliseconds0), 0);
                    TEST_ASSERT_EQUAL_UINT64((10000000 - us) * 1000,
                                             h.remaining(TriggerSettings::MaximumHoldoffUs, at(123 + us, hz, cycles0, milliseconds0)));
                }
    // Hours later, and the millisecond count read just before or after its tick.
    TEST_ASSERT_EQUAL_UINT64(36000ULL * 1000000000, TriggerHoldoff::elapsed(at(0), at(36000ULL * 1000000)));
    auto early = at(20000000); --early.milliseconds;
    TEST_ASSERT_EQUAL_UINT64(20ULL * 1000000000, TriggerHoldoff::elapsed(at(0), early));
}
// Performance profiles change the core clock between two captures: milliseconds alone, and never short.
void test_clock_change() {
    const auto from = at(1900);
    TEST_ASSERT_EQUAL_UINT64(0, TriggerHoldoff::elapsed(from, at(2100, 200000000))); // 0.2 ms, one tick.
    TEST_ASSERT_EQUAL_UINT64(48000000, TriggerHoldoff::elapsed(from, at(50100, 200000000))); // 48.2 ms.
    TriggerHoldoff h;
    h.accept(from, 0);
    TEST_ASSERT_EQUAL_UINT64(2000000, h.remaining(50000, at(50100, 200000000)));
    TEST_ASSERT_EQUAL_UINT64(0, h.remaining(50000, at(53000, 200000000)));
}
// The report's pulse trains. Without a holdoff the scope re-arms inside a train and most records start at
// a later pulse. One longer than the train and shorter than the period puts each at the first pulse.
void test_pulse_trains() {
    for (const auto mode : {TriggerMode::Normal, TriggerMode::Auto}) {
        Bench off(edge(mode, 0));
        unsigned inside = 0;
        for (unsigned n = 0; n < 40; ++n) {
            uint64_t t = 0;
            if (off.capture(t) == Bench::Result::Triggered && t % Period) ++inside;
        }
        TEST_ASSERT_GREATER_THAN(20, inside);
        for (const uint32_t holdoff : {13000U, 25000U, 39000U}) { // Up to just under the period.
            Bench bench(edge(mode, holdoff));
            uint64_t last = 0, t = 0;
            bench.skipTo(5000000ULL * Period + Train + 2000); // RUN in the gap: the first record is a train's start.
            unsigned triggered = 0;
            for (unsigned n = 0; n < 60 && triggered < 30; ++n) {
                if (bench.capture(t) != Bench::Result::Triggered) continue; // Auto's timeout in a gap.
                TEST_ASSERT_EQUAL_UINT64(0, t % Period);
                if (last) TEST_ASSERT_EQUAL_UINT64(Period, t - last); // And no train is missed.
                last = t; ++triggered;
            }
            TEST_ASSERT_EQUAL(30, triggered);
        }
        // Started inside a train it still settles on the first pulse once the holdoff ends in a gap.
        Bench bench(edge(mode, 30000));
        bench.skipTo(5000000ULL * Period + 5 * Spacing);
        uint64_t t = 0;
        unsigned settled = 0;
        for (unsigned n = 0; n < 40; ++n)
            if (bench.capture(t) == Bench::Result::Triggered) settled = t % Period ? 0 : settled + 1;
        TEST_ASSERT_GREATER_THAN(10, settled);
    }
}
// Whatever its length, no two accepted triggers are closer than the holdoff.
void test_spacing() {
    for (const auto mode : {TriggerMode::Normal, TriggerMode::Auto})
        for (const uint32_t holdoff : {100U, 2500U, 3300U, 7777U, 10010U, 95000U}) {
            Bench bench(edge(mode, holdoff));
            uint64_t last = 0, t = 0;
            for (unsigned n = 0; n < 60; ++n) {
                if (bench.capture(t) != Bench::Result::Triggered) continue;
                if (last) TEST_ASSERT_TRUE(t - last >= holdoff);
                last = t;
            }
        }
}
// Single arms a new acquisition each time: the first pulse after it, whatever came before.
void test_single() {
    Bench bench(edge(TriggerMode::Single, TriggerSettings::MaximumHoldoffUs));
    const uint64_t base = 5000000ULL * Period;
    uint64_t t = 0;
    bench.skipTo(base + 5 * Spacing + 200);
    TEST_ASSERT_TRUE(bench.capture(t) == Bench::Result::Triggered);
    TEST_ASSERT_EQUAL_UINT64(base + 6 * Spacing, t);
    bench.run(); // SINGLE again.
    TEST_ASSERT_TRUE(bench.capture(t) == Bench::Result::Triggered);
    TEST_ASSERT_TRUE(t < base + Train);
}
// The search of the ring itself: the pulses from before the arming belong to the train held off. They
// are in the pre-trigger history, and a comparator event can lie closer to them than to its own edge.
void test_edges_before_the_arming() {
    constexpr uint32_t Samples = 4096, Count = 1024, Old = 2000, New = 2050, Wide = 10, Armed = 2015, Event = 2020;
    std::vector<uint16_t> words(Samples, uint8_t(-20));
    for (const uint32_t p : {Old, New}) for (uint32_t i = 0; i < Wide; ++i) words[p + i] = 20;
    FrameMetadata m;
    m.samples = m.ring = Samples; m.layout = Layout::Linear; m.samplesPerSecond = {1000000, 1}; m.channels[1].enabled = false;
    const uint16_t *banks[4] = {words.data()};
    const FrameView ring(m, banks, Samples);
    for (const auto type : {TriggerType::Edge, TriggerType::Width})
        for (const auto mode : {TriggerMode::Auto, TriggerMode::Normal, TriggerMode::Single}) {
            auto s = edge(mode, 5000);
            s.type = type; s.reject = false; s.minimumNs = 5000; // Every pulse is wider than 5 us.
            const auto select = [&](bool forced = false) {
                const auto r = TriggerRecord::select(ring, s, Count, Event, forced, !forced, true, Armed);
                return r.valid() && r.metadata().triggered ? r.metadata().origin + r.metadata().triggerIndex : 0;
            };
            const uint32_t tail = type == TriggerType::Edge ? 0 : Wide; // Pulse width: the trailing crossing.
            // Auto takes an edge near its event only: the wide pulse's end is too far, the record untriggered.
            TEST_ASSERT_EQUAL(mode == TriggerMode::Auto && tail ? 0 : New + tail, select());
            TEST_ASSERT_EQUAL(Old + tail, select(true)); // A force takes the ring as it is.
            s.holdoffUs = 0;
            TEST_ASSERT_EQUAL(Old + tail, select());
        }
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_limits);
    RUN_TEST(test_remaining_time);
    RUN_TEST(test_counter_wraps);
    RUN_TEST(test_clock_change);
    RUN_TEST(test_pulse_trains);
    RUN_TEST(test_spacing);
    RUN_TEST(test_single);
    RUN_TEST(test_edges_before_the_arming);
    return UNITY_END();
}
