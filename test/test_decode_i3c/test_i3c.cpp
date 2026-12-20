// MIPI I3C SDR (src/decode/protocols/i3c.cpp) and its text (src/decode/table_text.cpp) and CSV columns.
// Synthetic SDA (CH1) and SCL (CH2) as test_decode_i2c: 20 points a bit, SDA changing 5 points into SCL
// low. The ENTDAA values are the worked example of ST AN5879 (dynamic address 0x32, PAR 0, BCR 07, DCR
// 44); the T-bit examples (0x0F T 1, 0xF2 T 0) are from the same note. No real I3C capture was found
// to test against (sigrok-dumps has none).
#include "openosc/decode/export/csv_stream.hpp"
#include "openosc/decode/protocols/i3c.hpp"
#include "openosc/decode/settings.hpp"
#include "openosc/decode/table_text.hpp"
#include <unity.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

using namespace openosc::decoding;
using namespace openosc::decoding::protocols;

namespace {
ResultSet result;
using D = I3cDecoder;

struct Bus {
    std::vector<Transition> edges;
    uint32_t t = 100, q = 5; // q: a quarter bit.
    int sda = 1, scl = 1;
    void set(uint8_t channel, int level, uint32_t at) {
        int &line = channel == 0 ? sda : scl;
        if (line == level) return;
        line = level;
        edges.push_back({at, uint8_t(level), channel});
    }
    void start() { set(0, 0, t); set(1, 0, t + 2 * q); t += 2 * q; }
    void repeatedStart() { set(0, 1, t + q); set(1, 1, t + 2 * q); set(0, 0, t + 3 * q); set(1, 0, t + 4 * q); t += 4 * q; }
    void bit(int b) { set(0, b, t + q); set(1, 1, t + 2 * q); set(1, 0, t + 4 * q); t += 4 * q; }
    void bits(uint32_t value, unsigned n) { while (n--) bit((value >> n) & 1u); }
    void addr(uint8_t address, bool read, int nack = 0) { bits(uint32_t(address) << 1 | read, 8); bit(nack); }
    void write(uint8_t v) { bits(v, 8); bit(D::tBit(v)); }
    void writeT(uint8_t v, int t9) { bits(v, 8); bit(t9); }       // Any ninth bit (I2C ACK, a bad T).
    void read(uint8_t v, int more) { bits(v, 8); bit(more); }     // The target's T: 1 more, 0 the last.
    void abortRead(uint8_t v) { bits(v, 8); repeatedStart(); }    // T 1, the controller's Sr on it.
    void stop() { set(0, 0, t + q); set(1, 1, t + 2 * q); set(0, 1, t + 4 * q); t += 8 * q; }
    // One ENTDAA round after Sr 7E/R ACK: PID, BCR, DCR from the target, the address and its odd parity
    // from the controller, the target's ACK.
    void daa(std::initializer_list<uint8_t> idBcrDcr, uint8_t address, int nack = 0, int flipParity = 0) {
        for (uint8_t v : idBcrDcr) bits(v, 8);
        bits(address, 7);
        bit(int(!D::parity(address)) ^ flipParity);
        bit(nack);
    }
    void entdaa() { start(); addr(0x7E, false); write(D::Entdaa); }
    // HDR words: SCL toggling with SDA changing on both levels (as DDR), no four falls in one SCL low.
    void hdrTraffic(unsigned words) {
        for (unsigned i = 0; i < words; ++i) {
            set(0, int(i & 1u), t + q); set(1, 1, t + 2 * q); set(0, int(!(i & 1u)), t + 3 * q); set(1, 0, t + 4 * q);
            t += 4 * q;
        }
    }
    // HDR exit: four SDA falls while SCL is low, SCL rises with SDA low, then STOP.
    void hdrExit() {
        set(1, 0, t);
        for (unsigned i = 0; i < 4; ++i) { set(0, 1, t + q); set(0, 0, t + 2 * q); t += 2 * q; }
        set(1, 1, t + q); set(0, 1, t + 3 * q); t += 6 * q;
    }
};

void decodeEdges(const std::vector<Transition> &edges, uint32_t samples, uint32_t window = 1) {
    I3cDecoder decoder;
    I3cOptions o;
    o.windowPoints = window;
    TEST_ASSERT_TRUE(decoder.configure(o));
    RecordKey key;
    key.valid = true; key.samples = samples;
    result.reset(key, 0, Protocol::I3c);
    decoder.start(result, 1);
    decoder.initialLevel(1, 1);
    decoder.feed(edges.data(), unsigned(edges.size()), result);
    decoder.finish(key.samples, result);
    result.status = DecodeStatus::Done;
    result.processed = result.samples = key.samples;
    result.samplesPerSecond = {2000000, 1};
}
void decode(const Bus &bus, uint32_t extra = 100) {
    I3cDecoder decoder;
    I3cOptions o;
    TEST_ASSERT_TRUE(decoder.configure(o));
    RecordKey key;
    key.valid = true; key.samples = bus.t + extra;
    result.reset(key, 0, Protocol::I3c);
    decoder.start(result, 1);
    decoder.initialLevel(1, 1);
    decoder.feed(bus.edges.data(), unsigned(bus.edges.size()), result);
    decoder.finish(key.samples, result);
    result.status = DecodeStatus::Done;
    result.processed = result.samples = key.samples;
    result.samplesPerSecond = {2000000, 1};
}
// Every Detail line of event `index`, one after the other.
std::string details(unsigned index) {
    static TableText::Line line;
    Settings s;
    s.protocol = Protocol::I3c;
    std::string all;
    for (unsigned n = 0; TableText::detail(result, index, s, n, line); ++n) { all += line; all += '\n'; }
    return all;
}
std::string label(unsigned index) {
    char out[TableText::Capacity];
    TableText::label(result, index, out, sizeof out);
    return out;
}
std::string row(unsigned index) {
    TableText::Line line;
    TableText::row(result, index, TableText::unit(result), false, line);
    return line;
}
void contains(const char *expected, const std::string &text) {
    if (text.find(expected) == std::string::npos) TEST_FAIL_MESSAGE(text.c_str());
}
std::string csv() {
    exporting::DecodeCsvStream stream;
    TEST_ASSERT_TRUE(stream.begin(result, {}));
    std::string out;
    uint8_t chunk[64];
    for (size_t n; (n = stream.read(chunk, sizeof chunk));) out.append(reinterpret_cast<const char *>(chunk), n);
    TEST_ASSERT_TRUE(stream.done());
    return out;
}
std::vector<uint8_t> bytes(unsigned index) {
    const auto &e = result.event(index);
    const uint8_t *p = result.pool(e.payload);
    return std::vector<uint8_t>(p, p + e.count);
}
const DecodeEvent &event(unsigned index) { return result.event(index); }
// The CSV cell `name` of event `index` (simple fields: no quoted commas in the columns read here).
std::string cell(const std::string &text, unsigned index, const char *name) {
    std::vector<std::vector<std::string>> rows;
    size_t at = 0;
    while (at < text.size()) {
        const size_t end = text.find('\n', at);
        const std::string line = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
        at = end == std::string::npos ? text.size() : end + 1;
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> fields(1);
        bool quoted = false;
        for (char c : line) {
            if (c == '"') quoted = !quoted;
            else if (c == ',' && !quoted) fields.emplace_back();
            else if (c != '\r') fields.back() += c;
        }
        rows.push_back(fields);
    }
    TEST_ASSERT_TRUE(rows.size() > index + 1);
    for (unsigned k = 0; k < rows[0].size(); ++k)
        if (rows[0][k] == name) return k < rows[index + 1].size() ? rows[index + 1][k] : std::string();
    TEST_FAIL_MESSAGE(name);
    return {};
}
// I3C SDR in real time (ns) at a sample rate: the header after START in open drain, then push-pull at
// 12.5 MHz (80 ns a bit) with SDA changing `hold` ns after SCL falls, conditions `cond` ns from SCL edges.
struct Fast {
    std::vector<Transition> edges;
    double rate = 0.1, t = 1000, hold = 4, cond = 40; // rate: points a ns.
    int sda = 1, scl = 1;
    void set(uint8_t channel, int level, double at) {
        int &line = channel == 0 ? sda : scl;
        if (line == level) return;
        line = level;
        edges.push_back({uint32_t(std::lround(at * rate)), uint8_t(level), channel});
    }
    void start() { set(0, 0, t); set(1, 0, t + 100); t += 100; }
    void od(int b) { set(0, b, t + 20); set(1, 1, t + 200); set(1, 0, t + 400); t += 400; }
    void pp(int b) { set(0, b, t + hold); set(1, 1, t + 40); set(1, 0, t + 80); t += 80; }
    void word(unsigned value, unsigned n = 9) { while (n--) pp((value >> n) & 1u); }
    void sr() { set(0, 1, t + hold); set(1, 1, t + 40); set(0, 0, t + 40 + cond); set(1, 0, t + 40 + 2 * cond); t += 40 + 2 * cond; }
    void abortOn(unsigned value) { word(value, 8); sr(); } // The target's T 1, the controller's Sr on it.
    void stop() { set(0, 0, t + hold); set(1, 1, t + 40); set(0, 1, t + 40 + cond); t += 40 + cond + 500; }
    uint32_t samples() const { return uint32_t(t * rate) + 100; }
};
constexpr uint16_t Errors = ErrorFlags | Ambiguous | FsLow | DecodeEvent::Cut;
// The known I3C target: 0x32 by ENTDAA.
void assign(Bus &bus) {
    bus.entdaa();
    bus.repeatedStart(); bus.addr(0x7E, true); bus.daa({0x02, 0x08, 0x00, 0x6C, 0x10, 0x0B, 0x07, 0x44}, 0x32);
    bus.repeatedStart(); bus.addr(0x7E, true, 1); bus.stop();
}
} // namespace

