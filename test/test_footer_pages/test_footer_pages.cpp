// The footer's page plan with the cursors' page ahead of the others (GitHub #585).
#include "openosc/ui/components/footer_pages.hpp"
#include <initializer_list>
#include <unity.h>

using openosc::scope::Measurement;
using openosc::scope::ReadoutSelection;
using openosc::ui::FooterPages;
using Kind = FooterPages::Kind;

void setUp() {}
void tearDown() {}

namespace {
constexpr bool Both[2] = {true, true};
constexpr uint8_t Time = FooterPages::TimeCursors, Level = FooterPages::LevelCursors;
ReadoutSelection readouts(bool later) { // Two a channel, or with a third one: a second page.
    ReadoutSelection s;
    for (auto &channel : s.values)
        for (unsigned i = 0; i < ReadoutSelection::PerChannel; ++i)
            channel[i] = uint32_t(i == 0 ? Measurement::Frequency : i == 1 ? Measurement::PeakToPeak : i == 2 && later ? Measurement::Rms : Measurement::Off);
    return s;
}
void kinds(const FooterPages &pages, std::initializer_list<Kind> expected) {
    TEST_ASSERT_EQUAL_UINT(expected.size(), pages.count());
    unsigned page = 0;
    for (const auto kind : expected) TEST_ASSERT_EQUAL(int(kind), int(pages.kind(page++)));
}
} // namespace

void test_the_cursors_page_leads() {
    FooterPages pages;
    pages.plan(readouts(true), Both, true, true, false, Time | Level);
    kinds(pages, {Kind::Cursors, Kind::Spectrum, Kind::Readouts, Kind::Readouts, Kind::Scales});
    TEST_ASSERT_EQUAL_UINT(FooterPages::MaximumPages, pages.count());
    TEST_ASSERT_EQUAL_UINT8(0, pages.cell(2, 0).slot);
    TEST_ASSERT_EQUAL_UINT8(2, pages.cell(3, 0).slot);
    TEST_ASSERT_EQUAL_UINT8(1, pages.cell(3, 2).channel);
    TEST_ASSERT_EQUAL_UINT8(FooterPages::Empty, pages.cell(0, 0).slot);
    pages.plan(readouts(false), Both, false, false, false, Level);
    kinds(pages, {Kind::Cursors, Kind::Readouts});
}
void test_switching_a_pair_shows_it() {
    FooterPages pages;
    pages.plan(readouts(false), Both, false, true);
    kinds(pages, {Kind::Readouts, Kind::Scales});
    pages.next();
    TEST_ASSERT_TRUE(pages.plan(readouts(false), Both, false, true, false, Time));
    TEST_ASSERT_EQUAL(int(Kind::Cursors), int(pages.kind()));
    pages.next(); pages.next();
    TEST_ASSERT_FALSE(pages.plan(readouts(false), Both, false, true, false, Time)); // A line moved.
    TEST_ASSERT_EQUAL(int(Kind::Scales), int(pages.kind()));
    TEST_ASSERT_TRUE(pages.plan(readouts(false), Both, false, true, false, Time | Level));
    TEST_ASSERT_EQUAL(int(Kind::Cursors), int(pages.kind()));
}
void test_switching_them_off_keeps_the_page() {
    for (const auto shown : {Kind::Readouts, Kind::Scales}) {
        FooterPages pages;
        pages.plan(readouts(false), Both, false, true, false, Time);
        while (pages.kind() != shown) pages.next();
        TEST_ASSERT_TRUE(pages.plan(readouts(false), Both, false, true));
        TEST_ASSERT_EQUAL(int(shown), int(pages.kind()));
    }
    FooterPages pages;
    pages.plan(readouts(false), Both, false, true, false, Time);
    pages.plan(readouts(false), Both, false, true);
    TEST_ASSERT_EQUAL(int(Kind::Readouts), int(pages.kind())); // From the cursors' own page: the first one.
}
void test_the_eye_keeps_its_pages() {
    FooterPages pages;
    pages.plan(readouts(true), Both, false, true, true);
    kinds(pages, {Kind::Eye, Kind::Eye, Kind::Scales});
    TEST_ASSERT_EQUAL_UINT(0, pages.eyePage());
    pages.next();
    TEST_ASSERT_EQUAL_UINT(1, pages.eyePage());
}

// The Video view: one page of its own in the readouts' place (two of them, a third: still one), no FFT page.
void test_video_has_one_page() {
    FooterPages pages;
    TEST_ASSERT_TRUE(pages.plan(readouts(true), Both, true, true, false, 0, false, true));
    kinds(pages, {Kind::Video, Kind::Scales});
    pages.plan(readouts(false), Both, false, false, false, Time, false, true);
    kinds(pages, {Kind::Cursors, Kind::Video});
    TEST_ASSERT_TRUE(pages.plan(readouts(false), Both, false, false, false, Time));
    kinds(pages, {Kind::Cursors, Kind::Readouts});
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_the_cursors_page_leads);
    RUN_TEST(test_switching_a_pair_shows_it);
    RUN_TEST(test_switching_them_off_keeps_the_page);
    RUN_TEST(test_the_eye_keeps_its_pages);
    RUN_TEST(test_video_has_one_page);
    return UNITY_END();
}
