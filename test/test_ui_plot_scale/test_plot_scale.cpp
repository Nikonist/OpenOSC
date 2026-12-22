// The FFT's dBV and dBu scales in the theme's plot (GitHub #685): written as dBFS, which older firmware
// reads, and exactly under fft.scale_exact, which it ignores.
#include "openosc/settings/plot_json.hpp"
#include <string>
#include <unity.h>

using namespace openosc;
using scope::SpectrumScale;

namespace {
std::string encode(SpectrumScale scale) {
    plot::Options options;
    options.spectrum.scale = scale;
    StaticJsonDocument<4096> document;
    PlotJson::encode(document.to<JsonObject>(), options);
    std::string json;
    serializeJson(document, json);
    return json;
}
bool parse(const std::string &json, SpectrumScale &scale) {
    StaticJsonDocument<4096> document;
    TEST_ASSERT_FALSE(deserializeJson(document, json));
    plot::Options options;
    const bool read = PlotJson::parse(document.as<JsonObjectConst>(), options);
    scale = options.spectrum.scale;
    return read;
}
SpectrumScale read(const std::string &json) {
    SpectrumScale scale{};
    TEST_ASSERT_TRUE_MESSAGE(parse(json, scale), json.c_str());
    return scale;
}
std::string replaced(std::string json, const std::string &from, const std::string &to) {
    const auto at = json.find(from);
    TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, from.c_str());
    return json.replace(at, from.size(), to);
}
} // namespace

void setUp() {}
void tearDown() {}

void test_every_scale_round_trips() {
    for (auto scale : {SpectrumScale::Linear, SpectrumScale::Dbfs, SpectrumScale::Dbv, SpectrumScale::Dbu})
        TEST_ASSERT_EQUAL_UINT8(uint8_t(scale), uint8_t(read(encode(scale))));
}

void test_absolute_scales_are_written_as_dbfs() {
    const auto dbv = encode(SpectrumScale::Dbv), dbu = encode(SpectrumScale::Dbu);
    TEST_ASSERT_TRUE(dbv.find("\"scale\":\"dbfs\"") != std::string::npos);
    TEST_ASSERT_TRUE(dbv.find("\"scale_exact\":\"dbv\"") != std::string::npos);
    TEST_ASSERT_TRUE(dbu.find("\"scale_exact\":\"dbu\"") != std::string::npos);
    // The other scales: the plain key alone, as before.
    TEST_ASSERT_TRUE(encode(SpectrumScale::Dbfs).find("scale_exact") == std::string::npos);
    TEST_ASSERT_TRUE(encode(SpectrumScale::Linear).find("scale_exact") == std::string::npos);
}

// What older firmware takes from the file: the plain key, dBFS.
void test_without_the_exact_key_dbfs() {
    const auto json = replaced(encode(SpectrumScale::Dbv), "\"scale_exact\":\"dbv\"", "\"scale_exact_\":0");
    TEST_ASSERT_EQUAL_UINT8(uint8_t(SpectrumScale::Dbfs), uint8_t(read(json)));
}

// An older editor changed the scale to Linear and left scale_exact behind.
void test_a_stale_exact_key_does_not_override_the_scale() {
    const auto json = replaced(encode(SpectrumScale::Dbv), "\"scale\":\"dbfs\"", "\"scale\":\"linear\"");
    TEST_ASSERT_EQUAL_UINT8(uint8_t(SpectrumScale::Linear), uint8_t(read(json)));
}

void test_an_unknown_exact_value_keeps_dbfs() {
    const auto future = replaced(encode(SpectrumScale::Dbv), "\"scale_exact\":\"dbv\"", "\"scale_exact\":\"dbspl\"");
    TEST_ASSERT_EQUAL_UINT8(uint8_t(SpectrumScale::Dbfs), uint8_t(read(future)));
    const auto plain = replaced(encode(SpectrumScale::Dbv), "\"scale_exact\":\"dbv\"", "\"scale_exact\":\"linear\"");
    TEST_ASSERT_EQUAL_UINT8(uint8_t(SpectrumScale::Dbfs), uint8_t(read(plain)));
}

void test_a_wrong_type_refuses_the_plot() {
    SpectrumScale scale{};
    TEST_ASSERT_FALSE(parse(replaced(encode(SpectrumScale::Dbv), "\"scale_exact\":\"dbv\"", "\"scale_exact\":2"), scale));
    // The plain key keeps its two values, as older firmware reads them.
    TEST_ASSERT_FALSE(parse(replaced(encode(SpectrumScale::Dbfs), "\"scale\":\"dbfs\"", "\"scale\":\"dbv\""), scale));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_every_scale_round_trips);
    RUN_TEST(test_absolute_scales_are_written_as_dbfs);
    RUN_TEST(test_without_the_exact_key_dbfs);
    RUN_TEST(test_a_stale_exact_key_does_not_override_the_scale);
    RUN_TEST(test_an_unknown_exact_value_keeps_dbfs);
    RUN_TEST(test_a_wrong_type_refuses_the_plot);
    return UNITY_END();
}
