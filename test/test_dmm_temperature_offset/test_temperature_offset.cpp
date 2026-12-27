// The temperature reading offset (GitHub #608) from the packet to the logs.
// - It is added once to every absolute temperature: a thermocouple's, a platinum RTD's, the meter's own.
// - The input is judged first: an overload, no reading and the ends of an RTD's curve are the same with any offset.
// - A new offset shows on the last reading at once, and what was kept with the old one restarts.
// - The meter's own REL is a difference and stays as it is.
// - The logs name the offset in their values, so the reading before it can be had back.
#include "openosc/data/csv.hpp"
#include "openosc/data/session_log.hpp"
#include "openosc/measurement/dmm/session.hpp"
#include "../support/dmm_wire.hpp"
#include <cstdlib>
#include <cstring>
#include <string>
#include <unity.h>
#include <vector>

using namespace openosc;
using namespace openosc::dmm;
using namespace dmm_test;

void setUp() {}
void tearDown() {}

namespace {
constexpr int8_t Limit = TemperatureSettings::OffsetLimit;
TemperatureSettings with(int8_t offsetDeciC, TemperatureSensor sensor = TemperatureSensor::Thermocouple, uint8_t leadCentiOhms = 0) {
    TemperatureSettings settings; // Type K, the junction at 25.0 degC.
    settings.sensor = sensor;
    settings.leadCentiOhms = leadCentiOhms;
    settings.offsetDeciC = offsetDeciC;
    return settings;
}
struct Meter {
    Session session;
    TemperatureSettings settings;
    uint64_t now = 1000;
    explicit Meter(const TemperatureSettings &s, bool view = true) : settings(s) {
        session.configureTemperature(settings, now);
        session.thermocouple(view, now);
    }
    const Result &read(const Wire &wire) {
        TEST_ASSERT_TRUE(session.accept(wire.bytes, sizeof wire.bytes, now += 300000));
        session.service(now);
        return session.displayed();
    }
    const Result &offset(int8_t deciC) {
        settings.offsetDeciC = deciC;
        session.configureTemperature(settings, now + 1000);
        return session.displayed();
    }
};
// 0 mV: the thermocouple is at its junction's 25.0 degC.
Wire junction(unsigned flags = Automatic) { return {"000.00", "mV", Kind::Dc, flags}; }
Wire ohms(const char *text, unsigned flags = Automatic) { return {text, "&", Kind::Resistance, flags}; }
Wire kiloohms(const char *text) { return {text, "K&", Kind::Resistance}; }
Wire own(const char *text, unsigned flags = Automatic) { return {text, "x", Kind::Resistance, flags}; } // The meter's own temperature.

void shows(const char *text, double celsius, const Result &reading) {
    TEST_ASSERT_EQUAL_STRING(text, reading.mainText);
    TEST_ASSERT_EQUAL(int(DataStatus::Ok), int(reading.primary.status));
    TEST_ASSERT_EQUAL(int(Quantity::Temperature), int(reading.primary.quantity));
    TEST_ASSERT_DOUBLE_WITHIN(.05, celsius, reading.primary.si);
}
void has(const char *text, const char *part) { TEST_ASSERT_NOT_NULL_MESSAGE(std::strstr(text, part), text); }
void hasNot(const char *text, const char *part) { TEST_ASSERT_NULL_MESSAGE(std::strstr(text, part), text); }
} // namespace

