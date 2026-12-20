// cJTAG decoder (src/decode/protocols/cjtag.cpp) on synthetic TCKC/TMSC lines.
// TMSC is read at TCKC's rising edge; TMSC edges while TCKC is high are an escape. The connect
// sequences follow the OpenOCD ftdi driver (reset escape, three TMS 0 clocks, selection escape, OAC 1100
// EC 1000 CP 0000) and the SEGGER J-Link knowledge base (the long form, then STFMT 9 at control level 2).
#include "openosc/decode/protocols/cjtag.hpp"
#include "openosc/decode/table_text.hpp"
#include <cstring>
#include <unity.h>
#include <vector>

using namespace openosc;
using namespace openosc::decoding;
using namespace openosc::decoding::protocols;
using D = CjtagDecoder;

namespace {
ResultSet result;

struct Bus {
    std::vector<Transition> edges;
    uint32_t t = 1000, half = 20;
    int clock = 0, data = 0;
    void set(uint8_t channel, int level, uint32_t at) {
        int &line = channel == 0 ? clock : data;
        if (line == level) return;
        line = level;
        edges.push_back({at, uint8_t(level), channel});
    }
    // One TCKC cycle: TMSC set while TCKC is low, read at the rising edge.
    void cycle(unsigned value) {
        set(1, int(value & 1u), t + 2);
        set(0, 1, t + half);
        set(0, 0, t + 2 * half);
        t += 2 * half;
    }
    void cycles(uint64_t value, unsigned count) { for (unsigned i = 0; i < count; ++i) cycle(unsigned(value >> i) & 1u); }
    // `edges` TMSC toggles while TCKC is high, the first `firstAt` points after the rising edge;
    // `nearFall` adds one a point before the falling edge.
    void escape(unsigned toggles, bool nearFall = false, uint32_t firstAt = 8) {
        set(0, 1, t + half);
        uint32_t at = t + half + firstAt;
        for (unsigned i = 0; i < toggles; ++i, at += 4) set(1, data ^ 1, at);
        const uint32_t fall = at + 6;
        if (nearFall) set(1, data ^ 1, fall - 1);
        set(0, 0, fall);
        t = fall + half;
    }
    // OScan1: nTDI, TMS, TDO.
    void packet(unsigned tms, unsigned tdi = 0, unsigned tdo = 0) { cycle(!tdi); cycle(tms); cycle(tdo); }
    void packets(uint32_t tms, unsigned count) { for (unsigned i = 0; i < count; ++i) packet((tms >> i) & 1u); }
    // A shift of `bits` from Run-Test/Idle back to it, TDI and TDO LSB first.
    void oscanScan(bool ir, uint64_t tdi, uint64_t tdo, unsigned bits) {
        packet(1);
        if (ir) packet(1);
        packet(0); packet(0); // Capture, Shift.
        for (unsigned i = 0; i < bits; ++i) packet(i + 1 == bits, unsigned(tdi >> i) & 1u, unsigned(tdo >> i) & 1u);
        packet(1); packet(0); // Update, Idle.
    }
    // JScan0: a DR scan of `bits` Shift-DR clocks from Run-Test/Idle (0 bits: a ZBS).
    void standardDr(unsigned bits) {
        cycle(1); cycle(0);
        if (!bits) { cycle(1); cycle(1); cycle(0); return; } // Exit1, Update, Idle.
        cycle(0);
        for (unsigned i = 1; i < bits; ++i) cycle(0);
        cycle(1); cycle(1); cycle(0);
    }
};

void decode(const Bus &bus, uint32_t window = 1, bool atEnd = false) {
    D decoder;
    CjtagOptions options;
    options.windowPoints = window;
    TEST_ASSERT_TRUE(decoder.configure(options));
    result.reset(RecordKey{}, 0, Protocol::Cjtag);
    result.samplesPerSecond = Rational{100000000, 1};
    decoder.start(result, 0);
    decoder.initialLevel(1, 0);
    for (const auto &edge : bus.edges) decoder.feed(&edge, 1, result);
    decoder.finish(atEnd ? bus.edges.back().index + 1 : bus.t + 100, result);
}
// The index of the first event of `kind` with link type or scan type `sub` from `from` on, or -1.
int find(uint8_t kind, unsigned sub, unsigned from = 0) {
    for (unsigned i = from; i < result.count(); ++i) {
        const auto &e = result.event(i);
        if (e.kind == kind && (kind == CjtagLink ? D::link(e) : D::type(e)) == sub) return int(i);
    }
    return -1;
}
uint32_t word(const DecodeEvent &e, bool tdo) {
    uint32_t v = 0;
    const uint8_t *p = result.pool(e.payload);
    for (unsigned i = 0; i < e.count && i < 4; ++i) v |= uint32_t(p[2 * i + (tdo ? 1 : 0)]) << (8 * i);
    return v;
}
// A real capture: sigrok-dumps jtag/cjtag/cjtag_n305_sba_snippet.sr (public domain), 50 MHz, TCKC on
// probe 1 and TMSC on probe 2, samples 253930 to 605900. Each entry is the points since the previous
// edge times 2, plus the channel (0 TCKC, 1 TMSC); both lines start low. It holds a reset escape, a
// selection escape, OAC 1100 EC 1000 CP 0000, then OScan1 to a RISC-V debug transport: IR 0x10
// (dtmcs) and a 32-bit DR read of dtmcs (0x7071: version 1, 7 address bits).
const uint32_t N305[] = {
    24, 12, 18, 21, 23, 19, 23, 19, 23, 19, 23, 20, 18, 21, 23, 19, 23, 19, 23, 20, 18, 22, 18, 21, 22, 18,
    22, 18, 23, 20, 18, 22, 18, 22, 18, 21, 22, 18, 23, 20, 18, 22, 18, 22, 18, 22, 18, 662659, 50, 50, 50,
    50, 66, 3, 48, 17, 52, 48, 52, 48, 68, 1, 50, 17, 50, 50, 19, 50, 48, 68, 50, 17, 50, 50, 50, 50, 68, 1,
    48, 19, 50, 50, 50, 50, 66, 3, 48, 17, 52, 48, 19, 50, 50, 66, 50, 17, 52, 48, 19, 50, 50, 66, 50, 68, 48,
    52, 48, 68, 1, 50, 19, 48, 50, 50, 50, 68, 48, 68, 50, 50, 50, 66, 50, 68, 48, 52, 48, 68, 50, 66, 50, 50,
    50, 68, 48, 68, 50, 50, 50, 66, 3, 48, 19, 50, 48, 19, 50, 50, 66, 50, 19, 50, 48, 52, 48, 68, 3, 48, 66,
    50, 52, 48, 68, 50, 66, 50, 50, 50, 68, 48, 68, 50, 17, 50, 50, 68, 1, 48, 16148, 50, 50, 48, 68, 50, 66,
    50, 52, 48, 68, 50, 66, 50, 19, 50, 48, 68, 1, 50, 66, 50, 19, 50, 48, 68, 1, 50, 66, 50, 19, 50, 48, 68,
    1, 50, 66, 50, 19, 50, 48, 68, 1, 50, 66, 50, 19, 50, 48, 68, 1, 50, 66, 50, 19, 50, 48, 68, 1, 50, 17,
    50, 50, 17, 52, 48, 68, 50, 17, 50, 50, 50, 50, 68, 1, 48, 68, 50, 50, 50, 66, 50, 68, 48, 52, 48, 68, 50,
    66, 50, 19, 50, 48, 68, 1, 50, 66, 50, 50, 50, 68, 48, 68, 50, 17, 50, 50, 68, 1, 48, 68, 50, 17, 50, 50,
    68, 1, 48, 68, 50, 19, 48, 50, 68, 1, 48, 68, 50, 19, 48, 50, 68, 48, 19, 50, 50, 19, 48, 50, 68, 48, 19,
    50, 50, 19, 48, 50, 68, 48, 19, 50, 50, 19, 48, 50, 68, 1, 48, 68, 50, 19, 48, 50, 68, 1, 48, 68, 50, 19,
    48, 50, 68, 1, 50, 66, 50, 19, 50, 48, 68, 50, 17, 50, 50, 19, 50, 48, 68, 50, 17, 50, 50, 19, 50, 48, 68,
    50, 17, 50, 50, 19, 50, 48, 68, 50, 17, 50, 50, 19, 50, 48, 68, 50, 17, 50, 50, 19, 50, 48, 68, 1, 50, 66,
    50, 19, 50, 48, 68, 1, 50, 66, 50, 19, 50, 48, 68, 1, 50, 66, 50, 19, 50, 48, 68, 50, 17, 50, 50, 19, 50,
    48, 68, 50, 17, 50, 50, 19, 50, 48, 68, 50, 17, 50, 50, 19, 50, 48, 68, 50, 17, 50, 50, 19, 50, 48, 68,
    50, 17, 50, 50, 19, 50, 48, 68, 50, 17, 50, 50, 19, 50, 48, 68, 50, 17, 50, 50, 19, 50, 48, 68, 50, 17,
    50, 50, 19, 50, 48, 68, 50, 17, 50, 50, 19, 50, 48, 68, 50, 17, 52, 48, 19, 50, 50, 66, 50, 17, 52, 48,
    19, 50, 50, 66, 50, 17, 52, 48, 19, 50, 50, 66, 50, 17, 52, 48, 19, 50, 50, 66, 50, 17, 52, 48, 19, 50,
    50, 66, 50, 17, 52, 48, 19, 50, 50, 66, 50, 17, 52, 48, 52, 48, 68, 1, 50, 17, 50, 50, 19, 50, 48, 68, 50,
    17, 50, 50, 50, 50, 68, 1, 48, 19, 50, 50, 50, 50, 66, 3, 48, 17, 52, 48, 19, 50, 50, 66, 50, 17, 52, 48};

void openocdConnect(Bus &bus) {
    bus.escape(8);
    bus.cycles(0, 3);
    bus.escape(6);
    bus.cycles(0xC | 0x8 << 4, 12); // OAC 1100, EC 1000, CP 0000.
}
} // namespace

