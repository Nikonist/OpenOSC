// RTD temperature sessions (GitHub #641): the session file names the sensor a temperature session
// started with ("sensor=pt1000", no thermocouple type), the reader reads it back, and a reading of
// another sensor or of a thermocouple is another function of the session.
#include "openosc/data/session_log.hpp"
#include <cstring>
#include <unity.h>

using namespace openosc::dmm;

namespace {
Result temperature(double celsius) {
    Result result;
    result.sequence = 1;
    result.primary = {celsius, openosc::Quantity::Temperature, openosc::DataStatus::Ok};
    std::strcpy(result.unit, "degC");
    return result;
}
// The metadata of a session of `context`, and the context the reader takes from it.
LogContext roundTrip(const LogContext &context, char (&text)[2 * SessionCsv::LineBytes]) {
    const size_t bytes = SessionCsv::metadata(LogSettings{}, context, "ZT703S", text, sizeof text);
    TEST_ASSERT_GREATER_THAN_UINT(0, bytes);
    SessionInfo info;
    LogRecord record;
    for (const char *line = text; *line;) {
        const char *end = std::strstr(line, "\r\n");
        const size_t length = end ? size_t(end - line) : std::strlen(line);
        SessionParser::parse(line, length, info, record);
        line += length + (end ? 2 : 0);
    }
    return info.context;
}
} // namespace

void setUp() {}
void tearDown() {}

void test_rtd_session_names_its_sensor() {
    LogContext context;
    TEST_ASSERT_TRUE(LogContext::of(temperature(21.5), Function::Temperature, context, ThermocoupleType::Count, TemperatureSensor::Pt1000));
    char text[2 * SessionCsv::LineBytes];
    const auto read = roundTrip(context, text);
    TEST_ASSERT_NOT_NULL(std::strstr(text, ",sensor=pt1000"));
    TEST_ASSERT_NULL(std::strstr(text, "thermocouple="));
    TEST_ASSERT_EQUAL(int(Function::Temperature), int(read.function));
    TEST_ASSERT_EQUAL(int(TemperatureSensor::Pt1000), int(read.sensor));
    TEST_ASSERT_EQUAL(int(ThermocoupleType::Count), int(read.thermocouple));
}

void test_thermocouple_session_unchanged() {
    LogContext context;
    TEST_ASSERT_TRUE(LogContext::of(temperature(21.5), Function::Temperature, context, ThermocoupleType::J));
    char text[2 * SessionCsv::LineBytes];
    const auto read = roundTrip(context, text);
    TEST_ASSERT_NULL(std::strstr(text, "sensor="));
    TEST_ASSERT_NOT_NULL(std::strstr(text, ",thermocouple=J"));
    TEST_ASSERT_EQUAL(int(TemperatureSensor::Thermocouple), int(read.sensor));
    TEST_ASSERT_EQUAL(int(ThermocoupleType::J), int(read.thermocouple));
}

void test_other_sensor_is_another_function() {
    LogContext context;
    const auto reading = temperature(21.5);
    TEST_ASSERT_TRUE(LogContext::of(reading, Function::Temperature, context, ThermocoupleType::Count, TemperatureSensor::Pt100));
    TEST_ASSERT_EQUAL(int(LogStatus::Ok), int(context.classify(reading, Function::Temperature, ThermocoupleType::Count, TemperatureSensor::Pt100)));
    TEST_ASSERT_EQUAL(int(LogStatus::OtherFunction),
                      int(context.classify(reading, Function::Temperature, ThermocoupleType::Count, TemperatureSensor::Pt1000)));
    TEST_ASSERT_EQUAL(int(LogStatus::OtherFunction), int(context.classify(reading, Function::Temperature, ThermocoupleType::K)));
}

void test_unknown_sensor_is_ignored() {
    SessionInfo info;
    LogRecord record;
    const char line[] = "# function=temperature_k,quantity=temperature,unit=degC,dmm_relative=0,board=ZT703S,sensor=pt50";
    SessionParser::parse(line, sizeof line - 1, info, record);
    TEST_ASSERT_EQUAL(int(Function::Temperature), int(info.context.function));
    TEST_ASSERT_EQUAL(int(TemperatureSensor::Thermocouple), int(info.context.sensor));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_rtd_session_names_its_sensor);
    RUN_TEST(test_thermocouple_session_unchanged);
    RUN_TEST(test_other_sensor_is_another_function);
    RUN_TEST(test_unknown_sensor_is_ignored);
    return UNITY_END();
}
