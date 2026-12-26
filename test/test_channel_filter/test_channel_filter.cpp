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
void test_keypad_opens_on_the_cutoff_in_force() {
    using K = ui::CutoffKeypad;
    struct Case { double hz; const char *text; K::Unit unit; };
    static constexpr Case cases[] = {
        {10, "10", K::Unit::Hz}, {12.34, "12.34", K::Unit::Hz}, {99.99, "99.99", K::Unit::Hz},
        {99.996, "100", K::Unit::Hz}, {100.1, "100.1", K::Unit::Hz}, {999.9, "999.9", K::Unit::Hz},
        {999.96, "1", K::Unit::KHz}, {1000, "1", K::Unit::KHz}, {1001, "1.001", K::Unit::KHz},
        {1234.4996, "1.234", K::Unit::KHz}, {12000, "12", K::Unit::KHz}, {12340, "12.34", K::Unit::KHz},
        {100000, "100", K::Unit::KHz}, {999900, "999.9", K::Unit::KHz}, {999960, "1", K::Unit::MHz},
        {1e6, "1", K::Unit::MHz}, {1.05e6, "1.05", K::Unit::MHz}, {12.34e6, "12.34", K::Unit::MHz},
        {49.99e6, "49.99", K::Unit::MHz}, {50e6, "50", K::Unit::MHz},
    };
    for (const Case &c : cases) {
        K keys;
        keys.begin(c.hz);
        TEST_ASSERT_EQUAL_STRING(c.text, keys.text());
        TEST_ASSERT_EQUAL_INT(int(c.unit), int(keys.unit()));
        TEST_ASSERT_TRUE(keys.valid());
        keys.press(K::Digit7); // The first digit replaces it, in the same unit.
        TEST_ASSERT_EQUAL_STRING("7", keys.text());
        TEST_ASSERT_EQUAL_INT(int(c.unit), int(keys.unit()));
    }
    // Every cutoff the filter can store opens as the same number.
    for (double decade = 0.01; decade < 1e5; decade *= 10)
        for (unsigned digits = 1000; digits < 10000; ++digits) {
            ChannelFilter stored;
            if (!stored.cutoffHz(digits * decade)) continue;
            K keys;
            keys.begin(stored.cutoffHz());
            TEST_ASSERT_DOUBLE_WITHIN(stored.cutoffHz() * 1e-9, stored.cutoffHz(), keys.hz());
        }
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
void test_both_channels_filter_at_once_and_leave_math_raw() {
    // CH1: 1 kHz plus 50 kHz, low-pass. CH2: 50 Hz hum plus 2 kHz, notch. MATH: a filter of its own on either input.
    const auto one = [](uint32_t i) { return 40 * std::sin(2 * Pi * 1000 * i / 1e6) + 40 * std::sin(2 * Pi * 50000 * i / 1e6); };
    const auto two = [](uint32_t i) { return 50 * std::sin(2 * Pi * 50 * i / 1e6) + 20 * std::sin(2 * Pi * 2000 * i / 1e6); };
    const Record r(40000, 1000000, one, two);
    Statistics st;
    auto frame = r.view();
    auto filters = filter(0, FilterKind::LowPass, 5000);
    filters.channels[1].kind(FilterKind::Notch50);
    const auto alone = [&](unsigned c) { ChannelFilters f; f.channels[c] = filters.channels[c]; return f; };
    const ChannelFilters first = alone(0), second = alone(1);
    for (const Math math : {Math::Add, Math::Multiply, Math::LowPass, Math::Notch50}) {
        for (unsigned input = 0; input < 2; ++input) {
            Options o;
            o.math = math; o.mathInput = uint8_t(input);
            std::vector<int32_t> expected[3];
            const auto read = [&](const ChannelFilters *f, unsigned c) { // One Source filters at a time: each runs alone.
                Source s(frame, o, st, f);
                if (f) s.prepareFilters(0, 40000);
                if (s.advanced()) TEST_ASSERT_TRUE(s.prepareMath(0, 40000, 133));
                for (uint32_t i = 0; i < 40000; i += 7) {
                    int32_t v[3];
                    TEST_ASSERT_TRUE(s.sample(i, v));
                    expected[c].push_back(v[c]);
                }
            };
            read(&first, 0); read(&second, 1); read(nullptr, 2);
            Source s(frame, o, st, &filters);
            s.prepareFilters(0, 40000);
            if (s.advanced()) TEST_ASSERT_TRUE(s.prepareMath(0, 40000, 133));
            TEST_ASSERT_TRUE(s.filtered(0) && s.filtered(1));
            for (uint32_t i = 0, k = 0; i < 40000; i += 7, ++k) {
                int32_t v[3];
                TEST_ASSERT_TRUE(s.sample(i, v));
                for (unsigned c = 0; c < 3; ++c) TEST_ASSERT_EQUAL_INT32(expected[c][k], v[c]);
            }
        }
    }
}
void test_a_refused_filter_leaves_the_other_channel_filtered() {
    const Record r(4000, 100000, [](uint32_t i) { return i % 2 ? 30.0 : -30.0; }, [](uint32_t i) { return i % 2 ? 30.0 : -30.0; });
    Statistics st;
    auto frame = r.view();
    auto filters = filter(0, FilterKind::HighPass, 2e6);
    filters.channels[1].kind(FilterKind::LowPass);
    Source s(frame, {}, st, &filters);
    s.prepareFilters(0, 4000);
    TEST_ASSERT_TRUE(!s.filtered(0) && s.filtered(1));
    TEST_ASSERT_EQUAL_INT(int(MathIssue::Cutoff), int(s.filterIssue(0)));
    TEST_ASSERT_EQUAL_INT(int(MathIssue::None), int(s.filterIssue(1)));
    int32_t v[3];
    TEST_ASSERT_TRUE(s.sample(2001, v));
    TEST_ASSERT_EQUAL_INT32(30 * 256, v[0]);
    TEST_ASSERT_INT32_WITHIN(256, 0, v[1]);
}
void test_clipping_is_the_inputs_and_codes_round_to_the_nearest() {
    // One sample in ten at the ADC's end: the low-passed trace stays far from it.
    const Record r(4000, 1000000, [](uint32_t i) { return i % 10 ? 0.0 : -128.0; }, [](uint32_t) { return 0.0; });
    Statistics st;
    auto frame = r.view();
    auto filters = filter(0, FilterKind::LowPass, 1000);
    filters.channels[1].kind(FilterKind::LowPass);
    Source s(frame, {}, st, &filters);
    s.prepareFilters(0, 4000);
    for (uint32_t i = 2000; i < 2020; ++i) {
        int32_t v[3];
        TEST_ASSERT_TRUE(s.sample(i, v));
        TEST_ASSERT_FALSE(Source::adcLimit(v[0], v[0]));
    }
    TEST_ASSERT_FALSE(s.inputClipped(0)); // Reading, as the interpolation does beyond the window, claims nothing.
    for (uint32_t i = 2001; i < 2010; ++i) s.input(0, i);
    TEST_ASSERT_FALSE(s.inputClipped(0));
    for (unsigned c = 0; c < 2; ++c) s.input(c, 2010);
    TEST_ASSERT_TRUE(s.inputClipped(0));
    TEST_ASSERT_FALSE(s.inputClipped(1));
    TEST_ASSERT_EQUAL_INT(11, Source::nearestCode(2790)); // 10.9: up as well as down.
    TEST_ASSERT_EQUAL_INT(-11, Source::nearestCode(-2790));
    TEST_ASSERT_EQUAL_INT(127, Source::nearestCode(32512));
    TEST_ASSERT_EQUAL_INT(-128, Source::nearestCode(-32768));
}
// The section of the textbook, each output from the two before it, in extended precision: what the blocks must give.
std::vector<double> butterworth(const std::vector<double> &x, bool low, double hz, double fs, uint32_t start) {
    const long double w = 2 * 3.14159265358979323846L * hz / fs, alpha = std::sin(w) / std::sqrt(2.0L), a0 = 1 + alpha;
    const long double half = low ? std::sin(w / 2) : std::cos(w / 2), b0 = half * half / a0, b1 = low ? 2 * b0 : -2 * b0;
    const long double a1 = -2 * std::cos(w) / a0, a2 = (1 - alpha) / a0;
    long double x1 = x[start], x2 = x1, y1 = low ? x1 : 0, y2 = y1;
    std::vector<double> y(x.size());
    for (uint32_t i = start; i < x.size(); ++i) {
        const long double v = b0 * x[i] + b1 * x1 + b0 * x2 - a1 * y1 - a2 * y2;
        x2 = x1; x1 = x[i]; y2 = y1; y1 = v;
        y[i] = double(v);
    }
    return y;
}
// A record of both channels in `layout`, its first point `origin` into the ring.
struct Ring {
    std::vector<uint16_t> lanes[4];
    std::vector<int8_t> codes[2];
    scope::FrameMetadata metadata;
    const uint16_t *banks[4]{};
    Ring(scope::Layout layout, uint32_t samples, uint32_t origin, Rational rate, double zero1, double zero2) {
        using L = scope::Layout;
        const bool single = layout == L::FourByteBanks || layout == L::InterleavedCh1;
        metadata.samples = metadata.ring = samples;
        metadata.origin = origin;
        metadata.samplesPerSecond = rate;
        metadata.layout = layout;
        for (auto &c : metadata.channels) { c.enabled = c.calibrated = true; c.voltsPerCode = 0.04; c.millivoltsPerDivision = 1000; }
        metadata.channels[0].zeroCode = zero1; metadata.channels[1].zeroCode = zero2;
        metadata.channels[1].enabled = !single;
        for (auto &lane : lanes) lane.assign(layout == L::Linear ? samples : samples / 4, 0);
        for (unsigned i = 0; i < 4; ++i) banks[i] = lanes[i].data();
        uint32_t seed = 12345;
        for (uint32_t i = 0; i < samples; ++i) {
            const uint32_t p = (origin + i) % samples;
            uint8_t byte[2];
            for (unsigned c = 0; c < 2; ++c) { // Tones and noise to both rails, the bus glitch's codes among them.
                seed = seed * 1664525 + 1013904223;
                const double tone = (c ? 70 : 90) * std::sin(2 * Pi * (c ? 3 : 5) * i / samples) + int(seed >> 24) - 128;
                const int code = int(std::lround(std::clamp(tone, -128.0, 127.0)));
                byte[c] = uint8_t(int8_t(code));
                codes[c].push_back(int8_t(code));
            }
            const uint16_t both = uint16_t(byte[0] | byte[1] << 8);
            if (layout == L::Linear) lanes[0][p] = both;
            else if (layout == L::FourBanks) lanes[p & 3][p >> 2] = both;
            else if (layout == L::FourByteBanks) reinterpret_cast<uint8_t *>(lanes[p & 3].data())[p >> 2] = byte[0];
            else { auto &word = lanes[(p >> 1) & 3][p >> 3]; word = uint16_t(p & 1 ? (word & 0xFF00) | byte[0] : (word & 0xFF) | byte[0] << 8); }
        }
    }
    scope::FrameView view() const { return scope::FrameView(metadata, banks, lanes[0].size()); }
};
void test_blocks_read_and_filter_as_point_by_point() {
    using L = scope::Layout;
    constexpr uint32_t Samples = 8192;
    Statistics st;
    for (const auto layout : {L::Linear, L::FourBanks, L::FourByteBanks, L::InterleavedCh1}) {
        const Ring r(layout, Samples, 5003, {3200000, 1}, 3.25, -7.5);
        const auto frame = r.view();
        TEST_ASSERT_TRUE(frame.valid());
        const bool two = r.metadata.channels[1].enabled;
        for (const auto kinds : {std::pair(FilterKind::LowPass, FilterKind::HighPass), std::pair(FilterKind::HighPass, FilterKind::Notch60),
                                 std::pair(FilterKind::Notch50, FilterKind::LowPass), std::pair(FilterKind::Off, FilterKind::LowPass)}) {
            auto filters = filter(0, kinds.first, 40000);
            filters.channels[1].kind(kinds.second);
            const bool slow = kinds.first == FilterKind::Notch50 || kinds.second == FilterKind::Notch60;
            auto m = r.metadata; // The notch needs a mains period.
            if (slow) m.samplesPerSecond = {100000, 1};
            const scope::FrameView view(m, r.banks, r.lanes[0].size());
            for (const uint32_t first : {0U, 3U, 2500U}) {
                std::vector<int32_t> expected[2];
                {
                    Source s(view, {}, st, &filters);
                    s.prepareFilters(first, Samples);
                    TEST_ASSERT_TRUE(s.filtered(0) == (kinds.first != FilterKind::Off) && s.filtered(1) == two);
                    for (uint32_t i = first; i < Samples; ++i) {
                        int32_t v[3];
                        TEST_ASSERT_TRUE(s.sample(i, v));
                        for (unsigned c = 0; c < 2; ++c) expected[c].push_back(v[c]);
                    }
                }
                Source s(view, {}, st, &filters);
                s.prepareFilters(first, Samples);
                bool clipped[2]{};
                uint32_t at = first;
                for (unsigned k = 0; at < Samples; ++k) { // Blocks of every length.
                    const unsigned n = std::min<uint32_t>(1 + k * 7 % Source::Block, Samples - at);
                    Source::Values values;
                    s.read(at, n, values);
                    for (unsigned i = 0; i < n; ++i) {
                        int32_t v[3];
                        TEST_ASSERT_TRUE(s.recorded(at + i, v));
                        for (unsigned c = 0; c <= unsigned(two); ++c) {
                            TEST_ASSERT_EQUAL_INT32(v[c], values[c][i]);
                            clipped[c] |= s.filtered(c) && Source::adcLimit(v[c], v[c]);
                        }
                    }
                    s.filter(at, n, values);
                    for (unsigned i = 0; i < n; ++i)
                        for (unsigned c = 0; c <= unsigned(two); ++c) TEST_ASSERT_EQUAL_INT32(expected[c][at - first + i], values[c][i]);
                    for (unsigned c = 0; c < 2; ++c) TEST_ASSERT_TRUE(s.inputClipped(c) == clipped[c]);
                    at += n;
                }
                // Point by point after the blocks: the last ones kept, an earlier one started again.
                if (s.filtered(1)) {
                    TEST_ASSERT_EQUAL_INT32(expected[1].back(), s.filteredQ8(Samples - 1, 1));
                    TEST_ASSERT_INT32_WITHIN(256, expected[1][3000], s.filteredQ8(first + 3000, 1)); // Its warm-up starts elsewhere.
                }
            }
        }
    }
}
void test_blocks_follow_the_textbook_filter() {
    // Cutoffs from a poles' distance of 1e-6 from 1 up to next to half the rate, both kinds, with the channels' zeros.
    constexpr uint32_t Samples = 32768;
    Statistics st;
    for (const auto [rate, hz] : {std::pair(50000000U, 10.0), std::pair(3225806U, 1000.0), std::pair(1000000U, 200000.0), std::pair(1000000U, 499000.0)})
        for (const bool low : {true, false}) {
            const Ring r(scope::Layout::FourBanks, Samples, 777, {rate, 1}, 12.5, -20.25);
            const auto frame = r.view();
            const auto kind = low ? FilterKind::LowPass : FilterKind::HighPass;
            auto filters = filter(0, kind, hz);
            filters.channels[1] = filters.channels[0];
            Source s(frame, {}, st, &filters);
            s.prepareFilters(0, Samples);
            std::vector<double> x[2], y[2];
            const int32_t zero[2] = {3200, -5184};
            for (unsigned c = 0; c < 2; ++c) {
                for (uint32_t i = 0; i < Samples; ++i) {
                    int32_t v[3];
                    TEST_ASSERT_TRUE(s.recorded(i, v));
                    x[c].push_back(v[c] - zero[c]);
                }
                y[c] = butterworth(x[c], low, hz, rate, 0);
            }
            unsigned apart = 0;
            for (uint32_t at = 0; at < Samples; at += Source::Block) {
                Source::Values values;
                s.read(at, Source::Block, values);
                s.filter(at, Source::Block, values);
                for (unsigned c = 0; c < 2; ++c)
                    for (unsigned i = 0; i < Source::Block; ++i) {
                        const auto wanted = int32_t(std::lround(std::clamp(y[c][at + i] + zero[c], -32768.0, 32512.0)));
                        TEST_ASSERT_INT32_WITHIN(1, wanted, values[c][i]); // 1/256 of a code.
                        apart += wanted != values[c][i];
                    }
            }
            TEST_ASSERT_LESS_THAN_UINT(20, apart); // Halves alone round apart.
        }
}
int main() {
    UNITY_BEGIN();
    RUN_TEST(test_stored_filter_fits_three_bytes);
    RUN_TEST(test_keypad_types_a_frequency_in_its_unit);
    RUN_TEST(test_keypad_opens_on_the_cutoff_in_force);
    RUN_TEST(test_keypad_keys_move_press_delete_and_go_back);
    RUN_TEST(test_low_pass_on_a_channel_keeps_math_on_the_raw_inputs);
    RUN_TEST(test_high_pass_and_notch_on_channel_two_and_their_refusals);
    RUN_TEST(test_both_channels_filter_at_once_and_leave_math_raw);
    RUN_TEST(test_a_refused_filter_leaves_the_other_channel_filtered);
    RUN_TEST(test_clipping_is_the_inputs_and_codes_round_to_the_nearest);
    RUN_TEST(test_blocks_read_and_filter_as_point_by_point);
    RUN_TEST(test_blocks_follow_the_textbook_filter);
    return UNITY_END();
}