void setUp() {}
void tearDown() {}

void test_escape_classes_count_edges_odd_as_even() {
    const struct { unsigned toggles, expected; } cases[] = {
        {2, D::Custom}, {3, D::Custom}, {4, D::Deselection}, {5, D::Deselection},
        {6, D::Selection}, {7, D::Selection}, {8, D::Reset}, {10, D::Reset}, {13, D::Reset}};
    for (const auto &c : cases) {
        Bus bus;
        bus.escape(c.toggles);
        decode(bus);
        const int i = find(CjtagLink, D::Escape);
        TEST_ASSERT_TRUE(i >= 0);
        TEST_ASSERT_EQUAL_UINT(c.expected, D::escapeClass(result.event(unsigned(i))));
        TEST_ASSERT_EQUAL_UINT(c.toggles, D::edges(result.event(unsigned(i))));
    }
}

void test_one_edge_while_high_is_a_bit_not_an_escape() {
    Bus bus;
    bus.escape(8);
    bus.escape(1); // Read as TMS 0 at its rising edge: Test-Logic-Reset to Run-Test/Idle.
    decode(bus);
    TEST_ASSERT_EQUAL_INT(-1, find(CjtagLink, D::Escape, 1));
    const int move = find(CjtagScan, D::Move);
    TEST_ASSERT_TRUE(move >= 0);
    TEST_ASSERT_EQUAL_UINT(D::TestLogicReset, D::startState(result.event(unsigned(move))));
    TEST_ASSERT_EQUAL_UINT(D::RunTestIdle, D::endState(result.event(unsigned(move))));
}

