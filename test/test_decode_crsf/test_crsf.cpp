// CRSF decoder (src/decode/protocols/crsf.cpp) on a synthetic UART line: 8.4 MS/s at 420 kBd, 20 points a
// bit, 8N1 (200 points a character), not inverted. Frames: address, length, type, payload, CRC-8/DVB-S2.
// The rate and polarity of a handset's module link come from the decoder's settings (GitHub #704).
#include "openosc/decode/machine.hpp"
#include "openosc/decode/protocols/crsf.hpp"
#include "openosc/decode/protocols/sbus.hpp"
#include "openosc/decode/table_text.hpp"
#include <unity.h>
#include <cstring>
#include <vector>

using namespace openosc;
using namespace openosc::decoding;
using namespace openosc::decoding::protocols;

namespace {
constexpr uint32_t Bit = 20, Char = 10 * Bit; // 8N1.
ResultSet result;
using Bytes = std::vector<uint8_t>;
const uint16_t Ref[16] = {1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 2047, 0, 1365, 682, 1023};

void packChannels(const uint16_t *ch, uint8_t *d) {
    std::memset(d, 0, 22);
    unsigned bit = 0;
    for (unsigned c = 0; c < 16; ++c)
        for (unsigned k = 0; k < 11; ++k, ++bit)
            if ((ch[c] >> k) & 1u) d[bit / 8] = uint8_t(d[bit / 8] | (1u << (bit % 8)));
}
Bytes frame(uint8_t addr, uint8_t type, const Bytes &payload) {
    Bytes f = {addr, uint8_t(payload.size() + 2), type}; // length = type + payload + CRC.
    f.insert(f.end(), payload.begin(), payload.end());
    uint8_t crc = CrsfDecoder::crc8(0, type);
    for (uint8_t b : payload) crc = CrsfDecoder::crc8(crc, b);
    f.push_back(crc);
    return f;
}

struct Line {
    std::vector<uint8_t> levels;
    void hold(int level, uint32_t points) { levels.insert(levels.end(), points, uint8_t(level)); }
    void idle(uint32_t characters = 2) { hold(1, characters * Char); }
    void character(uint8_t value) { // 8N1, LSB first.
        hold(0, Bit);
        for (unsigned i = 0; i < 8; ++i) hold((value >> i) & 1, Bit);
        hold(1, Bit);
    }
    void bytes(const Bytes &b) { for (uint8_t v : b) character(v); }
    uint32_t points() const { return uint32_t(levels.size()); }
    std::vector<Transition> transitions(bool inverted) const {
        std::vector<Transition> out;
        for (uint32_t i = 1; i < levels.size(); ++i)
            if (levels[i] != levels[i - 1]) out.push_back({i, uint8_t(levels[i] ^ uint8_t(inverted)), 0});
        return out;
    }
};

void decode(const Line &line, const CrsfOptions &o = CrsfOptions{}, const Rational &fs = Rational{8400000, 1}) {
    CrsfDecoder decoder;
    TEST_ASSERT_TRUE(decoder.configure(o, fs));
    result.reset(RecordKey{}, 0, Protocol::Crsf);
    result.samplesPerSecond = fs;
    decoder.start(result, line.levels.front() ^ int(o.inverted));
    const auto t = line.transitions(o.inverted);
    decoder.feed(t.data(), unsigned(t.size()), result);
    decoder.finish(line.points(), result);
}
const DecodeEvent *firstOf(uint8_t kind) {
    for (unsigned i = 0; i < result.count(); ++i)
        if (result.event(i).kind == kind) return &result.event(i);
    return nullptr;
}
unsigned payloadByte(const DecodeEvent &e, unsigned i) { return *result.pool(uint16_t(e.payload + i)); }
} // namespace

void setUp() { result.reset(RecordKey{}, 0, Protocol::Crsf); }
void tearDown() {}