void test_every_source_has_the_offset_once() {
    for (const int8_t offset : {int8_t(20), int8_t(-15), Limit, int8_t(-Limit), int8_t(0)}) {
        const double celsius = offset / 10.0;
        Meter thermocouple(with(offset)), rtd(with(offset, TemperatureSensor::Pt100, 35)), itself(with(offset), false);
        for (unsigned i = 0; i < 3; ++i) { // Packet after packet: never on top of the one before.
            TEST_ASSERT_DOUBLE_WITHIN(.05, 25 + celsius, thermocouple.read(junction()).primary.si);
            TEST_ASSERT_DOUBLE_WITHIN(.02, 100 + celsius, rtd.read(ohms("138.86")).primary.si); // 0.35 ohm of leads.
            TEST_ASSERT_DOUBLE_WITHIN(1e-9, 25 + celsius, itself.read(own("25.0")).primary.si);
        }
        for (const auto *meter : {&thermocouple, &rtd, &itself}) {
            const auto &statistics = meter->session.statistics();
            TEST_ASSERT_EQUAL_UINT(3, statistics.count());
            TEST_ASSERT_DOUBLE_WITHIN(1e-9, meter->session.live().primary.si, statistics.minimum());
            TEST_ASSERT_DOUBLE_WITHIN(1e-9, meter->session.live().primary.si, statistics.maximum());
            TEST_ASSERT_TRUE(meter->session.recorded().primary.si == meter->session.live().primary.si); // As the logs take it.
        }
    }
}

void test_fahrenheit_has_the_same_offset() {
    auto settings = with(20);
    settings.fahrenheit = true;
    Meter meter(settings);
    shows("80.6", 27, meter.read(junction())); // 77.0 and 3.6 degF.
    TEST_ASSERT_EQUAL_STRING("degF", meter.session.displayed().unit);
    shows("78.8", 26, meter.offset(10));
    meter.settings.fahrenheit = false; // The unit alone changes the text, never the temperature.
    meter.session.configureTemperature(meter.settings, meter.now);
    shows("26.0", 26, meter.read(junction()));

    settings = with(25, TemperatureSensor::Pt1000);
    settings.fahrenheit = true;
    Meter rtd(settings);
    shows("216.5", 102.5, rtd.read(kiloohms("1.3851")));
}

void test_a_new_offset_shows_at_once() {
    for (const auto sensor : {TemperatureSensor::Thermocouple, TemperatureSensor::Pt100}) {
        const bool rtd = sensor != TemperatureSensor::Thermocouple;
        Meter meter(with(0, sensor));
        const Wire wire = rtd ? ohms("138.51") : junction();
        const double before = rtd ? 100 : 25;
        meter.read(wire);
        const auto sequence = meter.session.latest().sequence;
        shows(rtd ? "102.0" : "27.0", before + 2, meter.offset(20));
        shows(rtd ? "98.5" : "23.5", before - 1.5, meter.offset(-15)); // From the packet, not from the reading before.
        TEST_ASSERT_EQUAL_UINT(sequence, meter.session.displayed().sequence);
        TEST_ASSERT_EQUAL(int(DataStatus::Ok), int(meter.session.status(meter.now + 1000, 2000000)));
        shows(rtd ? "98.5" : "23.5", before - 1.5, meter.read(wire));
        shows(rtd ? "98.5" : "23.5", before - 1.5, meter.offset(-15));
        TEST_ASSERT_EQUAL_UINT(1, meter.session.statistics().count()); // The same offset again restarts nothing.
        shows(rtd ? "100.0" : "25.0", before, meter.offset(0));
    }
    Meter itself(with(0), false);
    itself.read(own("25.0"));
    shows("22.5", 22.5, itself.offset(-25));
    shows("22.5", 22.5, itself.read(own("25.0")));
}

void test_what_was_kept_restarts() {
    Meter meter(with(0));
    for (unsigned i = 0; i < 4; ++i) meter.read(junction());
    TEST_ASSERT_TRUE(meter.session.relative(true));
    meter.read(junction());
    TEST_ASSERT_TRUE(meter.session.hold(true));
    TEST_ASSERT_TRUE(meter.session.relative().active() && meter.session.holding() && !meter.session.history().empty());

    shows("27.0", 27, meter.offset(20)); // The held digits had the old offset.
    TEST_ASSERT_FALSE(meter.session.holding());
    TEST_ASSERT_FALSE(meter.session.relative().active());
    TEST_ASSERT_EQUAL_UINT(0, meter.session.statistics().count());
    TEST_ASSERT_TRUE(meter.session.history().empty());
    for (unsigned i = 0; i < 2; ++i) meter.read(junction());
    const auto &statistics = meter.session.statistics(); // Nothing of the 25 degC before.
    TEST_ASSERT_EQUAL_UINT(2, statistics.count());
    TEST_ASSERT_DOUBLE_WITHIN(.05, 27, statistics.minimum());
    TEST_ASSERT_DOUBLE_WITHIN(.05, 27, statistics.maximum());
    TEST_ASSERT_DOUBLE_WITHIN(.05, 27, statistics.average());
    TEST_ASSERT_TRUE(meter.session.relative(true)); // Its reference is the reading with the offset.
    TEST_ASSERT_DOUBLE_WITHIN(.05, 27, meter.session.relative().reference().si);

    HoldSettings hold;
    hold.mode = HoldMode::Delayed;
    hold.delayMs = 1000;
    meter.session.configureHold(hold);
    TEST_ASSERT_TRUE(meter.session.armHold(meter.now));
    for (unsigned i = 0; i < 6; ++i) meter.read(junction());
    TEST_ASSERT_TRUE(meter.session.holding());
    shows("26.0", 26, meter.offset(10)); // Nor does a hold mode's snapshot stay.
    TEST_ASSERT_FALSE(meter.session.holding());
}

