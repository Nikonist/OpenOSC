// Platinum RTD conversion (include/openosc/measurement/dmm/rtd.hpp) against the IEC 60751 Pt100
// reference table (alpha 0.00385):
// - the table's resistances convert to their temperatures, both sides of 0 degC;
// - every sensor scales by its R0 (Pt200..Pt2000 read R0 / 100 times the Pt100 resistance);
// - resistance() and convert() are inverses over the whole -200..850 degC;
// - outside the range (open or shorted probe), a non-finite reading and no R0 give no temperature;
// - the names and R0 of every sensor, and which ones are RTDs.
#include "openosc/measurement/dmm/rtd.hpp"
#include <cmath>
#include <limits>
#include <unity.h>

using namespace openosc::dmm;

namespace {
struct Point { double ohms, celsius; };
// IEC 60751 Pt100 table values, rounded to 0.0001 ohm: about 0.0003 degC.
constexpr Point Pt100[] = {
    {18.5201, -200}, {60.2558, -100}, {80.3063, -50}, {96.0859, -10}, {100.0, 0}, {103.9025, 10},
    {138.5055, 100}, {175.8560, 200}, {247.0920, 400}, {345.2835, 700}, {390.4811, 850},
};
constexpr double Tolerance = 0.002;
} // namespace

void setUp() {}
void tearDown() {}

void test_pt100_table() {
    for (const auto &point : Pt100) {
        double celsius = std::nan("");
        TEST_ASSERT_TRUE(Rtd::convert(point.ohms, 100, celsius));
        TEST_ASSERT_DOUBLE_WITHIN(Tolerance, point.celsius, celsius);
        TEST_ASSERT_DOUBLE_WITHIN(0.0002, point.ohms, Rtd::resistance(point.celsius, 100));
    }
}

void test_every_sensor_scales_by_r0() {
    for (unsigned i = 1; i < unsigned(TemperatureSensor::Count); ++i) {
        const double r0 = Rtd::nominalOhms(TemperatureSensor(i));
        for (const auto &point : Pt100) {
            double celsius = std::nan("");
            TEST_ASSERT_TRUE(Rtd::convert(point.ohms * r0 / 100, r0, celsius));
            TEST_ASSERT_DOUBLE_WITHIN(Tolerance, point.celsius, celsius);
        }
    }
}

void test_round_trip() {
    for (double t = Rtd::Minimum; t <= Rtd::Maximum; t += 0.5) {
        double celsius = std::nan("");
        TEST_ASSERT_TRUE(Rtd::convert(Rtd::resistance(t, 1000), 1000, celsius));
        TEST_ASSERT_DOUBLE_WITHIN(0.0005, t, celsius);
    }
}

void test_out_of_range_and_invalid() {
    double celsius = 42;
    TEST_ASSERT_FALSE(Rtd::convert(Rtd::resistance(Rtd::Minimum, 100) - 0.01, 100, celsius)); // Shorted.
    TEST_ASSERT_FALSE(Rtd::convert(Rtd::resistance(Rtd::Maximum, 100) + 0.01, 100, celsius)); // Open.
    TEST_ASSERT_FALSE(Rtd::convert(0, 100, celsius));
    TEST_ASSERT_FALSE(Rtd::convert(-5, 100, celsius));
    TEST_ASSERT_FALSE(Rtd::convert(std::numeric_limits<double>::infinity(), 100, celsius));
    TEST_ASSERT_FALSE(Rtd::convert(std::nan(""), 100, celsius));
    TEST_ASSERT_FALSE(Rtd::convert(100, 0, celsius)); // A thermocouple has no R0.
    TEST_ASSERT_EQUAL_DOUBLE(42, celsius);
    TEST_ASSERT_TRUE(Rtd::convert(Rtd::resistance(Rtd::Minimum, 100), 100, celsius));
    TEST_ASSERT_DOUBLE_WITHIN(Tolerance, Rtd::Minimum, celsius);
    TEST_ASSERT_TRUE(Rtd::convert(Rtd::resistance(Rtd::Maximum, 100), 100, celsius));
    TEST_ASSERT_DOUBLE_WITHIN(Tolerance, Rtd::Maximum, celsius);
}

// A meter's reading: half of its last digit past an end is the end, convert() itself stays exact.
void test_a_reading_has_its_last_digit() {
    double celsius = 42;
    TEST_ASSERT_FALSE(Rtd::convert(18.52, 100, celsius));
    TEST_ASSERT_FALSE(Rtd::convertReading(18.52, 0, 0, 100, celsius)); // No digit known: exact.
    TEST_ASSERT_FALSE(Rtd::convertReading(18.51, .01, 0, 100, celsius));
    TEST_ASSERT_FALSE(Rtd::convertReading(390.6, .1, 0, 100, celsius));
    TEST_ASSERT_FALSE(Rtd::convertReading(0, 100, 0, 100, celsius)); // A short in a MOhm range.
    TEST_ASSERT_FALSE(Rtd::convertReading(18.52, .01, 0, 0, celsius));
    TEST_ASSERT_FALSE(Rtd::convertReading(std::nan(""), .01, 0, 100, celsius));
    TEST_ASSERT_FALSE(Rtd::convertReading(std::numeric_limits<double>::infinity(), .01, 0, 100, celsius));
    TEST_ASSERT_EQUAL_DOUBLE(42, celsius);
    TEST_ASSERT_TRUE(Rtd::convertReading(18.52, .01, 0, 100, celsius) && celsius == Rtd::Minimum);
    TEST_ASSERT_TRUE(Rtd::convertReading(391.0, .1, .5, 100, celsius) && celsius == Rtd::Maximum);
}

void test_names_and_r0() {
    constexpr const char *names[] = {"", "Pt100", "Pt200", "Pt500", "Pt1000", "Pt2000"};
    constexpr unsigned ohms[] = {0, 100, 200, 500, 1000, 2000};
    for (unsigned i = 0; i < unsigned(TemperatureSensor::Count); ++i) {
        TEST_ASSERT_EQUAL_STRING(names[i], Rtd::name(TemperatureSensor(i)));
        TEST_ASSERT_EQUAL_UINT(ohms[i], Rtd::nominalOhms(TemperatureSensor(i)));
        TEST_ASSERT_EQUAL(i != 0, Rtd::rtd(TemperatureSensor(i)));
    }
    TEST_ASSERT_EQUAL_STRING("", Rtd::name(TemperatureSensor::Count));
    TEST_ASSERT_EQUAL_UINT(0, Rtd::nominalOhms(TemperatureSensor::Count));
    TEST_ASSERT_FALSE(Rtd::rtd(TemperatureSensor::Count));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_pt100_table);
    RUN_TEST(test_every_sensor_scales_by_r0);
    RUN_TEST(test_round_trip);
    RUN_TEST(test_out_of_range_and_invalid);
    RUN_TEST(test_a_reading_has_its_last_digit);
    RUN_TEST(test_names_and_r0);
    return UNITY_END();
}