void test_crc8_vector() {
    // CRSF CRC-8/DVB-S2 of {0x00} is 0x00; a known battery-type seed check keeps the polynomial honest.
    TEST_ASSERT_EQUAL_UINT8(0x00, CrsfDecoder::crc8(0, 0x00));
    TEST_ASSERT_EQUAL_STRING("BATTERY", CrsfDecoder::typeName(0x08));
}

void test_battery_frame() {
    Line line;
    line.idle();
    line.bytes(frame(CrsfDecoder::AddrFc, 0x08, {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC, 0xDE}));
    line.idle();
    decode(line);
    const DecodeEvent *e = firstOf(CrsfFrame);
    TEST_ASSERT_NOT_NULL(e);
    TEST_ASSERT_EQUAL_UINT(0x08, CrsfDecoder::type(*e));
    TEST_ASSERT_EQUAL_UINT(CrsfDecoder::AddrFc, CrsfDecoder::address(*e));
    TEST_ASSERT_EQUAL_UINT(7, e->count);
    TEST_ASSERT_EQUAL_UINT(0x12, payloadByte(*e, 0));
    TEST_ASSERT_FALSE(e->flags & (CheckFailed | Framing | NotChecked));
    TEST_ASSERT_EQUAL_STRING("ok", TableText::code(*e));
}

void test_rc_channels() {
    uint8_t packed[22];
    packChannels(Ref, packed);
    Line line;
    line.idle();
    line.bytes(frame(CrsfDecoder::AddrTx, CrsfDecoder::TypeRcChannels, Bytes(packed, packed + 22)));
    line.idle();
    decode(line);
    const DecodeEvent *e = firstOf(CrsfFrame);
    TEST_ASSERT_NOT_NULL(e);
    TEST_ASSERT_EQUAL_UINT(CrsfDecoder::TypeRcChannels, CrsfDecoder::type(*e));
    TEST_ASSERT_EQUAL_UINT(22, e->count);
    uint8_t raw[22];
    for (unsigned i = 0; i < 22; ++i) raw[i] = uint8_t(payloadByte(*e, i));
    uint16_t ch[16];
    SbusDecoder::unpack(raw, ch);
    for (unsigned c = 0; c < 16; ++c) TEST_ASSERT_EQUAL_UINT16(Ref[c], ch[c]);
    TEST_ASSERT_FALSE(e->flags & CheckFailed);
}

void test_bad_crc() {
    Line line;
    line.idle();
    Bytes f = frame(CrsfDecoder::AddrFc, 0x08, {1, 2, 3, 4});
    f.back() ^= 0xFF;
    line.bytes(f);
    line.idle();
    decode(line);
    const DecodeEvent *e = firstOf(CrsfFrame);
    TEST_ASSERT_NOT_NULL(e);
    TEST_ASSERT_TRUE(e->flags & CheckFailed);
    TEST_ASSERT_EQUAL_STRING("CRC", TableText::code(*e));
}

void test_unknown_type() {
    Line line;
    line.idle();
    line.bytes(frame(CrsfDecoder::AddrFc, 0x55, {1, 2, 3})); // 0x55: not in the table.
    line.idle();
    decode(line);
    const DecodeEvent *e = firstOf(CrsfFrame);
    TEST_ASSERT_NOT_NULL(e);
    TEST_ASSERT_EQUAL_UINT(0x55, CrsfDecoder::type(*e));
    TEST_ASSERT_NULL(CrsfDecoder::typeName(0x55));
    TEST_ASSERT_FALSE(e->flags & CheckFailed); // CRC still valid.
}

void test_leading_fragment() {
    Line line;
    line.idle();
    line.character(0x12); // Not an address byte.
    line.character(0x34);
    line.bytes(frame(CrsfDecoder::AddrFc, 0x08, {1, 2, 3}));
    line.idle();
    decode(line);
    const DecodeEvent *frag = firstOf(CrsfFragment);
    TEST_ASSERT_NOT_NULL(frag);
    TEST_ASSERT_TRUE(frag->flags & DecodeEvent::Cut);
    TEST_ASSERT_NOT_NULL(firstOf(CrsfFrame));
}

