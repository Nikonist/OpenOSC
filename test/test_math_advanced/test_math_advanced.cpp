// Advanced MATH (docs/SCOPE_MATH.md) through plot::Source: the product and quotient of two inputs, the integral,
// derivative, filters, mains notch and average of one, their units and reach, and the refusals.
#include "openosc/ui/scope/source.hpp"
#include <unity.h>
#include <cmath>
#include <vector>

using namespace openosc;
using namespace openosc::plot;
void setUp() {}
void tearDown() {}
namespace {
constexpr double Pi = 3.14159265358979323846;
struct Record {
    std::vector<uint16_t> words;
    scope::FrameMetadata metadata;
    const uint16_t *banks[4]{};
    template <class F, class G> Record(uint32_t samples, uint32_t rate, F ch1, G ch2) : words(samples) {
        for (uint32_t i = 0; i < samples; ++i)
            words[i] = uint16_t(uint8_t(int8_t(std::lround(std::clamp(ch1(i), -128.0, 127.0)))) |
                                uint16_t(uint8_t(int8_t(std::lround(std::clamp(ch2(i), -128.0, 127.0))))) << 8);
        metadata.samples = metadata.ring = samples;
        metadata.samplesPerSecond = {rate, 1};
        metadata.layout = scope::Layout::Linear;
        for (auto &c : metadata.channels) { c.enabled = c.calibrated = true; c.voltsPerCode = 0.04; c.millivoltsPerDivision = 1000; }
        banks[0] = words.data();
    }
    scope::FrameView view() const { return scope::FrameView(metadata, banks, words.size()); }
};
Options with(Math m, unsigned input = 0) {
    Options o; o.math = m; o.mathInput = uint8_t(input); return o;
}
double volts(int32_t q8, const Source &s) { return q8 * s.mathUnitPerQ8(); }
} // namespace

