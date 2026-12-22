// Waveform clone (docs/WAVEFORM_CLONE.md): one period found and timed exactly, the screen and the cursors'
// span, the generator's limits (points, rate), levels, inversion and the refusals.
#include "openosc/acquisition/waveform_clone.hpp"
#include <unity.h>
#include <cmath>
#include <vector>

using namespace openosc::scope;
void setUp() {}
void tearDown() {}
namespace {
struct Record {
    std::vector<uint16_t> words;
    FrameMetadata metadata;
    const uint16_t *banks[4]{};
    // A sine of `period` points (fractional) and `amplitude` codes on CH1, a flat CH2.
    Record(uint32_t samples, double period, double amplitude = 100, uint32_t rate = 1000000) : words(samples) {
        for (uint32_t i = 0; i < samples; ++i) words[i] = uint16_t(uint8_t(int8_t(std::lround(amplitude * std::sin(2 * M_PI * i / period)))));
        metadata.samples = metadata.ring = samples;
        metadata.samplesPerSecond = {rate, 1};
        metadata.layout = Layout::Linear;
        for (auto &c : metadata.channels) c.enabled = true;
        banks[0] = words.data();
    }
    FrameView view() const { return FrameView(metadata, banks, words.size()); }
};
CloneRequest screen(double first, double last) {
    CloneRequest r; r.first = first; r.last = last; return r;
}
} // namespace