// The input decides first: no offset makes a temperature of an overload, nor an overload of a temperature.
void test_the_input_is_judged_before_the_offset() {
    struct End { const char *text; bool kilo; double celsius; }; // The ends as a DMM rounds them (GitHub #641).
    constexpr End good[] = {{"018.52", false, -200}, {"0.3905", true, 850}};
    constexpr End beyond[] = {{"018.51", false, 0}, {"0.3906", true, 0}, {"0L", false, 0}, {"000.00", false, 0}};
    for (const int8_t offset : {int8_t(0), Limit, int8_t(-Limit)}) {
        for (const auto &end : good) {
            Meter meter(with(offset, TemperatureSensor::Pt100));
            const auto &reading = meter.read(end.kilo ? kiloohms(end.text) : ohms(end.text));
            TEST_ASSERT_EQUAL(int(DataStatus::Ok), int(reading.primary.status));
            TEST_ASSERT_DOUBLE_WITHIN(1e-9, end.celsius + offset / 10.0, reading.primary.si); // -210.0 to 860.0.
        }
        for (const auto &end : beyond) {
            Meter meter(with(offset, TemperatureSensor::Pt100));
            meter.read(end.kilo ? kiloohms(end.text) : ohms(end.text));
            for (const int8_t other : {offset, Limit, int8_t(-Limit)}) {
                const auto &reading = meter.offset(other);
                TEST_ASSERT_EQUAL_MESSAGE(int(DataStatus::Overload), int(reading.primary.status), end.text);
                TEST_ASSERT_EQUAL_STRING("--", reading.mainText);
            }
            TEST_ASSERT_EQUAL_UINT(0, meter.session.statistics().count());
        }
        Meter thermocouple(with(offset));
        TEST_ASSERT_EQUAL(int(DataStatus::Overload), int(thermocouple.read({"0L", "mV", Kind::Dc}).primary.status));
        TEST_ASSERT_EQUAL(int(DataStatus::Overload), int(thermocouple.read({"200.00", "mV", Kind::Dc}).primary.status));
        // The meter's REL and another function give a thermocouple no reading, and the offset alone is none.
        for (const Wire &wire : {junction(Automatic | Relative), Wire("0.0000", "V", Kind::Dc)}) {
            thermocouple.read(wire);
            const auto &reading = thermocouple.offset(int8_t(offset ? 0 : 5));
            TEST_ASSERT_EQUAL(int(DataStatus::NoReading), int(reading.primary.status));
            TEST_ASSERT_EQUAL_STRING("--", reading.mainText);
            thermocouple.offset(offset);
        }
    }
}

void test_the_meters_own_rel_is_a_difference() {
    Meter meter(with(-25), false);
    shows("22.5", 22.5, meter.read(own("25.0")));
    const auto &difference = meter.read(own("25.0", Automatic | Relative));
    TEST_ASSERT_TRUE(difference.peerRelative);
    shows("25.0", 25, difference);
    shows("25.0", 25, meter.offset(40));
    shows("29.0", 29, meter.read(own("25.0")));
}

