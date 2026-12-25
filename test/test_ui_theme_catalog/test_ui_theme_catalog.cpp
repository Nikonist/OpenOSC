// Settings > Display > Appearance > Theme (ThemeCatalog): the names shown, the files taken, a theme pack's
// file through the real parser, a palette applied to the theme in force and a saved theme read back.
#include "openosc/settings/theme_catalog.hpp"
#include "openosc/ui/editors/theme_list.hpp"
#include <unity.h>
#include <cstdio>
#include <cstring>
#include <string>

using namespace openosc;
void setUp() {}
void tearDown() {}
namespace {
const char *Nord = R"JSON({
  "schema": 1,
  "palette_revision": 1,
  "layout": "cards",
  "colors": {
    "background": "#2E3440",
    "foreground": "#ECEFF4",
    "accent": "#88C0D0",
    "grid": "#4C566A",
    "channel1": "#EBCB8B",
    "channel2": "#81A1C1",
    "panel": "#3B4252",
    "muted": "#9AA5B8",
    "generator": "#D08770",
    "math": "#A3BE8C",
    "reference": "#B48EAD",
    "cursor": "#ECEFF4"
  },
  "scope": [
    { "id": "status" },
    { "id": "waveform" },
    { "id": "measurements" },
    { "id": "reading" },
    { "id": "unit" },
    { "id": "icon" },
    { "id": "parameters" },
    { "id": "details" },
    { "id": "preview" }
  ],
  "multimeter": [
    { "id": "status" },
    { "id": "waveform" },
    { "id": "measurements" },
    { "id": "reading" },
    { "id": "unit" },
    { "id": "icon" },
    { "id": "parameters" },
    { "id": "details" },
    { "id": "preview" }
  ],
  "generator": [
    { "id": "status" },
    { "id": "waveform" },
    { "id": "measurements" },
    { "id": "reading" },
    { "id": "unit" },
    { "id": "icon" },
    { "id": "parameters" },
    { "id": "details" },
    { "id": "preview" }
  ]
}
)JSON";
const char *Paper = R"JSON({
  "schema": 1,
  "palette_revision": 1,
  "layout": "cards",
  "colors": {
    "background": "#EFEADB",
    "foreground": "#1C1C1A",
    "accent": "#1F4E8C",
    "grid": "#C9C0A8",
    "channel1": "#B5601C",
    "channel2": "#1F6F8B",
    "panel": "#E1DAC6",
    "muted": "#645D50",
    "generator": "#C0262D",
    "math": "#3B7A3B",
    "reference": "#6A4C93",
    "cursor": "#1C1C1A"
  },
  "scope": [
    { "id": "status" },
    { "id": "waveform" },
    { "id": "measurements" },
    { "id": "reading" },
    { "id": "unit" },
    { "id": "icon" },
    { "id": "parameters" },
    { "id": "details" },
    { "id": "preview" }
  ],
  "multimeter": [
    { "id": "status" },
    { "id": "waveform" },
    { "id": "measurements" },
    { "id": "reading" },
    { "id": "unit" },
    { "id": "icon" },
    { "id": "parameters" },
    { "id": "details" },
    { "id": "preview" }
  ],
  "generator": [
    { "id": "status" },
    { "id": "waveform" },
    { "id": "measurements" },
    { "id": "reading" },
    { "id": "unit" },
    { "id": "icon" },
    { "id": "parameters" },
    { "id": "details" },
    { "id": "preview" }
  ]
}
)JSON";
bool parse(const char *json, Theme &theme) { return ThemeParser::parse(json, std::strlen(json), theme); }
std::string shown(const char *name, bool folder) {
    char text[ThemeCatalog::NameBytes];
    ThemeCatalog::displayName(name, folder, text, sizeof text);
    return text;
}
} // namespace

