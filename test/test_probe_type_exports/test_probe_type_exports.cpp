// A current probe's channel in the record files and SCPI (GitHub #324):
// - CSV names its column chN_amperes and says unit=A in the channel's metadata line;
// - RAW keeps the probe type in byte 34 of the channel's block (zero in older files: Voltage), and a
//   type this firmware does not know refuses the file, as any other reserved byte does;
// - SCPI reads A, mA and uA for a current channel's values, V, mV and uV for a voltage one.
#include "openosc/data/csv.hpp"
#include "openosc/data/raw_capture.hpp"
#include "openosc/data/binary.hpp"
#include "openosc/update/crc32.hpp"
#include "openosc/scpi/header.hpp"
#include <cstring>
#include <unity.h>

using namespace openosc;
using scope::ProbeKind;

namespace {
constexpr unsigned Samples = 64;
uint16_t samples[Samples];

scope::FrameMetadata metadata(ProbeKind ch1, ProbeKind ch2) {
    scope::FrameMetadata m;
    m.samples = m.ring = Samples;
    m.samplesPerSecond = {1000000, 1};
    m.timebaseNs = 10000;
    m.layout = scope::Layout::Linear;
    for (auto &c : m.channels) { c.enabled = c.calibrated = true; c.voltsPerCode = .01; c.probeNumerator = 10; }
    m.channels[0].probeKind = ch1;
    m.channels[1].probeKind = ch2;
    return m;
}
bool raw(const scope::FrameMetadata &m, uint8_t (&header)[RawCaptureCodec::HeaderBytes]) {
    const uint16_t *banks[] = {samples, nullptr, nullptr, nullptr};
    const scope::FrameView frame(m, banks, Samples);
    TEST_ASSERT_TRUE(frame.valid());
    return RawCaptureCodec::encode(frame, 0, header, sizeof header);
}
} // namespace

void setUp() {}
void tearDown() {}

void test_csv_columns_follow_the_unit() {
    TEST_ASSERT_EQUAL_STRING("index,time_seconds,ch1_code,ch2_code,ch1_volts,ch2_volts\r\n",
                             Csv::scopeHeader(metadata(ProbeKind::Voltage, ProbeKind::Voltage)));
    TEST_ASSERT_EQUAL_STRING("index,time_seconds,ch1_code,ch2_code,ch1_amperes,ch2_volts\r\n",
                             Csv::scopeHeader(metadata(ProbeKind::Current, ProbeKind::Voltage)));
    TEST_ASSERT_EQUAL_STRING("index,time_seconds,ch1_code,ch2_code,ch1_volts,ch2_amperes\r\n",
                             Csv::scopeHeader(metadata(ProbeKind::Voltage, ProbeKind::Current)));
    TEST_ASSERT_EQUAL_STRING("index,time_seconds,ch1_code,ch2_code,ch1_amperes,ch2_amperes\r\n",
                             Csv::scopeHeader(metadata(ProbeKind::Current, ProbeKind::Current)));
}

void test_csv_metadata_names_the_unit() {
    char text[1024];
    TEST_ASSERT_GREATER_THAN_UINT(0, Csv::scopeMetadata(metadata(ProbeKind::Current, ProbeKind::Voltage), text, sizeof text));
    const char *ch1 = std::strstr(text, "# ch1: "), *ch2 = std::strstr(text, "# ch2: ");
    TEST_ASSERT_NOT_NULL(ch1);
    TEST_ASSERT_NOT_NULL(ch2);
    const char *unit1 = std::strstr(ch1, ",unit=A\r\n"), *unit2 = std::strstr(ch2, ",unit=V\r\n");
    TEST_ASSERT_TRUE(unit1 && unit1 < ch2);
    TEST_ASSERT_NOT_NULL(unit2);
}

void test_raw_keeps_the_probe_type() {
    uint8_t header[RawCaptureCodec::HeaderBytes];
    TEST_ASSERT_TRUE(raw(metadata(ProbeKind::Voltage, ProbeKind::Current), header));
    TEST_ASSERT_EQUAL_UINT8(0, header[52 + 34]);
    TEST_ASSERT_EQUAL_UINT8(1, header[52 + 40 + 34]);
    RawCaptureHeader read;
    TEST_ASSERT_TRUE(RawCaptureCodec::header(header, sizeof header, read));
    TEST_ASSERT_EQUAL(ProbeKind::Voltage, read.metadata.channels[0].probeKind);
    TEST_ASSERT_EQUAL(ProbeKind::Current, read.metadata.channels[1].probeKind);
}

void test_raw_refuses_an_unknown_type() {
    uint8_t header[RawCaptureCodec::HeaderBytes];
    TEST_ASSERT_TRUE(raw(metadata(ProbeKind::Current, ProbeKind::Voltage), header));
    RawCaptureHeader read;
    TEST_ASSERT_TRUE(RawCaptureCodec::header(header, sizeof header, read));
    header[52 + 34] = uint8_t(ProbeKind::Count); // A newer type: its values could be in any unit.
    Binary::writeLe(header + 156, Crc32::compute(header, 156), 4); // As a newer firmware would seal it.
    TEST_ASSERT_FALSE(RawCaptureCodec::header(header, sizeof header, read));
}

void test_scpi_reads_amperes() {
    double value = 0;
    TEST_ASSERT_TRUE(scpi::Header::number("500MA", value, scpi::Header::Unit::Current));
    TEST_ASSERT_EQUAL_DOUBLE(.5, value);
    TEST_ASSERT_TRUE(scpi::Header::number("20 uA", value, scpi::Header::Unit::Current));
    TEST_ASSERT_EQUAL_DOUBLE(20e-6, value);
    TEST_ASSERT_TRUE(scpi::Header::number("2A", value, scpi::Header::Unit::Current));
    TEST_ASSERT_EQUAL_DOUBLE(2, value);
    TEST_ASSERT_TRUE(scpi::Header::number("3", value, scpi::Header::Unit::Current));
    TEST_ASSERT_EQUAL_DOUBLE(3, value);
    TEST_ASSERT_FALSE(scpi::Header::number("2V", value, scpi::Header::Unit::Current));
    TEST_ASSERT_FALSE(scpi::Header::number("2A", value, scpi::Header::Unit::Voltage));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_csv_columns_follow_the_unit);
    RUN_TEST(test_csv_metadata_names_the_unit);
    RUN_TEST(test_raw_keeps_the_probe_type);
    RUN_TEST(test_raw_refuses_an_unknown_type);
    RUN_TEST(test_scpi_reads_amperes);
    return UNITY_END();
}