void test_edge_beside_the_falling_edge_is_not_counted() {
    Bus bus;
    bus.escape(6, true); // Six toggles and the probe's next bit a point before TCKC falls.
    decode(bus, 4);
    const int i = find(CjtagLink, D::Escape);
    TEST_ASSERT_TRUE(i >= 0);
    TEST_ASSERT_EQUAL_UINT(D::Selection, D::escapeClass(result.event(unsigned(i))));
    TEST_ASSERT_TRUE(result.event(unsigned(i)).flags & Ambiguous);
}

void test_activity_before_the_first_escape_is_a_cut_region() {
    Bus bus;
    bus.cycles(0x5A5A, 16);
    bus.escape(8);
    decode(bus);
    TEST_ASSERT_EQUAL_HEX8(CjtagLink, result.event(0).kind);
    TEST_ASSERT_EQUAL_UINT(D::Region, D::link(result.event(0)));
    TEST_ASSERT_EQUAL_UINT(D::BeforeEscape, D::reason(result.event(0)));
    TEST_ASSERT_EQUAL_UINT(16, D::clocks(result.event(0)));
    TEST_ASSERT_TRUE(result.event(0).flags & DecodeEvent::Cut);
    TEST_ASSERT_EQUAL_STRING("CUT", TableText::code(result.event(0)));
}

void test_standard_format_follows_the_tap_from_tms() {
    Bus bus;
    bus.escape(8);
    bus.cycles(0x1F, 5); // Stays in Test-Logic-Reset.
    bus.cycle(0);        // Run-Test/Idle.
    bus.cycles(0x0, 0);
    // An IR scan of 4 bits: 1 1 0 0, three Shift-IR 0s and the 1 to Exit1, 1 Update, 0 Idle.
    for (unsigned v : {1u, 1u, 0u, 0u, 0u, 0u, 0u, 1u, 1u, 0u}) bus.cycle(v);
    decode(bus);
    const int ir = find(CjtagScan, D::Ir);
    TEST_ASSERT_TRUE(ir >= 0);
    const auto &e = result.event(unsigned(ir));
    TEST_ASSERT_EQUAL_UINT(4, D::bits(e));
    TEST_ASSERT_FALSE(D::values(e));
    TEST_ASSERT_EQUAL_UINT(D::RunTestIdle, D::startState(e));
    TEST_ASSERT_EQUAL_UINT(D::RunTestIdle, D::endState(e));
    TEST_ASSERT_EQUAL_UINT8(0, e.count);
}

void test_openocd_activation_then_oscan1_scans() {
    Bus bus;
    openocdConnect(bus);
    bus.packet(0); // Test-Logic-Reset after the reset escape, then Run-Test/Idle.
    bus.oscanScan(true, 0xC, 0x1, 4);
    bus.oscanScan(false, 0, 0x4BA00477, 32);
    decode(bus);
    const int act = find(CjtagLink, D::Activation);
    TEST_ASSERT_TRUE(act >= 0);
    const auto &a = result.event(unsigned(act));
    TEST_ASSERT_EQUAL_UINT(0xC, D::oac(a));
    TEST_ASSERT_EQUAL_UINT(0x8, D::ec(a));
    TEST_ASSERT_EQUAL_UINT(0x0, D::cp(a));
    TEST_ASSERT_EQUAL_UINT(12, D::activationBits(a));
    TEST_ASSERT_EQUAL_INT(-1, find(CjtagLink, D::Region, unsigned(act))); // The TAP state is known.
    const int ir = find(CjtagScan, D::Ir);
    TEST_ASSERT_TRUE(ir >= 0);
    const auto &i = result.event(unsigned(ir));
    TEST_ASSERT_TRUE(D::values(i));
    TEST_ASSERT_EQUAL_UINT(4, D::bits(i));
    TEST_ASSERT_EQUAL_HEX32(0xC, word(i, false));
    TEST_ASSERT_EQUAL_HEX32(0x1, word(i, true));
    const int dr = find(CjtagScan, D::Dr);
    TEST_ASSERT_TRUE(dr >= 0);
    const auto &d = result.event(unsigned(dr));
    TEST_ASSERT_EQUAL_UINT(32, D::bits(d));
    TEST_ASSERT_EQUAL_UINT8(4, d.count);
    TEST_ASSERT_EQUAL_HEX32(0x4BA00477, word(d, true));
    TEST_ASSERT_EQUAL_HEX32(0, word(d, false));
    TEST_ASSERT_EQUAL_UINT16(0, d.flags);
    // The table: ID IR, DATA "4b C/1"; the DR row's TDO.
    char line[TableText::Capacity];
    TableText::Unit unit;
    TableText::row(result, unsigned(ir), unit, false, line);
    TEST_ASSERT_NOT_NULL(std::strstr(line, "IR"));
    TEST_ASSERT_NOT_NULL(std::strstr(line, "4b C/1"));
    TableText::detail(result, unsigned(dr), Settings{}, 7, line);
    TEST_ASSERT_NOT_NULL(std::strstr(line, "TDO 4BA00477"));
    TableText::label(result, unsigned(dr), line, sizeof line);
    TEST_ASSERT_EQUAL_STRING("DR32", line);
}

