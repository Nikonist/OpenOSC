// RTD temperature readings in the DMM session (GitHub #641): with a Pt sensor chosen, Temperature
// converts the meter's resistance packets (IEC 60751) after taking the leads' resistance off.
// - Pt100 in ohm and Pt1000 in kOhm convert; degF scales;
// - the lead resistance is subtracted, and a change of it restarts the reading;
// - OL (open probe) and a resistance beyond the curve are overloads; the meter's own REL and a
//   millivolt packet (the probe's function not reached yet) give no reading;
// - a reading the DMM rounded past an end of the curve, by half its last digit at most, is that end;
// - every packet is shown at once (GitHub #181): the readings while AUTO settles after OL, and the old
//   range's digits at a range step, only stay out of the statistics and the trend;
// - an RTD needs no cold junction (configured with none set), and shows no junction window;
// - a change of sensor moves the DMM to its function, and out of a manual range (SensorSwitch);
// - a setting only the other kind of sensor uses leaves the reading and its statistics.
#include "openosc/measurement/dmm/function.hpp"
#include "openosc/measurement/dmm/packet.hpp"
#include "openosc/measurement/dmm/sensor_switch.hpp"
#include "openosc/measurement/dmm/session.hpp"
#include <cstdio>
#include <cstring>
#include <unity.h>

using namespace openosc;
using namespace openosc::dmm;

namespace {
struct Synthetic {
    uint8_t bytes[Packet::Bytes]{0xff};
    void seal() { bytes[17] = Packet::checksum(bytes); }
};

uint8_t segment(char c) {
    switch (c) {
    case '0': return 0xeb; case '1': return 0x0a; case '2': return 0xad; case '3': return 0x8f; case '4': return 0x4e;
    case '5': return 0xc7; case '6': return 0xe7; case '7': return 0x8a; case '8': return 0xef; case '9': return 0xcf;
    case 'L': return 0x61; default: return 0;
    }
}
// A resistance packet showing `text` (five positions, at most one point), AUTO, in ohm or kOhm.
Synthetic resistance(const char *text, bool kilo = false, bool peerRelative = false) {
    Synthetic s;
    auto *p = s.bytes + 1;
    for (unsigned i = 0; i < 5; ++i) p[i] = 0;
    unsigned position = 4;
    for (const char *c = text; *c; ++c) {
        if (*c == '.') { p[position] |= 0x10; continue; } // The point before the next position.
        p[position] |= segment(*c);
        if (c[1] && c[1] != '.') --position;
        else if (c[1] == '.') --position;
    }
    p[9] = peerRelative ? 0x20 : 0x00;
    p[10] = 0x04; // AUTO.
    p[14] = 0x00;
    p[15] = 0x40 | (kilo ? 0x20 : 0x00); // Ohm (K: kOhm).
    s.seal();
    return s;
}
// "0.000" mV DC, auto range.
Synthetic zeroMillivoltsDc() {
    Synthetic s;
    auto *p = s.bytes + 1;
    p[4] = 0x00; p[3] = 0xeb; p[2] = 0xeb | 0x10; p[1] = 0xeb; p[0] = 0xeb;
    p[10] = 0x10 | 0x04; // DC, AUTO.
    p[15] = 0x08 | 0x02; // mV.
    s.seal();
    return s;
}
TemperatureSettings rtd(TemperatureSensor sensor, uint8_t leadCentiOhms = 0, bool fahrenheit = false) {
    TemperatureSettings settings;
    settings.junctionDeciC = TemperatureSettings::Unset; // An RTD needs none.
    settings.fahrenheit = fahrenheit;
    settings.sensor = sensor;
    settings.leadCentiOhms = leadCentiOhms;
    return settings;
}
// A session reading Temperature through `settings`.
void start(Session &session, const TemperatureSettings &settings) {
    session.configureTemperature(settings, 1000);
    session.thermocouple(true, 1000);
    TEST_ASSERT_TRUE(session.thermocouple());
}
uint64_t at = 2000;
const Result &read(Session &session, const Synthetic &packet) {
    TEST_ASSERT_TRUE(session.accept(packet.bytes, Packet::Bytes, at += 1000));
    return session.displayed();
}
} // namespace