void setUp() {}
void tearDown() {}

void test_t_bit_is_odd_parity() {
    TEST_ASSERT_TRUE(D::tBit(0x0F));  // AN5879: 0x0F, T 1.
    TEST_ASSERT_FALSE(D::tBit(0xF2)); // AN5879: 0xF2, T 0.
    TEST_ASSERT_TRUE(D::tBit(0x00));
    TEST_ASSERT_FALSE(D::tBit(0x01));
    TEST_ASSERT_EQUAL_STRING("ENTDAA", D::cccName(0x07));
    TEST_ASSERT_EQUAL_STRING("GETPID", D::cccName(0x8D));
    TEST_ASSERT_EQUAL_STRING("SETMWL", D::cccName(0x09));
    TEST_ASSERT_EQUAL_STRING("SETMWL", D::cccName(0x89));
    TEST_ASSERT_NULL(D::cccName(0x0D));        // Reserved.
    TEST_ASSERT_NULL(D::cccName(0x61));        // Vendor.
}

void test_broadcast_ccc_with_data() {
    Bus bus;
    bus.start(); bus.addr(0x7E, false); bus.write(0x00); bus.write(0x01); bus.stop(); // ENEC, INT enabled.
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(1, result.count());
    const auto &e = event(0);
    TEST_ASSERT_EQUAL_HEX8(I3cMessage, e.kind);
    TEST_ASSERT_EQUAL_UINT(D::Ccc, D::type(e));
    TEST_ASSERT_TRUE(D::hasCcc(e));
    TEST_ASSERT_EQUAL_HEX8(0x00, D::ccc(e));
    TEST_ASSERT_EQUAL_HEX16(0, e.flags & Errors);
    TEST_ASSERT_TRUE(e.aux & D::AuxEndedStop);
    TEST_ASSERT_EQUAL_UINT(2, e.count);
    TEST_ASSERT_EQUAL_STRING("ENEC", label(0).c_str());
    contains("ENEC 01", row(0));
    contains("CCC 00 ENEC broadcast", details(0));
    contains("T parity ok", details(0));
}

void test_header_then_private_write_and_parity() {
    Bus bus;
    assign(bus);
    bus.start(); bus.addr(0x7E, false); bus.repeatedStart(); bus.addr(0x32, false); bus.write(0x0F); bus.write(0xF2); bus.stop();
    bus.start(); bus.addr(0x32, false); bus.writeT(0x0F, 0); bus.stop(); // Wrong T to a known target.
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(6, result.count());
    TEST_ASSERT_EQUAL_UINT(D::Ccc, D::type(event(3)));
    TEST_ASSERT_FALSE(D::hasCcc(event(3)));
    contains("7E header alone", details(3));
    const auto &w = event(4);
    TEST_ASSERT_EQUAL_UINT(D::Private, D::type(w));
    TEST_ASSERT_TRUE(w.aux & D::AuxBeganSr);
    TEST_ASSERT_EQUAL_HEX16(0, w.flags & Errors);
    TEST_ASSERT_EQUAL_STRING("32W", label(4).c_str());
    const auto &bad = event(5);
    TEST_ASSERT_EQUAL_UINT(D::Private, D::type(bad));
    TEST_ASSERT_TRUE(bad.flags & ParityError);
    contains("T parity bad", details(5));
}