void test_selection_without_a_reset_waits_for_five_tms_1() {
    Bus bus;
    bus.escape(4); // Deselection, then selection: the TAP state is not known.
    bus.escape(6);
    bus.cycles(0xC | 0x8 << 4, 12);
    bus.packets(0x1F, 5);
    bus.packet(0);
    bus.oscanScan(true, 0x5, 0x1, 4);
    decode(bus);
    const int act = find(CjtagLink, D::Activation);
    TEST_ASSERT_TRUE(act >= 0);
    const int sync = find(CjtagLink, D::Region, unsigned(act));
    TEST_ASSERT_TRUE(sync >= 0);
    TEST_ASSERT_EQUAL_UINT(D::Unsynced, D::reason(result.event(unsigned(sync))));
    TEST_ASSERT_EQUAL_UINT(15, D::clocks(result.event(unsigned(sync)))); // Five packets of three clocks.
    const int ir = find(CjtagScan, D::Ir);
    TEST_ASSERT_TRUE(ir > sync);
    TEST_ASSERT_EQUAL_HEX32(0x5, word(result.event(unsigned(ir)), false));
}

void test_jscan0_scan_before_the_selection_waits_for_five_tms_1() {
    Bus bus;
    bus.escape(8);
    bus.cycle(0);
    bus.standardDr(4); // TMS 1 in JScan0: Test-Logic-Reset is no longer assumed.
    bus.escape(6);
    bus.cycles(0xC | 0x8 << 4, 12);
    bus.packets(0x1F, 5);
    decode(bus);
    const int act = find(CjtagLink, D::Activation);
    TEST_ASSERT_TRUE(act >= 0);
    const int sync = find(CjtagLink, D::Region, unsigned(act));
    TEST_ASSERT_TRUE(sync >= 0);
    TEST_ASSERT_EQUAL_UINT(D::Unsynced, D::reason(result.event(unsigned(sync))));
}

void test_jlink_long_form_and_stfmt_switch_to_oscan1() {
    Bus bus;
    bus.escape(10);
    bus.cycles(0x3FFFFF, 22); // Test-Logic-Reset.
    bus.cycle(0);             // Run-Test/Idle.
    bus.escape(7);
    bus.cycles(0, 36);        // OAC 0, EC 0, 24 register bits 0, CP 0.
    bus.standardDr(0); bus.standardDr(0); // Two ZBS: control level 2.
    bus.standardDr(1);        // Lock.
    bus.standardDr(1); bus.standardDr(1); // STC1 1.
    bus.standardDr(3); bus.standardDr(9); // STFMT 9: OScan1.
    bus.cycles(0, 4);         // Check packet.
    bus.oscanScan(true, 0x5, 0x1, 4);
    decode(bus);
    const int act = find(CjtagLink, D::Activation);
    TEST_ASSERT_TRUE(act >= 0);
    TEST_ASSERT_TRUE(D::longForm(result.event(unsigned(act))));
    TEST_ASSERT_EQUAL_UINT(36, D::activationBits(result.event(unsigned(act))));
    const int zbs1 = find(CjtagScan, D::Zbs), zbs2 = find(CjtagScan, D::Zbs, unsigned(zbs1) + 1);
    TEST_ASSERT_TRUE(zbs1 >= 0 && zbs2 >= 0);
    TEST_ASSERT_EQUAL_UINT(1, D::level(result.event(unsigned(zbs1))));
    TEST_ASSERT_EQUAL_UINT(2, D::level(result.event(unsigned(zbs2))));
    const int lock = find(CjtagScan, D::Lock);
    TEST_ASSERT_TRUE(lock > zbs2);
    unsigned commands[4] = {0, 0, 0, 0}, n = 0;
    for (int i = find(CjtagScan, D::Command); i >= 0 && n < 4; i = find(CjtagScan, D::Command, unsigned(i) + 1)) commands[n++] = unsigned(i);
    TEST_ASSERT_EQUAL_UINT(4, n);
    TEST_ASSERT_EQUAL_UINT(1, D::part(result.event(commands[2])));
    TEST_ASSERT_EQUAL_UINT(3, D::bits(result.event(commands[2])));
    TEST_ASSERT_EQUAL_UINT(2, D::part(result.event(commands[3])));
    TEST_ASSERT_EQUAL_UINT(3, D::opcode(result.event(commands[3])));
    TEST_ASSERT_EQUAL_UINT(9, D::bits(result.event(commands[3])));
    const int format = find(CjtagLink, D::Format);
    TEST_ASSERT_TRUE(format > int(commands[3]));
    TEST_ASSERT_EQUAL_UINT(D::Oscan1, D::format(result.event(unsigned(format))));
    // The IR scan after it: in OScan1, still at control level 2 (an IR scan leaves it).
    const int ir = find(CjtagScan, D::Ir, unsigned(format));
    TEST_ASSERT_TRUE(ir >= 0);
    TEST_ASSERT_TRUE(D::values(result.event(unsigned(ir))));
    TEST_ASSERT_EQUAL_HEX32(0x5, word(result.event(unsigned(ir)), false));
    TEST_ASSERT_EQUAL_HEX32(0x1, word(result.event(unsigned(ir)), true));
    char line[TableText::Capacity];
    TableText::Unit unit;
    TableText::row(result, commands[3], unit, false, line);
    TEST_ASSERT_NOT_NULL(std::strstr(line, "STFMT 9 OScan1"));
}