void test_other_readings_are_left_alone() {
    Meter meter(with(0), false);
    const Wire volts("1.8000", "V", Kind::Dc);
    for (unsigned i = 0; i < 3; ++i) meter.read(volts);
    TEST_ASSERT_TRUE(meter.session.hold(true));
    meter.offset(20);
    TEST_ASSERT_TRUE(meter.session.held());
    TEST_ASSERT_EQUAL_UINT(3, meter.session.statistics().count());
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, 1.8, meter.session.displayed().primary.si);
    TEST_ASSERT_TRUE(meter.session.hold(false));
    meter.session.thermocouple(true, meter.now); // It is there when temperature is chosen.
    TEST_ASSERT_EQUAL(int(DataStatus::NoData), int(meter.offset(30).primary.status)); // Nothing to show before a packet.
    TEST_ASSERT_EQUAL_STRING("--", meter.session.displayed().mainText);
    shows("28.0", 28, meter.read(junction()));
}

// GitHub #181: an offset set in the middle of a range step hides no reading, and the step's digits stay out of
// what accumulates.
void test_a_range_step_is_shown_at_once() {
    Meter meter(with(0, TemperatureSensor::Pt100));
    meter.read(ohms("210.00"));
    meter.offset(10);
    for (const Wire &wire : {ohms("0210.0"), ohms("0215.0"), ohms("0215.0")}) {
        const auto &reading = meter.read(wire);
        TEST_ASSERT_EQUAL_UINT(meter.session.latest().sequence, reading.sequence);
        TEST_ASSERT_TRUE(reading.primary.valid());
        const double celsius = reading.primary.si;
        TEST_ASSERT_DOUBLE_WITHIN(1e-9, celsius + 1, meter.offset(int8_t(meter.settings.offsetDeciC + 10)).primary.si);
        TEST_ASSERT_EQUAL_UINT(meter.session.latest().sequence, meter.session.displayed().sequence);
    }
}

void test_range_and_validity() {
    TemperatureSettings settings;
    TEST_ASSERT_EQUAL_INT(0, settings.offsetDeciC);
    TEST_ASSERT_EQUAL_UINT(8, sizeof settings); // It sits in the Preferences stack budget.
    for (const int offset : {-Limit, -1, 0, 1, int(Limit)}) {
        TEST_ASSERT_TRUE(TemperatureSettings::offsetInRange(offset));
        settings.offsetDeciC = int8_t(offset);
        TEST_ASSERT_TRUE(settings.valid());
        TEST_ASSERT_EQUAL(offset == 0, settings == TemperatureSettings{});
    }
    Meter meter(with(20));
    meter.read(junction());
    for (const int offset : {-Limit - 1, Limit + 1, -128, 127}) {
        TEST_ASSERT_FALSE(TemperatureSettings::offsetInRange(offset));
        shows("27.0", 27, meter.offset(int8_t(offset))); // Refused as a whole.
        TEST_ASSERT_EQUAL_INT(20, meter.session.temperatureSettings().offsetDeciC);
    }
}

void test_packet_csv_has_both() {
    char line[320];
    const auto number = [&](unsigned column) {
        const char *at = line;
        while (column-- && at) if ((at = std::strchr(at, ','))) ++at;
        TEST_ASSERT_NOT_NULL(at);
        return std::strtod(at, nullptr);
    };
    const auto write = [&](const Meter &meter, bool settings = true) {
        TEST_ASSERT_GREATER_THAN_UINT(0, Csv::dmm(meter.session.recorded(), false, line, sizeof line, nullptr, settings ? &meter.settings : nullptr));
    };
    has(Csv::DmmHeader, ",loop_state,temp_raw_si,temp_offset_c\r\n");
    Meter rtd(with(-5, TemperatureSensor::Pt100, 35));
    rtd.read(ohms("138.86"));
    write(rtd);
    has(line, ",-0.5\r\n");
    TEST_ASSERT_DOUBLE_WITHIN(.02, 99.5, number(4)); // value_si, as on the screen.
    TEST_ASSERT_DOUBLE_WITHIN(.02, 100, number(14));  // temp_raw_si.
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, .5, number(14) - number(4));
    rtd.settings.fahrenheit = true; // The columns stay in degC.
    rtd.session.configureTemperature(rtd.settings, rtd.now);
    rtd.read(ohms("138.86"));
    write(rtd);
    has(line, "\"degF\",\"211.1\"");
    has(line, ",-0.5\r\n");
    TEST_ASSERT_DOUBLE_WITHIN(.02, 100, number(14));
    rtd.read(ohms("0L")); // No reading to give back, with the offset in force.
    write(rtd);
    has(line, ",temperature,,");
    has(line, ",,,,,,-0.5\r\n");
    write(rtd, false);
    has(line, ",,,,,,\r\n");
    Meter none(with(0));
    none.read(junction());
    write(none);
    has(line, ",0.0\r\n");
    TEST_ASSERT_TRUE(number(4) == number(14));
    Meter itself(with(20), false);
    itself.read(own("25.0", Automatic | Relative));
    write(itself);
    has(line, ",,,,,,\r\n");
    itself.read({"1.8000", "V", Kind::Dc});
    write(itself);
    has(line, ",,,,,,\r\n");
}