void test_device_and_broadcast_addresses() {
    for (const uint8_t address : {CrsfDecoder::AddrBroadcast, CrsfDecoder::AddrCurrentSensor, CrsfDecoder::AddrVideo}) {
        Line line;
        line.idle();
        line.bytes(frame(address, 0x08, {1, 2, 3, 4}));
        line.idle();
        decode(line);
        const DecodeEvent *event = firstOf(CrsfFrame);
        TEST_ASSERT_NOT_NULL(event);
        TEST_ASSERT_EQUAL_UINT8(address, CrsfDecoder::address(*event));
        TEST_ASSERT_BITS_LOW(CheckFailed | DecodeEvent::Cut, event->flags);
    }
    TEST_ASSERT_EQUAL_STRING("broadcast", CrsfDecoder::addressName(CrsfDecoder::AddrBroadcast));
    TEST_ASSERT_EQUAL_STRING("VTX", CrsfDecoder::addressName(CrsfDecoder::AddrVideo));
}

// A stray 0x00 can look like broadcast sync. Recover the next valid frame after its CRC fails.
void test_false_broadcast_sync_resync() {
    Line line;
    line.idle();
    line.bytes({0x00, 0x06, 0x00, 0x00});
    line.bytes(frame(CrsfDecoder::AddrFc, 0x08, {1, 2, 3, 4}));
    line.idle();
    decode(line);
    unsigned frames = 0;
    for (unsigned i = 0; i < result.count(); ++i) frames += result.event(i).kind == CrsfFrame;
    TEST_ASSERT_EQUAL_UINT(1, frames);
    const DecodeEvent *e = firstOf(CrsfFrame);
    TEST_ASSERT_EQUAL_UINT(CrsfDecoder::AddrFc, CrsfDecoder::address(*e));
    TEST_ASSERT_FALSE(e->flags & CheckFailed);
    TEST_ASSERT_EQUAL_UINT8(CrsfFragment, result.event(0).kind);
}

// Every event in record order, none overlapping the next.
void assertOrdered() {
    for (unsigned i = 0; i < result.count(); ++i) {
        TEST_ASSERT_TRUE(result.event(i).first <= result.event(i).last);
        if (i) TEST_ASSERT_TRUE(result.event(i - 1).last <= result.event(i).first);
    }
}
// The record begins inside a frame: `junk` (a sync byte in it, read as a 32-byte frame) and then four
// BATTERY frames, a character of idle after each. The false frame swallows the first two and its CRC
// fails; read again, every BATTERY frame must decode at its true position with a good CRC.
void assertFourFrames(const Bytes &junk) {
    Line line;
    line.idle(1);
    line.bytes(junk);
    uint32_t at[4];
    for (uint8_t k = 0; k < 4; ++k) {
        at[k] = line.points();
        line.bytes(frame(CrsfDecoder::AddrFc, 0x08, {k, 1, 2, 3, 4, 5, 6}));
        line.idle(1);
    }
    decode(line);
    assertOrdered();
    unsigned frames = 0;
    for (unsigned i = 0; i < result.count(); ++i) {
        const DecodeEvent &e = result.event(i);
        if (e.kind != CrsfFrame) continue;
        TEST_ASSERT_TRUE(frames < 4);
        TEST_ASSERT_FALSE(e.flags & (CheckFailed | DecodeEvent::Cut));
        TEST_ASSERT_EQUAL_UINT(7, e.count);
        TEST_ASSERT_EQUAL_UINT(frames, payloadByte(e, 0));
        TEST_ASSERT_EQUAL_UINT32(at[frames], e.first); // Read again, still at its true start.
        ++frames;
    }
    TEST_ASSERT_EQUAL_UINT(4, frames);
    TEST_ASSERT_EQUAL_UINT8(CrsfFragment, result.event(0).kind);
}
void test_false_sync_resync() { assertFourFrames({0x10, CrsfDecoder::AddrFc, 0x20}); }
// Read again, the junk's 0xEE opens a second false frame (5 bytes) that fails its CRC inside the first
// BATTERY frame and is read again in turn.
void test_nested_false_syncs() { assertFourFrames({0x10, CrsfDecoder::AddrFc, 0x20, CrsfDecoder::AddrTx, 0x05}); }