void test_entdaa_round() {
    Bus bus;
    assign(bus);
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(3, result.count());
    const auto &c = event(0);
    TEST_ASSERT_EQUAL_UINT(D::Ccc, D::type(c));
    TEST_ASSERT_EQUAL_HEX8(D::Entdaa, D::ccc(c));
    TEST_ASSERT_TRUE(c.aux & D::AuxEndedSr);
    const auto &r = event(1);
    TEST_ASSERT_EQUAL_UINT(D::Daa, D::type(r));
    TEST_ASSERT_EQUAL_UINT(D::DaaBits, D::daaBits(r));
    TEST_ASSERT_EQUAL_HEX16(0, r.flags & Errors);
    const std::vector<uint8_t> want = {0x02, 0x08, 0x00, 0x6C, 0x10, 0x0B, 0x07, 0x44, 0x32 << 1}; // PAR 0.
    TEST_ASSERT_TRUE(bytes(1) == want);
    TEST_ASSERT_EQUAL_STRING("DA32", label(1).c_str());
    contains("32 PID 0208006C100B", row(1));
    contains("PID 0208006C100B BCR 07 DCR 44", details(1));
    contains("addr 0x32 PAR ok ACK ok", details(1));
    const auto &end = event(2);
    TEST_ASSERT_EQUAL_UINT(D::Daa, D::type(end));
    TEST_ASSERT_TRUE(end.aux & D::AuxAddressNack);
    TEST_ASSERT_EQUAL_HEX16(0, end.flags & Errors); // 7E/R NACKed: the normal end.
    contains("ENTDAA ends", details(2));
    const std::string text = csv();
    contains(",i3c_daa,", text);
    contains("daa_address_parity,ok", text);
}

void test_entdaa_bad_parity_and_nack() {
    Bus bus;
    bus.entdaa();
    bus.repeatedStart(); bus.addr(0x7E, true); bus.daa({1, 2, 3, 4, 5, 6, 7, 8}, 0x32, 0, 1);
    bus.repeatedStart(); bus.addr(0x7E, true); bus.daa({1, 2, 3, 4, 5, 7, 7, 8}, 0x33, 1);
    bus.repeatedStart(); bus.addr(0x7E, true, 1); bus.stop();
    // Neither address was assigned: a bad T-bit to them is taken as I2C.
    bus.start(); bus.addr(0x32, false); bus.writeT(0x00, 0); bus.stop();
    bus.start(); bus.addr(0x33, false); bus.writeT(0x00, 0); bus.stop();
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(6, result.count());
    TEST_ASSERT_TRUE(event(1).flags & ParityError);
    contains("PAR bad", details(1));
    TEST_ASSERT_TRUE(event(2).flags & NoAck);
    contains("ACK NACK", details(2));
    contains("data_nak", csv());
    TEST_ASSERT_EQUAL_UINT(D::Legacy, D::type(event(4)));
    TEST_ASSERT_EQUAL_UINT(D::Legacy, D::type(event(5)));
    Bus cut;
    cut.entdaa();
    cut.repeatedStart(); cut.addr(0x7E, true); cut.bits(0x01, 8); cut.stop(); // A round cut short.
    decode(cut);
    TEST_ASSERT_EQUAL_UINT(2, result.count());
    TEST_ASSERT_TRUE(event(1).flags & Framing);
    TEST_ASSERT_EQUAL_UINT(8, D::daaBits(event(1)));
    contains("8/73 bits", row(1));
}

void test_direct_ccc_and_target_segment() {
    Bus bus;
    assign(bus);
    bus.start(); bus.addr(0x7E, false); bus.write(0x8D); bus.repeatedStart(); bus.addr(0x32, true);
    for (uint8_t v : {0x02, 0x08, 0x00, 0x6C, 0x10}) bus.read(v, 1);
    bus.read(0x0B, 0);
    bus.stop();
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(5, result.count());
    TEST_ASSERT_EQUAL_HEX8(0x8D, D::ccc(event(3)));
    contains("CCC 8D GETPID direct", details(3));
    const auto &t = event(4);
    TEST_ASSERT_EQUAL_UINT(D::CccTarget, D::type(t));
    TEST_ASSERT_EQUAL_HEX8(0x8D, D::ccc(t));
    TEST_ASSERT_TRUE(t.aux & D::AuxEndOfData);
    TEST_ASSERT_EQUAL_HEX16(0, t.flags & Errors);
    TEST_ASSERT_EQUAL_UINT(6, t.count);
    TEST_ASSERT_EQUAL_STRING("GETPID", label(4).c_str());
    contains("GETPID to 0x32 read", details(4));
    contains("T=0 end", details(4));
    contains(",i3c_ccc_target,", csv());
}

void test_setdasa_assigns_an_address() {
    Bus bus;
    bus.start(); bus.addr(0x7E, false); bus.write(D::Setdasa); bus.repeatedStart(); bus.addr(0x50, false);
    bus.write(0x3A << 1); bus.stop();
    bus.start(); bus.addr(0x3A, false); bus.writeT(0x00, 0); bus.stop(); // Known now: a parity error, not I2C.
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(3, result.count());
    contains("SETDASA to 0x50 write new 0x3A", details(1));
    TEST_ASSERT_EQUAL_UINT(D::Private, D::type(event(2)));
    TEST_ASSERT_TRUE(event(2).flags & ParityError);
}

void test_rstdaa_forgets_addresses() {
    Bus bus;
    assign(bus);
    bus.start(); bus.addr(0x7E, false); bus.write(D::Rstdaa); bus.stop();
    bus.start(); bus.addr(0x32, false); bus.writeT(0x00, 0); bus.stop();
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(5, result.count());
    TEST_ASSERT_EQUAL_UINT(D::Legacy, D::type(event(4)));
}

void test_legacy_i2c_write_and_read() {
    Bus bus;
    bus.start(); bus.addr(0x50, false); bus.writeT(0x00, 0); bus.writeT(0x10, 0); bus.writeT(0x55, 1); bus.stop();
    bus.start(); bus.addr(0x50, true); bus.read(0x11, 0); bus.read(0x22, 1); bus.stop();
    bus.start(); bus.addr(0x51, true); bus.read(0x33, 1); bus.stop();
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(3, result.count());
    const auto &w = event(0);
    TEST_ASSERT_EQUAL_UINT(D::Legacy, D::type(w));
    TEST_ASSERT_TRUE(w.flags & NoAck); // The last byte NACKed.
    TEST_ASSERT_FALSE(w.flags & ParityError);
    contains("data NACK", details(0));
    contains("I2C 00 10 55", row(0));
    const auto &r = event(1);
    TEST_ASSERT_EQUAL_UINT(D::Legacy, D::type(r));
    TEST_ASSERT_EQUAL_HEX16(0, r.flags & Errors);
    contains("NACK end", details(1));
    TEST_ASSERT_EQUAL_UINT(D::Legacy, D::type(event(2))); // One byte, NACK, no abort.
    const std::string text = csv();
    contains(",i3c_legacy_i2c,", text);
    TEST_ASSERT_EQUAL(std::string::npos, text.find("t_bit_odd_parity"));
}

