// The desktop emulator's multimeter (tools/emulator/meter_model.hpp) on the ranges of the board it is built for:
// `native` runs it as a ZT703S (25000 counts), `native_zt706s` as a ZT706S (66000 counts).
#include "../../tools/emulator/meter_model.hpp"
#include "openosc/measurement/dmm/function.hpp"
#include <cstring>
#include <string>
#include <unity.h>

using namespace openosc;
using namespace openosc::emulator;

void setUp() {}
void tearDown() {}

namespace {
constexpr bool Zt706s = board::Current::Features.dmmCounts == board::DmmCounts::Counts66000;

void shows(ModeIndex mode, double si, const char *text, const char *unit, double fullScale) {
    const auto r = reading(Modes[mode], si, false);
    TEST_ASSERT_EQUAL_STRING(text, r.mainText);
    TEST_ASSERT_EQUAL_STRING(unit, r.unit);
    TEST_ASSERT_TRUE(r.primary.valid());
    TEST_ASSERT_EQUAL_DOUBLE(si, r.primary.si);
    TEST_ASSERT_EQUAL_DOUBLE(fullScale, dmm::Ranges::fullScale(r));
}
void overloads(ModeIndex mode, double si, bool key, const char *unit, double fullScale) {
    const auto r = reading(Modes[mode], si, key);
    TEST_ASSERT_EQUAL_STRING("OL", r.mainText);
    TEST_ASSERT_EQUAL_STRING(unit, r.unit);
    TEST_ASSERT_TRUE(r.primary.status == DataStatus::Overload);
    TEST_ASSERT_EQUAL_DOUBLE(fullScale, dmm::Ranges::fullScale(r));
}

void test_start_values() {
    shows(VDc, Modes[VDc].initial, "12.345", "V", Zt706s ? 66 : 25);
    shows(VAc, Modes[VAc].initial, "230.10", "V", Zt706s ? 660 : 250);
    shows(Ohm, Modes[Ohm].initial, "10.600", "kOhm", Zt706s ? 66e3 : 25e3);
    shows(Capacitance, Modes[Capacitance].initial, "10.00", "nF", 99.99e-9);
    shows(ADc, Modes[ADc].initial, "1.2340", "A", Zt706s ? 6.6 : 2.5);
    shows(MvDc, Modes[MvDc].initial, "123.40", "mV", Zt706s ? .66 : .25);
    // Without ranges.
    shows(Continuity, Modes[Continuity].initial, "12.300", "Ohm", 0);
    shows(Diode, Modes[Diode].initial, "0.6120", "V", 0);
}
void test_values_between_the_two_models_ranges() {
    shows(VDc, 5, Zt706s ? "5.0000" : "5.000", "V", Zt706s ? 6.6 : 25);
    shows(VDc, 50, Zt706s ? "50.000" : "50.00", "V", Zt706s ? 66 : 250);
    shows(ADc, 5, Zt706s ? "5.0000" : "5.000", "A", Zt706s ? 6.6 : 10);
    shows(MvDc, .05, Zt706s ? "50.000" : "50.00", "mV", Zt706s ? .066 : .25);
    shows(Ohm, 500, Zt706s ? "500.00" : "0.5000", Zt706s ? "Ohm" : "kOhm", Zt706s ? 660 : 2500);
    shows(Ohm, 5e5, Zt706s ? "500.00" : "0.5000", Zt706s ? "kOhm" : "MOhm", Zt706s ? 660e3 : 2.5e6);
    if (Zt706s) overloads(MvDc, .7, false, "mV", .66);
    else overloads(MvDc, .3, false, "mV", .25);
    shows(Continuity, 5, Zt706s ? "5.0000" : "5.000", "Ohm", 0);
    shows(Continuity, 50, Zt706s ? "50.000" : "50.00", "Ohm", 0);
    shows(Continuity, 500, Zt706s ? "500.00" : "500.0", "Ohm", 0);
}
// Every end of every range: the reading is in that range, and just above it in the next one or OL in the last.
void test_every_range_and_its_end() {
    for (const auto &mode : Modes) {
        unsigned count;
        const auto *ranges = dmm::Ranges::list(mode.function, count);
        TEST_ASSERT_EQUAL(dmm::Functions::ranged(mode.function), count > 0);
        for (unsigned i = 0; i < count; ++i) {
            const double end = ranges[i].maximumSi;
            for (const double si : {end, -end, end * 1.0001}) {
                const auto r = reading(mode, si, false);
                const bool above = std::fabs(si) > end, over = above && i + 1 == count;
                unsigned index = 99;
                TEST_ASSERT_TRUE(dmm::Functions::identify(r) == mode.function);
                TEST_ASSERT_NOT_NULL(dmm::Ranges::current(r, &index));
                TEST_ASSERT_EQUAL(above && !over ? i + 1 : i, index);
                TEST_ASSERT_TRUE(r.primary.status == (over ? DataStatus::Overload : DataStatus::Ok));
                TEST_ASSERT_TRUE(r.primary.quantity == dmm::Functions::quantity(mode.function));
                TEST_ASSERT_TRUE(r.range == dmm::RangeMode::Auto);
                TEST_ASSERT_EQUAL(mode.function == dmm::Function::CurrentDc, r.currentInput);
                if (over) continue;
                // The digits are the value in the shown unit, and the counts are the digits.
                NumericValue read;
                TEST_ASSERT_TRUE(UnitParser::parse(r.mainText, r.unit, read));
                TEST_ASSERT_DOUBLE_WITHIN(end * 1e-3, si, read.si);
                std::string digits(r.mainText);
                digits.erase(digits.find('.'), 1);
                TEST_ASSERT_EQUAL(std::abs(std::stol(digits)), r.rawMagnitude);
            }
        }
    }
}
void test_overload_and_extremes() {
    overloads(VDc, 12.345, true, "V", Zt706s ? 66 : 25); // The o key: OL in the range shown.
    overloads(Ohm, 1e12, false, "MOhm", Zt706s ? 66e6 : 250e6);
    overloads(Capacitance, 1, false, "mF", 99.99e-3);
    overloads(VDc, INFINITY, false, "V", 1000);
    overloads(Diode, 1e6, false, "V", 0);
    overloads(Diode, .612, true, "V", 0);
    overloads(Continuity, INFINITY, false, "Ohm", 0);
    shows(VDc, 0, "0.0000", "V", Zt706s ? 6.6 : 2.5);
    shows(Ohm, 1e-9, "0.00", "Ohm", Zt706s ? 660 : 250);
}
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_start_values);
    RUN_TEST(test_values_between_the_two_models_ranges);
    RUN_TEST(test_every_range_and_its_end);
    RUN_TEST(test_overload_and_extremes);
    return UNITY_END();
}
