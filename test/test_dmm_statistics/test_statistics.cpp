// MIN, MAX and AVG over the controller's own packets, as recorded on a ZT703S and a ZT706S with the input
// left alone: the zeros it sends after a change of the voltage function or range (dmm::SwitchSettle),
// and the reading with the old range's digits that can come before them. The trend, the ampere-hours and
// moving inputs are in test_dmm_range_change.
#include "openosc/measurement/dmm/packet.hpp"
#include "openosc/measurement/dmm/session.hpp"
#include <cstdio>
#include <unity.h>

using namespace openosc;
using namespace openosc::dmm;

void setUp() {}
void tearDown() {}

namespace {
struct Meter {
    Session session;
    uint64_t now = 0;
    // A recorded packet, as SYST:DMM:PACK? prints it. The reading itself is always shown.
    void feed(const char *hex, double shown) {
        uint8_t bytes[Packet::Bytes];
        for (unsigned i = 0; i < sizeof bytes; ++i) {
            unsigned value = 0;
            TEST_ASSERT_EQUAL_INT(1, std::sscanf(hex + 2 * i, "%2x", &value));
            bytes[i] = uint8_t(value);
        }
        TEST_ASSERT_TRUE(session.accept(bytes, sizeof bytes, now += 164000));
        TEST_ASSERT_DOUBLE_WITHIN(1e-9, shown, session.displayed().primary.si);
    }
    void expect(unsigned count, double minimum, double maximum, double average) const {
        const auto &statistics = session.statistics();
        TEST_ASSERT_EQUAL_UINT(count, statistics.count());
        TEST_ASSERT_DOUBLE_WITHIN(1e-9, minimum, statistics.minimum());
        TEST_ASSERT_DOUBLE_WITHIN(1e-9, maximum, statistics.maximum());
        TEST_ASSERT_DOUBLE_WITHIN(1e-9, average, statistics.average());
    }
};
constexpr char AcMillivoltsZero[] = "FFEBEBFBEBEBEBEBFBEB0244080000000AC3"; // 00.000 mV
// ZT703S, AC mV, 250 mV to 25 mV: 014.84, then its digits as 01.481, a zero and the input again.
constexpr char Down250[] = "FF4EFF4E0AEB8ADFCF4E02400C0000000A73", Down25[] = "FF0AEF5E0AEB8ADFCF4E02400C0000000A2F",
               DownZero[] = "FFEBEBFBEBEB8ADFCF4E0240080000000A88", DownInput[] = "FFCF8A9A4E0AC7FF0AC70240FEFF00000A32";
constexpr char Zero250[] = "FFEBFBEBEBEBCFDFCF4E0240080000000ACD"; // 000.00 mV, AC.
} // namespace