void test_product_and_quotient_in_their_units() {
    const Record r(4000, 1000000, [](uint32_t) { return 50.0; }, [](uint32_t) { return 25.0; }); // 2 V and 1 V.
    Statistics st;
    auto frame = r.view();
    auto o = with(Math::Multiply);
    Source m(frame, o, st);
    TEST_ASSERT_TRUE(m.enabled(2) && m.advanced() && m.prepareMath(0, 4000, 13));
    TEST_ASSERT_DOUBLE_WITHIN(0.01, 2.0, volts(m.mathAt(100), m)); // 2 V x 1 V = 2 V².
    TEST_ASSERT_EQUAL_STRING("V\xc2\xb2", m.mathUnit());
    o = with(Math::Divide);
    Source d(frame, o, st);
    TEST_ASSERT_TRUE(d.prepareMath(0, 4000, 13));
    TEST_ASSERT_DOUBLE_WITHIN(0.01, 2.0, volts(d.mathAt(100), d)); // 2 V / 1 V.
    TEST_ASSERT_EQUAL_STRING("", d.mathUnit());
}
// A current probe on either input (GitHub #324): 2 V or A on CH1, 1 V or A on CH2 behind 10 A/V.
void test_units_of_voltage_and_current_inputs() {
    using scope::ProbeKind;
    Record r(4000, 1000000, [](uint32_t) { return 50.0; }, [](uint32_t) { return 25.0; });
    r.metadata.channels[1].voltsPerCode = 0.004;
    r.metadata.channels[1].probeNumerator = 10;
    Statistics st;
    auto frame = r.view();
    const struct { ProbeKind ch1, ch2; Math math; const char *unit; double value; } cases[] = {
        {ProbeKind::Voltage, ProbeKind::Current, Math::Multiply, "W", 2},
        {ProbeKind::Current, ProbeKind::Voltage, Math::Multiply, "W", 2},
        {ProbeKind::Current, ProbeKind::Current, Math::Multiply, "A\xc2\xb2", 2},
        {ProbeKind::Voltage, ProbeKind::Current, Math::Divide, "\xce\xa9", 2},
        {ProbeKind::Current, ProbeKind::Voltage, Math::Divide, "S", 2},
        {ProbeKind::Current, ProbeKind::Current, Math::Divide, "", 2},
        {ProbeKind::Current, ProbeKind::Current, Math::Add, "A", 3},
        {ProbeKind::Current, ProbeKind::Current, Math::Subtract, "A", 1},
    };
    for (const auto &c : cases) {
        r.metadata.channels[0].probeKind = c.ch1;
        r.metadata.channels[1].probeKind = c.ch2;
        const auto view = r.view();
        const auto o = with(c.math);
        Source s(view, o, st);
        TEST_ASSERT_TRUE(s.enabled(2) && s.prepareMath(0, 4000, 13));
        TEST_ASSERT_EQUAL_STRING(c.unit, s.mathUnit());
        int32_t values[3];
        TEST_ASSERT_TRUE(s.sample(100, values));
        TEST_ASSERT_DOUBLE_WITHIN(0.02, c.value, volts(values[2], s));
    }
    // Volts and amperes never add up.
    r.metadata.channels[0].probeKind = ProbeKind::Voltage;
    r.metadata.channels[1].probeKind = ProbeKind::Current;
    const auto mixed = r.view();
    for (const auto math : {Math::Add, Math::Subtract}) {
        const auto o = with(math);
        Source s(mixed, o, st);
        TEST_ASSERT_FALSE(s.enabled(2));
        TEST_ASSERT_TRUE(s.mathIssue() == MathIssue::Inputs);
    }
    // One input: its own unit, whatever the other channel has.
    const struct { Math math; const char *unit; } own[] = {{Math::Integral, "A\xc2\xb7s"}, {Math::Derivative, "A/s"}, {Math::Average, "A"}};
    for (const auto &c : own) {
        const auto o = with(c.math, 1);
        Source s(mixed, o, st);
        TEST_ASSERT_TRUE(s.enabled(2) && s.prepareMath(0, 4000, 13));
        TEST_ASSERT_EQUAL_STRING(c.unit, s.mathUnit());
    }
}
void test_integral_and_derivative_of_a_ramp() {
    // CH1 a ramp of one code (0.04 V) a sample at 1 MS/s: 40 kV/s. Then a flat 1 V, integrated from the left edge.
    const Record r(200, 1000000, [](uint32_t i) { return -100.0 + i; }, [](uint32_t) { return 0.0; });
    Statistics st;
    auto frame = r.view();
    auto o = with(Math::Derivative);
    Source s(frame, o, st);
    TEST_ASSERT_TRUE(s.prepareMath(0, 200, 6.7));
    TEST_ASSERT_DOUBLE_WITHIN(400, 40000, volts(s.mathAt(100), s));
    TEST_ASSERT_EQUAL_STRING("V/s", s.mathUnit());
    const Record flat(2000, 1000000, [](uint32_t) { return 25.0; }, [](uint32_t) { return 0.0; }); // 1 V.
    auto f = flat.view();
    o = with(Math::Integral);
    Source in(f, o, st);
    TEST_ASSERT_TRUE(in.prepareMath(500, 1500, 3.3));
    TEST_ASSERT_DOUBLE_WITHIN(2e-6, 1e-3, volts(in.mathAt(1499), in)); // 1 V for 1 ms: 1 mV·s.
    TEST_ASSERT_DOUBLE_WITHIN(2e-6, 0.5e-3, volts(in.mathAt(999), in));
    TEST_ASSERT_DOUBLE_WITHIN(2e-6, 0.25e-3, volts(in.mathAt(749), in)); // Backwards: summed again from the edge.
}
void test_filters_pass_and_stop() {
    // 1 kHz plus 50 kHz at 1 MS/s; low-pass at 5 kHz keeps the first, high-pass at 20 kHz the second.
    const auto signal = [](uint32_t i) { return 40 * std::sin(2 * Pi * 1000 * i / 1e6) + 40 * std::sin(2 * Pi * 50000 * i / 1e6); };
    const Record r(20000, 1000000, signal, [](uint32_t) { return 0.0; });
    Statistics st;
    auto frame = r.view();
    auto o = with(Math::LowPass);
    o.mathCutoff(8); // 5 kHz
    Source lp(frame, o, st);
    TEST_ASSERT_TRUE(lp.prepareMath(10000, 20000, 33));
    double worst = 0;
    for (uint32_t i = 10000; i < 20000; ++i)
        worst = std::max(worst, std::fabs(lp.mathAt(i) / 256.0 - 40 * std::sin(2 * Pi * 1000 * i / 1e6 - 0.3)));
    TEST_ASSERT_TRUE(worst < 16); // The 50 kHz part is down 40 dB; a small phase shift of the 1 kHz one.
    o = with(Math::HighPass);
    o.mathCutoff(10); // 20 kHz
    Source hp(frame, o, st);
    TEST_ASSERT_TRUE(hp.prepareMath(10000, 20000, 33));
    double low = 1e9, high = -1e9;
    for (uint32_t i = 10000; i < 20000; ++i) { low = std::min(low, hp.mathAt(i) / 256.0); high = std::max(high, hp.mathAt(i) / 256.0); }
    TEST_ASSERT_TRUE(high - low > 60 && high - low < 100); // The 50 kHz part (80 p-p), the 1 kHz one gone.
    o.mathCutoff(15); // 1 MHz: above half the rate.
    Source no(frame, o, st);
    TEST_ASSERT_FALSE(no.prepareMath(0, 20000, 33));
    TEST_ASSERT_EQUAL_INT(int(MathIssue::Cutoff), int(no.mathIssue()));
}
void test_notch_removes_hum_and_keeps_the_signal() {
    // 50 Hz hum and its 3rd harmonic over a 1 kHz tone, at 100 kS/s, 40 ms on screen.
    const auto signal = [](uint32_t i) {
        const double t = i / 1e5;
        return 30 * std::sin(2 * Pi * 50 * t + 0.4) + 10 * std::sin(2 * Pi * 150 * t) + 20 * std::sin(2 * Pi * 1000 * t);
    };
    const Record r(4000, 100000, signal, [](uint32_t) { return 0.0; });
    Statistics st;
    auto frame = r.view();
    auto o = with(Math::Notch50);
    Source n(frame, o, st);
    TEST_ASSERT_TRUE(n.prepareMath(0, 4000, 13));
    double worst = 0;
    for (uint32_t i = 0; i < 4000; ++i) worst = std::max(worst, std::fabs(n.mathAt(i) / 256.0 - 20 * std::sin(2 * Pi * 1000 * i / 1e5)));
    TEST_ASSERT_TRUE(worst < 2.5); // Quantisation and the tone's leakage into the fit.
    TEST_ASSERT_FALSE(n.prepareMath(0, 1000, 3)); // 10 ms: less than one period.
    TEST_ASSERT_EQUAL_INT(int(MathIssue::Period), int(n.mathIssue()));
}
void test_average_and_inputs() {
    const Record r(4000, 1000000, [](uint32_t i) { return (i & 1) ? 40.0 : -40.0; }, [](uint32_t) { return 20.0; });
    Statistics st;
    auto frame = r.view();
    auto o = with(Math::Average);
    o.mathPoints(3); // 16
    Source a(frame, o, st);
    TEST_ASSERT_TRUE(a.prepareMath(0, 4000, 13));
    for (uint32_t i = 100; i < 200; ++i) TEST_ASSERT_INT_WITHIN(1, 0, a.mathAt(i)); // A square of 2 points averaged away.
    o = with(Math::Average, 1);
    Source b(frame, o, st);
    TEST_ASSERT_TRUE(b.prepareMath(0, 4000, 13));
    TEST_ASSERT_INT_WITHIN(1, 20 * 256, b.mathAt(500)); // CH2's own.
    Record off = r;
    off.banks[0] = off.words.data();
    off.metadata.channels[1].enabled = false;
    auto offFrame = off.view();
    Source none(offFrame, o, st); // CH2 off: no trace, whatever CH1 does.
    TEST_ASSERT_FALSE(none.enabled(2));
    TEST_ASSERT_EQUAL_INT(int(MathIssue::Inputs), int(none.mathIssue()));
    o = with(Math::Average, 0);
    Source one(offFrame, o, st); // CH1 alone is enough.
    TEST_ASSERT_TRUE(one.enabled(2));
}

