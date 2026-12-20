// The backlight timeout's choices (GitHub #436).
#include "openosc/platform/idle_policy.hpp"
#include <initializer_list>
#include <unity.h>

using namespace openosc;

void setUp() {}
void tearDown() {}

void test_minutes_are_offered_and_time_out() {
    for (uint32_t seconds : {300u, 600u, 1800u}) {
        IdleSettings settings;
        settings.backlightSeconds = seconds;
        TEST_ASSERT_TRUE(settings.valid());
        IdlePolicy policy;
        policy.configure(settings, 1000);
        TEST_ASSERT_FALSE(policy.poll(1000 + seconds * 1000 - 1, false).dimmed);
        TEST_ASSERT_TRUE(policy.poll(1000 + seconds * 1000, false).dimmed);
    }
    IdleSettings other;
    other.backlightSeconds = 3600;
    TEST_ASSERT_FALSE(other.valid());
}

void test_activity_restarts_long_timeout_across_tick_wrap() {
    IdleSettings settings;
    settings.backlightSeconds = 1800;
    IdlePolicy policy;
    constexpr uint32_t start = UINT32_MAX - 1000;
    constexpr uint32_t delay = 1800U * 1000;
    policy.configure(settings, start);
    policy.measured(start + 500);
    TEST_ASSERT_FALSE(policy.poll(start + delay, false).dimmed);
    TEST_ASSERT_TRUE(policy.poll(start + 500 + delay, false).dimmed);
    policy.activity(start + 501 + delay);
    TEST_ASSERT_FALSE(policy.poll(start + 501 + delay, false).dimmed);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_minutes_are_offered_and_time_out);
    RUN_TEST(test_activity_restarts_long_timeout_across_tick_wrap);
    return UNITY_END();
}