namespace {
struct Rows : SessionLog::Sink {
    std::vector<LogRecord> rows;
    bool record(const LogRecord &row) override { rows.push_back(row); return true; }
};
// The header's function line, read back.
LogContext readBack(const char *header) {
    const char *line = std::strstr(header, "# function=");
    TEST_ASSERT_NOT_NULL(line);
    SessionInfo info;
    LogRecord record;
    TEST_ASSERT_EQUAL(int(SessionParser::Line::Comment), int(SessionParser::parse(line, size_t(std::strstr(line, "\r\n") - line), info, record)));
    return info.context;
}
} // namespace

void test_session_log_names_its_offset() {
    char header[2 * SessionCsv::LineBytes];
    const auto temperature = Function::Temperature;
    const auto none = ThermocoupleType::Count;
    const auto pt1000 = TemperatureSensor::Pt1000;
    Meter meter(with(-Limit, pt1000));
    const auto &reading = meter.read(kiloohms("1.3851"));
    LogContext context;
    TEST_ASSERT_TRUE(LogContext::of(reading, temperature, context, none, pt1000, -Limit));
    LogSettings longest; // The longest header of all fits the recorder's buffer.
    longest.intervalS(3600);
    longest.durationS(86400);
    TEST_ASSERT_GREATER_THAN_UINT(0, SessionCsv::metadata(longest, context, "ZT703S", header, sizeof header));
    has(header, ",sensor=pt1000,temp_offset_c=-10.0\r\n");
    TEST_ASSERT_EQUAL_INT(-Limit, readBack(header).offsetDeciC);
    TEST_ASSERT_EQUAL(int(pt1000), int(readBack(header).sensor));
    TEST_ASSERT_EQUAL(int(LogStatus::Ok), int(context.classify(reading, temperature, none, pt1000, -Limit)));
    TEST_ASSERT_EQUAL(int(LogStatus::OtherFunction), int(context.classify(reading, temperature, none, pt1000, 0)));

    Meter thermocouple(with(15));
    TEST_ASSERT_TRUE(LogContext::of(thermocouple.read(junction()), temperature, context, ThermocoupleType::J, TemperatureSensor::Thermocouple, 15));
    TEST_ASSERT_GREATER_THAN_UINT(0, SessionCsv::metadata(LogSettings{}, context, "ZT706S", header, sizeof header));
    has(header, ",thermocouple=J,temp_offset_c=1.5\r\n");
    TEST_ASSERT_EQUAL_INT(15, readBack(header).offsetDeciC);
    TEST_ASSERT_EQUAL(int(ThermocoupleType::J), int(readBack(header).thermocouple));

    // Under the meter's own REL there is no offset in the values: no key, and another one changes nothing.
    Meter itself(with(15), false);
    const auto &difference = itself.read(own("25.0", Automatic | Relative));
    TEST_ASSERT_TRUE(LogContext::of(difference, temperature, context, none, TemperatureSensor::Thermocouple, 15));
    TEST_ASSERT_EQUAL_INT(0, context.offsetDeciC);
    TEST_ASSERT_GREATER_THAN_UINT(0, SessionCsv::metadata(LogSettings{}, context, "ZT703S", header, sizeof header));
    hasNot(header, "temp_offset_c");
    TEST_ASSERT_EQUAL(int(LogStatus::Ok), int(context.classify(difference, temperature, none, TemperatureSensor::Thermocouple, 20)));

    const auto &volts = itself.read({"1.8000", "V", Kind::Dc});
    TEST_ASSERT_TRUE(LogContext::of(volts, Function::VoltageDc, context, none, TemperatureSensor::Thermocouple, 15));
    TEST_ASSERT_GREATER_THAN_UINT(0, SessionCsv::metadata(LogSettings{}, context, "ZT703S", header, sizeof header));
    hasNot(header, "temp_offset_c");
    TEST_ASSERT_EQUAL(int(LogStatus::Ok), int(context.classify(volts, Function::VoltageDc, none, TemperatureSensor::Thermocouple, 20)));

    // A file of an earlier firmware, and a damaged key.
    TEST_ASSERT_EQUAL_INT(0, readBack("# function=temperature_k,quantity=temperature,unit=degC,dmm_relative=0,board=ZT703S\r\n").offsetDeciC);
    for (const char *bad : {"10.1", "-99", "x", ""}) {
        const auto line = std::string("# function=temperature_k,quantity=temperature,temp_offset_c=") + bad + "\r\n";
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, readBack(line.c_str()).offsetDeciC, bad);
    }
}