void test_stfmt_to_another_format_is_not_decoded() {
    Bus bus;
    openocdConnect(bus);
    bus.packets(0x1F, 5);
    bus.packet(0);
    // Two ZBS, lock, STFMT 10 in OScan1.
    for (unsigned k = 0; k < 2; ++k) { bus.packet(1); bus.packet(0); bus.packet(1); bus.packet(1); bus.packet(0); }
    bus.oscanScan(false, 0, 0, 1);
    bus.oscanScan(false, 0, 0, 3);
    bus.oscanScan(false, 0, 0, 10);
    bus.cycles(0x3, 30);
    decode(bus);
    const int notDecoded = find(CjtagLink, D::Region, 1u + unsigned(find(CjtagLink, D::Activation)));
    TEST_ASSERT_TRUE(notDecoded >= 0);
    const auto &e = result.event(unsigned(notDecoded));
    TEST_ASSERT_EQUAL_UINT(D::NotDecoded, D::reason(e));
    TEST_ASSERT_EQUAL_UINT(10, D::format(e));
    TEST_ASSERT_EQUAL_UINT(30, D::clocks(e));
    TEST_ASSERT_EQUAL_STRING("N/C", TableText::code(e));
    TEST_ASSERT_EQUAL_INT(-1, find(CjtagScan, D::Dr, unsigned(notDecoded)));
}

void test_escape_inside_a_scan_cuts_it() {
    Bus bus;
    openocdConnect(bus);
    bus.packets(0x1F, 5);
    bus.packet(0);
    bus.packet(1); bus.packet(0); bus.packet(0); // Into Shift-DR.
    for (unsigned i = 0; i < 9; ++i) bus.packet(0, 1, 1);
    bus.cycle(1);   // Half a packet.
    bus.escape(4);  // Deselection.
    bus.cycles(0, 7);
    decode(bus);
    const int dr = find(CjtagScan, D::Dr);
    TEST_ASSERT_TRUE(dr >= 0);
    TEST_ASSERT_TRUE(result.event(unsigned(dr)).flags & DecodeEvent::Cut);
    TEST_ASSERT_EQUAL_UINT(9, D::bits(result.event(unsigned(dr))));
    TEST_ASSERT_EQUAL_HEX32(0x1FF, word(result.event(unsigned(dr)), false));
    const int esc = find(CjtagLink, D::Escape, unsigned(dr));
    TEST_ASSERT_EQUAL_UINT(D::Deselection, D::escapeClass(result.event(unsigned(esc))));
    const int offline = find(CjtagLink, D::Region, unsigned(esc));
    TEST_ASSERT_EQUAL_UINT(D::Offline, D::reason(result.event(unsigned(offline))));
    TEST_ASSERT_EQUAL_UINT(7, D::clocks(result.event(unsigned(offline))));
}

void test_unknown_activation_code_is_not_decoded() {
    Bus bus;
    bus.escape(8);
    bus.cycle(0);
    bus.escape(6);
    bus.cycles(0x5 | 0x3 << 4, 12);
    bus.cycles(0x2A, 9);
    decode(bus);
    const int act = find(CjtagLink, D::Activation);
    TEST_ASSERT_EQUAL_UINT(5, D::oac(result.event(unsigned(act))));
    const int region = find(CjtagLink, D::Region, unsigned(act));
    TEST_ASSERT_TRUE(region >= 0);
    TEST_ASSERT_EQUAL_UINT(D::UnknownActivation, D::reason(result.event(unsigned(region))));
    TEST_ASSERT_EQUAL_UINT(9, D::clocks(result.event(unsigned(region))));
}

void test_record_ending_inside_the_activation_is_cut() {
    Bus bus;
    bus.escape(8);
    bus.escape(6);
    bus.cycles(0x3, 5);
    decode(bus);
    const int act = find(CjtagLink, D::Activation);
    TEST_ASSERT_TRUE(act >= 0);
    TEST_ASSERT_EQUAL_UINT(5, D::activationBits(result.event(unsigned(act))));
    TEST_ASSERT_TRUE(result.event(unsigned(act)).flags & DecodeEvent::Cut);
}

void test_fast_clock_is_flagged_fs_low() {
    Bus bus;
    bus.half = 2;
    bus.escape(8);
    bus.cycle(0);
    bus.cycle(1);
    bus.cycle(0);
    decode(bus);
    // The escape's high phase is long; the three 2-point clocks after it are flagged.
    TEST_ASSERT_EQUAL_UINT(3, result.count());
    TEST_ASSERT_EQUAL_UINT8(CjtagLink, result.event(0).kind);
    TEST_ASSERT_EQUAL_UINT16(0, result.event(0).flags & FsLow);
    for (unsigned i = 1; i < 3; ++i) {
        TEST_ASSERT_EQUAL_UINT8(CjtagScan, result.event(i).kind);
        TEST_ASSERT_TRUE(result.event(i).flags & FsLow);
    }
    TEST_ASSERT_EQUAL_UINT(D::TestLogicReset, D::startState(result.event(1)));
    TEST_ASSERT_EQUAL_UINT(D::RunTestIdle, D::endState(result.event(1)));
}