void test_inputs_on_different_ranges() {
    // CH2 on a ten times coarser range: 5 of its codes are 2 V, as CH1's 50.
    Record r(4000, 1000000, [](uint32_t) { return 50.0; }, [](uint32_t) { return 5.0; });
    r.metadata.channels[1].voltsPerCode = 0.4;
    Statistics st;
    auto frame = r.view();
    auto o = with(Math::Multiply);
    Source m(frame, o, st);
    TEST_ASSERT_TRUE(m.prepareMath(0, 4000, 13));
    TEST_ASSERT_DOUBLE_WITHIN(0.02, 4.0, volts(m.mathAt(10), m));
    // The reach follows both full scales: CH2's ten times larger span gives a ten times larger division.
    Record same(4000, 1000000, [](uint32_t) { return 50.0; }, [](uint32_t) { return 5.0; });
    auto sameFrame = same.view();
    Source unit(sameFrame, o, st);
    TEST_ASSERT_DOUBLE_WITHIN(0.01, 10.0, m.mathDivisionQ8(8) / unit.mathDivisionQ8(8));
    o = with(Math::Divide);
    Source d(frame, o, st);
    TEST_ASSERT_TRUE(d.prepareMath(0, 4000, 13));
    TEST_ASSERT_DOUBLE_WITHIN(0.01, 1.0, volts(d.mathAt(10), d));
}
void test_division_threshold_is_the_divisors_own_code() {
    // CH2 ten times finer: 3 of its codes (12 mV) divide CH1's one (40 mV), far from saturation.
    Record r(100, 1000000, [](uint32_t) { return 1.0; }, [](uint32_t i) { return i < 50 ? 3.0 : 0.0; });
    r.metadata.channels[1].voltsPerCode = 0.004;
    Statistics st;
    auto frame = r.view();
    auto o = with(Math::Divide);
    Source d(frame, o, st);
    TEST_ASSERT_TRUE(d.prepareMath(0, 100, 1));
    TEST_ASSERT_DOUBLE_WITHIN(0.01, 40.0 / 12, volts(d.mathAt(10), d));
    TEST_ASSERT_EQUAL_INT(Source::MathLimitQ8, d.mathAt(60)); // A divisor of zero codes: saturated, CH1's sign.
}
void test_integral_is_zero_at_the_left_edge() {
    // A ramp of one code a sample (0.04 V) at 1 MS/s, integrated from a fractional edge at 100.25.
    const Record r(400, 1000000, [](uint32_t i) { return -200.0 + i; }, [](uint32_t) { return 0.0; });
    Statistics st;
    auto frame = r.view();
    auto o = with(Math::Integral);
    Source in(frame, o, st);
    TEST_ASSERT_TRUE(in.prepareMath(100, 300, 1, 100.25));
    const auto exact = [](double t) { return 0.04 * ((t * t / 2 - 200 * t) - (100.25 * 100.25 / 2 - 200 * 100.25)) * 1e-6; };
    const double step = in.mathUnitPerQ8() * 0.6; // Below one Q8 of the trace.
    TEST_ASSERT_DOUBLE_WITHIN(step, exact(299), volts(in.mathAt(299), in));
    TEST_ASSERT_DOUBLE_WITHIN(step, exact(101), volts(in.mathAt(101), in));
    TEST_ASSERT_DOUBLE_WITHIN(step, exact(97), volts(in.mathAt(97), in)); // Left of the edge: negative area.
    TEST_ASSERT_DOUBLE_WITHIN(step, exact(250), volts(in.mathAt(250), in));
    Source whole(frame, o, st);
    TEST_ASSERT_TRUE(whole.prepareMath(100, 300, 1, 100));
    TEST_ASSERT_EQUAL_INT(0, whole.mathAt(100));
}
void test_any_index_order_gives_the_same_values() {
    const auto signal = [](uint32_t i) { return 30 * std::sin(2 * Pi * 50 * i / 1e4) + 20 * std::sin(2 * Pi * 700 * i / 1e4) + ((i * 7919) % 13); };
    const Record r(6000, 10000, signal, [](uint32_t) { return 0.0; });
    Statistics st;
    auto frame = r.view();
    for (const Math op : {Math::Integral, Math::LowPass, Math::HighPass, Math::Notch50, Math::Average, Math::Derivative}) {
        auto o = with(op);
        o.mathCutoff(4); // 200 Hz
        o.mathPoints(4); // 32
        Source ordered(frame, o, st), shuffled(frame, o, st);
        TEST_ASSERT_TRUE(ordered.prepareMath(1000, 5000, 4, 1000.5));
        TEST_ASSERT_TRUE(shuffled.prepareMath(1000, 5000, 4, 1000.5));
        // The filters start again eight time constants back, settled on that point: a small transient remains.
        const int tolerance = op == Math::LowPass || op == Math::HighPass ? 32 : 1;
        std::vector<int32_t> values(6000);
        for (uint32_t i = 990; i < 5010; ++i) values[i] = ordered.mathAt(i);
        for (uint32_t k = 0; k < 400; ++k) {
            const uint32_t i = 993 + (k * 2654435761U) % 4012; // Forwards, backwards, near and far.
            TEST_ASSERT_INT_WITHIN(tolerance, values[i], shuffled.mathAt(i));
            for (uint32_t j = i - 3; j < i + 5; ++j) TEST_ASSERT_INT_WITHIN(tolerance, values[j], shuffled.mathAt(j)); // Sinc's reach.
        }
    }
}
void test_notch_keeps_what_its_aliases_would_remove() {
    // 260 S/s: the 3rd harmonic (150 Hz) would alias to 110 Hz, where this tone is.
    const auto tone = [](uint32_t i) { return 20 * std::sin(2 * Pi * 110 * i / 260.0); };
    const Record r(520, 260, [&](uint32_t i) { return 30 * std::sin(2 * Pi * 50 * i / 260.0 + 0.3) + tone(i); }, [](uint32_t) { return 0.0; });
    Statistics st;
    auto frame = r.view();
    auto o = with(Math::Notch50);
    Source n(frame, o, st);
    TEST_ASSERT_TRUE(n.prepareMath(0, 520, 1));
    double worst = 0;
    for (uint32_t i = 0; i < 520; ++i) worst = std::max(worst, std::fabs(n.mathAt(i) / 256.0 - tone(i)));
    TEST_ASSERT_TRUE(worst < 2.5);
    // 200 S/s: the 2nd harmonic sits at Nyquist and the 3rd on the mains' own alias; the fundamental alone is fitted.
    const Record low(400, 200, [](uint32_t i) { return 30 * std::sin(2 * Pi * 50 * i / 200.0 + 0.7) + 20 * std::sin(2 * Pi * 10 * i / 200.0); },
                     [](uint32_t) { return 0.0; });
    auto lowFrame = low.view();
    Source slow(lowFrame, o, st);
    TEST_ASSERT_TRUE(slow.prepareMath(0, 400, 1));
    worst = 0;
    for (uint32_t i = 0; i < 400; ++i) worst = std::max(worst, std::fabs(slow.mathAt(i) / 256.0 - 20 * std::sin(2 * Pi * 10 * i / 200.0)));
    TEST_ASSERT_TRUE(worst < 2.5);
    // 100 S/s: the mains itself is at Nyquist.
    const Record none(400, 100, [](uint32_t) { return 0.0; }, [](uint32_t) { return 0.0; });
    auto noneFrame = none.view();
    Source refused(noneFrame, o, st);
    TEST_ASSERT_FALSE(refused.prepareMath(0, 400, 1));
    TEST_ASSERT_EQUAL_INT(int(MathIssue::Cutoff), int(refused.mathIssue()));
}

