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

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_one_period_is_found_and_timed);
    RUN_TEST(test_the_screen_and_the_cursors_span);
    RUN_TEST(test_the_generators_limits);
    RUN_TEST(test_levels_inversion_and_refusals);
    return UNITY_END();
}
