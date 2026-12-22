// QC check (include/openosc/measurement/dmm/qc_check.hpp), made by Nikonist.
#include "openosc/measurement/dmm/qc_check.hpp"
#include "openosc/ui/format/qc_text.hpp"
#include <unity.h>

using namespace openosc::dmm;

void setUp() {}
void tearDown() {}

namespace {
QcSettings resistor() {
    QcSettings settings;
    settings.enabled = true;
    settings.function = Function::Resistance;
    settings.nominal = 1000; settings.nominalSet = true;
    return settings;
}
} // namespace

void test_tolerance_window() {
    double low = 0, high = 0;
    TEST_ASSERT_TRUE(resistor().bounds(low, high));
    TEST_ASSERT_EQUAL_DOUBLE(950, low);
    TEST_ASSERT_EQUAL_DOUBLE(1050, high);
}
void test_verdicts() {
    const auto settings = resistor();
    TEST_ASSERT_EQUAL(int(QcVerdict::Pass), int(QcCheck::verdict(settings, Function::Resistance, true, 1049)));
    TEST_ASSERT_EQUAL(int(QcVerdict::Pass), int(QcCheck::verdict(settings, Function::Resistance, true, 950)));
    TEST_ASSERT_EQUAL(int(QcVerdict::Fail), int(QcCheck::verdict(settings, Function::Resistance, true, 1051)));
    TEST_ASSERT_EQUAL(int(QcVerdict::Fail), int(QcCheck::verdict(settings, Function::Resistance, true, 949)));
}
void test_no_verdict_without_a_valid_match() {
    auto settings = resistor();
    TEST_ASSERT_EQUAL(int(QcVerdict::None), int(QcCheck::verdict(settings, Function::VoltageDc, true, 1000)));  // Another function.
    TEST_ASSERT_EQUAL(int(QcVerdict::None), int(QcCheck::verdict(settings, Function::Resistance, false, 1000))); // OL, no data.
    settings.enabled = false;
    TEST_ASSERT_EQUAL(int(QcVerdict::None), int(QcCheck::verdict(settings, Function::Resistance, true, 1000)));
    QcSettings none;
    none.enabled = true;
    TEST_ASSERT_EQUAL(int(QcVerdict::None), int(QcCheck::verdict(none, Function::Resistance, true, 1000))); // No limits yet.
}
void test_low_high_mode() {
    auto settings = resistor();
    settings.mode = QcMode::Limits;
    settings.low = 900; settings.high = 1100;
    double low, high;
    TEST_ASSERT_FALSE(settings.bounds(low, high)); // Neither taken yet.
    settings.lowSet = true;
    TEST_ASSERT_FALSE(settings.bounds(low, high)); // Max still missing.
    settings.highSet = true;
    TEST_ASSERT_EQUAL(int(QcVerdict::Pass), int(QcCheck::verdict(settings, Function::Resistance, true, 1080)));
    settings.low = 1200; // Above Max: taken in either order, the window is 1100..1200.
    TEST_ASSERT_TRUE(settings.bounds(low, high));
    TEST_ASSERT_EQUAL_DOUBLE(1100, low);
    TEST_ASSERT_EQUAL_DOUBLE(1200, high);
}
void test_zero_and_negative_nominal() {
    QcSettings zero;
    zero.enabled = true;
    zero.function = Function::VoltageDc; zero.nominalSet = true;
    double low, high;
    TEST_ASSERT_TRUE(zero.bounds(low, high));
    TEST_ASSERT_TRUE(low < 0 && high > 0);
    QcSettings negative;
    negative.function = Function::VoltageDc; negative.nominal = -5; negative.nominalSet = true;
    TEST_ASSERT_TRUE(negative.bounds(low, high));
    TEST_ASSERT_TRUE(low < high && low <= -5 && high >= -5);
}
namespace {
// A 5 V source checked at 5 % (4.75..5.25 V): one reading fed to the tracker.
QcVerdict feed(QcTracker &tracker, double volts, bool fresh = true, bool valid = true) {
    QcSettings source;
    source.enabled = true; source.function = Function::VoltageDc; source.nominal = 5; source.nominalSet = true;
    double low = 0, high = 0;
    source.bounds(low, high);
    return tracker.update(QcCheck::verdict(source, Function::VoltageDc, valid, volts), fresh, volts, low, high);
}
} // namespace
void test_tracker_announces_a_part_once() {
    QcTracker tracker;
    TEST_ASSERT_EQUAL(int(QcVerdict::None), int(feed(tracker, 5.01)));
    TEST_ASSERT_EQUAL(int(QcVerdict::None), int(feed(tracker, 5.01, false))); // Not a new reading: not counted.
    TEST_ASSERT_EQUAL(int(QcVerdict::None), int(feed(tracker, 5.02)));
    TEST_ASSERT_EQUAL(int(QcVerdict::Pass), int(feed(tracker, 5.01)));
    for (int i = 0; i < 10; ++i) TEST_ASSERT_EQUAL(int(QcVerdict::None), int(feed(tracker, 5.01))); // The same part.
}
void test_lifting_the_probes_after_a_pass_is_no_fail() {
    QcTracker tracker;
    for (int i = 0; i < 3; ++i) feed(tracker, 5.0);
    TEST_ASSERT_TRUE(tracker.settled());
    // The reading falls away as the probes leave: red on the screen, never a counted FAIL.
    for (double v : {4.2, 3.1, 3.1, 3.1, 3.1, 3.1, 3.1, 2.0, 0.6, 0.02, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0})
        TEST_ASSERT_EQUAL(int(QcVerdict::None), int(feed(tracker, v)));
    TEST_ASSERT_FALSE(tracker.settled()); // Ready for the next part.
    for (int i = 0; i < 2; ++i) TEST_ASSERT_EQUAL(int(QcVerdict::None), int(feed(tracker, 4.99)));
    TEST_ASSERT_EQUAL(int(QcVerdict::Pass), int(feed(tracker, 4.99)));
}
void test_a_held_value_after_a_pass_needs_the_probes_lifted() {
    QcTracker tracker;
    for (int i = 0; i < 3; ++i) feed(tracker, 5.0);
    for (int i = 0; i < 10; ++i) TEST_ASSERT_EQUAL(int(QcVerdict::None), int(feed(tracker, 3.3))); // Floating, never near zero.
    feed(tracker, 0, true, false); // OL or no reading: the probes are off.
    for (int i = 0; i < 4; ++i) TEST_ASSERT_EQUAL(int(QcVerdict::None), int(feed(tracker, 3.3)));
    TEST_ASSERT_EQUAL(int(QcVerdict::Fail), int(feed(tracker, 3.3))); // A bad part: five steady readings.
}
void test_a_moving_reading_is_not_counted() {
    QcTracker tracker;
    for (double v : {1.0, 2.0, 3.0, 4.0, 5.5, 6.5, 7.5, 8.5, 9.5, 10.5}) TEST_ASSERT_EQUAL(int(QcVerdict::None), int(feed(tracker, v)));
    for (int i = 0; i < 4; ++i) TEST_ASSERT_EQUAL(int(QcVerdict::None), int(feed(tracker, 6.0)));
    TEST_ASSERT_EQUAL(int(QcVerdict::Fail), int(feed(tracker, 6.0)));
}
void test_a_change_of_verdict_starts_again() {
    QcTracker tracker;
    feed(tracker, 5.0);
    feed(tracker, 5.0);
    TEST_ASSERT_EQUAL(int(QcVerdict::None), int(feed(tracker, 5.3))); // Not settled yet.
}
void test_a_pass_after_a_fail_counts_without_an_idle_reading() {
    QcTracker tracker;
    for (int i = 0; i < 5; ++i) feed(tracker, 6.0);
    TEST_ASSERT_TRUE(tracker.settled());
    feed(tracker, 5.0); feed(tracker, 5.0);
    TEST_ASSERT_EQUAL(int(QcVerdict::Pass), int(feed(tracker, 5.0)));
}
void test_reset_keeps_only_the_function() {
    auto settings = resistor();
    settings.mode = QcMode::Limits; settings.tolerancePermille = 200; settings.beep = false;
    settings.low = 1; settings.high = 2; settings.lowSet = settings.highSet = true;
    settings.reset();
    TEST_ASSERT_TRUE(settings.enabled);
    TEST_ASSERT_EQUAL(int(Function::Resistance), int(settings.function));
    TEST_ASSERT_EQUAL(int(QcMode::Tolerance), int(settings.mode));
    TEST_ASSERT_EQUAL_UINT16(50, settings.tolerancePermille);
    TEST_ASSERT_TRUE(settings.beep);
    TEST_ASSERT_FALSE(settings.nominalSet || settings.lowSet || settings.highSet);
    double low, high;
    TEST_ASSERT_FALSE(settings.bounds(low, high));
}
void test_values_keep_the_unit_of_the_mode() {
    char text[32];
    const auto shown = [&](Function f, double si) { openosc::ui::QcText::value(f, si, text, sizeof text); return text; };
    TEST_ASSERT_EQUAL_STRING("0.4987 V", shown(Function::VoltageDc, 0.4987)); // Not 498.7 mV in the V mode.
    TEST_ASSERT_EQUAL_STRING("12.35 V", shown(Function::VoltageAc, 12.345));
    TEST_ASSERT_EQUAL_STRING("123.4 mV", shown(Function::MillivoltsDc, 0.1234));
    TEST_ASSERT_EQUAL_STRING("0.0123 A", shown(Function::CurrentDc, 0.0123)); // Not 12.30 mA in the A mode.
    TEST_ASSERT_EQUAL_STRING("12.30 mA", shown(Function::MilliampsDc, 0.0123));
    TEST_ASSERT_EQUAL_STRING("0.0012 mA", shown(Function::MilliampsAc, 1.2e-6));
    TEST_ASSERT_EQUAL_STRING("1.003 k\xCE\xA9", shown(Function::Resistance, 1003)); // Ω and F: the prefix that fits.
    TEST_ASSERT_EQUAL_STRING("4.700 nF", shown(Function::Capacitance, 4.7e-9));
}