void test_sigrok_capture_of_a_risc_v_debug_transport() {
    std::vector<Transition> edges;
    uint32_t at = 0;
    uint8_t line[2] = {0, 0};
    for (uint32_t v : N305) {
        at += v >> 1;
        const uint8_t channel = uint8_t(v & 1u);
        line[channel] ^= 1u;
        edges.push_back({at, line[channel], channel});
    }
    D decoder;
    TEST_ASSERT_TRUE(decoder.configure(CjtagOptions{}));
    result.reset(RecordKey{}, 0, Protocol::Cjtag);
    result.samplesPerSecond = Rational{50000000, 1};
    decoder.start(result, 0);
    decoder.initialLevel(0, 0);
    decoder.initialLevel(1, 0);
    for (const auto &e : edges) decoder.feed(&e, 1, result);
    decoder.finish(at + 100, result);
    TEST_ASSERT_EQUAL_UINT32(0, result.lost());
    // The clock before the first escape, two escapes, the activation, then the TAP.
    const int reset = find(CjtagLink, D::Escape);
    TEST_ASSERT_TRUE(reset >= 0);
    TEST_ASSERT_EQUAL_UINT(D::Reset, D::escapeClass(result.event(unsigned(reset))));
    TEST_ASSERT_EQUAL_UINT(8, D::edges(result.event(unsigned(reset))));
    const int select = find(CjtagLink, D::Escape, unsigned(reset) + 1);
    TEST_ASSERT_EQUAL_UINT(D::Selection, D::escapeClass(result.event(unsigned(select))));
    TEST_ASSERT_EQUAL_UINT(6, D::edges(result.event(unsigned(select))));
    const int act = find(CjtagLink, D::Activation);
    TEST_ASSERT_EQUAL_INT(select + 1, act);
    const auto &a = result.event(unsigned(act));
    TEST_ASSERT_EQUAL_UINT(0xC, D::oac(a));
    TEST_ASSERT_EQUAL_UINT(0x8, D::ec(a));
    TEST_ASSERT_EQUAL_UINT(0x0, D::cp(a));
    TEST_ASSERT_EQUAL_INT(-1, find(CjtagLink, D::Region, unsigned(act)));
    // Test-Logic-Reset to Run-Test/Idle, then three scans, each back in Run-Test/Idle.
    const struct { unsigned type, bits; uint32_t tdi, tdo; } scans[] = {
        {D::Ir, 7, 0x7F, 0x61}, {D::Ir, 5, 0x10, 0x1F}, {D::Dr, 32, 0, 0x7071}};
    unsigned i = unsigned(act) + 1;
    TEST_ASSERT_EQUAL_UINT(D::Move, D::type(result.event(i)));
    TEST_ASSERT_EQUAL_UINT(D::TestLogicReset, D::startState(result.event(i)));
    TEST_ASSERT_EQUAL_UINT(D::RunTestIdle, D::endState(result.event(i)));
    for (const auto &s : scans) {
        const auto &e = result.event(++i);
        TEST_ASSERT_EQUAL_UINT8(CjtagScan, e.kind);
        TEST_ASSERT_EQUAL_UINT(s.type, D::type(e));
        TEST_ASSERT_EQUAL_UINT(s.bits, D::bits(e));
        TEST_ASSERT_EQUAL_UINT(D::RunTestIdle, D::startState(e));
        TEST_ASSERT_EQUAL_UINT(D::RunTestIdle, D::endState(e));
        TEST_ASSERT_TRUE(D::values(e));
        TEST_ASSERT_EQUAL_HEX32(s.tdi, word(e, false));
        TEST_ASSERT_EQUAL_HEX32(s.tdo, word(e, true));
        TEST_ASSERT_EQUAL_UINT16(0, e.flags);
    }
    TEST_ASSERT_EQUAL_UINT(i + 1, result.count());
}

void test_tap_state_table_is_ieee_1149_1() {
    // IEEE 1149.1 figure 6-1: the next state for TMS 0 and TMS 1, in State order.
    const unsigned expected[16][2] = {
        {D::RunTestIdle, D::TestLogicReset}, {D::RunTestIdle, D::SelectDr}, {D::CaptureDr, D::SelectIr},
        {D::ShiftDr, D::Exit1Dr}, {D::ShiftDr, D::Exit1Dr}, {D::PauseDr, D::UpdateDr},
        {D::PauseDr, D::Exit2Dr}, {D::ShiftDr, D::UpdateDr}, {D::RunTestIdle, D::SelectDr},
        {D::CaptureIr, D::TestLogicReset}, {D::ShiftIr, D::Exit1Ir}, {D::ShiftIr, D::Exit1Ir},
        {D::PauseIr, D::UpdateIr}, {D::PauseIr, D::Exit2Ir}, {D::ShiftIr, D::UpdateIr},
        {D::RunTestIdle, D::SelectDr}};
    for (unsigned state = 0; state < 16; ++state)
        for (unsigned tms = 0; tms < 2; ++tms) TEST_ASSERT_EQUAL_UINT(expected[state][tms], D::nextState(state, tms));
    TEST_ASSERT_EQUAL_UINT(D::Unknown, D::nextState(D::Unknown, 1));
}