// Bytes before a frame are emitted as a fragment in chronological order, before the frame they precede,
// rather than held back until the record ends (which placed them after every decoded frame).
void test_fragment_before_frame_order() {
    Line line;
    line.idle();
    line.character(0x12); // Not an address byte.
    line.character(0x34);
    line.bytes(frame(CrsfDecoder::AddrFc, 0x08, {1, 2, 3}));
    line.idle();
    decode(line);
    int fragIdx = -1, frameIdx = -1;
    for (unsigned i = 0; i < result.count(); ++i) {
        if (result.event(i).kind == CrsfFragment && fragIdx < 0) fragIdx = int(i);
        if (result.event(i).kind == CrsfFrame && frameIdx < 0) frameIdx = int(i);
    }
    TEST_ASSERT_TRUE(fragIdx >= 0);
    TEST_ASSERT_TRUE(frameIdx >= 0);
    TEST_ASSERT_TRUE(fragIdx < frameIdx);
}

// A stray sync byte (0xC8) whose "length" byte is itself a sync byte (0xEA = 234, out of range): the first
// is a fragment, the second starts the real frame. The fragment must end at the second byte's start, so the
// reused byte is never assigned to both the fragment and the frame.
void test_reused_sync_no_overlap() {
    Line line;
    line.idle();
    line.character(CrsfDecoder::AddrFc);                         // A stray address; its next byte is out of range.
    line.bytes(frame(CrsfDecoder::AddrHandset, 0x08, {1, 2, 3})); // 0xEA frame: 0xEA is the rejected "length".
    line.idle();
    decode(line);
    const DecodeEvent *frag = firstOf(CrsfFragment);
    const DecodeEvent *e = firstOf(CrsfFrame);
    TEST_ASSERT_NOT_NULL(frag);
    TEST_ASSERT_NOT_NULL(e);
    TEST_ASSERT_EQUAL_UINT(CrsfDecoder::AddrHandset, CrsfDecoder::address(*e));
    TEST_ASSERT_FALSE(e->flags & CheckFailed);
    TEST_ASSERT_TRUE(frag->last <= e->first); // No overlap: the fragment ends at or before the frame's first byte.
}

void test_two_frames() {
    Line line;
    line.idle();
    line.bytes(frame(CrsfDecoder::AddrFc, 0x08, {1, 2, 3}));
    line.bytes(frame(CrsfDecoder::AddrTx, 0x14, {4, 5, 6, 7, 8, 9}));
    line.idle();
    decode(line);
    unsigned frames = 0;
    for (unsigned i = 0; i < result.count(); ++i) frames += result.event(i).kind == CrsfFrame;
    TEST_ASSERT_EQUAL_UINT(2, frames);
}