void test_unknown_address_with_bad_parity_but_no_i2c_pattern() {
    Bus bus;
    bus.start(); bus.addr(0x7E, false); bus.repeatedStart(); bus.addr(0x50, false);
    bus.writeT(0x01, 1); bus.writeT(0x03, 0); bus.stop(); // First T fails and is 1: not an ACK.
    bus.start(); bus.addr(0x7E, false); bus.repeatedStart(); bus.addr(0x51, false); bus.write(0x0F); bus.write(0x00); bus.stop();
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(4, result.count());
    TEST_ASSERT_EQUAL_UINT(D::Private, D::type(event(1)));
    TEST_ASSERT_TRUE(event(1).flags & ParityError);
    TEST_ASSERT_EQUAL_UINT(D::Private, D::type(event(3)));
    TEST_ASSERT_EQUAL_HEX16(0, event(3).flags & Errors);
    const std::string text = csv();
    contains("t_bit_odd_parity,failed", text);
    contains("t_bit_odd_parity,ok", text);
}

void test_read_ends_on_t0_and_data_after_it() {
    Bus bus;
    bus.start(); bus.addr(0x7E, false); bus.repeatedStart(); bus.addr(0x50, true);
    bus.read(0xA1, 1); bus.read(0xA2, 1); bus.read(0xA3, 0); bus.stop();
    bus.start(); bus.addr(0x7E, false); bus.repeatedStart(); bus.addr(0x50, true);
    bus.read(0xB1, 1); bus.read(0xB2, 0); bus.read(0xB3, 1); bus.stop();
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(4, result.count());
    const auto &r = event(1);
    TEST_ASSERT_EQUAL_UINT(D::Private, D::type(r));
    TEST_ASSERT_TRUE(r.aux & D::AuxEndOfData);
    TEST_ASSERT_EQUAL_HEX16(0, r.flags & Errors);
    contains("T=0 end", details(1));
    TEST_ASSERT_TRUE(event(3).flags & Framing);
}

void test_controller_aborts_a_read() {
    Bus bus;
    bus.start(); bus.addr(0x7E, false); bus.repeatedStart(); bus.addr(0x50, true);
    bus.read(0xC1, 1); bus.abortRead(0xC2);
    bus.addr(0x7E, false); bus.stop();
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(3, result.count());
    const auto &r = event(1);
    TEST_ASSERT_EQUAL_UINT(D::Private, D::type(r));
    TEST_ASSERT_TRUE(r.aux & D::AuxAborted);
    TEST_ASSERT_TRUE(r.aux & D::AuxEndedSr);
    TEST_ASSERT_EQUAL_HEX16(0, r.flags & Errors);
    TEST_ASSERT_EQUAL_UINT(2, r.count);
    contains("ended by ctrl", details(1));
    TEST_ASSERT_TRUE(event(2).aux & D::AuxBeganSr);
    TEST_ASSERT_EQUAL_HEX16(0, event(2).flags & Errors);
}

void test_abort_then_stop_is_no_message() {
    Bus bus;
    bus.start(); bus.addr(0x7E, false); bus.repeatedStart(); bus.addr(0x50, true);
    bus.read(0xC1, 1); bus.abortRead(0xC2); bus.stop(); // Sr on the T-bit, then STOP: no message between.
    bus.start(); bus.stop();                             // START, STOP: none either.
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(2, result.count());
    TEST_ASSERT_TRUE(event(1).aux & D::AuxAborted);
    TEST_ASSERT_EQUAL_HEX16(0, event(1).flags & Errors);
}

void test_ibi_and_hot_join() {
    Bus bus;
    bus.start(); bus.addr(0x7E, false); bus.write(0x00); bus.stop();   // A STOP: the next condition is a START.
    bus.start(); bus.addr(0x32, true); bus.read(0x5A, 0); bus.stop();  // IBI with its mandatory byte.
    bus.start(); bus.addr(D::HotJoinAddress, false); bus.stop();       // Hot-Join request.
    bus.start(); bus.addr(D::HotJoinAddress, false, 1); bus.stop();    // ... NACKed by the controller.
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(4, result.count());
    TEST_ASSERT_EQUAL_UINT(D::Ibi, D::type(event(1)));
    TEST_ASSERT_EQUAL_STRING("IBI32", label(1).c_str());
    contains("IBI 5A", row(1));
    contains("IBI from 0x32", details(1));
    TEST_ASSERT_EQUAL_HEX16(0, event(1).flags & Errors);
    TEST_ASSERT_EQUAL_UINT(D::HotJoin, D::type(event(2)));
    TEST_ASSERT_EQUAL_STRING("HJ", label(2).c_str());
    contains("Hot-Join", row(2));
    TEST_ASSERT_TRUE(event(3).flags & NoAck);
    const std::string text = csv();
    contains(",i3c_ibi,", text);
    contains(",i3c_hot_join,", text);
    contains("addr_nak", text);
}

void test_hdr_until_its_exit() {
    Bus bus;
    bus.start(); bus.addr(0x7E, false); bus.write(0x20); // ENTHDR0: HDR-DDR follows.
    bus.hdrTraffic(20);
    bus.hdrExit();
    bus.start(); bus.addr(0x7E, false); bus.write(0x01); bus.stop(); // DISEC decodes after the exit.
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(3, result.count());
    const auto &c = event(0);
    TEST_ASSERT_EQUAL_HEX8(0x20, D::ccc(c));
    TEST_ASSERT_TRUE(c.aux & D::AuxEndedHdr);
    TEST_ASSERT_EQUAL_HEX16(0, c.flags & Errors);
    const auto &h = event(1);
    TEST_ASSERT_EQUAL_HEX8(I3cHdr, h.kind);
    TEST_ASSERT_EQUAL_UINT(0, h.field);
    TEST_ASSERT_TRUE(h.flags & NotChecked);
    TEST_ASSERT_FALSE(h.flags & DecodeEvent::Cut);
    TEST_ASSERT_EQUAL_STRING("N/C", TableText::code(h));
    contains("DDR not decoded", row(1));
    contains("HDR-DDR (mode 0) not decoded", details(1));
    TEST_ASSERT_EQUAL_UINT(D::Ccc, D::type(event(2)));
    TEST_ASSERT_EQUAL_HEX8(0x01, D::ccc(event(2)));
    TEST_ASSERT_EQUAL_HEX16(0, event(2).flags & Errors);
    contains(",i3c_hdr,", csv());
}