void test_drift_does_not_count_a_part_early() {
    QcTracker tracker;
    const auto check = [&](double value, double low, double high) {
        const auto verdict = value < low || value > high ? QcVerdict::Fail : QcVerdict::Pass;
        return tracker.update(verdict, true, value, low, high);
    };
    for (double v : {85., 87.5, 89., 89.6, 89.9, 90.4, 90.6})
        TEST_ASSERT_EQUAL(int(QcVerdict::None), int(check(v * 1e-6, 90e-6, 110e-6)));
    TEST_ASSERT_EQUAL(int(QcVerdict::Pass), int(check(90.6e-6, 90e-6, 110e-6)));
    tracker.reset();
    for (int t = 25; t <= 99; t += 2)
        TEST_ASSERT_EQUAL(int(QcVerdict::None), int(check(t, 95, 105)));
    // 99, 100, 100 fit exactly within the one-degree stability band.
    for (int n = 1; n <= 5; ++n)
        TEST_ASSERT_EQUAL(int(n == 2 ? QcVerdict::Pass : QcVerdict::None), int(check(100, 95, 105)));
}
void test_pause_discards_pending_readings_but_preserves_a_lock() {
    QcTracker tracker;
    feed(tracker, 5); feed(tracker, 5);
    tracker.pause();
    feed(tracker, 5); feed(tracker, 5);
    TEST_ASSERT_FALSE(tracker.settled());
    TEST_ASSERT_EQUAL(int(QcVerdict::Pass), int(feed(tracker, 5)));
    tracker.pause();
    for (int i = 0; i < 6; ++i) TEST_ASSERT_EQUAL(int(QcVerdict::None), int(feed(tracker, 5)));
}
void test_unsupported_settings_and_temperature() {
    auto settings = resistor();
    settings.tolerancePermille = 37;
    TEST_ASSERT_FALSE(settings.valid());
    settings.tolerancePermille = 50;
    for (auto f : {Function::Diode, Function::Continuity, Function::CurrentLoop}) {
        settings.function = f;
        TEST_ASSERT_FALSE(settings.valid());
        TEST_ASSERT_EQUAL(int(QcVerdict::None), int(QcCheck::verdict(settings, f, true, 1000)));
    }
    char text[32];
    openosc::ui::QcText::value(Function::Temperature, 25, text, sizeof text, true);
    TEST_ASSERT_EQUAL_STRING("77.0 °F", text);
}
int main() {
    UNITY_BEGIN();
    RUN_TEST(test_drift_does_not_count_a_part_early);
    RUN_TEST(test_pause_discards_pending_readings_but_preserves_a_lock);
    RUN_TEST(test_unsupported_settings_and_temperature);
    RUN_TEST(test_tolerance_window);
    RUN_TEST(test_verdicts);
    RUN_TEST(test_no_verdict_without_a_valid_match);
    RUN_TEST(test_low_high_mode);
    RUN_TEST(test_zero_and_negative_nominal);
    RUN_TEST(test_tracker_announces_a_part_once);
    RUN_TEST(test_lifting_the_probes_after_a_pass_is_no_fail);
    RUN_TEST(test_a_held_value_after_a_pass_needs_the_probes_lifted);
    RUN_TEST(test_a_moving_reading_is_not_counted);
    RUN_TEST(test_a_change_of_verdict_starts_again);
    RUN_TEST(test_a_pass_after_a_fail_counts_without_an_idle_reading);
    RUN_TEST(test_reset_keeps_only_the_function);
    RUN_TEST(test_values_keep_the_unit_of_the_mode);
    return UNITY_END();
}