void setUp() {}
void tearDown() {}

void test_packets_decode_as_resistance() {
    Result result;
    const auto ohms = resistance("138.51");
    TEST_ASSERT_TRUE(Decoder::decode(ohms.bytes, Packet::Bytes, result));
    TEST_ASSERT_EQUAL_STRING("138.51", result.mainText);
    TEST_ASSERT_EQUAL_STRING("Ohm", result.unit);
    TEST_ASSERT_EQUAL(int(Function::Resistance), int(Functions::identify(result)));
    const auto kilo = resistance("1.3851", true);
    TEST_ASSERT_TRUE(Decoder::decode(kilo.bytes, Packet::Bytes, result));
    TEST_ASSERT_EQUAL_STRING("kOhm", result.unit);
    TEST_ASSERT_DOUBLE_WITHIN(1e-6, 1385.1, result.primary.si);
}

void test_pt100_and_pt1000_convert() {
    Session pt100;
    start(pt100, rtd(TemperatureSensor::Pt100));
    auto shown = read(pt100, resistance("138.51"));
    TEST_ASSERT_EQUAL(int(DataStatus::Ok), int(shown.primary.status));
    TEST_ASSERT_EQUAL(int(Quantity::Temperature), int(shown.primary.quantity));
    TEST_ASSERT_DOUBLE_WITHIN(0.02, 100.0, shown.primary.si);
    TEST_ASSERT_EQUAL_STRING("100.0", shown.mainText);
    TEST_ASSERT_EQUAL_STRING("degC", shown.unit);
    shown = read(pt100, resistance("80.31"));
    TEST_ASSERT_EQUAL_STRING("-50.0", shown.mainText);
    TEST_ASSERT_EQUAL(int(Function::Temperature), int(pt100.functionOf(shown)));

    Session pt1000;
    start(pt1000, rtd(TemperatureSensor::Pt1000, 0, true));
    shown = read(pt1000, resistance("1.3851", true));
    TEST_ASSERT_DOUBLE_WITHIN(0.02, 100.0, shown.primary.si);
    TEST_ASSERT_EQUAL_STRING("212.0", shown.mainText);
    TEST_ASSERT_EQUAL_STRING("degF", shown.unit);
}

void test_lead_resistance_is_subtracted() {
    Session session;
    auto settings = rtd(TemperatureSensor::Pt100, 35); // 0.35 ohm of leads.
    start(session, settings);
    auto shown = read(session, resistance("138.86"));
    TEST_ASSERT_EQUAL_STRING("100.0", shown.mainText);
    settings.leadCentiOhms = 0; // A change starts the reading again, as another junction does.
    session.configureTemperature(settings, at += 1000);
    TEST_ASSERT_EQUAL(int(DataStatus::NoData), int(session.displayed().primary.status));
    shown = read(session, resistance("138.86"));
    TEST_ASSERT_EQUAL_STRING("100.9", shown.mainText);
}

void test_open_probe_and_out_of_range_are_overloads() {
    for (const char *text : {" 0.L", "10.00", "400.00"}) { // Open; below -200 degC (a short); above 850 degC.
        Session session;
        start(session, rtd(TemperatureSensor::Pt100));
        const auto shown = read(session, resistance(text));
        TEST_ASSERT_EQUAL(int(DataStatus::Overload), int(shown.primary.status));
    }
}

