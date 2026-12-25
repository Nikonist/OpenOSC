// The DMM controller's start after a power-on (Functions::starting, FunctionSelector, GitHub #584 and #737):
// the frames recorded on entering the DMM from Scope, the same on a ZT703S and a ZT706S.
#include "openosc/measurement/dmm/function.hpp"
#include "openosc/measurement/dmm/packet.hpp"
#include <unity.h>

using namespace openosc;
using namespace openosc::dmm;

void setUp() {}
void tearDown() {}

namespace {
constexpr uint8_t Blank[Packet::Bytes] = {0xff, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x04, 0, 0, 0, 0, 0, 0x04};
constexpr uint8_t VoltsDc[Packet::Bytes] = {0xff, 0xeb, 0xeb, 0xeb, 0xfb, 0xeb, 0, 0, 0, 0, 0, 0x14, 0x08, 0, 0, 0, 0x02, 0xc9};
constexpr uint64_t ActivatedUs = 100000;
constexpr uint32_t BlankMs = 463, KnownMs = 1621;

Result decoded(const uint8_t (&bytes)[Packet::Bytes], uint32_t sequence, uint32_t atMs) {
    Result result;
    TEST_ASSERT_TRUE(Decoder::decode(bytes, sizeof bytes, result));
    result.sequence = sequence;
    result.timestampUs = uint64_t(atMs) * 1000;
    return result;
}
} // namespace

void test_only_the_blank_auto_frame_is_the_start() {
    auto blank = decoded(Blank, 1, BlankMs);
    TEST_ASSERT_TRUE(Functions::starting(blank));
    TEST_ASSERT_FALSE(Functions::starting(decoded(VoltsDc, 2, KnownMs)));
    TEST_ASSERT_FALSE(Functions::starting(Result{}));
    blank.range = RangeMode::Manual;
    TEST_ASSERT_FALSE(Functions::starting(blank));
}
void test_the_default_function_needs_no_key() {
    FunctionSelector selector;
    CommandGroup key;
    TEST_ASSERT_TRUE(selector.request(Function::VoltageDc, Result{}, 100, ActivatedUs));
    const auto blank = decoded(Blank, 1, BlankMs);
    for (uint32_t now = BlankMs; now < KnownMs; ++now) TEST_ASSERT_FALSE(selector.poll(blank, now, key));
    TEST_ASSERT_TRUE(selector.busy());
    TEST_ASSERT_FALSE(selector.poll(decoded(VoltsDc, 2, KnownMs), KnownMs, key));
    TEST_ASSERT_TRUE(selector.status() == DataStatus::Ok);
}
void test_another_function_waits_for_the_first_known_one() {
    FunctionSelector selector;
    CommandGroup key;
    TEST_ASSERT_TRUE(selector.request(Function::Resistance, Result{}, 100, ActivatedUs));
    TEST_ASSERT_FALSE(selector.poll(decoded(Blank, 1, BlankMs), BlankMs, key));
    TEST_ASSERT_TRUE(selector.poll(decoded(VoltsDc, 2, KnownMs), KnownMs, key));
    TEST_ASSERT_TRUE(key == CommandGroup::ResistanceGroup);
}
void test_a_start_that_never_ends_times_out() {
    FunctionSelector selector;
    CommandGroup key;
    TEST_ASSERT_TRUE(selector.request(Function::VoltageDc, Result{}, 100, ActivatedUs));
    const auto blank = decoded(Blank, 1, BlankMs);
    TEST_ASSERT_FALSE(selector.poll(blank, 100 + FunctionSelector::DeadlineMs - 1, key));
    TEST_ASSERT_TRUE(selector.busy());
    TEST_ASSERT_FALSE(selector.poll(blank, 100 + FunctionSelector::DeadlineMs, key));
    TEST_ASSERT_TRUE(selector.status() == DataStatus::Timeout);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_only_the_blank_auto_frame_is_the_start);
    RUN_TEST(test_the_default_function_needs_no_key);
    RUN_TEST(test_another_function_waits_for_the_first_known_one);
    RUN_TEST(test_a_start_that_never_ends_times_out);
    return UNITY_END();
}
