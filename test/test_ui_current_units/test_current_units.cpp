// Amperes for a channel with a current probe (GitHub #324): the probe ratio is in amperes per volt,
// so the readings are already amperes and only their unit and names follow the probe type.
// - a current probe reads as its sensitivity ("10mV/A"), a voltage probe as before ("x10");
// - the measurements in volts read in amperes, Vpp as Ipp; frequency, period, duty and counts stay.
#include "openosc/ui/components/readout_text.hpp"
#include "openosc/ui/scope/display_scale.hpp"
#include "openosc/ui/scope/format.hpp"
#include "openosc/acquisition/measurements.hpp"
#include "openosc/ui/settings/calibration_rows.hpp"
#include <cstring>
#include <unity.h>

using namespace openosc;
using scope::Measurement;
using scope::ProbeKind;

namespace {
char text[32];

scope::ChannelMetadata channel(ProbeKind kind, uint32_t numerator, uint32_t denominator = 1) {
    scope::ChannelMetadata metadata;
    metadata.probeKind = kind;
    metadata.probeNumerator = numerator;
    metadata.probeDenominator = denominator;
    return metadata;
}
const char *probe(const scope::ChannelMetadata &metadata) {
    plot::DisplayScale::probe(metadata, text, sizeof text);
    return text;
}
} // namespace

void setUp() {}
void tearDown() {}

void test_sensitivity_of_the_clamp_presets() {
    TEST_ASSERT_TRUE(plot::Format::sensitivity(10, 1, text, sizeof text));
    TEST_ASSERT_EQUAL_STRING("100mV/A", text);
    TEST_ASSERT_TRUE(plot::Format::sensitivity(100, 1, text, sizeof text));
    TEST_ASSERT_EQUAL_STRING("10mV/A", text);
    TEST_ASSERT_TRUE(plot::Format::sensitivity(1000, 1, text, sizeof text));
    TEST_ASSERT_EQUAL_STRING("1mV/A", text);
    TEST_ASSERT_TRUE(plot::Format::sensitivity(1000, 185, text, sizeof text)); // An ACS712 at 185 mV/A.
    TEST_ASSERT_EQUAL_STRING("185mV/A", text);
    TEST_ASSERT_TRUE(plot::Format::sensitivity(1, 1, text, sizeof text)); // 1 A/V.
    TEST_ASSERT_EQUAL_STRING("1V/A", text);
    TEST_ASSERT_FALSE(plot::Format::sensitivity(0, 1, text, sizeof text));
}

void test_probe_label_follows_the_type() {
    TEST_ASSERT_EQUAL_STRING("x10", probe(channel(ProbeKind::Voltage, 10)));
    TEST_ASSERT_EQUAL_STRING("100mV/A", probe(channel(ProbeKind::Current, 10)));
    TEST_ASSERT_EQUAL_STRING("1mV/A", probe(channel(ProbeKind::Current, 1000)));
}

void test_channel_unit() {
    TEST_ASSERT_EQUAL_STRING("V", channel(ProbeKind::Voltage, 10).unit());
    TEST_ASSERT_EQUAL_STRING("A", channel(ProbeKind::Current, 10).unit());
}

void test_measurement_units_and_tags() {
    using M = scope::Measurements;
    for (unsigned k = 0; k < M::Count; ++k) {
        TEST_ASSERT_EQUAL_STRING(M::Units[k], M::unit(k, ProbeKind::Voltage));
        TEST_ASSERT_EQUAL_STRING(M::Tags[k], M::tag(k, ProbeKind::Voltage));
        const bool volts = !std::strcmp(M::Units[k], "V");
        TEST_ASSERT_EQUAL_STRING(volts ? "A" : M::Units[k], M::unit(k, ProbeKind::Current));
    }
    TEST_ASSERT_EQUAL_STRING("Ipp", M::tag(unsigned(Measurement::PeakToPeak), ProbeKind::Current));
    TEST_ASSERT_EQUAL_STRING("RMS", M::tag(unsigned(Measurement::Rms), ProbeKind::Current));
    TEST_ASSERT_EQUAL_STRING("Hz", M::unit(unsigned(Measurement::Frequency), ProbeKind::Current));
    TEST_ASSERT_EQUAL_STRING("%", M::unit(unsigned(Measurement::Duty), ProbeKind::Current));
    TEST_ASSERT_EQUAL_STRING("s", M::unit(unsigned(Measurement::Period), ProbeKind::Current));
}

void test_readouts_in_amperes() {
    ui::ReadoutParts parts;
    TEST_ASSERT_TRUE(ui::ReadoutText::form(unsigned(Measurement::PeakToPeak), true, .5, "", 0, parts, 12, 0, {}, true, 0, ProbeKind::Current));
    TEST_ASSERT_EQUAL_STRING("Ipp", parts.tag);
    TEST_ASSERT_EQUAL_STRING("500mA", parts.value);
    TEST_ASSERT_TRUE(ui::ReadoutText::form(unsigned(Measurement::Maximum), true, 12.5, "", 0, parts, 12, 0, {}, true, 0, ProbeKind::Current));
    TEST_ASSERT_EQUAL_STRING("Max", parts.tag);
    TEST_ASSERT_EQUAL_STRING("12.5A", parts.value);
    TEST_ASSERT_TRUE(ui::ReadoutText::form(unsigned(Measurement::PeakToPeak), true, .5, "", 0, parts));
    TEST_ASSERT_EQUAL_STRING("Vpp", parts.tag); // Voltage, the default: as before.
    TEST_ASSERT_EQUAL_STRING("500mV", parts.value);
}

// The values keep the probe type of the record they were computed on: older values still shown
// after a type change (a stale Full pass) read in their own unit, not the new record's.
void test_measurements_keep_their_probe_type() {
    scope::SignalSummary summary;
    TEST_ASSERT_EQUAL(ProbeKind::Current, scope::Measurements::calculate(summary, channel(ProbeKind::Current, 10)).probe());
    TEST_ASSERT_EQUAL(ProbeKind::Voltage, scope::Measurements::calculate(summary, channel(ProbeKind::Voltage, 10)).probe());
    TEST_ASSERT_EQUAL(ProbeKind::Voltage, scope::Measurements{}.probe());
}

// Gain calibration takes a reference in volts at the tip: for a current probe's channel the expected
// span is not a number to act on.
void test_gain_span_is_unknown_for_a_current_probe() {
    ui::CalibrationDraft draft;
    ui::CalibrationStatus status;
    status.spanKnown = true; status.span = 80;
    char text[48];
    ui::CalibrationRows(draft, status).value(ui::SettingsAction::GainSpan, text, sizeof text);
    TEST_ASSERT_NOT_NULL(std::strstr(text, "80"));
    status.voltageProbe = false;
    ui::CalibrationRows(draft, status).value(ui::SettingsAction::GainSpan, text, sizeof text);
    TEST_ASSERT_EQUAL_STRING("--", text);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_measurements_keep_their_probe_type);
    RUN_TEST(test_gain_span_is_unknown_for_a_current_probe);
    RUN_TEST(test_sensitivity_of_the_clamp_presets);
    RUN_TEST(test_probe_label_follows_the_type);
    RUN_TEST(test_channel_unit);
    RUN_TEST(test_measurement_units_and_tags);
    RUN_TEST(test_readouts_in_amperes);
    return UNITY_END();
}