// After OL the meter's AUTO hunts: its settling readings show at once and are not counted. Resistance itself
// waits for them, as before.
void test_settling_after_open_probe_is_shown_and_not_counted() {
    Session session;
    start(session, rtd(TemperatureSensor::Pt1000));
    read(session, resistance(" 0.L"));
    auto shown = read(session, resistance("1.9000", true)); // Another range on the way down.
    TEST_ASSERT_EQUAL(int(DataStatus::Ok), int(shown.primary.status));
    TEST_ASSERT_DOUBLE_WITHIN(0.02, 238.7, shown.primary.si);
    TEST_ASSERT_FALSE(session.settled());
    TEST_ASSERT_EQUAL_UINT(0, session.statistics().count());
    shown = read(session, resistance("1.3851", true));
    TEST_ASSERT_EQUAL_STRING("100.0", shown.mainText);
    TEST_ASSERT_TRUE(session.settled());
    TEST_ASSERT_EQUAL_UINT(1, session.statistics().count());
    TEST_ASSERT_DOUBLE_WITHIN(0.02, 100, session.statistics().maximum());

    Session ohms;
    read(ohms, resistance(" 0.L"));
    TEST_ASSERT_EQUAL(int(DataStatus::Overload), int(read(ohms, resistance("1.9000", true)).primary.status));
    TEST_ASSERT_EQUAL_STRING("1.3851", read(ohms, resistance("1.3851", true)).mainText);
}

// Pt100 cooling through the end of the lowest range, whose first packet has the old digits: 26 ohm, a
// valid -182.6 degC. It shows at once and never reaches MIN. A real step counts, with the next packet.
void test_range_step_digits_are_shown_and_not_counted() {
    Session session;
    start(session, rtd(TemperatureSensor::Pt100));
    read(session, resistance("0.2600", true));
    read(session, resistance("0.2600", true));
    auto shown = read(session, resistance("026.00"));
    TEST_ASSERT_DOUBLE_WITHIN(0.02, -182.57, shown.primary.si);
    TEST_ASSERT_FALSE(session.settled());
    shown = read(session, resistance("249.90"));
    TEST_ASSERT_DOUBLE_WITHIN(0.5, 408.3, shown.primary.si);
    TEST_ASSERT_FALSE(session.released());
    TEST_ASSERT_EQUAL_UINT(3, session.statistics().count());
    TEST_ASSERT_DOUBLE_WITHIN(0.5, 408.3, session.statistics().minimum());

    Session real;
    start(real, rtd(TemperatureSensor::Pt100));
    read(real, resistance("0.2600", true));
    read(real, resistance("026.00"));
    TEST_ASSERT_FALSE(real.settled());
    read(real, resistance("026.00"));
    TEST_ASSERT_TRUE(real.settled() && real.released());
    TEST_ASSERT_EQUAL_UINT(3, real.statistics().count());
    TEST_ASSERT_DOUBLE_WITHIN(0.02, -182.57, real.statistics().minimum());
}