void test_scan_longer_than_one_segment_carries_its_fields_in_every_segment() {
    Bus bus;
    openocdConnect(bus);
    bus.packet(0);
    bus.packet(1); bus.packet(0); bus.packet(0); // Select-DR, Capture-DR, Shift-DR.
    const unsigned bits = 2100;                  // 263 elements: two segments.
    for (unsigned i = 0; i < bits; ++i) bus.packet(i + 1 == bits, 1, i & 1u);
    bus.packet(1); bus.packet(0);
    decode(bus);
    unsigned segments = 0;
    int first = -1;
    for (unsigned i = 0; i < result.count(); ++i) {
        const auto &e = result.event(i);
        if (e.kind != CjtagScan || D::type(e) == D::Move) continue;
        if (first < 0) first = int(i);
        ++segments;
        TEST_ASSERT_EQUAL_UINT(D::Dr, D::type(e));
        TEST_ASSERT_EQUAL_UINT(bits, D::bits(e));
        TEST_ASSERT_EQUAL_UINT(D::RunTestIdle, D::startState(e));
        TEST_ASSERT_EQUAL_UINT(D::RunTestIdle, D::endState(e));
        TEST_ASSERT_EQUAL(segments > 1, (e.flags & DecodeEvent::Continued) != 0);
    }
    TEST_ASSERT_EQUAL_UINT(2, segments);
    TEST_ASSERT_EQUAL_UINT8(255, result.event(unsigned(first)).count);
    TEST_ASSERT_EQUAL_HEX32(0xFFFFFFFF, word(result.event(unsigned(first)), false));
    TEST_ASSERT_EQUAL_HEX32(0xAAAAAAAA, word(result.event(unsigned(first)), true));
    // The first row holds 2040 of the 2100 bits: its value is marked as a part.
    char line[TableText::Capacity];
    TableText::Unit unit;
    TableText::row(result, unsigned(first), unit, false, line);
    TEST_ASSERT_NOT_NULL(std::strstr(line, "2100b ..."));
}

void test_second_selection_without_a_reset_waits_for_five_tms_1() {
    Bus bus;
    openocdConnect(bus);
    bus.packet(0);
    bus.oscanScan(true, 0x5, 0x1, 4);
    bus.escape(6); // Selection again, no reset: OpenOCD's Test-Logic-Reset no longer applies.
    bus.cycles(0xC | 0x8 << 4, 12);
    bus.packets(0x1F, 5);
    decode(bus);
    const int second = find(CjtagLink, D::Activation, 1u + unsigned(find(CjtagLink, D::Activation)));
    TEST_ASSERT_TRUE(second >= 0);
    const int sync = find(CjtagLink, D::Region, unsigned(second));
    TEST_ASSERT_TRUE(sync >= 0);
    TEST_ASSERT_EQUAL_UINT(D::Unsynced, D::reason(result.event(unsigned(sync))));
}

void test_jscan0_activation_after_deselection_does_not_keep_a_stale_state() {
    Bus bus;
    bus.escape(10);
    bus.cycles(0x1F, 5);
    bus.cycle(0);
    bus.cycle(1); bus.cycle(0); bus.cycle(0); bus.cycle(0); // Into Shift-DR, then cut.
    bus.escape(4);     // Deselection: the TAP may move while this decoder does not follow it.
    bus.escape(6);
    bus.cycles(0, 36); // The long form, all zero: JScan0.
    bus.cycles(0x1F, 5);
    decode(bus);
    const int act = find(CjtagLink, D::Activation);
    TEST_ASSERT_TRUE(act >= 0);
    const int sync = find(CjtagLink, D::Region, unsigned(act));
    TEST_ASSERT_TRUE(sync >= 0);
    TEST_ASSERT_EQUAL_UINT(D::Unsynced, D::reason(result.event(unsigned(sync))));
    TEST_ASSERT_EQUAL_UINT(5, D::clocks(result.event(unsigned(sync))));
    TEST_ASSERT_EQUAL_INT(-1, find(CjtagScan, D::Move, unsigned(act)));
}

void test_stfmt_0_in_oscan1_returns_to_jscan0() {
    Bus bus;
    openocdConnect(bus);
    bus.packet(0);
    for (unsigned k = 0; k < 2; ++k) { bus.packet(1); bus.packet(0); bus.packet(1); bus.packet(1); bus.packet(0); }
    bus.oscanScan(false, 0, 0, 1);                                         // Lock.
    bus.oscanScan(false, 0, 0, 3);                                         // STFMT.
    bus.packet(1); bus.packet(0); bus.packet(1); bus.packet(1); bus.packet(0); // ZBS: format 0.
    bus.cycles(0x1F, 5);
    bus.cycle(0);
    bus.standardDr(4);
    decode(bus);
    for (int i = find(CjtagLink, D::Region); i >= 0; i = find(CjtagLink, D::Region, unsigned(i) + 1))
        TEST_ASSERT_NOT_EQUAL(D::NotDecoded, D::reason(result.event(unsigned(i))));
    const int format = find(CjtagLink, D::Format);
    TEST_ASSERT_TRUE(format >= 0);
    TEST_ASSERT_EQUAL_UINT(D::Jscan0, D::format(result.event(unsigned(format))));
    const int dr = find(CjtagScan, D::Dr, unsigned(format));
    TEST_ASSERT_TRUE(dr >= 0);
    TEST_ASSERT_EQUAL_UINT(4, D::bits(result.event(unsigned(dr))));
    TEST_ASSERT_FALSE(D::values(result.event(unsigned(dr))));
}

void test_custom_escape_with_an_edge_beside_the_rising_edge() {
    Bus bus;
    bus.escape(8);
    bus.cycle(0);
    bus.escape(2, false, 2); // The first edge 2 points after the rising edge: inside a 4-point window.
    decode(bus, 4);
    const int reset = find(CjtagLink, D::Escape);
    const int custom = find(CjtagLink, D::Escape, unsigned(reset) + 1);
    TEST_ASSERT_TRUE(custom >= 0);
    const auto &e = result.event(unsigned(custom));
    TEST_ASSERT_EQUAL_UINT(D::Custom, D::escapeClass(e));
    TEST_ASSERT_EQUAL_UINT(2, D::edges(e));
    TEST_ASSERT_TRUE(e.flags & Ambiguous);
}

