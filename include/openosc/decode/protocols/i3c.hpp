#pragma once
#include "openosc/decode/protocols/types.hpp"

namespace openosc::decoding::protocols {
struct I3cOptions {
    uint8_t sdaChannel = 0, sclChannel = 1; // Transition::channel of each line (0 CH1, 1 CH2).
    uint32_t windowPoints = 1;              // As I2cOptions::windowPoints: edges of the two lines this close are of unknown order.
    bool valid() const { return sdaChannel <= 1 && sclChannel <= 1 && sdaChannel != sclChannel && windowPoints; }
};
// MIPI I3C (I3C Basic) in SDR mode on SDA and SCL. START, Sr and STOP are SDA edges while SCL is high
// and a bit is SDA at the rising SCL edge, as in I2C. A message runs from its START or Sr to the next Sr,
// STOP or HDR entry: an address byte (7 bits, RnW, ACK), then 9-bit data words whose ninth bit is the
// T-bit: odd parity on a controller write (T = NOT XOR of the 8 bits), end of data on a target read
// (1 more data follows, 0 the last word). A read the controller ends on a T-bit of 1 has an Sr right
// on that T-bit (aborted by the controller, not an error).
// One I3cMessage event a message:
//   field  the 7-bit address (0x7E the broadcast address)
//   aux    bit 0 read, 1 the record's first condition with nothing before it (START or Sr not known),
//          2 address NACK, 3 began with Sr, 4 ended with Sr, 5 ended with STOP, 6 ended by an ENTHDR CCC
//          (HDR follows), 7 read ended by the controller on T = 1, bits 8-11 the type, 12 the target
//          ended its read (T = 0), 13 bits 16-23 hold the CCC code (a CccTarget: the direct CCC it
//          answers), 14 the address byte and its ACK bit were received; for Daa bits 16-23 the bits of
//          the round received (73 whole); 24-31 segment group
//   payload the bytes: Ccc: the CCC code, then its defining byte and data; Daa: the provisioned ID (6
//          bytes, first sent first), BCR, DCR, then the assigned address byte (address << 1 | parity);
//          every other type its data bytes.
// Types: Private (an address other than 7E), Ccc (7E/W: a broadcast or direct CCC, or the 7E header
// alone), CccTarget (a target's segment after Sr while a direct CCC is in effect), Daa (an ENTDAA round:
// Sr 7E/R, 64 bits of PID, BCR and DCR from the target, the address and its odd parity bit, the
// target's ACK; a NACK of 7E/R ends the assignment. Any 7E/R after Sr is taken as one: AN5879 shows no
// other use, so a record that begins inside ENTDAA still decodes), Ibi (a read header right after a
// START: an in-band interrupt, or a private read sent without the 7E header), HotJoin (7'h02/W right
// after a START), Legacy (an I2C message on the I3C bus, see below). The record's first condition, with
// no clock before it, may be an Sr of a frame the record began inside: its message is not called IBI
// or Hot-Join (Private); clocks before it make it an Sr.
// Legacy I2C on the bus is a heuristic: the address phase is the same; only the ninth bits tell a
// message apart. Addresses assigned in this record are I3C: ENTDAA (ACKed, good parity), SETDASA and
// SETNEWDA (which frees the old one); RSTDAA, broadcast or direct, clears them. SETAASA's static
// addresses are not in the record, so not learned. A write or read to any other address is taken as
// I2C when its ninth bits are no valid I3C T-bits but form the I2C pattern: a write whose T parity
// fails with every ninth bit before the last 0 (ACKs), a read of two or more bytes with a 0 (ACK)
// before its last, or a one-byte read ending in 1 (NACK) with a condition after it. Its ninth bits are
// then ACK / NACK, as in I2C. An I2C write whose ACK bits happen to match the parity reads as I3C.
// I3cHdr: from the end of an ENTHDRx CCC (entered even with a bad T-bit, flagged on the CCC) to the HDR
// exit pattern (four or more SDA falls while SCL is low, then SCL rising): field the HDR mode x (0 DDR,
// 1 TSP, 2 TSL, 3 BT). Not decoded: NotChecked.
// I3cFragment: clocked bits before the record's first START (Cut) or without a START (Framing).
// Push-pull at 12.5 MHz: SDA changes a few ns after SCL falls, often within the coincidence window (the
// four-lane read skew) of the SCL edges around it. Such an edge is data, not a condition, when it is
// nearer the SCL fall after it than the rise before it, or in the first third of SCL high (late data,
// as I2C); later in SCL high it is a START or STOP of unknown order (Ambiguous). See highSide().
// Flags: ParityError for a write T-bit or DAA address parity that fails; NoAck for a NACKed address (but
// the 7E/R that ends ENTDAA) or a NACKed DAA address or I2C write byte; Framing for a START/STOP inside
// a word or right on its ninth bit (but the controller's Sr on a read T-bit of 1), a message without its
// address, data clocked after the target's T = 0, or a DAA round cut or clocked past its ACK. A START or
// Sr followed by STOP with at most one clock between makes no event (an aborted read ended so).
// Ambiguous for an SDA edge whose order against an SCL edge is not known (above); FsLow for an SCL half
// period under 3 points; Cut when the record ends inside a message or HDR. A message over 255 bytes is
// segmented: its type and a parity error decided at its end are written back to every segment.
class I3cDecoder final : public ProtocolDecoder {
public:
    enum Type : uint8_t { Private, Ccc, CccTarget, Daa, Ibi, HotJoin, Legacy, TypeCount };
    static constexpr uint32_t AuxRead = 1u << 0, AuxStartUnknown = 1u << 1, AuxAddressNack = 1u << 2, AuxBeganSr = 1u << 3, AuxEndedSr = 1u << 4,
                              AuxEndedStop = 1u << 5, AuxEndedHdr = 1u << 6, AuxAborted = 1u << 7, AuxEndOfData = 1u << 12,
                              AuxCcc = 1u << 13, AuxAddressDone = 1u << 14;
    static constexpr uint8_t Broadcast = 0x7E, HotJoinAddress = 0x02, Entdaa = 0x07, Rstdaa = 0x06, RstdaaDirect = 0x86,
                             Setaasa = 0x29, Setdasa = 0x87, Setnewda = 0x88;
    static constexpr unsigned DaaBits = 64 + 8 + 1; // PID, BCR, DCR; address and parity; ACK.
    static Type type(const DecodeEvent &e) { return Type((e.aux >> 8) & 15u); }
    static unsigned address(const DecodeEvent &e) { return e.field & 0x7Fu; }
    static bool read(const DecodeEvent &e) { return e.aux & AuxRead; }
    static bool hasCcc(const DecodeEvent &e) { return e.aux & AuxCcc; }
    static unsigned ccc(const DecodeEvent &e) { return (e.aux >> 16) & 0xFFu; }
    static unsigned daaBits(const DecodeEvent &e) { return (e.aux >> 16) & 0xFFu; }
    // The CCC's name ("ENTDAA", "GETPID"), or null for a reserved or vendor code.
    static const char *cccName(unsigned code);
    static const char *hdrModeName(unsigned mode); // "DDR", "TSP", "TSL", "BT", or null.
    static bool tBit(uint8_t value) { return !parity(value); } // The odd-parity T-bit of a write.
    static bool parity(unsigned value) { value ^= value >> 4; value ^= value >> 2; value ^= value >> 1; return value & 1u; }
    bool configure(const I3cOptions &options);
    void start(ResultSet &result, int initialLevel) override;
    void initialLevel(uint8_t channel, int level);
    void feed(const Transition *transitions, unsigned count, ResultSet &result) override;
    void finish(uint32_t samples, ResultSet &result) override;
    uint32_t dropped() const { return writer_.dropped(); }
    uint32_t windowOverflows() const { return queue_.overflows(); }
private:
    // Pending: a START or Sr seen, its message begun at the second SCL rise after it (the first may be the
    // clock of a STOP right after it: a controller's Sr on a read T-bit, then STOP, is no message).
    enum class Phase : uint8_t { Idle, Pending, Address, Data, Daa, Hdr };
    enum class Side : uint8_t { NextData, LateData, Condition };
    Side highSide(uint32_t sda, uint32_t rise, const Transition *fall) const;
    void process(const CoincidenceQueue::Item &item, ResultSet &result);
    void clock(const Transition &t, bool ambiguous, ResultSet &result);
    void data(const Transition &t, bool ambiguous, ResultSet &result);
    void condition(uint32_t index, bool start, ResultSet &result);
    void pend(uint32_t index, bool repeated, bool unknown);
    void begin(ResultSet &result);
    void segments(ResultSet &result, uint32_t typeBits, uint16_t flags);
    void close(uint32_t index, uint32_t endBits, ResultSet &result);
    void addressByte(ResultSet &result);
    void dataByte(uint32_t index, ResultSet &result);
    void daaRise(int bit, uint32_t index, ResultSet &result);
    void daaBit(int bit, uint32_t index, ResultSet &result);
    void hdr(uint32_t index, ResultSet &result);
    void flushFragment(uint32_t index, ResultSet &result);
    void mark(uint16_t flags, ResultSet &result);
    void lowRate(ResultSet &result);
    bool known(unsigned address) const { return known_[address >> 3 & 15u] >> (address & 7u) & 1u; }
    void learn(unsigned address) { known_[address >> 3 & 15u] |= uint8_t(1u << (address & 7u)); }
    void forget(unsigned address) { known_[address >> 3 & 15u] &= uint8_t(~(1u << (address & 7u))); }
    I3cOptions options_;
    CoincidenceQueue queue_;
    EventWriter writer_;
    uint32_t sclRise_ = 0, sclFall_ = 0, byteFirst_ = 0, fragmentFirst_ = 0, fragmentLast_ = 0;
    uint32_t pendingIndex_ = 0, pendingRise_ = 0, heldIndex_ = 0, lastSda_ = 0, sclHigh_ = 0;
    uint16_t pendingFlags_ = 0;
    int8_t pendingBit_ = -1, heldBit_ = -1; // A DAA bit is held until the next SCL rise shows it is no condition's clock.
    uint16_t shift_ = 0, dataBytes_ = 0;
    uint8_t bits_ = 0, daaBits_ = 0, type_ = Private, frameCcc_ = 0xFF, hdrFalls_ = 0;
    uint8_t known_[16]{}; // Addresses assigned in this record: I3C targets.
    int8_t sda_ = -1, scl_ = -1;
    Phase phase_ = Phase::Idle;
    bool configured_ = false, fragment_ = false, fragmentAmbiguous_ = false, seenCondition_ = false, daa_ = false,
         lastNinth_ = false, zerosBefore_ = true, onesBefore_ = true, parityBad_ = false, ended_ = false,
         afterEnd_ = false, pendingRepeated_ = false, pendingUnknown_ = false, sdaSeen_ = false;
    uint8_t unit_ = 0;
};
} // namespace openosc::decoding::protocols