// The ends of the curve as the DMM shows them in the ranges of both models (0.01 ohm a digit, then 0.1 and 1):
// rounded past the end, they are the end; a digit further is an overload. At once either way.
void test_readings_rounded_past_the_ends() {
    using S = TemperatureSensor;
    struct End { S sensor; uint8_t lead; bool kilo; const char *rounded, *beyond; double celsius; };
    constexpr End ends[] = {
        {S::Pt100, 0, false, "018.52", "018.51", -200},   {S::Pt200, 0, false, "037.04", "037.03", -200},
        {S::Pt500, 0, false, "092.60", "092.59", -200},   {S::Pt1000, 0, false, "185.20", "185.19", -200},
        {S::Pt2000, 0, true, "0.3704", "0.3703", -200},   {S::Pt2000, 0, false, "370.40", "370.39", -200},
        {S::Pt100, 0, true, "0.3905", "0.3906", 850},     {S::Pt200, 0, true, "0.7810", "0.7811", 850},
        {S::Pt1000, 0, true, "03.905", "03.906", 850},    {S::Pt2000, 0, true, "07.810", "07.811", 850},
        {S::Pt100, 35, false, "018.87", "018.86", -200},  {S::Pt100, 255, false, "021.07", "021.06", -200},
        {S::Pt100, 30, true, "0.3908", "0.3909", 850},    {S::Pt1000, 255, false, "187.75", "187.74", -200},
    };
    for (const auto &end : ends) {
        Session session;
        start(session, rtd(end.sensor, end.lead));
        auto shown = read(session, resistance(end.rounded, end.kilo));
        TEST_ASSERT_EQUAL_MESSAGE(int(DataStatus::Ok), int(shown.primary.status), end.rounded);
        TEST_ASSERT_TRUE_MESSAGE(shown.primary.si == end.celsius, end.rounded);
        TEST_ASSERT_EQUAL_STRING(end.celsius < 0 ? "-200.0" : "850.0", shown.mainText);
        TEST_ASSERT_TRUE(session.settled());
        shown = read(session, resistance(end.beyond, end.kilo));
        TEST_ASSERT_EQUAL_MESSAGE(int(DataStatus::Overload), int(shown.primary.status), end.beyond);
        TEST_ASSERT_EQUAL_STRING("--", shown.mainText);
        TEST_ASSERT_EQUAL_UINT(1, session.statistics().count());
    }
    // The digit is the packet's own: 390.49 ohm in the ZT706S's 660 ohm range is past what 390.5 may be.
    Session fine;
    start(fine, rtd(S::Pt100));
    TEST_ASSERT_EQUAL_STRING("850.0", read(fine, resistance("390.48")).mainText);
    TEST_ASSERT_EQUAL(int(DataStatus::Overload), int(read(fine, resistance("390.49")).primary.status));
    // An end has its temperature in degF too.
    Session fahrenheit;
    start(fahrenheit, rtd(S::Pt100, 0, true));
    TEST_ASSERT_EQUAL_STRING("-328.0", read(fahrenheit, resistance("018.52")).mainText);
    TEST_ASSERT_EQUAL_STRING("1562.0", read(fahrenheit, resistance("0.3905", true)).mainText);
}

// GitHub #181 at the ends: the packet after an open probe, or in a new range, shows with its own temperature
// and only stays out of the statistics while the range settles.
void test_rounded_ends_are_shown_at_once() {
    Session session;
    start(session, rtd(TemperatureSensor::Pt100));
    read(session, resistance(" 0.L"));
    auto shown = read(session, resistance("0.3905", true));
    TEST_ASSERT_TRUE(shown.primary.valid() && shown.primary.si == 850);
    TEST_ASSERT_EQUAL_UINT(session.latest().sequence, shown.sequence);
    TEST_ASSERT_FALSE(session.settled());
    TEST_ASSERT_EQUAL_UINT(0, session.statistics().count());
    shown = read(session, resistance("0.3905", true));
    TEST_ASSERT_TRUE(shown.primary.si == 850 && session.settled());
    shown = read(session, resistance("018.52")); // The range below.
    TEST_ASSERT_TRUE(shown.primary.valid() && shown.primary.si == -200);
    TEST_ASSERT_EQUAL_UINT(session.latest().sequence, shown.sequence);
}

// Shorted leads read 0 in every range. In MOhm half a digit is more than the sensor: still an overload.
void test_a_short_is_an_overload_in_every_range() {
    for (const char *text : {"000.00", "0.0000", "00.000", "0000.0"}) {
        for (const uint8_t unit : {0x40, 0x60, 0x50}) { // Ohm, kOhm, MOhm.
            auto zero = resistance(text);
            zero.bytes[16] = unit;
            zero.seal();
            Session session;
            start(session, rtd(TemperatureSensor::Pt100));
            TEST_ASSERT_EQUAL(int(DataStatus::Overload), int(read(session, zero).primary.status));
        }
    }
}