void test_hdr_cut_by_the_record() {
    Bus bus;
    bus.start(); bus.addr(0x7E, false); bus.write(0x21); bus.hdrTraffic(8);
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(2, result.count());
    TEST_ASSERT_EQUAL_UINT(1, event(1).field);
    TEST_ASSERT_TRUE(event(1).flags & DecodeEvent::Cut);
    contains("the record ends in HDR", details(1));
}

void test_fragment_before_the_first_start() {
    Bus bus;
    bus.bits(0x2A5, 10); bus.stop();
    bus.start(); bus.addr(0x7E, false); bus.write(0x00); bus.stop();
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(2, result.count());
    TEST_ASSERT_EQUAL_HEX8(I3cFragment, event(0).kind);
    TEST_ASSERT_TRUE(event(0).flags & DecodeEvent::Cut);
    TEST_ASSERT_EQUAL_STRING("CUT", label(0).c_str()); // An error code before the ID.
    TEST_ASSERT_EQUAL_UINT(D::Ccc, D::type(event(1)));
}

void test_message_cut_by_the_record_and_framing() {
    Bus bus;
    bus.start(); bus.addr(0x7E, false); bus.bits(0x0, 4); bus.stop();    // STOP inside a word.
    bus.start(); bus.bits(0x7E, 4); bus.stop();                          // STOP inside the address.
    bus.start(); bus.addr(0x7E, false); bus.write(0x00); bus.bits(0, 8); bus.stop(); // STOP on a ninth bit.
    bus.start(); bus.addr(0x7E, false); bus.write(0x00); bus.bits(0, 3); // The record ends.
    decode(bus, 10);
    TEST_ASSERT_EQUAL_UINT(4, result.count());
    TEST_ASSERT_TRUE(event(0).flags & Framing);
    TEST_ASSERT_TRUE(event(1).flags & Framing);
    TEST_ASSERT_TRUE(event(2).flags & Framing);
    TEST_ASSERT_TRUE(event(3).flags & DecodeEvent::Cut);
    TEST_ASSERT_FALSE(event(3).flags & Framing);
}

void test_messages_over_255_bytes_keep_their_header() {
    Bus bus;
    assign(bus);
    bus.start(); bus.addr(0x7E, false); bus.repeatedStart(); bus.addr(0x32, true);
    for (unsigned i = 0; i < 299; ++i) bus.read(uint8_t(i), 1);
    bus.read(0xEE, 0);
    bus.stop();
    bus.start(); bus.addr(0x32, false);
    for (unsigned i = 0; i < 300; ++i) bus.write(uint8_t(i * 7));
    bus.stop();
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(8, result.count());
    for (unsigned i = 4; i < 8; ++i) {
        const auto &e = event(i);
        TEST_ASSERT_EQUAL_HEX8(I3cMessage, e.kind);
        TEST_ASSERT_EQUAL_UINT(0x32, D::address(e));
        TEST_ASSERT_EQUAL_UINT(D::Private, D::type(e));
        TEST_ASSERT_EQUAL(i < 6, D::read(e));
        TEST_ASSERT_EQUAL_HEX16(0, e.flags & Errors);
    }
    TEST_ASSERT_TRUE(event(5).flags & DecodeEvent::Continued);
    TEST_ASSERT_EQUAL_UINT(45, event(5).count);
    TEST_ASSERT_TRUE(event(5).aux & D::AuxEndOfData);
    TEST_ASSERT_TRUE(event(5).aux & D::AuxEndedStop);
    TEST_ASSERT_FALSE(event(4).aux & D::AuxEndOfData);
    contains("32R", row(5));
    contains("T parity ok", details(7));
    const std::string text = csv();
    TEST_ASSERT_EQUAL(std::string::npos, text.find("failed"));
}

void test_coincident_edges_are_ambiguous() {
    Bus bus;
    bus.start();
    bus.set(0, 1, bus.t + 2 * bus.q); bus.set(1, 1, bus.t + 2 * bus.q); bus.set(1, 0, bus.t + 4 * bus.q); // SDA with SCL.
    bus.t += 4 * bus.q;
    bus.bits(0xFC, 7); bus.bit(0); bus.write(0x00); bus.stop(); // The rest of 7E/W, then ENEC.
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(1, result.count());
    TEST_ASSERT_TRUE(event(0).flags & Ambiguous);
    TEST_ASSERT_EQUAL_UINT(D::Ccc, D::type(event(0)));
    TEST_ASSERT_EQUAL_HEX8(0x00, D::ccc(event(0)));
}

// The four-lane read skew window (ProtocolMachine::window: 1 + ceil(64 ns x rate)) at 12.5 MHz SDR: SDA
// edges right after SCL falls are data, never Ambiguous; only conditions this close to SCL edges are.
// 280 MS/s is CH1 alone on the instrument (I3C needs both channels): checked as a wider window anyway.
void test_push_pull_at_12_5_mhz() {
    struct Case { double msps; uint32_t window; } cases[] = {{100, 1}, {100, 8}, {140, 1}, {140, 10}, {280, 19}};
    for (const auto &c : cases) {
        for (double cond : {40.0, 200.0}) {
            Fast bus;
            bus.rate = c.msps / 1000; bus.cond = cond;
            bus.start();
            for (int i = 7; i >= 0; --i) bus.od((0xFC >> i) & 1); // 7E/W in open drain,
            bus.od(0);                                              // its ACK.
            bus.word(0x8Du << 1 | D::tBit(0x8D));                  // GETPID, push-pull from here.
            bus.sr(); bus.word(unsigned(0x32 << 1 | 1) << 1);
            for (unsigned i = 0; i < 5; ++i) bus.word((0x10 + i) << 1 | 1u);
            bus.abortOn(0x15);                                      // The controller ends the read.
            bus.word(unsigned(0x7E << 1) << 1); bus.word(0x00u << 1 | D::tBit(0x00)); bus.stop(); // Sr 7E/W ENEC.
            decodeEdges(bus.edges, bus.samples(), c.window);
            char what[48];
            std::snprintf(what, sizeof what, "%g MS/s window %u cond %g ns", c.msps, unsigned(c.window), cond);
            TEST_ASSERT_EQUAL_UINT_MESSAGE(3, result.count(), what);
            TEST_ASSERT_EQUAL_HEX8_MESSAGE(0x8D, D::ccc(event(0)), what);
            const auto &t = event(1);
            TEST_ASSERT_EQUAL_UINT_MESSAGE(D::CccTarget, D::type(t), what);
            TEST_ASSERT_EQUAL_UINT_MESSAGE(0x32, D::address(t), what);
            TEST_ASSERT_TRUE_MESSAGE(t.aux & D::AuxAborted, what);
            const std::vector<uint8_t> want = {0x10, 0x11, 0x12, 0x13, 0x14, 0x15};
            TEST_ASSERT_TRUE_MESSAGE(bytes(1) == want, what);
            TEST_ASSERT_EQUAL_HEX8_MESSAGE(0x00, D::ccc(event(2)), what);
            for (unsigned i = 0; i < 3; ++i) {
                TEST_ASSERT_EQUAL_HEX16_MESSAGE(0, event(i).flags & (ErrorFlags | FsLow | DecodeEvent::Cut), what);
                // Conditions 200 ns from SCL edges are outside every window here: nothing is ambiguous.
                if (cond > 100 || c.window == 1) TEST_ASSERT_FALSE_MESSAGE(event(i).flags & Ambiguous, what);
            }
        }
    }
}

