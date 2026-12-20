#include "openosc/ui/scope/display_scale.hpp"
#include <unity.h>

using namespace openosc;
using namespace openosc::plot;

void setUp() {}
void tearDown() {}

namespace {
scope::FrameMetadata record() {
    scope::FrameMetadata m;
    m.samples = m.ring = 32768;
    m.channels[0].enabled = true;
    m.samplesPerSecond = {100000000, 31};
    m.timebaseNs = 1000000;
    return m;
}

void expectPending(const scope::FrameMetadata &m, const Options &o, uint64_t nextNs, bool expected) {
    auto next = m;
    next.timebaseNs = nextNs;
    Viewport v;
    TEST_ASSERT_TRUE(v.calculate(m, o, 300, 180));
    TEST_ASSERT_EQUAL(expected, DisplayScale::timePending(m, o, next, v));
}
} // namespace

void test_hold_distinguishes_presets_at_same_drawn_scale() {
    const auto m = record();
    Options o;
    for (auto ns : {10, 25, 50, 100}) {
        o.heldTimebaseNs = ns;
        expectPending(m, o, ns, ns < 31);
    }
    o.zoom = 4;
    expectPending(m, o, 100, true);
    o.zoom = 1;
    o.zoomOut = 2;
    o.heldTimebaseNs = 25;
    expectPending(m, o, 25, false);
}

void test_exactly_one_interval_is_not_clamped() {
    auto m = record();
    Options o;
    o.heldTimebaseNs = 25;
    m.samplesPerSecond = {4000000, 1};
    expectPending(m, o, 25, false);
    m.samplesPerSecond = {3999940, 1}; // Rounds to 65535 in Q16.
    expectPending(m, o, 25, true);
    o.heldTimebaseNs = 0;
    m.timebaseNs = 25;
    expectPending(m, o, 25, false);
    expectPending(m, o, 50, true);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_hold_distinguishes_presets_at_same_drawn_scale);
    RUN_TEST(test_exactly_one_interval_is_not_clamped);
    return UNITY_END();
}