// Every sensor at both ends of its curve, in the range that has them: the first number of a new range shows
// with its own packet.
void test_every_sensor_across_the_ranges() {
    for (unsigned i = 1; i < unsigned(TemperatureSensor::Count); ++i) {
        const double r0 = Rtd::nominalOhms(TemperatureSensor(i));
        Session session;
        start(session, rtd(TemperatureSensor(i)));
        unsigned count = 0;
        for (double celsius = -199; celsius < 849; celsius += 1) {
            const double ohms = Rtd::resistance(celsius, r0);
            char text[16];
            const bool kilo = ohms >= 250;
            std::snprintf(text, sizeof text, kilo ? "%.4f" : "%06.2f", kilo ? ohms / 1000 : ohms);
            const auto shown = read(session, resistance(text, kilo));
            TEST_ASSERT_EQUAL(int(DataStatus::Ok), int(shown.primary.status));
            // The last digit is 0.01 ohm, and 0.1 ohm from 250 ohm on.
            TEST_ASSERT_DOUBLE_WITHIN((kilo ? .051 : .0051) / (.0029 * r0) + .001, celsius, shown.primary.si);
            TEST_ASSERT_TRUE(session.settled());
            TEST_ASSERT_EQUAL_UINT(++count, session.statistics().count());
        }
    }
}

// The DMM's commands a sensor needs: the function once nothing is under way, then AUTO, once.
void test_the_dmm_follows_the_sensor() {
    using Action = SensorSwitch::Action;
    constexpr auto Ok = DataStatus::Ok;
    Result manual;
    const auto packet = resistance("1.3851", true);
    TEST_ASSERT_TRUE(Decoder::decode(packet.bytes, Packet::Bytes, manual));
    auto automatic = manual;
    TEST_ASSERT_EQUAL(int(RangeMode::Auto), int(automatic.range));
    manual.range = RangeMode::Manual;
    const auto expect = [](Action wanted, Action given) { TEST_ASSERT_EQUAL(int(wanted), int(given)); };

    SensorSwitch sensor;
    expect(Action::None, sensor.poll(true, false, Ok, manual)); // Nothing asked for.
    sensor.changed();
    TEST_ASSERT_TRUE(sensor.pending());
    expect(Action::None, sensor.poll(true, true, DataStatus::Busy, manual)); // The last selection still runs.
    expect(Action::Select, sensor.poll(true, false, Ok, manual));
    expect(Action::Select, sensor.poll(true, false, Ok, manual)); // Refused: again.
    sensor.selected(true);
    TEST_ASSERT_FALSE(sensor.pending());
    expect(Action::None, sensor.poll(true, true, DataStatus::Busy, manual));
    expect(Action::Auto, sensor.poll(true, false, Ok, manual));
    expect(Action::None, sensor.poll(true, false, Ok, manual)); // Once.

    sensor.selected(true);
    expect(Action::None, sensor.poll(true, false, Ok, automatic));
    expect(Action::None, sensor.poll(true, false, Ok, manual));
    sensor.selected(true);
    expect(Action::None, sensor.poll(true, false, DataStatus::Timeout, manual)); // The DMM never got there.
    sensor.selected(false); // A thermocouple keeps the range it finds, as before.
    expect(Action::None, sensor.poll(true, false, Ok, manual));
    sensor.changed(); // No temperature shown: its next selection takes the new sensor.
    expect(Action::None, sensor.poll(false, false, Ok, manual));
    TEST_ASSERT_FALSE(sensor.pending());
}

// The settings of the other kind of sensor: no restart. A new sensor or lead resistance: a restart.
void test_only_what_the_sensor_uses_restarts_the_reading() {
    Session session;
    auto settings = rtd(TemperatureSensor::Pt100);
    start(session, settings);
    read(session, resistance("138.51"));
    settings.type = ThermocoupleType::J;
    settings.junctionDeciC = 300;
    settings.source = JunctionSource::McuLive;
    session.configureTemperature(settings, at);
    TEST_ASSERT_EQUAL_UINT(1, session.statistics().count());
    TEST_ASSERT_EQUAL_STRING("100.0", session.displayed().mainText);
    TEST_ASSERT_EQUAL(int(ThermocoupleType::Count), int(settings.curve()));
    settings.sensor = TemperatureSensor::Pt1000;
    session.configureTemperature(settings, at);
    TEST_ASSERT_EQUAL_UINT(0, session.statistics().count());
    TEST_ASSERT_EQUAL(int(DataStatus::NoData), int(session.displayed().primary.status));

    Session junction;
    TemperatureSettings thermocouple;
    start(junction, thermocouple);
    read(junction, zeroMillivoltsDc());
    thermocouple.leadCentiOhms = 50;
    junction.configureTemperature(thermocouple, at);
    TEST_ASSERT_EQUAL_UINT(1, junction.statistics().count());
    TEST_ASSERT_EQUAL_STRING("25.0", junction.displayed().mainText);
}

