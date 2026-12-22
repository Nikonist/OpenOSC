// Channel > Filter (docs/SCOPE_MATH.md#channel-filters): the stored filter in Theme's padding, the cutoff
// keypad, and MATH's filters on a channel's own trace through plot::Source.
#include "openosc/ui/scope/source.hpp"
#include "openosc/ui/editors/cutoff_keypad.hpp"
#include "openosc/platform/input.hpp"
#include "openosc/settings/theme.hpp"
#include <unity.h>
#include <algorithm>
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
ChannelFilters filter(unsigned channel, FilterKind kind, double hz = 1000) {
    ChannelFilters f;
    f.channels[channel].kind(kind);
    f.channels[channel].cutoffHz(hz);
    return f;
}
} // namespace

void test_stored_filter_fits_three_bytes() {
    ChannelFilter f;
    TEST_ASSERT_FALSE(f.on());
    TEST_ASSERT_EQUAL_DOUBLE(1000, f.cutoffHz()); // All zero: Off at 1 kHz.
    TEST_ASSERT_TRUE(f.cutoffHz(12500));
    TEST_ASSERT_EQUAL_DOUBLE(12500, f.cutoffHz());
    TEST_ASSERT_TRUE(f.cutoffHz(10));
    TEST_ASSERT_EQUAL_DOUBLE(10, f.cutoffHz());
    TEST_ASSERT_TRUE(f.cutoffHz(50e6));
    TEST_ASSERT_EQUAL_DOUBLE(50e6, f.cutoffHz());
    TEST_ASSERT_TRUE(f.cutoffHz(12.34));
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, 12.34, f.cutoffHz());
    TEST_ASSERT_TRUE(f.cutoffHz(1234567)); // Four significant digits.
    TEST_ASSERT_EQUAL_DOUBLE(1235000, f.cutoffHz());
    TEST_ASSERT_FALSE(f.cutoffHz(9.9));
    TEST_ASSERT_FALSE(f.cutoffHz(50.1e6));
    TEST_ASSERT_EQUAL_DOUBLE(1235000, f.cutoffHz()); // Refused: unchanged.
    f.kind(FilterKind::HighPass);
    TEST_ASSERT_TRUE(f.passes());
    TEST_ASSERT_EQUAL_DOUBLE(1235000, f.cutoffHz()); // The kind keeps the cutoff.
    f.kind(FilterKind::Notch60);
    TEST_ASSERT_FALSE(f.passes());
    TEST_ASSERT_EQUAL_INT(1 + 7, int(offsetof(Theme, plot))); // Layout, both filters and Show filter details: Theme's padding.
    ChannelFilters both;
    TEST_ASSERT_TRUE(both.details()); // Shown by default.
    ChannelFilters hidden = both;
    hidden.details(false);
    TEST_ASSERT_TRUE(hidden.sameFiltering(both) && hidden != both);
}
void test_keypad_types_a_frequency_in_its_unit() {
    using K = ui::CutoffKeypad;
    K keys;
    keys.begin(12500);
    TEST_ASSERT_EQUAL_STRING("12.5", keys.text());
    TEST_ASSERT_EQUAL_INT(int(K::Unit::KHz), int(keys.unit()));
    TEST_ASSERT_EQUAL_DOUBLE(12500, keys.hz());
    TEST_ASSERT_EQUAL_INT(int(K::Outcome::Changed), int(keys.press(K::Digit2))); // The first digit replaces it.
    keys.press(K::Digit5); keys.press(K::Point); keys.press(K::Point); keys.press(K::Digit5);
    TEST_ASSERT_EQUAL_STRING("25.5", keys.text()); // One point only.
    TEST_ASSERT_EQUAL_INT(int(K::Outcome::Changed), int(keys.press(K::UnitMHz)));
    TEST_ASSERT_EQUAL_INT(int(K::Outcome::Done), int(keys.press(K::Enter)));
    TEST_ASSERT_EQUAL_DOUBLE(25.5e6, keys.hz());
    keys.press(K::UnitHz); // 25.5 Hz.
    keys.press(K::Delete); keys.press(K::Delete); keys.press(K::Delete);
    TEST_ASSERT_EQUAL_STRING("2", keys.text());
    TEST_ASSERT_EQUAL_INT(int(K::Outcome::Invalid), int(keys.press(K::Enter))); // 2 Hz: below 10 Hz.
    keys.press(K::UnitKHz);
    keys.press(K::Digit0);
    TEST_ASSERT_EQUAL_DOUBLE(20000, keys.hz());
    keys.begin(50e6);
    TEST_ASSERT_EQUAL_STRING("50", keys.text());
    keys.press(K::Point);
    TEST_ASSERT_EQUAL_STRING("0.", keys.text()); // A point first: "0.".
    keys.press(K::Digit0); keys.press(K::Digit0); keys.press(K::Digit1);
    TEST_ASSERT_EQUAL_INT(int(K::Outcome::Done), int(keys.press(K::Enter))); // 0.001 MHz: 1 kHz.
    TEST_ASSERT_DOUBLE_WITHIN(1e-6, 1000, keys.hz());
}
void test_keypad_keys_move_press_delete_and_go_back() {
    using K = ui::CutoffKeypad;
    K keys;
    keys.begin(1000);
    TEST_ASSERT_EQUAL_INT(K::Digit1, K::key(keys.row(), keys.column())); // Opens on 1.
    keys.keys(Keypad::Menu);
    TEST_ASSERT_EQUAL_STRING("1", keys.text());
    keys.keys(Keypad::Up); // 4
    keys.keys(Keypad::Right); // 5
    keys.keys(Keypad::Menu);
    TEST_ASSERT_EQUAL_STRING("15", keys.text());
    keys.keys(Keypad::Left); keys.keys(Keypad::Left); // Wraps to the units: kHz.
    TEST_ASSERT_EQUAL_INT(K::UnitKHz, K::key(keys.row(), keys.column()));
    keys.keys(Keypad::Menu);
    keys.keys(Keypad::Down); keys.keys(Keypad::Down); // Enter.
    TEST_ASSERT_EQUAL_INT(K::Enter, K::key(keys.row(), keys.column()));
    TEST_ASSERT_EQUAL_INT(int(K::Outcome::Changed), int(keys.keys(Keypad::F2))); // F2 deletes.
    TEST_ASSERT_EQUAL_STRING("1", keys.text());
    TEST_ASSERT_EQUAL_INT(int(K::Outcome::Done), int(keys.keys(Keypad::Menu)));
    TEST_ASSERT_EQUAL_DOUBLE(1000, keys.hz());
    keys.keys(Keypad::Up); // Off Enter: F3 is Enter wherever the frame is.
    TEST_ASSERT_EQUAL_INT(int(K::Outcome::Done), int(keys.keys(Keypad::F3)));
    keys.keys(Keypad::F1); // F1 cycles the unit: kHz, MHz, Hz.
    TEST_ASSERT_EQUAL_INT(int(K::Unit::MHz), int(keys.unit()));
    keys.keys(Keypad::F1);
    TEST_ASSERT_EQUAL_INT(int(K::Unit::Hz), int(keys.unit()));
    TEST_ASSERT_EQUAL_INT(int(K::Outcome::Invalid), int(keys.keys(Keypad::F3))); // 1 Hz: refused, the keypad stays.
    keys.keys(Keypad::F1);
    TEST_ASSERT_EQUAL_INT(int(K::Unit::KHz), int(keys.unit()));
    TEST_ASSERT_EQUAL_INT(int(K::Outcome::Back), int(keys.keys(Keypad::F4)));
}
void test_low_pass_on_a_channel_keeps_math_on_the_raw_inputs() {
    // CH1: 1 kHz plus 50 kHz at 1 MS/s; CH2 flat. CH1's low-pass at 5 kHz keeps the 1 kHz part.
    const auto signal = [](uint32_t i) { return 40 * std::sin(2 * Pi * 1000 * i / 1e6) + 40 * std::sin(2 * Pi * 50000 * i / 1e6); };
    const Record r(20000, 1000000, signal, [](uint32_t) { return 10.0; });
    Statistics st;
    auto frame = r.view();
    Options o;
    o.math = Math::Add;
    const auto filters = filter(0, FilterKind::LowPass, 5000);
    Source s(frame, o, st, &filters);
    s.prepareFilters(10000, 20000);
    TEST_ASSERT_TRUE(s.filtered(0) && !s.filtered(1) && s.filtering());
    double worst = 0, math = 0;
    for (uint32_t i = 10000; i < 20000; ++i) {
        int32_t v[3];
        TEST_ASSERT_TRUE(s.sample(i, v));
        worst = std::max(worst, std::fabs(v[0] / 256.0 - 40 * std::sin(2 * Pi * 1000 * i / 1e6 - 0.3)));
        TEST_ASSERT_EQUAL_INT32(10 * 256, v[1]); // CH2 as recorded.
        math = std::max(math, std::fabs(v[2] / 256.0 - (std::lround(signal(i)) + 10))); // MATH: CH1 + CH2 unfiltered.
        TEST_ASSERT_EQUAL_INT32(v[0], s.filteredQ8(i, 0));
    }
    TEST_ASSERT_TRUE(worst < 16);
    TEST_ASSERT_TRUE(math < 0.01);
    // Backwards and far ahead: started again a warm-up before, the same values.
    const int32_t at = s.filteredQ8(15000, 0);
    TEST_ASSERT_INT32_WITHIN(1, at, s.filteredQ8(15000, 0));
    s.filteredQ8(19999, 0);
    TEST_ASSERT_INT32_WITHIN(1, at, s.filteredQ8(15000, 0));
}
void test_high_pass_and_notch_on_channel_two_and_their_refusals() {
    // CH2: 50 Hz hum over a 1 kHz tone at 100 kS/s, offset by 20 codes.
    const auto hum = [](uint32_t i) { const double t = i / 1e5; return 20 + 30 * std::sin(2 * Pi * 50 * t + 0.4) + 20 * std::sin(2 * Pi * 1000 * t); };
    const Record r(4000, 100000, [](uint32_t) { return 0.0; }, hum);
    Statistics st;
    auto frame = r.view();
    Options o;
    auto filters = filter(1, FilterKind::Notch50);
    Source n(frame, o, st, &filters);
    n.prepareFilters(0, 4000);
    TEST_ASSERT_TRUE(n.filtered(1));
    double worst = 0;
    for (uint32_t i = 0; i < 4000; ++i) worst = std::max(worst, std::fabs(n.filteredQ8(i, 1) / 256.0 - 20 - 20 * std::sin(2 * Pi * 1000 * i / 1e5)));
    TEST_ASSERT_TRUE(worst < 2.5); // The hum gone, its DC kept.
    n.prepareFilters(0, 1000); // 10 ms: under one period.
    TEST_ASSERT_FALSE(n.filtered(1));
    TEST_ASSERT_EQUAL_INT(int(MathIssue::Period), int(n.filterIssue(1)));
    int32_t v[3];
    TEST_ASSERT_TRUE(n.sample(10, v));
    TEST_ASSERT_EQUAL_INT32(std::lround(hum(10)) * 256, v[1]); // Unfiltered.
    filters = filter(1, FilterKind::HighPass, 300);
    Source hp(frame, o, st, &filters);
    hp.prepareFilters(2000, 4000);
    double low = 1e9, high = -1e9;
    for (uint32_t i = 2000; i < 4000; ++i) { low = std::min(low, hp.filteredQ8(i, 1) / 256.0); high = std::max(high, hp.filteredQ8(i, 1) / 256.0); }
    TEST_ASSERT_TRUE(high - low > 34 && high - low < 46); // The 1 kHz tone (40 p-p) left, the hum and the offset gone.
    TEST_ASSERT_TRUE(std::fabs((high + low) / 2) < 4);
    filters = filter(1, FilterKind::LowPass, 50000); // Half the rate.
    Source no(frame, o, st, &filters);
    no.prepareFilters(0, 4000);
    TEST_ASSERT_FALSE(no.filtering());
    TEST_ASSERT_EQUAL_INT(int(MathIssue::Cutoff), int(no.filterIssue(1)));
    o.channels[1].visible = false; // A hidden channel: nothing to filter, nothing to say.
    Source hidden(frame, o, st, &filters);
    hidden.prepareFilters(0, 4000);
    TEST_ASSERT_EQUAL_INT(int(MathIssue::None), int(hidden.filterIssue(1)));
}
int main() {
    UNITY_BEGIN();
    RUN_TEST(test_stored_filter_fits_three_bytes);
    RUN_TEST(test_keypad_types_a_frequency_in_its_unit);
    RUN_TEST(test_keypad_keys_move_press_delete_and_go_back);
    RUN_TEST(test_low_pass_on_a_channel_keeps_math_on_the_raw_inputs);
    RUN_TEST(test_high_pass_and_notch_on_channel_two_and_their_refusals);
    return UNITY_END();
}
