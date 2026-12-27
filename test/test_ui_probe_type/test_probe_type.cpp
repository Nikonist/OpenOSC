// A channel's probe type in the preferences file (scope.channels[c].probe_type, GitHub #324):
// - Voltage is written as older files have it (no key) and read from a file without the key;
// - Current is written as "current" for its channel only and read back;
// - an unknown name or a value that is not a text reads as Voltage, and the rest of the file is still
//   taken (as older firmware would see a newer type).
#include "openosc/settings/preferences_json.hpp"
#include <string>
#include <unity.h>

using namespace openosc;

namespace {
char buffer[32768];

std::string encode(const Preferences &prefs) {
    const size_t bytes = PreferencesJson::encode(prefs, buffer, sizeof buffer);
    TEST_ASSERT_GREATER_THAN_UINT(0, bytes);
    return std::string(buffer, bytes);
}
Preferences parse(const std::string &json) {
    Preferences prefs;
    for (unsigned c = 0; c < 2; ++c) prefs.scope.probeKind(c, scope::ProbeKind::Current); // The file replaces it.
    TEST_ASSERT_TRUE_MESSAGE(PreferencesJson::parse(json.data(), json.size(), prefs), "settings refused");
    return prefs;
}
std::string replaced(std::string json, const std::string &from, const std::string &to) {
    const auto at = json.find(from);
    TEST_ASSERT_TRUE(at != std::string::npos);
    return json.replace(at, from.size(), to);
}
std::string key(const std::string &json) {
    return json.find("\"probe_type\": \"current\"") != std::string::npos ? "\"probe_type\": \"current\"" : "\"probe_type\":\"current\"";
}
} // namespace

void setUp() {}
void tearDown() {}

void test_voltage_is_written_as_older_files() {
    Preferences prefs;
    prefs.scope.probeNumerator[0] = 10;
    const auto json = encode(prefs);
    TEST_ASSERT_TRUE(json.find("probe_type") == std::string::npos);
    const auto read = parse(json);
    for (unsigned c = 0; c < 2; ++c) TEST_ASSERT_EQUAL_UINT8(uint8_t(scope::ProbeKind::Voltage), uint8_t(read.scope.probeKind(c)));
    TEST_ASSERT_EQUAL_UINT32(10, read.scope.probeNumerator[0]);
    TEST_ASSERT_TRUE(read.valid());
}

void test_current_round_trips_per_channel() {
    for (unsigned c = 0; c < 2; ++c) {
        Preferences prefs;
        prefs.scope.probeKind(c, scope::ProbeKind::Current);
        prefs.scope.probeNumerator[c] = 100; // 10 mV/A.
        const auto read = parse(encode(prefs));
        TEST_ASSERT_EQUAL_UINT8(uint8_t(scope::ProbeKind::Current), uint8_t(read.scope.probeKind(c)));
        TEST_ASSERT_EQUAL_UINT8(uint8_t(scope::ProbeKind::Voltage), uint8_t(read.scope.probeKind(c ^ 1)));
        TEST_ASSERT_EQUAL_UINT32(100, read.scope.probeNumerator[c]);
        TEST_ASSERT_TRUE(read.valid());
    }
}

void test_unknown_values_read_as_voltage() {
    Preferences prefs;
    prefs.scope.probeKind(0, scope::ProbeKind::Current);
    prefs.brightness = 41;
    const auto json = encode(prefs);
    for (const char *value : {"\"probe_type\": \"power\"", "\"probe_type\": 1", "\"probe_type\": null", "\"probe_type\": \"\""}) {
        const auto read = parse(replaced(json, key(json), value));
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(uint8_t(scope::ProbeKind::Voltage), uint8_t(read.scope.probeKind(0)), value);
        TEST_ASSERT_EQUAL_UINT32(41, read.brightness); // The other settings are kept.
    }
}

void test_invalid_type_is_not_valid() {
    Preferences prefs;
    for (unsigned c = 0; c < 2; ++c) prefs.scope.probeKind(c, scope::ProbeKind::Current);
    TEST_ASSERT_TRUE(prefs.valid());
    prefs.scope.probeKind(1, scope::ProbeKind::Voltage); // One channel's bit, the other's kept.
    TEST_ASSERT_EQUAL_UINT8(uint8_t(scope::ProbeKind::Current), uint8_t(prefs.scope.probeKind(0)));
    prefs.scope.probeKindBits = 4; // A bit no channel has.
    TEST_ASSERT_FALSE(prefs.valid());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_voltage_is_written_as_older_files);
    RUN_TEST(test_current_round_trips_per_channel);
    RUN_TEST(test_unknown_values_read_as_voltage);
    RUN_TEST(test_invalid_type_is_not_valid);
    return UNITY_END();
}