void test_scan_goes_on_through_pause_states() {
    Bus bus;
    bus.escape(8);
    bus.cycle(0);
    // JScan0 DR: Select, Capture, Shift, Shift, Exit1, Pause, Pause, Exit2, Shift, Exit1, Update, Idle.
    for (unsigned tms : {1u, 0u, 0u, 0u, 1u, 0u, 0u, 1u, 0u, 1u, 1u, 0u}) bus.cycle(tms);
    bus.escape(8);
    bus.escape(6);
    bus.cycles(0xC | 0x8 << 4, 12);
    bus.packet(0);
    // OScan1 IR: Select-DR, Select-IR, Capture, Shift; TDI 1, 0 (Exit1), Pause, Exit2, Shift; TDI 1,
    // 1 (Exit1).
    bus.packet(1); bus.packet(1); bus.packet(0); bus.packet(0);
    bus.packet(0, 1, 1); bus.packet(1, 0, 0);
    bus.packet(0); bus.packet(1); bus.packet(0);
    bus.packet(0, 1, 0); bus.packet(1, 1, 1);
    bus.packet(1); bus.packet(0); // Update-IR, Idle.
    decode(bus);
    const int dr = find(CjtagScan, D::Dr);
    TEST_ASSERT_TRUE(dr >= 0);
    TEST_ASSERT_EQUAL_UINT(3, D::bits(result.event(unsigned(dr))));
    TEST_ASSERT_EQUAL_UINT(D::RunTestIdle, D::startState(result.event(unsigned(dr))));
    TEST_ASSERT_EQUAL_UINT(D::RunTestIdle, D::endState(result.event(unsigned(dr))));
    const int ir = find(CjtagScan, D::Ir);
    TEST_ASSERT_TRUE(ir >= 0);
    const auto &e = result.event(unsigned(ir));
    TEST_ASSERT_EQUAL_UINT(4, D::bits(e));
    TEST_ASSERT_EQUAL_UINT(D::RunTestIdle, D::endState(e));
    TEST_ASSERT_EQUAL_HEX32(0xD, word(e, false)); // TDI 1, 0, 1, 1 (first bit in bit 0).
    TEST_ASSERT_EQUAL_HEX32(0x9, word(e, true));  // TDO 1, 0, 0, 1.
    TEST_ASSERT_EQUAL_INT(-1, find(CjtagScan, D::Ir, unsigned(ir) + 1));
}

void test_reset_escape_at_the_record_end() {
    Bus whole;
    whole.escape(8);
    decode(whole);
    TEST_ASSERT_EQUAL_UINT(1, result.count());
    TEST_ASSERT_EQUAL_UINT(D::Reset, D::escapeClass(result.event(0)));
    TEST_ASSERT_EQUAL_UINT16(0, result.event(0).flags);
    // The record ends with TCKC still high after the edges: the escape is shown, cut short.
    Bus cut;
    cut.set(0, 1, cut.t + cut.half);
    for (unsigned i = 0; i < 8; ++i) cut.set(1, cut.data ^ 1, cut.t + cut.half + 8 + 4 * i);
    decode(cut, 1, true);
    TEST_ASSERT_EQUAL_UINT(1, result.count());
    TEST_ASSERT_EQUAL_UINT(D::Reset, D::escapeClass(result.event(0)));
    TEST_ASSERT_TRUE(result.event(0).flags & DecodeEvent::Cut);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_escape_classes_count_edges_odd_as_even);
    RUN_TEST(test_one_edge_while_high_is_a_bit_not_an_escape);
    RUN_TEST(test_edge_beside_the_falling_edge_is_not_counted);
    RUN_TEST(test_activity_before_the_first_escape_is_a_cut_region);
    RUN_TEST(test_standard_format_follows_the_tap_from_tms);
    RUN_TEST(test_openocd_activation_then_oscan1_scans);
    RUN_TEST(test_selection_without_a_reset_waits_for_five_tms_1);
    RUN_TEST(test_jscan0_scan_before_the_selection_waits_for_five_tms_1);
    RUN_TEST(test_jlink_long_form_and_stfmt_switch_to_oscan1);
    RUN_TEST(test_stfmt_to_another_format_is_not_decoded);
    RUN_TEST(test_escape_inside_a_scan_cuts_it);
    RUN_TEST(test_unknown_activation_code_is_not_decoded);
    RUN_TEST(test_record_ending_inside_the_activation_is_cut);
    RUN_TEST(test_fast_clock_is_flagged_fs_low);
    RUN_TEST(test_sigrok_capture_of_a_risc_v_debug_transport);
    RUN_TEST(test_tap_state_table_is_ieee_1149_1);
    RUN_TEST(test_scan_longer_than_one_segment_carries_its_fields_in_every_segment);
    RUN_TEST(test_second_selection_without_a_reset_waits_for_five_tms_1);
    RUN_TEST(test_jscan0_activation_after_deselection_does_not_keep_a_stale_state);
    RUN_TEST(test_stfmt_0_in_oscan1_returns_to_jscan0);
    RUN_TEST(test_custom_escape_with_an_edge_beside_the_rising_edge);
    RUN_TEST(test_scan_goes_on_through_pause_states);
    RUN_TEST(test_reset_escape_at_the_record_end);
    return UNITY_END();
}