// The rows have the values of the screen; another offset ends them, and the session's own brings them back.
void test_session_log_rows() {
    Meter meter(with(20));
    LogSettings settings;
    settings.mode(LogMode::Event);
    LogContext context;
    const auto type = ThermocoupleType::K;
    const auto sensor = TemperatureSensor::Thermocouple;
    TEST_ASSERT_TRUE(LogContext::of(meter.read(junction()), Function::Temperature, context, type, sensor, 20));
    SessionLog log;
    Rows rows;
    TEST_ASSERT_TRUE(log.begin(settings, context, meter.now));
    const auto observe = [&](int8_t offset) {
        meter.offset(offset);
        for (unsigned i = 0; i < 3; ++i) {
            meter.read(junction());
            log.observe(meter.session.recorded(), Function::Temperature, rows, type, sensor, meter.session.temperatureSettings().offsetDeciC);
        }
    };
    observe(20); observe(50); observe(20);
    log.finish(meter.now, LogEnd::Manual, rows);
    TEST_ASSERT_EQUAL_UINT(3, rows.rows.size());
    TEST_ASSERT_EQUAL(int(LogStatus::OtherFunction), int(rows.rows[1].status));
    TEST_ASSERT_EQUAL_UINT(0, rows.rows[1].readings);
    for (const unsigned i : {0u, 2u}) {
        TEST_ASSERT_EQUAL(int(LogStatus::Ok), int(rows.rows[i].status));
        TEST_ASSERT_EQUAL_UINT(3, rows.rows[i].readings);
        TEST_ASSERT_DOUBLE_WITHIN(.05, 27, rows.rows[i].minimum);
        TEST_ASSERT_DOUBLE_WITHIN(.05, 27, rows.rows[i].maximum);
    }
    TEST_ASSERT_DOUBLE_WITHIN(.05, 27, log.summary().average);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_every_source_has_the_offset_once);
    RUN_TEST(test_fahrenheit_has_the_same_offset);
    RUN_TEST(test_a_new_offset_shows_at_once);
    RUN_TEST(test_what_was_kept_restarts);
    RUN_TEST(test_the_input_is_judged_before_the_offset);
    RUN_TEST(test_the_meters_own_rel_is_a_difference);
    RUN_TEST(test_other_readings_are_left_alone);
    RUN_TEST(test_a_range_step_is_shown_at_once);
    RUN_TEST(test_range_and_validity);
    RUN_TEST(test_packet_csv_has_both);
    RUN_TEST(test_session_log_names_its_offset);
    RUN_TEST(test_session_log_rows);
    return UNITY_END();
}