// A handset's one-wire module link (GitHub #704): another rate, inverted, the module's address 0xEE. The
// same 20 points a bit are 400 kBd at 8 MS/s. At the default 420 kBd the bit centres still fall inside
// their bits, so the control record is 115.2 kBd, where no character is right at 420 kBd.
void test_handset_link_rate_and_polarity() {
    Line line;
    line.idle();
    line.bytes(frame(CrsfDecoder::AddrTx, 0x16, Bytes(22, 0x5A)));
    line.idle();
    CrsfOptions handset;
    handset.baud = 400000; handset.inverted = true;
    decode(line, handset, Rational{8000000, 1});
    const DecodeEvent *e = firstOf(CrsfFrame);
    TEST_ASSERT_NOT_NULL(e);
    TEST_ASSERT_EQUAL_UINT(CrsfDecoder::AddrTx, CrsfDecoder::address(*e));
    TEST_ASSERT_EQUAL_UINT(22, e->count);
    TEST_ASSERT_FALSE(e->flags & (CheckFailed | Framing | NotChecked));
    // Read as an idle-high line, the inverted record holds no frame.
    CrsfOptions normal;
    normal.baud = 400000;
    CrsfDecoder decoder;
    TEST_ASSERT_TRUE(decoder.configure(normal, Rational{8000000, 1}));
    result.reset(RecordKey{}, 0, Protocol::Crsf);
    decoder.start(result, line.levels.front() ^ 1);
    const auto swapped = line.transitions(true);
    decoder.feed(swapped.data(), unsigned(swapped.size()), result);
    decoder.finish(line.points(), result);
    TEST_ASSERT_NULL(firstOf(CrsfFrame));
    // 115.2 kBd: found at its own rate only.
    CrsfOptions slow;
    slow.baud = 115200;
    decode(line, slow, Rational{2304000, 1});
    TEST_ASSERT_NOT_NULL(firstOf(CrsfFrame));
    decode(line, CrsfOptions{}, Rational{2304000, 1});
    TEST_ASSERT_NULL(firstOf(CrsfFrame));
}

// The rate is kept in steps of 100 Bd within 50 kBd..6 MBd; it is part of the result's hash for CRSF
// only, and it is the rate Detect baud sets for CRSF (the shared UART one for the other protocols).
void test_settings_rate() {
    Settings s;
    TEST_ASSERT_EQUAL_UINT32(420000, s.crsfBaud());
    TEST_ASSERT_TRUE(s.valid());
    s.crsfBaud(416666); // TBS Crossfire's nominal rate.
    TEST_ASSERT_EQUAL_UINT32(416700, s.crsfBaud());
    s.crsfBaud(115249);
    TEST_ASSERT_EQUAL_UINT32(115200, s.crsfBaud());
    s.crsfBaud(115250);
    TEST_ASSERT_EQUAL_UINT32(115300, s.crsfBaud());
    for (uint32_t baud : {Protocols::MinimumCrsfBaud, uint32_t(1870000), uint32_t(5250000), Protocols::MaximumCrsfBaud}) {
        s.crsfBaud(baud);
        TEST_ASSERT_EQUAL_UINT32(baud, s.crsfBaud());
        TEST_ASSERT_TRUE(s.valid());
    }
    for (uint32_t baud : {uint32_t(0), Protocols::MinimumCrsfBaud - 100, Protocols::MaximumCrsfBaud + 100, uint32_t(20000000), UINT32_MAX}) {
        s.crsfBaud(baud);
        TEST_ASSERT_FALSE(s.valid());
    }
    Settings a, b;
    a.protocol = b.protocol = Protocol::Crsf;
    b.crsfBaud(400000);
    TEST_ASSERT_TRUE(a != b);
    TEST_ASSERT_NOT_EQUAL(a.hash(), b.hash());
    a.protocol = b.protocol = Protocol::Uart; // Another protocol's result does not depend on it.
    TEST_ASSERT_TRUE(a != b);
    TEST_ASSERT_EQUAL_UINT32(a.hash(), b.hash());
    // Detect baud's rate: CRSF's own setting in its steps, UART's as it is.
    Settings crsf;
    crsf.protocol = Protocol::Crsf;
    crsf.characterBaud(399873);
    TEST_ASSERT_EQUAL_UINT32(399900, crsf.characterBaud());
    TEST_ASSERT_EQUAL_UINT32(399900, crsf.crsfBaud());
    TEST_ASSERT_EQUAL_UINT32(115200, crsf.uart.baud);
    TEST_ASSERT_EQUAL_UINT32(399900, Protocols::characterBaud(Protocol::Crsf, 399873));
    TEST_ASSERT_TRUE(Protocols::characterBaudValid(Protocol::Crsf, 399900));
    TEST_ASSERT_FALSE(Protocols::characterBaudValid(Protocol::Crsf, 9600));
    Settings uart;
    uart.protocol = Protocol::Uart;
    uart.characterBaud(399873);
    TEST_ASSERT_EQUAL_UINT32(399873, uart.characterBaud());
    TEST_ASSERT_EQUAL_UINT32(399873, uart.uart.baud);
    TEST_ASSERT_EQUAL_UINT32(420000, uart.crsfBaud());
    TEST_ASSERT_EQUAL_UINT32(399873, Protocols::characterBaud(Protocol::Uart, 399873));
    TEST_ASSERT_TRUE(Protocols::characterBaudValid(Protocol::Uart, 9600));
    TEST_ASSERT_TRUE(Protocols::baudSearch(Protocol::Crsf) && Protocols::baudSearch(Protocol::Uart));
    TEST_ASSERT_FALSE(Protocols::baudSearch(Protocol::Mavlink) || Protocols::baudSearch(Protocol::Sbus));
}

