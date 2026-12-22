// Leaving the DMM from the Ohm key group (include/openosc/measurement/dmm/exit_voltage.hpp, GitHub #691).
#include "openosc/measurement/dmm/exit_voltage.hpp"
#include <cstring>
#include <unity.h>

using namespace openosc;
using namespace openosc::dmm;

void setUp() {}
void tearDown() {}

namespace {
uint32_t sequence = 0;
Result packet(Kind kind, Quantity quantity, const char *unit) {
    Result result;
    result.kind = kind;
    result.sequence = ++sequence;
    result.primary.quantity = quantity;
    std::strncpy(result.unit, unit, sizeof result.unit - 1);
    return result;
}
Result ohms() { return packet(Kind::Resistance, Quantity::Resistance, "kOhm"); }
Result voltsDc() { return packet(Kind::Dc, Quantity::Voltage, "V"); }
Result voltsAc() { return packet(Kind::Ac, Quantity::Voltage, "V"); }
} // namespace

void test_the_ohm_group_needs_the_v_key() {
    TEST_ASSERT_TRUE(ExitToVoltage::needed(ohms()));
    TEST_ASSERT_TRUE(ExitToVoltage::needed(packet(Kind::Continuity, Quantity::Resistance, "Ohm")));
    TEST_ASSERT_TRUE(ExitToVoltage::needed(packet(Kind::Diode, Quantity::Voltage, "V")));
    TEST_ASSERT_TRUE(ExitToVoltage::needed(packet(Kind::DiodeWithBeeper, Quantity::Voltage, "V")));
    TEST_ASSERT_TRUE(ExitToVoltage::needed(packet(Kind::Capacitance, Quantity::Capacitance, "nF")));
}
void test_other_functions_leave_at_once() {
    TEST_ASSERT_FALSE(ExitToVoltage::needed(voltsDc()));
    TEST_ASSERT_FALSE(ExitToVoltage::needed(voltsAc()));
    TEST_ASSERT_FALSE(ExitToVoltage::needed(packet(Kind::Dc, Quantity::Voltage, "mV")));
    TEST_ASSERT_FALSE(ExitToVoltage::needed(packet(Kind::Dc, Quantity::Current, "mA")));
    TEST_ASSERT_FALSE(ExitToVoltage::needed(packet(Kind::Ac, Quantity::Current, "A")));
    TEST_ASSERT_FALSE(ExitToVoltage::needed(packet(Kind::Unknown, Quantity::Unknown, "")));
    TEST_ASSERT_FALSE(ExitToVoltage::needed(Result{})); // No reading yet.
}
void test_the_key_is_owed_until_sent() {
    ExitToVoltage exit;
    TEST_ASSERT_FALSE(exit.active());
    exit.begin();
    TEST_ASSERT_TRUE(exit.active());
    TEST_ASSERT_TRUE(exit.keyOwed());
    TEST_ASSERT_FALSE(exit.settled(voltsDc())); // A packet before the key went out is not its answer.
    TEST_ASSERT_FALSE(exit.expired(100000));    // No deadline before the key.
    exit.sent(1000);
    TEST_ASSERT_FALSE(exit.keyOwed());
    TEST_ASSERT_TRUE(exit.active());
}
void test_a_packet_outside_the_group_settles_it() {
    ExitToVoltage exit;
    exit.begin();
    exit.sent(1000);
    TEST_ASSERT_FALSE(exit.settled(ohms())); // The controller still shows the old function.
    TEST_ASSERT_FALSE(exit.settled(packet(Kind::Unknown, Quantity::Unknown, "")));
    TEST_ASSERT_TRUE(exit.settled(voltsDc()));
    TEST_ASSERT_TRUE(exit.settled(voltsAc())); // The V key may land on AC V: high impedance as well.
}
void test_the_deadline_runs_from_the_key() {
    ExitToVoltage exit;
    exit.begin();
    exit.sent(0xffffff00u); // Across the millisecond counter's wrap.
    TEST_ASSERT_FALSE(exit.expired(0xffffff00u + ExitToVoltage::DeadlineMs - 1));
    TEST_ASSERT_TRUE(exit.expired(0xffffff00u + ExitToVoltage::DeadlineMs));
    exit.end();
    TEST_ASSERT_FALSE(exit.active());
    TEST_ASSERT_FALSE(exit.expired(0xffffff00u + ExitToVoltage::DeadlineMs));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_the_ohm_group_needs_the_v_key);
    RUN_TEST(test_other_functions_leave_at_once);
    RUN_TEST(test_the_key_is_owed_until_sent);
    RUN_TEST(test_a_packet_outside_the_group_settles_it);
    RUN_TEST(test_the_deadline_runs_from_the_key);
    return UNITY_END();
}