void test_meter_rel_and_other_functions_give_no_reading() {
    Session session;
    start(session, rtd(TemperatureSensor::Pt100));
    auto shown = read(session, resistance("138.51", false, true));
    TEST_ASSERT_EQUAL(int(DataStatus::NoReading), int(shown.primary.status));
    TEST_ASSERT_FALSE(shown.peerRelative);
    TEST_ASSERT_EQUAL_STRING("--", shown.mainText);
    shown = read(session, zeroMillivoltsDc()); // Still on mV: the switch to resistance is under way.
    TEST_ASSERT_EQUAL(int(DataStatus::NoReading), int(shown.primary.status));
    TEST_ASSERT_EQUAL_STRING("--", shown.mainText);
}

void test_rtd_needs_no_cold_junction() {
    auto settings = rtd(TemperatureSensor::Pt500);
    TEST_ASSERT_TRUE(settings.valid());
    TEST_ASSERT_FALSE(settings.manualConfigured());
    TEST_ASSERT_TRUE(settings.configured());
    settings.type = ThermocoupleType::B; // A junction outside B's window would be noted for a thermocouple.
    settings.junctionDeciC = -500;
    TEST_ASSERT_FALSE(settings.junctionOutsideWindow(std::nullopt));
    settings.sensor = TemperatureSensor::Thermocouple;
    TEST_ASSERT_TRUE(settings.junctionOutsideWindow(std::nullopt));
    settings.junctionDeciC = TemperatureSettings::Unset;
    TEST_ASSERT_FALSE(settings.configured());
    settings.sensor = TemperatureSensor::Count;
    TEST_ASSERT_FALSE(settings.valid());
}

void test_thermocouple_unchanged() {
    Session session;
    TemperatureSettings settings; // Thermocouple K, 25.0 degC manual junction.
    start(session, settings);
    auto shown = read(session, zeroMillivoltsDc());
    TEST_ASSERT_EQUAL_STRING("25.0", shown.mainText);
    shown = read(session, resistance("138.51")); // A thermocouple reads mV only.
    TEST_ASSERT_EQUAL(int(DataStatus::NoReading), int(shown.primary.status));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_packets_decode_as_resistance);
    RUN_TEST(test_pt100_and_pt1000_convert);
    RUN_TEST(test_lead_resistance_is_subtracted);
    RUN_TEST(test_open_probe_and_out_of_range_are_overloads);
    RUN_TEST(test_settling_after_open_probe_is_shown_and_not_counted);
    RUN_TEST(test_range_step_digits_are_shown_and_not_counted);
    RUN_TEST(test_readings_rounded_past_the_ends);
    RUN_TEST(test_rounded_ends_are_shown_at_once);
    RUN_TEST(test_a_short_is_an_overload_in_every_range);
    RUN_TEST(test_every_sensor_across_the_ranges);
    RUN_TEST(test_the_dmm_follows_the_sensor);
    RUN_TEST(test_only_what_the_sensor_uses_restarts_the_reading);
    RUN_TEST(test_meter_rel_and_other_functions_give_no_reading);
    RUN_TEST(test_rtd_needs_no_cold_junction);
    RUN_TEST(test_thermocouple_unchanged);
    return UNITY_END();
}