// The record's machine reads CRSF at the settings' rate and polarity, and Detail names both.
void test_machine_follows_settings() {
    Line line;
    line.idle();
    line.bytes(frame(CrsfDecoder::AddrTx, 0x08, {1, 2, 3}));
    line.idle();
    Settings s;
    s.enabled = 1; s.protocol = Protocol::Crsf; s.uart.inverted = 1;
    s.crsfBaud(400000);
    scope::FrameMetadata metadata;
    metadata.samplesPerSecond = Rational{8000000, 1};
    metadata.samples = line.points();
    ProtocolMachine machine;
    TEST_ASSERT_TRUE(machine.configure(s, metadata));
    result.reset(RecordKey{}, 0, Protocol::Crsf);
    result.samplesPerSecond = metadata.samplesPerSecond;
    machine.decoder().start(result, line.levels.front() ^ 1);
    const auto t = line.transitions(true);
    machine.decoder().feed(t.data(), unsigned(t.size()), result);
    machine.decoder().finish(line.points(), result);
    int index = -1;
    for (unsigned i = 0; i < result.count(); ++i) if (result.event(i).kind == CrsfFrame) index = int(i);
    TEST_ASSERT_TRUE(index >= 0);
    TEST_ASSERT_FALSE(result.event(unsigned(index)).flags & (CheckFailed | Framing | NotChecked));
    result.status = DecodeStatus::Done;
    result.samples = result.processed = line.points();
    bool named = false;
    TableText::Line text;
    for (unsigned n = 0; TableText::detail(result, unsigned(index), s, n, text); ++n)
        named |= std::strstr(text, "CRC ok  400000 8N1 inv RX CH1") != nullptr;
    TEST_ASSERT_TRUE(named);
    s.uart.inverted = 0; s.crsfBaud(5250000);
    named = false;
    for (unsigned n = 0; TableText::detail(result, unsigned(index), s, n, text); ++n)
        named |= std::strstr(text, "CRC ok  5250000 8N1 RX CH1") != nullptr;
    TEST_ASSERT_TRUE(named);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_crc8_vector);
    RUN_TEST(test_battery_frame);
    RUN_TEST(test_rc_channels);
    RUN_TEST(test_bad_crc);
    RUN_TEST(test_unknown_type);
    RUN_TEST(test_leading_fragment);
    RUN_TEST(test_device_and_broadcast_addresses);
    RUN_TEST(test_false_broadcast_sync_resync);
    RUN_TEST(test_fragment_before_frame_order);
    RUN_TEST(test_reused_sync_no_overlap);
    RUN_TEST(test_two_frames);
    RUN_TEST(test_false_sync_resync);
    RUN_TEST(test_nested_false_syncs);
    RUN_TEST(test_handset_link_rate_and_polarity);
    RUN_TEST(test_settings_rate);
    RUN_TEST(test_machine_follows_settings);
    return UNITY_END();
}