void test_notch60_preserves_dc_over_a_fractional_period_window() {
    const Record r(4096, 48000, [](uint32_t i) {
        const double a = 2 * Pi * 60 * i / 48000;
        return 14 + 25 * std::cos(a) + 15 * std::sin(2 * a) - 12 * std::cos(3 * a + 0.7);
    }, [](uint32_t) { return 0.0; });
    Statistics st;
    auto frame = r.view();
    auto o = with(Math::Notch60);
    Source source(frame, o, st);
    TEST_ASSERT_TRUE(source.prepareMath(271, 1438, 4));
    for (uint32_t i = 271; i < 1438; ++i)
        TEST_ASSERT_INT_WITHIN(2 * 256, 14 * 256, source.mathAt(i));
}

void test_long_notch_does_not_alias_high_frequencies_into_mains() {
    // At 2 kS/s, fitting only every second point mistakes a 950 Hz tone for 50 Hz hum.
    constexpr uint32_t count = 100000, first = 131;
    const auto signal = [](uint32_t i) { return 32 * std::sin(2 * Pi * 950 * i / 2000 + 0.2); };
    const Record r(count + first, 2000, [&](uint32_t i) {
        return signal(i) + 18 * std::cos(2 * Pi * 50 * i / 2000);
    }, [](uint32_t) { return 0.0; });
    Statistics st;
    auto frame = r.view();
    auto o = with(Math::Notch50);
    Source source(frame, o, st);
    TEST_ASSERT_TRUE(source.prepareMath(first, first + count, 333));
    double worst = 0;
    for (uint32_t i = first; i < first + count; ++i)
        worst = std::max(worst, std::fabs(source.mathAt(i) / 256.0 - signal(i)));
    TEST_ASSERT_TRUE(worst < 2.5);
}

