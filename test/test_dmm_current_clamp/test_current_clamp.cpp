// Current clamps on the DMM's voltage input (dmm::CurrentClamp, GitHub #741): packets of the controller
// through dmm::Session, on both models.
#include "openosc/data/csv.hpp"
#include "openosc/measurement/dmm/activity.hpp"
#include "openosc/measurement/dmm/bar.hpp"
#include "openosc/measurement/dmm/packet.hpp"
#include "openosc/measurement/dmm/session.hpp"
#include "openosc/measurement/dmm/terminals.hpp"
#include "openosc/measurement/dmm/voltage_warning.hpp"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unity.h>

using namespace openosc;
using namespace openosc::dmm;
using Scale = CurrentClamp::Scale;

void setUp() {}
void tearDown() {}

namespace {
constexpr auto Off = CurrentClamp::Off, C100 = CurrentClamp::MillivoltsPerAmpere100,
               C10 = CurrentClamp::MillivoltsPerAmpere10, C1 = CurrentClamp::MillivoltsPerAmpere1;
constexpr Scale Scales[] = {C100, C10, C1};
enum Flag : unsigned { Automatic = 1, Hold = 2, Relative = 4 };
// The packet the controller sends for "[-]1.2345" (at most five positions, blanks in front) and a unit.
struct Wire {
    uint8_t bytes[Packet::Bytes]{};
    Wire(const char *text, const char *unit, Kind kind, unsigned flags = Automatic) {
        uint8_t *p = bytes + 1;
        bytes[0] = 0xff;
        const bool negative = *text == '-' && text[1] >= '0' && text[1] <= '9';
        if (negative) ++text;
        unsigned length = 0;
        for (const char *c = text; *c; ++c) length += *c != '.';
        unsigned position = 5 - length;
        bool point = false;
        for (const char *c = text; *c; ++c) {
            if (*c == '.') { point = true; continue; }
            p[4 - position] = uint8_t(segments(*c) | (point ? 0x10 : 0));
            point = false;
            ++position;
        }
        if (negative) p[4] |= 0x10;
        p[10] = uint8_t((kind == Kind::Dc ? 0x10 : kind == Kind::Ac ? 0x40 : 0) | (flags & Automatic ? 4 : 0) | (flags & Hold ? 0x80 : 0));
        p[9] = flags & Relative ? 0x20 : 0;
        for (const char *c = unit; *c; ++c) p[15] |= *c == 'm' ? 8 : *c == 'V' ? 2 : *c == 'A' ? 1 : *c == '&' ? 0x40 : 0;
        unsigned checksum = 255;
        for (unsigned i = 1; i <= 15; ++i) {
            checksum += bytes[i];
            checksum = (checksum & 255) + (checksum >> 8);
        }
        bytes[17] = uint8_t(checksum + bytes[16]);
    }
    static uint8_t segments(char c) {
        for (unsigned s = 0; s < 256; ++s)
            if (!(s & 0x10) && Decoder::character(uint8_t(s)) == c) return uint8_t(s);
        return 0;
    }
};
struct Meter {
    Session session;
    uint64_t us = 0;
    explicit Meter(Scale scale = Off) { session.configureClamp(scale); }
    const Result &read(const Wire &wire) {
        us += 300000;
        TEST_ASSERT_TRUE(session.accept(wire.bytes, sizeof wire.bytes, us));
        return session.displayed();
    }
};
int index(Function f) { return int(f); }
} // namespace

