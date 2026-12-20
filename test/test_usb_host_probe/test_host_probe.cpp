#include "openosc/usb/host_probe.hpp"
#include <unity.h>

using openosc::usb::HostProbe;
constexpr uint32_t Grace = HostProbe::GraceMs;

void setUp() {}
void tearDown() {}

namespace {
void quiet(HostProbe &probe, uint32_t start, uint32_t duration, uint32_t frame = 7, uint32_t activity = 0) {
    for (uint32_t ms = 0; ms <= duration; ++ms)
        probe.sample(start + ms, frame, activity, true, false, true);
}
}

void test_unplug_after_safe_removal() {
    HostProbe probe;
    TEST_ASSERT_FALSE(probe.released());
    quiet(probe, 0, Grace - 1);
    TEST_ASSERT_FALSE(probe.released());
    quiet(probe, Grace, 0);
    TEST_ASSERT_TRUE(probe.released());
}
void test_sof_stream_keeps_an_idle_disk_claimed() {
    HostProbe probe;
    for (uint32_t ms = 0; ms < 4096; ++ms) {
        probe.sample(ms, ms & 2047, 0, true, false, true);
        TEST_ASSERT_FALSE(probe.released());
    }
}
void test_single_frame_even_at_wrap_restarts_quiet_interval() {
    HostProbe probe;
    quiet(probe, 0, Grace, 2047);
    TEST_ASSERT_TRUE(probe.released());
    quiet(probe, Grace + 1, Grace - 1, 0);
    TEST_ASSERT_FALSE(probe.released());
    quiet(probe, 2 * Grace + 1, 0, 0);
    TEST_ASSERT_TRUE(probe.released());
}
void test_transfer_or_resume_on_final_poll_revokes_release() {
    HostProbe probe;
    quiet(probe, 0, Grace);
    TEST_ASSERT_TRUE(probe.released());
    quiet(probe, Grace + 1, 0, 7, Grace + 1);
    TEST_ASSERT_FALSE(probe.released());
}
void test_eject_waits_for_csw_even_with_sof_and_polling() {
    HostProbe probe;
    quiet(probe, 0, Grace - 1);
    for (uint32_t ms = 0; ms <= Grace; ++ms) {
        probe.sample(Grace + ms, ms, ms, true, true, true);
        TEST_ASSERT_EQUAL(ms == Grace, probe.released());
    }
    probe.sample(2 * Grace + 1, 42, 0, true, false, true);
    TEST_ASSERT_FALSE(probe.released());
}
void test_write_failure_or_busy_transport_cannot_auto_release() {
    HostProbe probe;
    for (uint32_t ms = 0; ms <= Grace * 2; ++ms) {
        probe.sample(ms, 7, 0, ms < Grace, false, ms >= Grace);
        TEST_ASSERT_FALSE(probe.released());
    }
    quiet(probe, 2 * Grace + 1, Grace - 1);
    TEST_ASSERT_FALSE(probe.released());
    quiet(probe, 3 * Grace + 1, 0);
    TEST_ASSERT_TRUE(probe.released());
    probe.sample(3 * Grace + 2, 7, 0, false, false, true);
    TEST_ASSERT_FALSE(probe.released());
}
void test_short_bus_reset_is_not_a_detach() {
    HostProbe probe;
    for (uint32_t ms = 1; ms < 5 * Grace; ++ms) {
        probe.sample(ms, ms % 100 < 60 ? 0 : ms, 0, true, false, true);
        TEST_ASSERT_FALSE(probe.released());
    }
}
void test_stalled_tick_and_missing_samples_prove_nothing() {
    HostProbe probe;
    for (unsigned n = 0; n < 1000; ++n) probe.sample(9, 7, 0, true, false, true);
    TEST_ASSERT_FALSE(probe.released());
    quiet(probe, 9 + 2048, 0);
    TEST_ASSERT_FALSE(probe.released());
}
void test_quiet_interval_across_tick_wrap() {
    HostProbe probe;
    quiet(probe, UINT32_MAX - 100, Grace - 1);
    TEST_ASSERT_FALSE(probe.released());
    quiet(probe, Grace - 101, 0);
    TEST_ASSERT_TRUE(probe.released());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_unplug_after_safe_removal);
    RUN_TEST(test_sof_stream_keeps_an_idle_disk_claimed);
    RUN_TEST(test_single_frame_even_at_wrap_restarts_quiet_interval);
    RUN_TEST(test_transfer_or_resume_on_final_poll_revokes_release);
    RUN_TEST(test_eject_waits_for_csw_even_with_sof_and_polling);
    RUN_TEST(test_write_failure_or_busy_transport_cannot_auto_release);
    RUN_TEST(test_short_bus_reset_is_not_a_detach);
    RUN_TEST(test_stalled_tick_and_missing_samples_prove_nothing);
    RUN_TEST(test_quiet_interval_across_tick_wrap);
    return UNITY_END();
}