void test_names_shown_and_files_taken() {
    TEST_ASSERT_EQUAL_STRING("Solarized dark", shown("07_Solarized_dark", true).c_str());
    TEST_ASSERT_EQUAL_STRING("Tokyo Night", shown("16_Tokyo_Night", true).c_str());
    TEST_ASSERT_EQUAL_STRING("Nord", shown("Nord.json", false).c_str());
    TEST_ASSERT_EQUAL_STRING("2024", shown("2024", true).c_str()); // Digits alone: a name, not an order.
    TEST_ASSERT_EQUAL_STRING("My theme 1", shown("My_theme_1", true).c_str());
    TEST_ASSERT_TRUE(ThemeCatalog::themeFile("Nord.json"));
    TEST_ASSERT_TRUE(ThemeCatalog::themeFile("dark.JSON"));
    TEST_ASSERT_FALSE(ThemeCatalog::themeFile("theme.json"));          // The theme in force.
    TEST_ASSERT_FALSE(ThemeCatalog::themeFile("theme.previous.json")); // Its copies.
    TEST_ASSERT_FALSE(ThemeCatalog::themeFile("theme.bad.0001.json"));
    TEST_ASSERT_FALSE(ThemeCatalog::themeFile("logo.bmp"));
    TEST_ASSERT_FALSE(ThemeCatalog::themeFile(".json"));
}
void test_pack_theme_applies_its_colours_alone() {
    static Theme nord, active;
    TEST_ASSERT_TRUE(parse(Nord, nord));
    TEST_ASSERT_EQUAL_HEX32(0x2E3440, nord.background);
    active = Theme::defaults(LayoutPreset::Compact);
    active.plot.averaging = 4;  // The Scope's settings in theme.json.
    active.elements[0][0].x = 7; // A moved element.
    active.elements[1][1].color = 0x123456; // A colour of its own.
    const auto colors = ThemeColors::of(nord);
    colors.applyTo(active);
    TEST_ASSERT_TRUE(ThemeColors::of(active) == colors);
    TEST_ASSERT_EQUAL_INT(int(LayoutPreset::Compact), int(active.layout));
    TEST_ASSERT_EQUAL_UINT(4, active.plot.averaging);
    TEST_ASSERT_EQUAL_INT(7, active.elements[0][0].x);
    TEST_ASSERT_EQUAL_HEX32(0x123456, active.elements[1][1].color);
    // Elements that followed the palette follow the new one, as the parser gives them.
    for (unsigned mode = 0; mode < InstrumentModeCount; ++mode)
        for (unsigned i = 0; i < ElementCount; ++i)
            if (!(mode == 1 && i == 1)) TEST_ASSERT_EQUAL_HEX32(nord.elements[mode][i].color, active.elements[mode][i].color);
}
// A theme that gives the accent, CH1, the generator and the text one colour, then another one: the elements
// still take the colour theirs is in the stock theme.
void test_equal_colours_keep_their_elements_apart() {
    static Theme paper, active;
    TEST_ASSERT_TRUE(parse(Paper, paper));
    active = Theme::defaults();
    auto one = ThemeColors::of(paper);
    one.values[ThemeColors::Accent] = one.values[ThemeColors::Channel1] = one.values[ThemeColors::Generator] =
        one.values[ThemeColors::Foreground] = 0x808080;
    one.applyTo(active);
    for (const auto &screen : active.elements) for (const auto &e : screen) TEST_ASSERT_EQUAL_HEX32(0x808080, e.color);
    ThemeColors::of(paper).applyTo(active);
    for (unsigned mode = 0; mode < InstrumentModeCount; ++mode)
        for (unsigned i = 0; i < ElementCount; ++i)
            TEST_ASSERT_EQUAL_HEX32(paper.elements[mode][i].color, active.elements[mode][i].color);
    // And back to the stock palette: the stock theme.
    ThemeColors::of(Theme::builtin()).applyTo(active);
    TEST_ASSERT_TRUE(ThemeColors::of(active) == ThemeColors::of(Theme::builtin()));
    for (unsigned mode = 0; mode < InstrumentModeCount; ++mode)
        for (unsigned i = 0; i < ElementCount; ++i)
            TEST_ASSERT_EQUAL_HEX32(Theme::builtin().elements[mode][i].color, active.elements[mode][i].color);
}
void test_saved_theme_reads_back() {
    static Theme paper, back;
    TEST_ASSERT_TRUE(parse(Paper, paper));
    char text[700];
    const size_t length = ThemeCatalog::encode(ThemeColors::of(paper), LayoutPreset::Cards, text, sizeof text);
    TEST_ASSERT_TRUE(length > 0 && length < sizeof text);
    TEST_ASSERT_TRUE(parse(text, back));
    TEST_ASSERT_TRUE(ThemeColors::of(back) == ThemeColors::of(paper));
    TEST_ASSERT_EQUAL_UINT32(ThemeCatalog::hash(ThemeColors::of(paper)), ThemeCatalog::hash(ThemeColors::of(back)));
    TEST_ASSERT_NOT_EQUAL(ThemeCatalog::hash(ThemeColors::of(paper)), ThemeCatalog::hash(ThemeColors::of(Theme::builtin())));
    TEST_ASSERT_FALSE(parse("{\"schema\": 1, \"colors\": {\"background\": \"blue\"}}", back)); // Not a theme.
    TEST_ASSERT_EQUAL_UINT(0, ThemeCatalog::encode(ThemeColors::of(paper), LayoutPreset::Cards, text, 100)); // No room.
}
void test_list_rows() {
    static ThemeCatalog catalog; // No folder: Built-in, then Reload theme JSON.
    const ui::ThemeList list(catalog, ui::ThemeList::Builtin);
    TEST_ASSERT_EQUAL_UINT(2, list.count());
    TEST_ASSERT_EQUAL_UINT(1, list.reloadRow());
    TEST_ASSERT_FALSE(list.theme(1));
    // Sorted as they come; one deleted (F1) leaves the others in order.
    for (const char *name : {"12_Nord", "03_Dracula", "Paper.json"}) {
        ThemeCatalog::Entry e;
        std::strcpy(e.name, name);
        e.folder = std::strchr(name, '.') == nullptr;
        e.valid = true;
        catalog.add(e);
    }
    TEST_ASSERT_EQUAL_STRING("03_Dracula", catalog.entry(0).name);
    TEST_ASSERT_EQUAL_UINT(5, list.count());
    TEST_ASSERT_TRUE(list.theme(3) && !list.theme(4));
    catalog.remove(0);
    TEST_ASSERT_EQUAL_UINT(2, catalog.count());
    TEST_ASSERT_EQUAL_STRING("12_Nord", catalog.entry(0).name);
    TEST_ASSERT_EQUAL_STRING("Paper.json", catalog.entry(1).name);
    char value[32];
    list.value(ui::ThemeList::Builtin, value, sizeof value);
    TEST_ASSERT_EQUAL_STRING("Active", value);
    list.value(list.reloadRow(), value, sizeof value);
    TEST_ASSERT_EQUAL_STRING("", value);
}
void test_full_list_keeps_first_by_name() {
    static ThemeCatalog catalog; // 110 themes, read in reverse: the first 100 by name are kept.
    TEST_ASSERT_EQUAL_UINT(100, ThemeCatalog::Capacity);
    for (int i = 109; i >= 0; --i) {
        ThemeCatalog::Entry e;
        std::snprintf(e.name, sizeof e.name, "%03d_Theme", i);
        e.folder = true;
        catalog.add(e);
    }
    TEST_ASSERT_EQUAL_UINT(100, catalog.count());
    TEST_ASSERT_EQUAL_UINT(110, catalog.found());
    TEST_ASSERT_TRUE(catalog.truncated());
    TEST_ASSERT_EQUAL_STRING("000_Theme", catalog.entry(0).name);
    TEST_ASSERT_EQUAL_STRING("099_Theme", catalog.entry(99).name);
    catalog.clear();
    TEST_ASSERT_FALSE(catalog.truncated());
    TEST_ASSERT_EQUAL_UINT(0, catalog.found());
    TEST_ASSERT_EQUAL_STRING("", catalog.entry(0).name); // None: safe to read.
}
int main() {
    UNITY_BEGIN();
    RUN_TEST(test_names_shown_and_files_taken);
    RUN_TEST(test_pack_theme_applies_its_colours_alone);
    RUN_TEST(test_equal_colours_keep_their_elements_apart);
    RUN_TEST(test_saved_theme_reads_back);
    RUN_TEST(test_list_rows);
    RUN_TEST(test_full_list_keeps_first_by_name);
    return UNITY_END();
}