void test_scales_and_their_names() {
    TEST_ASSERT_EQUAL_STRING("", CurrentClamp::name(Off));
    TEST_ASSERT_EQUAL_STRING("100 mV/A", CurrentClamp::name(C100));
    TEST_ASSERT_EQUAL_STRING("10 mV/A", CurrentClamp::name(C10));
    TEST_ASSERT_EQUAL_STRING("1 mV/A", CurrentClamp::name(C1));
    TEST_ASSERT_EQUAL_DOUBLE(1, CurrentClamp::amperesPerVolt(Off));
    for (const auto scale : Scales)
        TEST_ASSERT_EQUAL_DOUBLE(1000, CurrentClamp::amperesPerVolt(scale) * CurrentClamp::millivoltsPerAmpere(scale));
}
// The meter's own digits: only the point and the unit move, and the value is exactly the text's.
void test_the_digits_keep_the_meters_resolution() {
    struct Case { const char *text, *unit; Scale scale; const char *shown, *shownUnit; unsigned decimals; double amperes; };
    static constexpr Case cases[] = {
        // The examples of the report: 100 mV is 1 A of a 100 mV/A clamp, 10 mV is 1 A of a 10 mV/A one.
        {"100.00", "mV", C100, "1.0000", "A", 4, 1}, {"10.000", "mV", C10, "1.0000", "A", 4, 1}, {"1.000", "mV", C1, "1.000", "A", 3, 1},
        {"12.345", "mV", C100, "123.45", "mA", 2, .12345}, {"12.345", "mV", C10, "1.2345", "A", 4, 1.2345},
        {"12.345", "mV", C1, "12.345", "A", 3, 12.345}, {"00.050", "mV", C10, "0.0050", "A", 4, .005},
        {"250.00", "mV", C1, "250.00", "A", 2, 250},
        {"1.2345", "V", C100, "12.345", "A", 3, 12.345}, {"1.2345", "V", C10, "123.45", "A", 2, 123.45},
        {"1.2345", "V", C1, "1234.5", "A", 1, 1234.5}, {"0.1234", "V", C100, "1.234", "A", 3, 1.234},
        {"0.0000", "V", C100, "0.000", "A", 3, 0}, {"-0.0123", "V", C100, "-0.123", "A", 3, -.123},
        {"-12.345", "V", C100, "-123.45", "A", 2, -123.45}, {"12.345", "V", C1, "12345", "A", 0, 12345},
        {"230.12", "V", C100, "2301.2", "A", 1, 2301.2}, {"230.12", "V", C10, "23012", "A", 0, 23012},
        {"230.12", "V", C1, "230.12", "kA", 2, 230120}, {"1000.0", "V", C100, "10000", "A", 0, 10000},
        {"1000.0", "V", C10, "100.00", "kA", 2, 100000}, {"1000.0", "V", C1, "1000.0", "kA", 1, 1000000}};
    for (const auto &c : cases) {
        for (const auto kind : {Kind::Dc, Kind::Ac}) {
            Meter meter(c.scale);
            const auto &r = meter.read({c.text, c.unit, kind});
            char message[48];
            std::snprintf(message, sizeof message, "%s %s at %s", c.text, c.unit, CurrentClamp::name(c.scale));
            TEST_ASSERT_EQUAL_STRING_MESSAGE(c.shown, r.mainText, message);
            TEST_ASSERT_EQUAL_STRING_MESSAGE(c.shownUnit, r.unit, message);
            TEST_ASSERT_EQUAL_UINT_MESSAGE(c.decimals, r.decimals, message);
            TEST_ASSERT_TRUE_MESSAGE(r.primary.valid() && r.primary.quantity == Quantity::Current, message);
            TEST_ASSERT_DOUBLE_WITHIN_MESSAGE(1e-9 * (1 + c.amperes * c.amperes), c.amperes, r.primary.si, message);
            // The packet itself stays in volts for the commands, the serial output and the voltage warning.
            const auto &packet = meter.session.latest();
            TEST_ASSERT_FALSE(packet.clamp.active());
            TEST_ASSERT_EQUAL_STRING(c.unit, packet.unit);
            TEST_ASSERT_DOUBLE_WITHIN_MESSAGE(1e-9 * (1 + c.amperes * c.amperes), c.amperes,
                                              packet.primary.si * CurrentClamp::amperesPerVolt(c.scale), message);
        }
    }
}
void test_the_function_stays_a_voltage_function() {
    struct Case { const char *text, *unit; Kind kind; Function function, reported; };
    static constexpr Case cases[] = {{"1.2345", "V", Kind::Dc, Function::VoltageDc, Function::CurrentDc},
                                     {"1.2345", "V", Kind::Ac, Function::VoltageAc, Function::CurrentAc},
                                     {"12.345", "mV", Kind::Dc, Function::MillivoltsDc, Function::CurrentDc},
                                     {"12.345", "mV", Kind::Ac, Function::MillivoltsAc, Function::CurrentAc}};
    for (const auto &c : cases) {
        Meter plain;
        const auto volts = plain.read({c.text, c.unit, c.kind});
        TEST_ASSERT_EQUAL_INT(index(c.function), index(plain.session.reported(volts)));
        unsigned voltRange = 99;
        const auto *range = Ranges::current(volts, &voltRange);
        TEST_ASSERT_NOT_NULL(range);
        for (const auto scale : Scales) {
            Meter meter(scale);
            const auto r = meter.read({c.text, c.unit, c.kind});
            TEST_ASSERT_EQUAL_INT(index(c.function), index(Functions::identify(r)));
            TEST_ASSERT_EQUAL_INT(index(c.function), index(meter.session.functionOf(r)));
            TEST_ASSERT_EQUAL_INT(index(c.reported), index(meter.session.reported(r)));
            TEST_ASSERT_EQUAL_INT(index(c.reported), index(Functions::reported(r)));
            TEST_ASSERT_EQUAL_STRING("COM+V", Terminals::forFunction(Functions::identify(r)));
            // The voltage range it was made in, its full scale in amperes, and the same bar and needle.
            unsigned clampRange = 99;
            TEST_ASSERT_EQUAL_PTR(range, Ranges::current(r, &clampRange));
            TEST_ASSERT_EQUAL_UINT(voltRange, clampRange);
            TEST_ASSERT_DOUBLE_WITHIN(1e-6, range->maximumSi * CurrentClamp::amperesPerVolt(scale), Ranges::fullScale(r));
            const auto bar = BarReading::from(r, DataStatus::Ok), before = BarReading::from(volts, DataStatus::Ok);
            TEST_ASSERT_TRUE(bar.scale == before.scale && bar.status == DataStatus::Ok);
            TEST_ASSERT_EQUAL_INT(before.counts, bar.counts);
            TEST_ASSERT_EQUAL_UINT(r.decimals, bar.decimals(r));
            TEST_ASSERT_EQUAL_STRING(r.unit, bar.unit(r));
            double dbm = 0;
            TEST_ASSERT_FALSE(Functions::voltageDbm(r, dbm));
            TEST_ASSERT_FALSE(ChargeCounter::counts(Functions::identify(r)));
        }
    }
}
// The dBm reading across each reference (GitHub #747): 10 log10(V^2 / (R * 1 mW)).
void test_dbm_references() {
    Meter meter(CurrentClamp::Off);
    const auto r = meter.read({"1.000", "V", Kind::Ac});
    double dbm = 0;
    TEST_ASSERT_TRUE(Functions::voltageDbm(r, dbm));                 // 50 Ω by default: 13.01 dBm.
    TEST_ASSERT_DOUBLE_WITHIN(0.005, 13.0103, dbm);
    for (unsigned i = 0; i < Functions::DbmReferenceCount; ++i) {
        const unsigned ohms = Functions::dbmReferenceOhms(i);
        TEST_ASSERT_TRUE(Functions::voltageDbm(r, dbm, ohms));
        TEST_ASSERT_DOUBLE_WITHIN(1e-6, 10 * std::log10(1.0 / (ohms * 1e-3)), dbm);
    }
    TEST_ASSERT_TRUE(Functions::voltageDbm(r, dbm, 600));             // 0.775 V is 0 dBm at 600 Ω; 1 V is 2.22 dBm.
    TEST_ASSERT_DOUBLE_WITHIN(0.005, 2.2185, dbm);
    TEST_ASSERT_EQUAL_UINT(50, Functions::dbmReferenceOhms(Functions::DbmReferenceCount)); // Out of range: the default.
    TEST_ASSERT_FALSE(Functions::voltageDbm(r, dbm, 0));
}
void test_overload_blank_and_other_functions() {
    Meter meter(C100);
    auto r = meter.read({"0L", "V", Kind::Dc});
    TEST_ASSERT_TRUE(r.primary.status == DataStatus::Overload && r.clamp.active());
    TEST_ASSERT_EQUAL_STRING("A", r.unit);
    TEST_ASSERT_EQUAL_INT(index(Function::VoltageDc), index(meter.session.functionOf(r)));
    r = meter.read({"--.", "mV", Kind::Dc});
    TEST_ASSERT_TRUE(r.primary.status == DataStatus::NoReading && r.clamp.active() && r.primary.quantity == Quantity::Current);
    TEST_ASSERT_EQUAL_UINT(255, r.decimals);
    // An overload that carries its range's point pegs the bar on that range's amperes.
    r = meter.read({"0L.", "V", Kind::Dc});
    const auto bar = BarReading::from(r, DataStatus::Ok);
    TEST_ASSERT_EQUAL_INT(bar.scale.fullScale, bar.counts);
    for (const char *unit : {"mA", "A", "&"}) {
        r = meter.read({"1.2345", unit, *unit == '&' ? Kind::Resistance : Kind::Dc});
        TEST_ASSERT_FALSE(r.clamp.active());
        TEST_ASSERT_EQUAL_INT(index(Functions::identify(r)), index(meter.session.reported(r)));
    }
}
void test_statistics_relative_and_hold_are_in_amperes() {
    Meter meter(C10);
    meter.read({"10.000", "mV", Kind::Dc});
    meter.read({"30.000", "mV", Kind::Dc});
    const auto &statistics = meter.session.statistics();
    TEST_ASSERT_TRUE(statistics.count() == 2 && statistics.quantity() == Quantity::Current);
    TEST_ASSERT_DOUBLE_WITHIN(1e-12, 1, statistics.minimum());
    TEST_ASSERT_DOUBLE_WITHIN(1e-12, 3, statistics.maximum());
    TEST_ASSERT_DOUBLE_WITHIN(1e-12, 2, statistics.average());
    TEST_ASSERT_TRUE(meter.session.relative(true));
    auto r = meter.read({"40.000", "mV", Kind::Dc});
    TEST_ASSERT_DOUBLE_WITHIN(1e-12, 1, meter.session.relative().apply(r).si);
    TEST_ASSERT_TRUE(meter.session.relative(false));
    TEST_ASSERT_TRUE(meter.session.hold(true));
    r = meter.read({"50.000", "mV", Kind::Dc});
    TEST_ASSERT_EQUAL_STRING("4.0000", r.mainText);
    TEST_ASSERT_EQUAL_STRING("5.0000", meter.session.live().mainText);
    TEST_ASSERT_EQUAL_DOUBLE(0, meter.session.charge().coulombs());
}
// Another clamp converts the last reading at once; nothing measured in the old scale stays.
void test_a_change_restarts_what_was_kept() {
    Meter meter;
    meter.read({"1.0000", "V", Kind::Dc});
    meter.read({"1.2345", "V", Kind::Dc});
    TEST_ASSERT_TRUE(meter.session.relative(true) && meter.session.hold(true));
    meter.session.configureClamp(C100);
    TEST_ASSERT_FALSE(meter.session.held() || meter.session.relative().active());
    TEST_ASSERT_EQUAL_STRING("12.345", meter.session.displayed().mainText);
    TEST_ASSERT_TRUE(!meter.session.statistics().count() && meter.session.history().empty());
    TEST_ASSERT_TRUE(meter.session.recorded().clamp.active());
    meter.read({"1.2345", "V", Kind::Dc});
    TEST_ASSERT_TRUE(meter.session.statistics().count() == 1);
    meter.session.configureClamp(C100); // The same: nothing restarts.
    TEST_ASSERT_TRUE(meter.session.statistics().count() == 1);
    meter.session.configureClamp(C10);
    TEST_ASSERT_EQUAL_STRING("123.45", meter.session.displayed().mainText);
    TEST_ASSERT_TRUE(!meter.session.statistics().count());
    meter.session.configureClamp(Off);
    TEST_ASSERT_EQUAL_STRING("1.2345", meter.session.displayed().mainText);
    TEST_ASSERT_FALSE(meter.session.recorded().clamp.active());
    // In another function its statistics go on.
    meter.read({"1.2345", "A", Kind::Dc});
    meter.session.configureClamp(C1);
    TEST_ASSERT_TRUE(meter.session.statistics().count() == 1);
    meter.session.configureClamp(CurrentClamp::Count);
    TEST_ASSERT_EQUAL_STRING("1234.5", meter.read({"1.2345", "V", Kind::Dc}).mainText);
}
// 230 V on a V jack left on a clamp's scale still warns: the warning reads the packet.
void test_the_voltage_warning_reads_volts() {
    for (const auto scale : {Off, C100, C10, C1}) {
        Meter meter(scale);
        const VoltageWarning warning;
        meter.read({"230.12", "V", Kind::Ac});
        TEST_ASSERT_TRUE(warning.warns(meter.session.latest(), false));
        meter.read({"5.0000", "V", Kind::Ac});
        TEST_ASSERT_FALSE(warning.warns(meter.session.latest(), true));
    }
}
void test_a_thermocouple_ignores_the_clamp() {
    Meter meter(C100);
    TemperatureSettings settings;
    settings.junctionDeciC = 250;
    meter.session.configureTemperature(settings, meter.us);
    meter.session.thermocouple(true, meter.us);
    const auto r = meter.read({"4.096", "mV", Kind::Dc});
    TEST_ASSERT_TRUE(!r.clamp.active() && r.primary.quantity == Quantity::Temperature);
    TEST_ASSERT_EQUAL_INT(index(Function::Temperature), index(meter.session.reported(r)));
    TEST_ASSERT_TRUE(&meter.session.recorded() == &meter.session.live());
}
// Wake on measurement moves with the same readings, whatever quantity they are in.
void test_activity_is_the_same() {
    for (const auto scale : {Off, C100, C10, C1}) {
        Meter meter(scale);
        ActivityDetector activity;
        const char *texts[] = {"0.1000", "0.1100", "2.0000", "2.0100"};
        const bool expected[] = {false, false, true, false};
        for (unsigned i = 0; i < 4; ++i) {
            const auto &r = meter.read({texts[i], "V", Kind::Dc});
            TEST_ASSERT_EQUAL_MESSAGE(expected[i], activity.observe(r, true), texts[i]);
        }
    }
}
void test_csv_row_is_in_amperes() {
    Meter meter(C100);
    const auto &r = meter.read({"1.2345", "V", Kind::Dc});
    char row[256];
    TEST_ASSERT_TRUE(Csv::dmm(r, false, row, sizeof row));
    TEST_ASSERT_NOT_NULL_MESSAGE(std::strstr(row, ",current,1.2345e+1,\"A\",\"12.345\","), row);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_scales_and_their_names);
    RUN_TEST(test_the_digits_keep_the_meters_resolution);
    RUN_TEST(test_the_function_stays_a_voltage_function);
    RUN_TEST(test_dbm_references);
    RUN_TEST(test_overload_blank_and_other_functions);
    RUN_TEST(test_statistics_relative_and_hold_are_in_amperes);
    RUN_TEST(test_a_change_restarts_what_was_kept);
    RUN_TEST(test_the_voltage_warning_reads_volts);
    RUN_TEST(test_a_thermocouple_ignores_the_clamp);
    RUN_TEST(test_activity_is_the_same);
    RUN_TEST(test_csv_row_is_in_amperes);
    return UNITY_END();
}