void test_single_mains_cycle_at_maximum_depth() {
    constexpr uint32_t count = 524288;
    const Record r(count, 50 * count, [](uint32_t) { return 0.0; }, [](uint32_t i) {
        const double a = 2 * Pi * i / count;
        return -27 + 45 * std::sin(a) - 11 * std::cos(2 * a) + 14 * std::sin(3 * a + 0.8);
    });
    Statistics st;
    auto frame = r.view();
    auto o = with(Math::Notch50, 1);
    Source source(frame, o, st);
    TEST_ASSERT_TRUE(source.prepareMath(0, count, 1748));
    double worst = 0;
    for (uint32_t i = 0; i < count; ++i)
        worst = std::max(worst, std::fabs(source.mathAt(i) / 256.0 + 27));
    TEST_ASSERT_TRUE(worst < 1.0);
    TEST_ASSERT_INT_WITHIN(256, -27 * 256, source.mathAt(17));
    TEST_ASSERT_INT_WITHIN(256, -27 * 256, source.mathAt(count - 1));
}

void test_interleaved_math_at_interpolated_positions() {
    scope::FrameMetadata m;
    m.samples = m.ring = 64;
    m.samplesPerSecond = {1000000, 1};
    m.layout = scope::Layout::InterleavedCh1;
    m.channels[0].enabled = m.channels[0].calibrated = true;
    m.channels[0].voltsPerCode = .04;
    m.channels[0].millivoltsPerDivision = 1000;
    m.channels[1].enabled = false;
    uint16_t words[8];
    for (auto &word : words) word = 0x1919; // 1 V on both ADCs.
    const uint16_t *banks[4] = {words, words, words, words};
    const scope::FrameView frame(m, banks, 8);
    TEST_ASSERT_TRUE(frame.valid());
    Statistics statistics;
    for (auto method : {Interpolation::Linear, Interpolation::Spline, Interpolation::Sinc}) {
        auto o = with(Math::Average);
        o.interpolation = method;
        o.channels[0].visible = false; // The selected input still feeds MATH.
        Source source(frame, o, statistics);
        TEST_ASSERT_TRUE(source.prepareMath(10, 20, 0.1));
        int32_t values[3];
        TEST_ASSERT_TRUE(source.interpolate((12LL << 16) + 32768, values));
        TEST_ASSERT_DOUBLE_WITHIN(.0002, 1., volts(values[2], source));
    }
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_product_and_quotient_in_their_units);
    RUN_TEST(test_units_of_voltage_and_current_inputs);
    RUN_TEST(test_integral_and_derivative_of_a_ramp);
    RUN_TEST(test_filters_pass_and_stop);
    RUN_TEST(test_notch_removes_hum_and_keeps_the_signal);
    RUN_TEST(test_average_and_inputs);
    RUN_TEST(test_inputs_on_different_ranges);
    RUN_TEST(test_division_threshold_is_the_divisors_own_code);
    RUN_TEST(test_integral_is_zero_at_the_left_edge);
    RUN_TEST(test_any_index_order_gives_the_same_values);
    RUN_TEST(test_notch_keeps_what_its_aliases_would_remove);
    RUN_TEST(test_notch60_preserves_dc_over_a_fractional_period_window);
    RUN_TEST(test_long_notch_does_not_alias_high_frequencies_into_mains);
    RUN_TEST(test_single_mains_cycle_at_maximum_depth);
    RUN_TEST(test_interleaved_math_at_interpolated_positions);
    return UNITY_END();
}