void test_function_switch_zt703s() { // DC mV to AC mV, F4.
    Meter meter;
    meter.feed("FFC7AD1AEBEB000000000014080000000A8D", .000125);
    meter.feed(AcMillivoltsZero, 0);
    meter.feed("FFEBEBFBEBEBEBDFCF4E0244080000000AED", 0); // The frequency is measured already.
    TEST_ASSERT_EQUAL_UINT(0, meter.session.statistics().count());
    meter.feed("FF0AADD74E0AEBDFCF4E0244FEFF00000A21", .014521);
    meter.feed("FFC70AD74E0AEFDFCF4E0244FEFF00000A3F", .014515);
    meter.expect(2, .014515, .014521, .014518);
}
void test_function_switch_zt706s() {
    Meter meter;
    meter.feed("FF8A8A9F8FFB0000000000148E0000000AEC", -.003377);
    for (unsigned i = 0; i < 3; ++i) meter.feed(AcMillivoltsZero, 0);
    meter.feed("FFE74EFBE7EBCFDFCF4E0244FE0000000A23", .006046);
    meter.expect(1, .006046, .006046, .006046);
}
void test_range_step_keeps_the_period() { // RANGE to the next one, ZT706S.
    Meter meter;
    meter.feed("FFADC7FBE7EBEFDFCF4E0240FE0000000A7E", .006052);
    for (unsigned i = 0; i < 3; ++i) meter.feed("FFEBFBEBEBEBEFDFCF4E0240080000000AED", 0);
    meter.expect(1, .006052, .006052, .006052);
    meter.feed("FF8F1AE7EBEBEFDFCF4E0240080000000AAB", .00613);
    meter.expect(2, .006052, .00613, .006091);
}
void test_a_shifted_reading_goes_with_the_zero_behind_it() { // The old range's digits, the new one's point.
    Meter down;
    down.feed(Down250, .01484);
    down.feed(Down25, .001481);
    down.expect(1, .01484, .01484, .01484); // Deferred: the count never goes back.
    down.feed(DownZero, 0);
    down.expect(1, .01484, .01484, .01484);
    down.feed(DownInput, .014779);
    down.expect(2, .014779, .01484, .0148095);
    Meter up; // ZT706S, DC mV, 66 mV to 660 mV: -16.385 mV sent as -163.85 mV.
    up.feed("FF8A8A1AE71A000000000010FEFF03000A4D", -.016177);
    up.feed("FFC7FF8FE71A000000000010FEFF03000A75", -.16385);
    up.expect(1, -.016177, -.016177, -.016177);
    up.feed("FFEBFBEBEBEB000000000010080000000ACD", 0);
    up.feed("FF8F1A8A0AFB0000000000100C0000000A60", -.01713);
    up.expect(2, -.01713, -.016177, -.0166535);
    Meter still; // The zeros behind it are bounded as any others: the fourth one counts.
    still.feed(Down250, .01484);
    still.feed(Down25, .001481);
    for (unsigned i = 0; i < 3; ++i) still.feed(DownZero, 0);
    still.expect(1, .01484, .01484, .01484);
    still.feed(DownZero, 0);
    still.expect(2, 0, .01484, .00742);
}
void test_a_shifted_reading_counts_without_that_zero() { // The input may really have changed ten times.
    Meter number;
    number.feed(Down250, .01484);
    number.feed(Down25, .001481);
    number.feed(Down25, .001481);
    number.expect(3, .001481, .01484, .017802 / 3);
    number.feed(DownZero, 0); // Not a starting zero either.
    number.expect(4, 0, .01484, .017802 / 4);
    Meter overload;
    overload.feed(Down250, .01484);
    overload.feed(Down25, .001481);
    overload.feed("FF00000061EB000000000040000000000A97", 0);
    overload.expect(2, .001481, .01484, .0081605);
    overload.feed(DownZero, 0);
    overload.expect(3, 0, .01484, .016321 / 3);
    Meter range; // A zero of yet another range says nothing of it.
    range.feed(Down250, .01484);
    range.feed(Down25, .001481);
    range.feed(Zero250, 0);
    range.expect(2, .001481, .01484, .0081605);
    Meter unknown; // Nor does one without a point, whose range is not known: both count.
    unknown.feed(Down250, .01484);
    unknown.feed(Down25, .001481);
    unknown.feed("FFEBEBEBEBEB8ADFCF4E0240080000000A78", 0);
    unknown.expect(3, 0, .01484, .016321 / 3);
}
void test_a_real_change_before_a_zero_counts() { // At a range step or a function change, without the shift.
    struct Case { const char *before; double from; const char *after; double to; };
    static constexpr Case cases[] = {
        {"FF8F1AE7EBEBEFDFCF4E0240080000000AAB", .00613, Down25, .001481},           // Other digits.
        {Down250, .01484, "FF0AEF5E0AFB000000000040000000000AA8", -.001481},         // The other sign.
        {"FFAD5EEBEBEB000000000040000000000A1A", .00042, "FFAD4EFBEBEB000000000040000000000A1A", .000042}}; // Too few counts.
    for (const auto &c : cases) {
        Meter meter;
        meter.feed(c.before, c.from);
        meter.feed(c.after, c.to);
        meter.feed(DownZero, 0);
        meter.expect(3, c.to < 0 ? c.to : 0, c.from, (c.from + c.to) / 3);
    }
    Meter function; // AC mV to DC mV: the same digits in the neighbouring range.
    function.feed(Down250, .01484);
    function.feed("FF0AEF5E0AEB000000000010000000000A68", .001481);
    function.expect(1, .001481, .001481, .001481);
    function.feed("FFEBEBFBEBEB000000000014080000000AD1", 0);
    function.expect(2, 0, .001481, .0007405);
}
void test_a_deferred_reading_ends_with_its_period() {
    const auto deferred = [](Meter &meter) {
        meter.feed(Down250, .01484);
        meter.feed(Down25, .001481);
    };
    for (const bool relative : {false, true}) for (const bool zero : {false, true}) { // Reset statistics and REL.
        Meter meter;
        deferred(meter);
        if (relative) TEST_ASSERT_TRUE(meter.session.relative(true));
        else meter.session.resetStatistics();
        if (zero) meter.feed(DownZero, 0);
        TEST_ASSERT_EQUAL_UINT(0, meter.session.statistics().count());
        meter.feed(DownInput, .014779);
        meter.expect(1, .014779, .014779, .014779);
    }
    Meter held; // HOLD: the next packet still decides, nothing that comes under it counts.
    deferred(held);
    TEST_ASSERT_TRUE(held.session.hold(true));
    held.feed(DownZero, .001481);
    held.feed(DownInput, .001481);
    held.expect(1, .01484, .01484, .01484);
    TEST_ASSERT_TRUE(held.session.hold(false));
    held.feed(DownInput, .014779);
    held.expect(2, .014779, .01484, .0148095);
    Meter kept; // Taken before HOLD and proved real under it: it is in the period, once.
    deferred(kept);
    TEST_ASSERT_TRUE(kept.session.hold(true));
    for (unsigned i = 0; i < 3; ++i) kept.feed(Down25, .001481);
    kept.expect(2, .001481, .01484, .0081605);
}
void test_a_zero_input_counts() { // Zeros that last, and those without a change before them.
    constexpr char VoltsDcZero[] = "FFEBEBEBFBEB0000000000140800000002C9";
    Meter meter;
    meter.feed("FFC7AD1AEBEB000000000014080000000A8D", .000125);
    for (unsigned i = 0; i < 5; ++i) meter.feed(VoltsDcZero, 0);
    meter.expect(2, 0, 0, 0);
    meter.session.resetStatistics();
    meter.feed(VoltsDcZero, 0);
    meter.expect(1, 0, 0, 0);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_function_switch_zt703s);
    RUN_TEST(test_function_switch_zt706s);
    RUN_TEST(test_range_step_keeps_the_period);
    RUN_TEST(test_a_shifted_reading_goes_with_the_zero_behind_it);
    RUN_TEST(test_a_shifted_reading_counts_without_that_zero);
    RUN_TEST(test_a_real_change_before_a_zero_counts);
    RUN_TEST(test_a_deferred_reading_ends_with_its_period);
    RUN_TEST(test_a_zero_input_counts);
    return UNITY_END();
}
