// The FFT's distortion readout in the theme's plot: fft.thd, which older firmware reads as THD, and for
// THD+N and SINAD fft.distortion, which it ignores.
#include "openosc/settings/plot_json.hpp"
#include <string>
#include <unity.h>

using namespace openosc;
using scope::SpectrumDistortion;

namespace {
std::string encode(bool thd, SpectrumDistortion readout) {
    plot::Options options;
    options.spectrum.thd = thd;
    options.spectrum.distortion = uint8_t(readout);
    StaticJsonDocument<4096> document;
    PlotJson::encode(document.to<JsonObject>(), options);
    std::string json;
    serializeJson(document, json);
    return json;
}
bool parse(const std::string &json, scope::SpectrumOptions &spectrum) {
    StaticJsonDocument<4096> document;
    TEST_ASSERT_FALSE(deserializeJson(document, json));
    plot::Options options;
    options.spectrum.thd = true; // The parser starts each readout from Off.
    options.spectrum.distortion = uint8_t(SpectrumDistortion::Sinad);
    const bool read = PlotJson::parse(document.as<JsonObjectConst>(), options);
    spectrum = options.spectrum;
    return read;
}
scope::SpectrumOptions read(const std::string &json) {
    scope::SpectrumOptions spectrum;
    TEST_ASSERT_TRUE_MESSAGE(parse(json, spectrum), json.c_str());
    return spectrum;
}
std::string replaced(std::string json, const std::string &from, const std::string &to) {
    const auto at = json.find(from);
    TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, from.c_str());
    return json.replace(at, from.size(), to);
}
void assertReadout(bool thd, SpectrumDistortion readout, const scope::SpectrumOptions &spectrum) {
    TEST_ASSERT_EQUAL(thd, spectrum.thd);
    TEST_ASSERT_EQUAL_UINT8(uint8_t(readout), spectrum.distortion);
}
} // namespace

void setUp() {}
void tearDown() {}

void test_every_readout_round_trips() {
    assertReadout(false, SpectrumDistortion::Thd, read(encode(false, SpectrumDistortion::Thd)));
    for (auto readout : {SpectrumDistortion::Thd, SpectrumDistortion::ThdN, SpectrumDistortion::Sinad})
        assertReadout(true, readout, read(encode(true, readout)));
}

void test_thd_alone_is_written_as_before() {
    const auto thd = encode(true, SpectrumDistortion::Thd);
    TEST_ASSERT_TRUE(thd.find("\"thd\":true") != std::string::npos);
    TEST_ASSERT_TRUE(thd.find("distortion") == std::string::npos);
    const auto off = encode(false, SpectrumDistortion::Sinad);
    TEST_ASSERT_TRUE(off.find("thd") == std::string::npos);
    TEST_ASSERT_TRUE(off.find("distortion") == std::string::npos);
    TEST_ASSERT_TRUE(encode(true, SpectrumDistortion::ThdN).find("\"distortion\":\"thdn\"") != std::string::npos);
    TEST_ASSERT_TRUE(encode(true, SpectrumDistortion::Sinad).find("\"distortion\":\"sinad\"") != std::string::npos);
}

// What older firmware takes from the file: thd alone, THD.
void test_without_the_distortion_key_thd() {
    const auto json = replaced(encode(true, SpectrumDistortion::Sinad), "\"distortion\":\"sinad\"", "\"distortion_\":0");
    assertReadout(true, SpectrumDistortion::Thd, read(json));
}

// An older editor turned the readout off and left distortion behind.
void test_a_stale_distortion_key_stays_off() {
    const auto json = replaced(encode(true, SpectrumDistortion::ThdN), "\"thd\":true", "\"thd\":false");
    assertReadout(false, SpectrumDistortion::Thd, read(json));
}

void test_an_unknown_distortion_keeps_thd() {
    const auto json = replaced(encode(true, SpectrumDistortion::ThdN), "\"distortion\":\"thdn\"", "\"distortion\":\"imd\"");
    assertReadout(true, SpectrumDistortion::Thd, read(json));
}

void test_a_wrong_type_refuses_the_plot() {
    scope::SpectrumOptions spectrum;
    TEST_ASSERT_FALSE(parse(replaced(encode(true, SpectrumDistortion::ThdN), "\"distortion\":\"thdn\"", "\"distortion\":1"), spectrum));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_every_readout_round_trips);
    RUN_TEST(test_thd_alone_is_written_as_before);
    RUN_TEST(test_without_the_distortion_key_thd);
    RUN_TEST(test_a_stale_distortion_key_stays_off);
    RUN_TEST(test_an_unknown_distortion_keeps_thd);
    RUN_TEST(test_a_wrong_type_refuses_the_plot);
    return UNITY_END();
}
