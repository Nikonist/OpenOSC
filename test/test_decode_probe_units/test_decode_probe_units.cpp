// A decoder's levels on a channel with a current probe (GitHub #324): the thresholds and hysteresis
// are in thousandths of the channel's unit at the probe tip, so with a current probe they are
// milliamperes. Detail writes them in A, Save CSV names them _ma; a voltage probe keeps V and _mv.
#include "openosc/decode/table_text.hpp"
#include "openosc/decode/export/csv_stream.hpp"
#include <cstring>
#include <string>
#include <unity.h>

using namespace openosc;
using namespace openosc::decoding;

namespace {
std::string csv(scope::ProbeKind kind) {
    static ResultSet set;
    RecordKey key;
    key.valid = true;
    set.reset(key, 0, Protocol::Uart);
    set.samplesPerSecond = Rational{1000000, 1};
    set.status = DecodeStatus::Done;
    exporting::CsvContext context;
    auto &line = context.lines[context.lineCount++];
    line.role = "RX"; line.channel = 0; line.threshold = true;
    line.thresholdMv = 1650; line.hysteresisMv = 200;
    line.probe = kind;
    exporting::DecodeCsvStream stream;
    TEST_ASSERT_TRUE(stream.begin(set, context));
    std::string text;
    uint8_t chunk[64];
    for (size_t n; (n = stream.read(chunk, sizeof chunk)) != 0;) text.append(reinterpret_cast<const char *>(chunk), n);
    TEST_ASSERT_TRUE(stream.done());
    return text;
}
} // namespace

void setUp() {}
void tearDown() {}

void test_levels_in_the_channel_unit() {
    char text[24];
    TableText::millivolts(1650, text, sizeof text);
    TEST_ASSERT_EQUAL_STRING("1.650V", text); // As before.
    TableText::millivolts(1650, text, sizeof text, "A");
    TEST_ASSERT_EQUAL_STRING("1.650A", text);
    TableText::millivolts(-20, text, sizeof text, "A");
    TEST_ASSERT_EQUAL_STRING("-0.020A", text);
}

void test_csv_names_milliamperes() {
    const auto volts = csv(scope::ProbeKind::Voltage);
    TEST_ASSERT_NOT_NULL(std::strstr(volts.c_str(), "# line1_threshold_mv=1650"));
    TEST_ASSERT_NOT_NULL(std::strstr(volts.c_str(), "# line1_hysteresis_mv=200"));
    const auto amperes = csv(scope::ProbeKind::Current);
    TEST_ASSERT_NOT_NULL(std::strstr(amperes.c_str(), "# line1_threshold_ma=1650"));
    TEST_ASSERT_NOT_NULL(std::strstr(amperes.c_str(), "# line1_hysteresis_ma=200"));
    TEST_ASSERT_NULL(std::strstr(amperes.c_str(), "_mv="));
}

// The hysteresis is one width for every line: it is in the unit of the first line read.
void test_hysteresis_in_the_first_line_unit() {
    Settings s;
    s.protocol = Protocol::Uart;
    s.channel = 1; // UART on CH2 only.
    TEST_ASSERT_EQUAL_UINT(2, s.sources());
    TEST_ASSERT_EQUAL_UINT(1, s.hysteresisChannel());
    s.channel = 0;
    TEST_ASSERT_EQUAL_UINT(0, s.hysteresisChannel());
    s.protocol = Protocol::I2c; // Both lines: CH1's.
    TEST_ASSERT_EQUAL_UINT(3, s.sources());
    TEST_ASSERT_EQUAL_UINT(0, s.hysteresisChannel());
}

// Two lines read together (a difference, I2C, SPI, MDIO) need one probe type: volts minus amperes is
// nothing, and one hysteresis would be volts on one line and amperes on the other.
void test_two_lines_need_one_probe_type() {
    using K = scope::ProbeKind;
    Settings s;
    s.protocol = Protocol::I2c;
    TEST_ASSERT_TRUE(s.oneProbeType(K::Voltage, K::Voltage));
    TEST_ASSERT_TRUE(s.oneProbeType(K::Current, K::Current));
    TEST_ASSERT_FALSE(s.oneProbeType(K::Voltage, K::Current));
    TEST_ASSERT_FALSE(s.oneProbeType(K::Current, K::Voltage));
    s.protocol = Protocol::Can;
    s.can.source = CanSource::Difference;
    TEST_ASSERT_FALSE(s.oneProbeType(K::Voltage, K::Current));
    s.can.source = CanSource::RxdCh1; // One line: the other channel's probe does not matter.
    TEST_ASSERT_TRUE(s.oneProbeType(K::Current, K::Voltage));
    s.protocol = Protocol::Uart;
    s.channel = 1;
    TEST_ASSERT_TRUE(s.oneProbeType(K::Voltage, K::Current));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_two_lines_need_one_probe_type);
    RUN_TEST(test_levels_in_the_channel_unit);
    RUN_TEST(test_csv_names_milliamperes);
    RUN_TEST(test_hysteresis_in_the_first_line_unit);
    return UNITY_END();
}