void test_record_starting_mid_daa() {
    Bus bus;
    bus.repeatedStart(); bus.addr(0x7E, true); bus.daa({0x02, 0x08, 0x00, 0x6C, 0x10, 0x0B, 0x07, 0x44}, 0x32);
    bus.repeatedStart(); bus.addr(0x7E, true, 1); bus.stop();
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(2, result.count());
    TEST_ASSERT_EQUAL_UINT(D::Daa, D::type(event(0)));
    TEST_ASSERT_EQUAL_UINT(D::DaaBits, D::daaBits(event(0)));
    TEST_ASSERT_EQUAL_HEX16(0, event(0).flags & Errors);
    TEST_ASSERT_EQUAL_STRING("DA32", label(0).c_str());
    TEST_ASSERT_EQUAL_UINT(D::Daa, D::type(event(1)));
    TEST_ASSERT_EQUAL_HEX16(0, event(1).flags & Errors);
    Bus start; // START 7E/R (no ENTDAA, no Sr): not a DAA round.
    start.start(); start.addr(0x7E, false); start.write(0x00); start.stop();
    start.start(); start.addr(0x7E, true); start.read(0x00, 0); start.stop();
    decode(start);
    TEST_ASSERT_EQUAL_UINT(D::Private, D::type(event(1)));
}

void test_record_starting_with_sr_and_a_read() {
    Bus bus;
    bus.repeatedStart(); bus.addr(0x32, true); bus.read(0x5A, 0); bus.stop(); // S or Sr: not known.
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(1, result.count());
    TEST_ASSERT_EQUAL_UINT(D::Private, D::type(event(0)));
    TEST_ASSERT_TRUE(event(0).aux & D::AuxStartUnknown);
    contains("S or Sr?", details(0));
    TEST_ASSERT_EQUAL_STRING("", cell(csv(), 0, "start_cond").c_str());
    Bus clocked; // Clocks before it: the bus was in a message, so it is an Sr.
    clocked.bits(0x2D, 6); clocked.repeatedStart(); clocked.addr(0x32, true); clocked.read(0x5A, 0); clocked.stop();
    decode(clocked);
    TEST_ASSERT_EQUAL_UINT(2, result.count());
    TEST_ASSERT_EQUAL_HEX8(I3cFragment, event(0).kind);
    TEST_ASSERT_TRUE(event(1).aux & D::AuxBeganSr);
    TEST_ASSERT_EQUAL_UINT(D::Private, D::type(event(1)));
    TEST_ASSERT_EQUAL_STRING("Sr", cell(csv(), 1, "start_cond").c_str());
}

void test_setaasa_is_named_but_not_learned() {
    Bus bus;
    bus.start(); bus.addr(0x7E, false); bus.write(D::Setaasa); bus.stop();
    bus.start(); bus.addr(0x50, false); bus.write(0x0F); bus.stop();
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(2, result.count());
    TEST_ASSERT_EQUAL_STRING("SETAASA", label(0).c_str());
    contains("CCC 29 SETAASA broadcast", details(0));
    TEST_ASSERT_EQUAL_UINT(D::Private, D::type(event(1))); // A valid T-bit: I3C, though 0x50 is not learned.
}

void test_direct_rstdaa_and_setnewda_forget_addresses() {
    Bus bus;
    assign(bus);                                                                     // 0x32 known.
    bus.start(); bus.addr(0x7E, false); bus.write(D::Setnewda); bus.repeatedStart(); bus.addr(0x32, false);
    bus.write(0x40 << 1); bus.stop();                                                // 0x32 -> 0x40.
    bus.start(); bus.addr(0x32, false); bus.writeT(0x00, 0); bus.stop();             // 5: old address, I2C.
    bus.start(); bus.addr(0x40, false); bus.writeT(0x00, 0); bus.stop();             // 6: new address, PE.
    bus.start(); bus.addr(0x7E, false); bus.write(D::RstdaaDirect); bus.repeatedStart(); bus.addr(0x40, false);
    bus.stop();                                                                      // 7, 8: direct RSTDAA.
    bus.start(); bus.addr(0x40, false); bus.writeT(0x00, 0); bus.stop();             // 9: forgotten, I2C.
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(10, result.count());
    contains("SETNEWDA to 0x32 write new 0x40", details(4));
    TEST_ASSERT_EQUAL_UINT(D::Legacy, D::type(event(5)));
    TEST_ASSERT_EQUAL_UINT(D::Private, D::type(event(6)));
    TEST_ASSERT_TRUE(event(6).flags & ParityError);
    TEST_ASSERT_EQUAL_STRING("RSTDAA", label(8).c_str());
    TEST_ASSERT_EQUAL_UINT(D::Legacy, D::type(event(9)));
}

void test_enthdr_with_a_bad_t_bit_still_enters_hdr() {
    Bus bus;
    bus.start(); bus.addr(0x7E, false); bus.writeT(0x20, !D::tBit(0x20)); bus.hdrTraffic(10); bus.hdrExit();
    bus.start(); bus.addr(0x7E, false); bus.write(0x01); bus.stop();
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(3, result.count());
    TEST_ASSERT_TRUE(event(0).flags & ParityError);
    TEST_ASSERT_TRUE(event(0).aux & D::AuxEndedHdr);
    TEST_ASSERT_EQUAL_HEX8(I3cHdr, event(1).kind);
    TEST_ASSERT_EQUAL_HEX8(0x01, D::ccc(event(2)));
}

void test_three_sda_falls_are_no_hdr_exit() {
    Bus bus;
    bus.start(); bus.addr(0x7E, false); bus.write(0x20); bus.hdrTraffic(4);
    bus.set(1, 0, bus.t);
    for (unsigned i = 0; i < 3; ++i) { bus.set(0, 1, bus.t + 5); bus.set(0, 0, bus.t + 10); bus.t += 10; } // A restart-like pattern.
    bus.set(1, 1, bus.t + 5); bus.t += 10;
    bus.hdrTraffic(4); bus.hdrExit();
    bus.start(); bus.addr(0x7E, false); bus.write(0x01); bus.stop();
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(3, result.count());
    TEST_ASSERT_EQUAL_HEX8(I3cHdr, event(1).kind);
    TEST_ASSERT_FALSE(event(1).flags & DecodeEvent::Cut);
    TEST_ASSERT_EQUAL_HEX8(0x01, D::ccc(event(2)));
}

