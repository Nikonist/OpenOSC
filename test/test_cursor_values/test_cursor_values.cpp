// Roll's 0 s for the time cursors (plot::Viewport::rollZero, GitHub #585): it keeps still while the window follows
// the grid of a moving history, and the pan alone moves a reading.
#include "openosc/ui/scope/viewport.hpp"
#include <initializer_list>
#include <unity.h>

using namespace openosc::plot;
using openosc::scope::FrameMetadata;

void setUp() {}
void tearDown() {}

namespace {
constexpr unsigned Width = 300, Height = 176;
FrameMetadata history(uint32_t samples) { // 2 s across the plot at 10 kS/s.
    FrameMetadata m;
    m.samples = m.ring = samples;
    m.samplesPerSecond = {10000, 1};
    m.timebaseNs = 200000000;
    m.rolling = true;
    m.channels[0].enabled = true;
    return m;
}
double seconds(const Viewport &view, int64_t zeroQ16, unsigned column) { return double(view.position(column) - zeroQ16) / 65536 / 10000; }
} // namespace

void test_the_right_edge_is_now() {
    for (const uint32_t samples : {500U, 20001U, 60000U})
        for (const uint16_t zoom : {1, 2, 200}) { // 200: fewer points than columns, no grid.
            auto m = history(samples);
            Options o;
            o.zoom = zoom;
            unsigned shifted = 0;
            for (uint64_t phase = 0; phase < 5000; phase += 37) {
                m.rollPhase = phase;
                Viewport view;
                TEST_ASSERT_TRUE(view.calculate(m, o, Width, Height));
                const int64_t zero = view.rollZero(m, o), newest = int64_t(samples - 1) * 65536;
                TEST_ASSERT_TRUE(zero >= newest && uint64_t(zero - newest) <= (view.spanQ16 + 65536) / Width + 1);
                shifted += zero != newest;
                TEST_ASSERT_EQUAL_DOUBLE(0, seconds(view, zero, Width - 1));
                TEST_ASSERT_DOUBLE_WITHIN(1e-9, -2.0 / zoom, seconds(view, zero, 0));
            }
            TEST_ASSERT_TRUE((zoom == 200) == !shifted);
        }
}
void test_the_pan_moves_a_reading() {
    auto m = history(20001);
    for (const int32_t pan : {-1000000000, -250000000, 123456789}) {
        Options o;
        o.panPpb = pan;
        for (uint64_t phase = 0; phase < 5000; phase += 37) {
            m.rollPhase = phase;
            Viewport view;
            TEST_ASSERT_TRUE(view.calculate(m, o, Width, Height));
            TEST_ASSERT_DOUBLE_WITHIN(1e-8, pan / 1e9 * 2, seconds(view, view.rollZero(m, o), Width - 1));
        }
    }
}
void test_zoomed_out_history() { // The window is bounded by the record, whatever the pan asks for.
    auto m = history(60000);
    Options o;
    o.zoomOut = 2; o.panPpb = 500000000;
    m.rollPhase = 1234;
    Viewport view;
    TEST_ASSERT_TRUE(view.calculate(m, o, Width, Height));
    TEST_ASSERT_EQUAL_DOUBLE(0, seconds(view, view.rollZero(m, o), Width - 1));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_the_right_edge_is_now);
    RUN_TEST(test_the_pan_moves_a_reading);
    RUN_TEST(test_zoomed_out_history);
    return UNITY_END();
}