void test_one_period_is_found_and_timed() {
    const Record r(20000, 1000.4, 100);
    auto request = screen(0, 19999);
    std::vector<uint16_t> codes(1024);
    const auto c = WaveformClone::make(r.view(), request, codes.data());
    TEST_ASSERT_TRUE(c.ok());
    TEST_ASSERT_DOUBLE_WITHIN(1, 1000.4, c.end - c.start); // Interpolated crossings: within a point.
    TEST_ASSERT_DOUBLE_WITHIN(1500, 10000, (c.start + c.end) / 2);   // The one nearest the middle.
    TEST_ASSERT_TRUE(c.points == 999 || c.points == 1000 || c.points == 1001);
    TEST_ASSERT_DOUBLE_WITHIN(1, 999.6, c.repeatHz);
    unsigned lowest = 4095, highest = 0;
    for (unsigned k = 0; k < c.points; ++k) { lowest = std::min<unsigned>(lowest, codes[k]); highest = std::max<unsigned>(highest, codes[k]); }
    TEST_ASSERT_TRUE(lowest <= 2 && highest >= 4093);
    TEST_ASSERT_TRUE(codes[0] > 1900 && codes[0] < 2200); // Starts at the rising middle: the loop has no step.
    TEST_ASSERT_TRUE(codes[c.points / 4] > 3900);
}
void test_the_screen_and_the_cursors_span() {
    const Record r(20000, 1000, 100);
    std::vector<uint16_t> codes(1024);
    auto request = screen(0, 4999);
    request.section = CloneRequest::Section::Screen;
    auto c = WaveformClone::make(r.view(), request, codes.data());
    TEST_ASSERT_TRUE(c.ok());
    TEST_ASSERT_EQUAL_UINT(1024, c.points); // 4999 points averaged into the generator's 1024.
    TEST_ASSERT_DOUBLE_WITHIN(1e-6, 4999e-6, c.seconds);
    TEST_ASSERT_DOUBLE_WITHIN(0.5, 1e6 / 4999, c.repeatHz);
    request = screen(3000, 2500); // The cursors in either order.
    request.section = CloneRequest::Section::Cursors;
    c = WaveformClone::make(r.view(), request, codes.data());
    TEST_ASSERT_TRUE(c.ok());
    TEST_ASSERT_EQUAL_UINT(500, c.points);
    TEST_ASSERT_EQUAL_DOUBLE(2500, c.start);
}
void test_the_generators_limits() {
    const Record r(20000, 1000, 100);
    std::vector<uint16_t> codes(1024);
    auto request = screen(0, 19999);
    request.maximumRate = 200000; // 1 ms a period: at most 200 points.
    auto c = WaveformClone::make(r.view(), request, codes.data());
    TEST_ASSERT_TRUE(c.ok());
    TEST_ASSERT_EQUAL_UINT(200, c.points);
    TEST_ASSERT_EQUAL_UINT32(200000, c.rate);
    request.maximumRate = 1000; // Not even two points.
    c = WaveformClone::make(r.view(), request, codes.data());
    TEST_ASSERT_EQUAL_INT(int(CloneResult::Status::TooFast), int(c.status));
    // The ZT706S module: 20 to 255 points; a part of 10 samples is interpolated up to 20.
    request = screen(100, 110);
    request.section = CloneRequest::Section::Cursors;
    request.minimumPoints = 20; request.maximumPoints = 255; request.maximumRate = 200000000;
    c = WaveformClone::make(r.view(), request, codes.data());
    TEST_ASSERT_TRUE(c.ok());
    TEST_ASSERT_EQUAL_UINT(20, c.points);
    TEST_ASSERT_TRUE(codes[19] > codes[0]); // A rising part of the sine stays rising.
}
void test_levels_inversion_and_refusals() {
    const Record r(20000, 1000, 100);
    std::vector<uint16_t> codes(1024);
    auto request = screen(0, 19999);
    request.levelPercent = 50; request.invert = true;
    auto c = WaveformClone::make(r.view(), request, codes.data());
    TEST_ASSERT_TRUE(c.ok());
    unsigned lowest = 4095, highest = 0;
    for (unsigned k = 0; k < c.points; ++k) { lowest = std::min<unsigned>(lowest, codes[k]); highest = std::max<unsigned>(highest, codes[k]); }
    TEST_ASSERT_TRUE(lowest >= 1020 && lowest <= 1030 && highest >= 3065 && highest <= 3075);
    TEST_ASSERT_TRUE(codes[c.points / 4] < 1100); // Inverted: the crest is the trough.
    const Record flat(20000, 1000, 1);
    c = WaveformClone::make(flat.view(), screen(0, 19999), codes.data());
    TEST_ASSERT_EQUAL_INT(int(CloneResult::Status::Flat), int(c.status));
    const Record slow(2000, 5000, 100); // Less than one period on screen.
    c = WaveformClone::make(slow.view(), screen(0, 1999), codes.data());
    TEST_ASSERT_EQUAL_INT(int(CloneResult::Status::NoPeriod), int(c.status));
    request = screen(0, 19999);
    request.channel = 1; // A flat CH2.
    Record off(20000, 1000);
    off.metadata.channels[1].enabled = false;
    c = WaveformClone::make(off.view(), request, codes.data());
    TEST_ASSERT_EQUAL_INT(int(CloneResult::Status::ChannelOff), int(c.status));
    off.metadata.rolling = true;
    request.channel = 0;
    c = WaveformClone::make(off.view(), request, codes.data());
    TEST_ASSERT_EQUAL_INT(int(CloneResult::Status::Rolling), int(c.status));
}