void test_read_cut_at_t1_is_not_i2c() {
    Bus bus;
    bus.start(); bus.addr(0x7E, false); bus.write(0x00); bus.stop();
    bus.start(); bus.addr(0x40, true); bus.read(0x12, 1); // The record ends here.
    decode(bus, 5);
    TEST_ASSERT_EQUAL_UINT(2, result.count());
    TEST_ASSERT_NOT_EQUAL(D::Legacy, D::type(event(1)));
    TEST_ASSERT_TRUE(event(1).flags & DecodeEvent::Cut);
}

void test_exact_255_byte_boundary_and_segments_agree() {
    Bus bus;
    assign(bus);
    bus.start(); bus.addr(0x32, false);
    for (unsigned i = 0; i < 255; ++i) bus.write(uint8_t(i));
    bus.stop();
    bus.start(); bus.addr(0x32, false);
    for (unsigned i = 0; i < 256; ++i) bus.write(uint8_t(i));
    bus.stop();
    bus.start(); bus.addr(0x50, false); // I2C to an unlearned address: ACKs, a parity that fails.
    for (unsigned i = 0; i < 300; ++i) bus.writeT(0x00, 0);
    bus.stop();
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(8, result.count());
    TEST_ASSERT_EQUAL_UINT(255, event(3).count);
    TEST_ASSERT_FALSE(event(4).flags & DecodeEvent::Continued);
    TEST_ASSERT_EQUAL_UINT(255, event(4).count);
    TEST_ASSERT_TRUE(event(5).flags & DecodeEvent::Continued);
    TEST_ASSERT_EQUAL_UINT(1, event(5).count);
    TEST_ASSERT_EQUAL_UINT(D::Legacy, D::type(event(6)));
    TEST_ASSERT_EQUAL_UINT(D::Legacy, D::type(event(7)));
    const std::string text = csv();
    TEST_ASSERT_EQUAL_STRING("", cell(text, 4, "ack").c_str()); // Continued below: the summary is on the last.
    TEST_ASSERT_EQUAL_STRING("ack", cell(text, 5, "ack").c_str());
    TEST_ASSERT_EQUAL_STRING("i3c_legacy_i2c", cell(text, 6, "kind").c_str());
}

void test_dropped_message_cannot_reclassify_stored_segments() {
    Bus bus;
    bus.start(); bus.addr(0x32, false);
    for (unsigned i = 0; i < ResultSet::Pool; ++i) bus.write(0x00);
    bus.stop();
    // No room for this I2C write. Its ACKs must not turn the preceding I3C write into I2C.
    bus.start(); bus.addr(0x50, false);
    bus.writeT(0x00, 0); bus.writeT(0x00, 0);
    bus.stop();
    decode(bus);
    TEST_ASSERT_EQUAL_UINT((ResultSet::Pool + 254) / 255, result.count());
    TEST_ASSERT_TRUE(result.lastEvent()->flags & Truncated);
    for (unsigned i = 0; i < result.count(); ++i)
        TEST_ASSERT_EQUAL_UINT(D::Private, D::type(event(i)));
}

void test_csv_ack_needs_the_address_ack_bit() {
    Bus bus;
    bus.start(); bus.addr(0x7E, false); bus.write(0x00); bus.stop();
    bus.start(); bus.bits(0x7E, 5); bus.stop();          // Broken inside the address.
    bus.start(); bus.addr(0x7E, false); bus.bits(0x7E, 4); // Cut.
    decode(bus, 5);
    TEST_ASSERT_EQUAL_UINT(3, result.count());
    const std::string text = csv();
    TEST_ASSERT_EQUAL_STRING("ack", cell(text, 0, "ack").c_str());
    TEST_ASSERT_EQUAL_STRING("", cell(text, 1, "ack").c_str());
    contains("address incomplete", details(1));
    TEST_ASSERT_EQUAL_STRING("ack", cell(text, 2, "ack").c_str());
}

void test_direct_ccc_to_two_targets() {
    Bus bus;
    bus.start(); bus.addr(0x7E, false); bus.write(0x80); bus.write(0x01);
    bus.repeatedStart(); bus.addr(0x32, false); bus.write(0x01);
    bus.repeatedStart(); bus.addr(0x33, false); bus.write(0x01);
    bus.repeatedStart(); bus.addr(0x7E, false); bus.write(0x00); bus.write(0x01); bus.stop(); // Ends the direct CCC.
    bus.start(); bus.addr(0x7E, false); bus.repeatedStart(); bus.addr(0x33, false); bus.write(0x0F); bus.stop();
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(6, result.count());
    TEST_ASSERT_EQUAL_HEX8(0x80, D::ccc(event(0)));
    contains("CCC 80 ENEC direct", details(0));
    for (unsigned i : {1u, 2u}) {
        TEST_ASSERT_EQUAL_UINT(D::CccTarget, D::type(event(i)));
        TEST_ASSERT_EQUAL_HEX8(0x80, D::ccc(event(i)));
        TEST_ASSERT_EQUAL_STRING("ENEC", label(i).c_str());
    }
    TEST_ASSERT_EQUAL_UINT(0x33, D::address(event(2)));
    TEST_ASSERT_EQUAL_UINT(D::Ccc, D::type(event(3)));
    TEST_ASSERT_EQUAL_HEX8(0x00, D::ccc(event(3)));
    TEST_ASSERT_EQUAL_UINT(D::Private, D::type(event(5)));
}

