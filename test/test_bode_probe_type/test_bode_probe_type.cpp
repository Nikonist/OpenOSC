// Bode measures a voltage gain (20*log10 of CH2/CH1 in volts) and the stimulus in Vpp: with a current
// probe on either channel the sweep does not start (GitHub #324), and the rule is ScopeRequest's.
#include "openosc/acquisition/bode.hpp"
#include <unity.h>

using namespace openosc;
using namespace openosc::scope;

namespace {
BodePoint points[BodeSettings::MaximumPoints];

bool starts(const ScopeRequest &request) {
    BodeSettings settings;
    const auto grid = BodeGrid::of(settings, 1000, 1000000000);
    TEST_ASSERT_TRUE(grid.valid());
    BodeSweep sweep;
    return sweep.start(settings, grid, request, points);
}
} // namespace

void setUp() {}
void tearDown() {}

void test_current_probe_is_marked() {
    ScopeRequest request;
    TEST_ASSERT_FALSE(request.current(0));
    request.probeKind[1] = ProbeKind::Current;
    TEST_ASSERT_FALSE(request.current(0));
    TEST_ASSERT_TRUE(request.current(1));
    TEST_ASSERT_FALSE(request.current(2)); // No such channel.
}

void test_sweep_needs_voltage_probes() {
    ScopeRequest request;
    TEST_ASSERT_TRUE(starts(request));
    for (unsigned c = 0; c < 2; ++c) {
        ScopeRequest current;
        current.probeKind[c] = ProbeKind::Current;
        TEST_ASSERT_FALSE(starts(current));
    }
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_current_probe_is_marked);
    RUN_TEST(test_sweep_needs_voltage_probes);
    return UNITY_END();
}