void test_loop_ends_before_the_next_rising_edge() {
    Record r(4, 2);
    r.words = {156, 100, 156, 100}; // -100, +100, -100, +100.
    r.banks[0] = r.words.data();
    auto q = screen(0, 3);
    uint16_t codes[2]{};
    q.maximumPoints = 2;
    const auto c = WaveformClone::make(r.view(), q, codes);
    TEST_ASSERT_TRUE(c.ok());
    TEST_ASSERT_EQUAL_DOUBLE(0.5, c.start);
    TEST_ASSERT_EQUAL_DOUBLE(2.5, c.end);
    TEST_ASSERT_EQUAL_UINT16(4095, codes[0]);
    TEST_ASSERT_EQUAL_UINT16(0, codes[1]);
    q.first = 0.75; // The first crossing is outside the cursor interval.
    TEST_ASSERT_FALSE(WaveformClone::make(r.view(), q, codes).ok());
    q.section = CloneRequest::Section::Screen;
    q.first = 0;
    q.last = 2;
    const auto cut = WaveformClone::make(r.view(), q, codes);
    TEST_ASSERT_TRUE(cut.ok());
    TEST_ASSERT_EQUAL_INT(-100, cut.low);
    TEST_ASSERT_EQUAL_INT(100, cut.high);
}
void test_point_count_tracks_whole_rates_and_clock_ticks() {
    uint16_t codes[1024]{};
    const Record slow(20001, 2000, 100, 100);
    auto q = screen(0, 20000);
    q.section = CloneRequest::Section::Screen;
    q.minimumPoints = 20; q.maximumPoints = 255;
    q.sampleClock = q.maximumRate = 200000000;
    auto c = WaveformClone::make(slow.view(), q, codes);
    TEST_ASSERT_TRUE(c.ok());
    TEST_ASSERT_EQUAL_UINT(200, c.points);
    TEST_ASSERT_EQUAL_UINT32(1, c.rate);
    const Record fast(40000, 50e6 / 9300, 100, 50000000);
    q = screen(0, 39999);
    q.maximumRate = 10000000;
    q.sampleClock = 360000000;
    c = WaveformClone::make(fast.view(), q, codes);
    TEST_ASSERT_TRUE(c.ok());
    const double divider = std::round(double(q.sampleClock) / c.rate);
    TEST_ASSERT_DOUBLE_WITHIN(6, 9300, q.sampleClock / (divider * c.points));
    TEST_ASSERT_DOUBLE_WITHIN(0.01, c.repeatHz, q.sampleClock / (divider * c.points));
}
void test_noise_near_an_oversampled_edge_does_not_move_the_loop() {
    Record r(48001, 12000, 90, 12000000);
    // A single negative excursion crosses the midpoint again before the rising
    // sine has cleared the hysteresis band. Keep a separate narrow pulse in the data.
    r.words[24200] = uint8_t(-6);
    for (unsigned i = 0; i < r.words.size(); ++i)
        if (i % 12000 >= 1000 && i % 12000 < 1024) r.words[i] = uint8_t(90);
    uint16_t codes[1024];
    auto q = screen(0, 48000);
    q.sampleClock = 200000000;
    const auto c = WaveformClone::make(r.view(), q, codes);
    TEST_ASSERT_TRUE(c.ok());
    TEST_ASSERT_DOUBLE_WITHIN(4, 12000, c.end - c.start);
    TEST_ASSERT_DOUBLE_WITHIN(1, 1000, c.repeatHz);
    const unsigned pulse = c.points / 12;
    TEST_ASSERT_TRUE(codes[pulse + 1] > 3950);
    TEST_ASSERT_TRUE(codes[pulse + 5] < 3350);
}
void test_invalid_ranges_leave_the_output_untouched() {
    Record r(128, 32);
    auto q = screen(0, 127);
    uint16_t codes[2] = {11, 22};
    q.maximumPoints = 2;
    q.minimumPoints = 20;
    TEST_ASSERT_FALSE(WaveformClone::make(r.view(), q, codes).ok());
    q.minimumPoints = 2;
    q.first = NAN;
    TEST_ASSERT_FALSE(WaveformClone::make(r.view(), q, codes).ok());
    TEST_ASSERT_EQUAL_UINT16(11, codes[0]);
    TEST_ASSERT_EQUAL_UINT16(22, codes[1]);
}
int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_one_period_is_found_and_timed);
    RUN_TEST(test_the_screen_and_the_cursors_span);
    RUN_TEST(test_the_generators_limits);
    RUN_TEST(test_levels_inversion_and_refusals);
    RUN_TEST(test_loop_ends_before_the_next_rising_edge);
    RUN_TEST(test_point_count_tracks_whole_rates_and_clock_ticks);
    RUN_TEST(test_noise_near_an_oversampled_edge_does_not_move_the_loop);
    RUN_TEST(test_invalid_ranges_leave_the_output_untouched);
    return UNITY_END();
}