// Every code against the CCC definitions of Zephyr include/zephyr/drivers/i3c/ccc.h (Apache-2.0), which
// agree with Linux include/linux/i3c/ccc.h where both define a code (Linux: DEFSLVS, GETACCMST and
// GETHDRCAP for 0x08, 0x91 and 0x95). Vendor (0x61-0x7F, 0xE0-0xFE) and reserved codes have no name.
void test_ccc_name_table_matches_the_sources() {
    struct Entry { uint8_t code; const char *name; };
    static constexpr Entry table[] = {
        {0x00, "ENEC"}, {0x80, "ENEC"}, {0x01, "DISEC"}, {0x81, "DISEC"}, {0x02, "ENTAS0"}, {0x82, "ENTAS0"},
        {0x03, "ENTAS1"}, {0x83, "ENTAS1"}, {0x04, "ENTAS2"}, {0x84, "ENTAS2"}, {0x05, "ENTAS3"}, {0x85, "ENTAS3"},
        {0x06, "RSTDAA"}, {0x86, "RSTDAA"}, {0x07, "ENTDAA"}, {0x08, "DEFTGTS"}, {0x09, "SETMWL"}, {0x89, "SETMWL"},
        {0x0A, "SETMRL"}, {0x8A, "SETMRL"}, {0x0B, "ENTTM"}, {0x0C, "SETBUSCON"}, {0x12, "ENDXFER"}, {0x92, "ENDXFER"},
        {0x20, "ENTHDR0"}, {0x21, "ENTHDR1"}, {0x22, "ENTHDR2"}, {0x23, "ENTHDR3"}, {0x24, "ENTHDR4"},
        {0x25, "ENTHDR5"}, {0x26, "ENTHDR6"}, {0x27, "ENTHDR7"}, {0x28, "SETXTIME"}, {0x98, "SETXTIME"},
        {0x29, "SETAASA"}, {0x2A, "RSTACT"}, {0x9A, "RSTACT"}, {0x2B, "DEFGRPA"}, {0x2C, "RSTGRPA"}, {0x9C, "RSTGRPA"},
        {0x2D, "MLANE"}, {0x9D, "MLANE"}, {0x87, "SETDASA"}, {0x88, "SETNEWDA"}, {0x8B, "GETMWL"}, {0x8C, "GETMRL"},
        {0x8D, "GETPID"}, {0x8E, "GETBCR"}, {0x8F, "GETDCR"}, {0x90, "GETSTATUS"}, {0x91, "GETACCCR"},
        {0x93, "SETBRGTGT"}, {0x94, "GETMXDS"}, {0x95, "GETCAPS"}, {0x96, "SETROUTE"}, {0x97, "D2DXFER"},
        {0x99, "GETXTIME"}, {0x9B, "SETGRPA"},
    };
    for (unsigned code = 0; code < 256; ++code) {
        const char *want = nullptr;
        for (const auto &entry : table) if (entry.code == code) want = entry.name;
        const char *got = D::cccName(code);
        char what[16];
        std::snprintf(what, sizeof what, "code %02X", code);
        if (!want) TEST_ASSERT_NULL_MESSAGE(got, what);
        else { TEST_ASSERT_NOT_NULL_MESSAGE(got, what); TEST_ASSERT_EQUAL_STRING_MESSAGE(want, got, what); }
    }
}

void test_fast_clock_is_fs_low() {
    Bus bus;
    bus.q = 1;
    bus.start(); bus.addr(0x7E, false); bus.write(0x00); bus.stop();
    decode(bus);
    TEST_ASSERT_EQUAL_UINT(1, result.count());
    TEST_ASSERT_TRUE(event(0).flags & FsLow);
}

void test_csv_columns() {
    Bus bus;
    bus.start(); bus.addr(0x7E, false); bus.write(0x00); bus.stop();
    decode(bus);
    const std::string text = csv();
    contains(",i3c,", text);
    contains(",i3c_ccc,", text);
    contains("t_bit_odd_parity,ok", text);
    contains(",7E,7,", text);
}

void test_protocol_entry() {
    TEST_ASSERT_EQUAL_STRING("I3C", Protocols::name(Protocol::I3c));
    TEST_ASSERT_EQUAL_STRING("i3c", Protocols::key(Protocol::I3c));
    TEST_ASSERT_EQUAL_UINT(Protocols::family(Protocol::I2c), Protocols::family(Protocol::I3c));
    TEST_ASSERT_EQUAL_UINT(Protocols::family(Protocol::I3c), protocolOf(I3cMessage));
    TEST_ASSERT_EQUAL_UINT(Protocols::family(Protocol::I3c), protocolOf(I3cHdr));
    TEST_ASSERT_EQUAL_UINT(Protocols::family(Protocol::I3c), protocolOf(I3cFragment));
    Settings s;
    s.protocol = Protocol::I3c; s.enabled = 1;
    TEST_ASSERT_TRUE(s.valid());
    TEST_ASSERT_EQUAL_UINT(3, s.sources());
    I3cOptions o;
    o.sclChannel = 0;
    TEST_ASSERT_FALSE(o.valid());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_t_bit_is_odd_parity);
    RUN_TEST(test_broadcast_ccc_with_data);
    RUN_TEST(test_header_then_private_write_and_parity);
    RUN_TEST(test_entdaa_round);
    RUN_TEST(test_entdaa_bad_parity_and_nack);
    RUN_TEST(test_direct_ccc_and_target_segment);
    RUN_TEST(test_setdasa_assigns_an_address);
    RUN_TEST(test_rstdaa_forgets_addresses);
    RUN_TEST(test_legacy_i2c_write_and_read);
    RUN_TEST(test_unknown_address_with_bad_parity_but_no_i2c_pattern);
    RUN_TEST(test_read_ends_on_t0_and_data_after_it);
    RUN_TEST(test_controller_aborts_a_read);
    RUN_TEST(test_abort_then_stop_is_no_message);
    RUN_TEST(test_ibi_and_hot_join);
    RUN_TEST(test_hdr_until_its_exit);
    RUN_TEST(test_hdr_cut_by_the_record);
    RUN_TEST(test_fragment_before_the_first_start);
    RUN_TEST(test_message_cut_by_the_record_and_framing);
    RUN_TEST(test_messages_over_255_bytes_keep_their_header);
    RUN_TEST(test_coincident_edges_are_ambiguous);
    RUN_TEST(test_push_pull_at_12_5_mhz);
    RUN_TEST(test_record_starting_mid_daa);
    RUN_TEST(test_record_starting_with_sr_and_a_read);
    RUN_TEST(test_setaasa_is_named_but_not_learned);
    RUN_TEST(test_direct_rstdaa_and_setnewda_forget_addresses);
    RUN_TEST(test_enthdr_with_a_bad_t_bit_still_enters_hdr);
    RUN_TEST(test_three_sda_falls_are_no_hdr_exit);
    RUN_TEST(test_read_cut_at_t1_is_not_i2c);
    RUN_TEST(test_exact_255_byte_boundary_and_segments_agree);
    RUN_TEST(test_dropped_message_cannot_reclassify_stored_segments);
    RUN_TEST(test_csv_ack_needs_the_address_ack_bit);
    RUN_TEST(test_direct_ccc_to_two_targets);
    RUN_TEST(test_ccc_name_table_matches_the_sources);
    RUN_TEST(test_fast_clock_is_fs_low);
    RUN_TEST(test_csv_columns);
    RUN_TEST(test_protocol_entry);
    return UNITY_END();
}
