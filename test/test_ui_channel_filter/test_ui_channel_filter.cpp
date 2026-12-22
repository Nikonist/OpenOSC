// Channel > Filter in the theme file (Theme::filters, PlotJson): written only when on, read back, refused when wrong.
#include "openosc/settings/plot_json.hpp"
#include "openosc/settings/theme.hpp"
#include <unity.h>

using namespace openosc;
using namespace openosc::plot;
void setUp() {}
void tearDown() {}
namespace {
ChannelFilters filter(unsigned channel, FilterKind kind, double hz = 1000) {
    ChannelFilters f;
    f.channels[channel].kind(kind);
    f.channels[channel].cutoffHz(hz);
    return f;
}
} // namespace
void test_filters_in_the_theme_json() {
    ChannelFilters f = filter(1, FilterKind::LowPass, 2500);
    f.channels[0].kind(FilterKind::Notch50);
    StaticJsonDocument<512> document;
    PlotJson::encodeFilters(document.to<JsonObject>(), f);
    TEST_ASSERT_EQUAL_STRING("notch50", document["ch1"]["type"]);
    TEST_ASSERT_TRUE(document["ch1"]["cutoff_hz"].isNull());
    TEST_ASSERT_EQUAL_STRING("lowpass", document["ch2"]["type"]);
    TEST_ASSERT_TRUE(document["ch2"]["cutoff_hz"].as<double>() == 2500); // native_ui: Unity without double support.
    ChannelFilters back;
    TEST_ASSERT_TRUE(PlotJson::parseFilters(document.as<JsonVariantConst>(), back));
    TEST_ASSERT_TRUE(back == f);
    TEST_ASSERT_TRUE(document["details"].isNull()); // Shown: not written.
    f.details(false);
    document.clear();
    PlotJson::encodeFilters(document.to<JsonObject>(), f);
    TEST_ASSERT_FALSE(document["details"].as<bool>());
    TEST_ASSERT_TRUE(PlotJson::parseFilters(document.as<JsonVariantConst>(), back));
    TEST_ASSERT_FALSE(back.details());
    StaticJsonDocument<256> wrong;
    TEST_ASSERT_TRUE(deserializeJson(wrong, R"({"ch1": {"type": "lowpass", "cutoff_hz": 2}})") == DeserializationError::Ok);
    TEST_ASSERT_FALSE(PlotJson::parseFilters(wrong.as<JsonVariantConst>(), back)); // Below 10 Hz.
    TEST_ASSERT_TRUE(deserializeJson(wrong, R"({"ch2": {"type": "bandpass"}})") == DeserializationError::Ok);
    TEST_ASSERT_FALSE(PlotJson::parseFilters(wrong.as<JsonVariantConst>(), back));
    TEST_ASSERT_TRUE(deserializeJson(wrong, R"({"ch2": {"type": "highpass", "cutoff_hz": 300}})") == DeserializationError::Ok);
    TEST_ASSERT_TRUE(PlotJson::parseFilters(wrong.as<JsonVariantConst>(), back));
    TEST_ASSERT_FALSE(back.channels[0].on());
    TEST_ASSERT_TRUE(back.channels[1].cutoffHz() == 300);
}
int main() {
    UNITY_BEGIN();
    RUN_TEST(test_filters_in_the_theme_json);
    return UNITY_END();
}
