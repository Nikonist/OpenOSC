#pragma once
#include "openosc/decode/protocols/types.hpp"

namespace openosc::decoding::protocols {
// Compact JTAG (IEEE 1149.7) on its two wires: TCKC on one channel, the bidirectional TMSC on the other.
// The scope has two channels, so there is no 4-wire IEEE 1149.1 decoder to build on: this one follows
// the JTAG TAP itself from the TMS, TDI and TDO bits the cJTAG formats carry.
//
// TMSC is read at TCKC's rising edge (its level just before the edge). TMSC edges while TCKC is high
// are an escape, known at TCKC's falling edge; a clock cycle that carries one is not a bit. The number
// of edges, an odd count read as the even one below it, says which escape it is: 2 custom, 4 deselection,
// 6 selection, 8 or more reset. An edge within the two lines' uncertainty window of a TCKC edge counts
// only beside a clear edge (the escape is then flagged Ambiguous): a probe drives TMSC at or just after
// a TCKC edge, so such an edge alone is a bit.
//   Reset: JScan0, the standard format, where TCKC is TCK and TMSC is TMS. The TAP is then in
//          Test-Logic-Reset and moves on TMS; TDI and TDO are not on the wire.
//   Selection: an activation packet follows, LSB first: OAC (4 bits), EC (4), CP (4). OAC 1100 with
//          EC 1000 starts OScan1, in Test-Logic-Reset when a reset escape and only TMS 0 clocks came
//          before the selection (OpenOCD's Test-Logic-Reset in OScan1), else in a TAP state known
//          after five TMS 1. OAC and EC 0000 is the long form: 24 bits of register values come
//          before CP; all zero keeps JScan0. Any other code is shown and its format not decoded.
//   Deselection: the TAP.7 controller is offline until the next escape.
// OScan1: three TCKC cycles per TCK, nTDI and TMS from the probe, then TDO from the target; the TAP
// moves at the third. A zero-bit DR scan (ZBS: Capture-DR, Exit1-DR, Update-DR) raises the control
// level, and the next DR scan through Shift-DR locks it. At control level 2 every DR scan is one part
// of a TAP.7 command: its value is its Shift-DR clock count. Store Format (STFMT, opcode 3) to 9 in
// JScan0 changes to OScan1 after its 4-clock check packet. STFMT 0 in OScan1 returns to JScan0, where
// the TAP state is known again after five TMS 1. Any other format is shown as not decoded until the
// next escape. Select-IR-Scan and Test-Logic-Reset leave the control level.
struct CjtagOptions {
    uint8_t clockChannel = 0, dataChannel = 1;
    uint32_t windowPoints = 1;
    bool valid() const { return clockChannel <= 1 && dataChannel <= 1 && clockChannel != dataChannel && windowPoints; }
};

// CjtagScan: one pass of the TAP from Test-Logic-Reset or Run-Test/Idle to the next one of them, or
// from Update-xR straight to Select-DR-Scan. A scan goes on through Pause-DR and Pause-IR.
//   field  bits 0-15 the clocks in Shift-xR (saturating), bits 16-19 the start state, bits 20-23 the end
//          state, bits 24-26 the type (Type), bits 27-29 the control level, bit 30 TDI and TDO known.
//   aux    bits 0-7 the command part (1 or 2), bits 8-15 a part 2's opcode, bits 24-31 group.
//   payload Words16, one element per 8 shifted bits: TDI in the low byte, TDO in the high byte, the
//          first shifted bit in bit 0 of each (JTAG shifts LSB first).
// CjtagLink: the link around the scans.
//   field  bits 0-3 the Link type. Escape: bits 4-7 its Escape class, bits 8-15 the TMSC edges counted.
//          Activation: bits 4-7 OAC, 8-11 EC, 12-15 CP, bits 16-21 the bits received. Format: bits 8-12
//          the scan format now in use. Region: bits 4-7 its Region, bits 8-12 the format (Region Format).
//   aux    Activation: the long form's 24 register bits. Region: the TCKC clocks in it. Bits 24-31 group.
// Flags: Cut (a scan or activation an escape or the record's end interrupted, activity before the
// record's first escape), NotChecked (a region whose format is not decoded), Ambiguous, FsLow.
class CjtagDecoder final : public ProtocolDecoder {
public:
    enum State : uint8_t {
        TestLogicReset, RunTestIdle, SelectDr, CaptureDr, ShiftDr, Exit1Dr, PauseDr, Exit2Dr, UpdateDr,
        SelectIr, CaptureIr, ShiftIr, Exit1Ir, PauseIr, Exit2Ir, UpdateIr, Unknown
    };
    enum Type : uint8_t { Move, Ir, Dr, Zbs, Lock, Command };
    enum Link : uint8_t { Escape, Activation, Format, Region };
    enum EscapeClass : uint8_t { None, Custom, Deselection, Selection, Reset };
    enum RegionReason : uint8_t { BeforeEscape, Offline, NotDecoded, UnknownActivation, Unsynced };
    static constexpr unsigned Oscan1 = 9, Jscan0 = 0, StoreFormat = 3, CheckPacketClocks = 4;
    static constexpr uint8_t OacOscan1 = 0xC, EcOscan1 = 0x8;
    static constexpr unsigned ShortActivationBits = 12, LongActivationBits = 36;

    bool configure(const CjtagOptions &options);
    void start(ResultSet &result, int initialLevel) override;
    void initialLevel(uint8_t channel, int level);
    void feed(const Transition *transitions, unsigned count, ResultSet &result) override;
    void finish(uint32_t samples, ResultSet &result) override;
    uint32_t dropped() const { return writer_.dropped(); }
    uint32_t windowOverflows() const { return queue_.overflows(); }

    // CjtagScan
    static unsigned bits(const DecodeEvent &e) { return e.field & 0xFFFFu; }
    static unsigned startState(const DecodeEvent &e) { return e.field >> 16 & 15u; }
    static unsigned endState(const DecodeEvent &e) { return e.field >> 20 & 15u; }
    static unsigned type(const DecodeEvent &e) { return e.field >> 24 & 7u; }
    static unsigned level(const DecodeEvent &e) { return e.field >> 27 & 7u; }
    static bool values(const DecodeEvent &e) { return e.field >> 30 & 1u; }
    static unsigned part(const DecodeEvent &e) { return e.aux & 0xFFu; }
    static unsigned opcode(const DecodeEvent &e) { return e.aux >> 8 & 0xFFu; }
    // CjtagLink
    static unsigned link(const DecodeEvent &e) { return e.field & 15u; }
    static unsigned escapeClass(const DecodeEvent &e) { return e.field >> 4 & 15u; }
    static unsigned edges(const DecodeEvent &e) { return e.field >> 8 & 0xFFu; }
    static unsigned oac(const DecodeEvent &e) { return e.field >> 4 & 15u; }
    static unsigned ec(const DecodeEvent &e) { return e.field >> 8 & 15u; }
    static unsigned cp(const DecodeEvent &e) { return e.field >> 12 & 15u; }
    static unsigned activationBits(const DecodeEvent &e) { return e.field >> 16 & 63u; }
    static bool longForm(const DecodeEvent &e) { return activationBits(e) >= 8 && oac(e) == 0 && ec(e) == 0; }
    static uint32_t registers(const DecodeEvent &e) { return e.aux & 0xFFFFFFu; }
    static unsigned format(const DecodeEvent &e) { return e.field >> 8 & 31u; }
    static unsigned reason(const DecodeEvent &e) { return e.field >> 4 & 15u; }
    static uint32_t clocks(const DecodeEvent &e) { return e.aux & 0xFFFFFFu; }
    static unsigned nextState(unsigned state, unsigned tms); // The IEEE 1149.1 TAP; Unknown stays Unknown.
    static const char *stateName(unsigned state);
    static const char *escapeName(unsigned escapeClass);
    // "OScan1", "JScan0", else null: the formats the decoder reads.
    static const char *formatName(unsigned format);

private:
    enum class Mode : uint8_t { Unknown, Offline, Standard, Oscan1, Activation, NotDecoded };
    void process(const CoincidenceQueue::Item &item, ResultSet &result);
    void cycle(uint32_t fall, ResultSet &result);
    // TMSC edges while TCKC was high. One inside a TCKC edge's window may be the probe's next bit, or the
    // first or last edge of an escape: beside a clear edge such edges count (the escape is then Ambiguous).
    unsigned escapeEdges() const { return edges_ ? unsigned(edges_) + excludedEdges_ : 0u; }
    void escape(unsigned count, uint32_t first, uint32_t last, ResultSet &result);
    void bit(unsigned value, uint32_t index, uint16_t flags, ResultSet &result);
    void activationBit(unsigned value, uint32_t index, uint16_t flags, ResultSet &result);
    void tap(unsigned tms, unsigned tdi, unsigned tdo, bool known, uint32_t first, uint32_t last, uint16_t flags,
             ResultSet &result);
    void openScan(uint32_t first, State from, ResultSet &result);
    void endScan(State end, uint32_t last, uint16_t flags, ResultSet &result);
    void regionClock(RegionReason reason, uint32_t first, uint32_t last, uint16_t flags, ResultSet &result,
                     unsigned clocks = 1);
    void endRegion(ResultSet &result);
    void endActivation(uint16_t flags, ResultSet &result);
    void link(uint32_t field, uint32_t aux, uint32_t first, uint32_t last, uint16_t flags, ResultSet &result);
    void clearControl() { zbs_ = 0; level_ = 0; part_ = 1; locked_ = false; }
    void enter(Mode mode, unsigned format = 0);

    CjtagOptions options_;
    CoincidenceQueue queue_;
    EventWriter writer_;
    // The clock cycle being read.
    uint32_t lastEdge_ = 0, rise_ = 0;
    uint16_t sampleFlags_ = 0;
    uint8_t edges_ = 0, excludedEdges_ = 0;
    int8_t clock_ = -1, data_ = -1;
    bool configured_ = false, seenEdge_ = false, low_ = false, pending_ = false, sample_ = false, excluded_ = false;
    // The link.
    Mode mode_ = Mode::Unknown;
    uint8_t format_ = 0;      // The format of a NotDecoded region.
    bool escaped_ = false;    // An escape was seen in this record.
    bool afterReset_ = false; // A reset escape, then only TMS 0 and a selection: not yet taken by an activation.
    bool followed_ = false;   // The TAP was followed without a gap since the last reset escape.
    uint64_t activation_ = 0;
    uint32_t activationFirst_ = 0, activationLast_ = 0;
    uint16_t activationFlags_ = 0;
    uint8_t activationBits_ = 0;
    // A region of clocks that are not decoded.
    bool regionOpen_ = false;
    RegionReason region_ = BeforeEscape;
    uint32_t regionFirst_ = 0, regionLast_ = 0, regionClocks_ = 0;
    uint16_t regionFlags_ = 0;
    uint8_t regionFormat_ = 0;
    // OScan1 packet.
    uint8_t phase_ = 0, ntdi_ = 0, tms_ = 0;
    uint32_t packetFirst_ = 0;
    uint16_t packetFlags_ = 0;
    // The TAP and the scan being written.
    State state_ = Unknown;
    uint8_t ones_ = 0;
    bool scanOpen_ = false, captureDr_ = false, captureIr_ = false, shiftDr_ = false, shiftIr_ = false,
         updateDr_ = false, selectIr_ = false;
    State scanStart_ = Unknown;
    uint32_t scanLast_ = 0, shifted_ = 0, chunkFirst_ = 0;
    uint16_t scanFlags_ = 0, chunk_ = 0, scanIndex_ = 0; // scanIndex_: the set's count when the scan began.
    uint8_t chunkBits_ = 0;
    // TAP.7 control level and command parts.
    uint8_t zbs_ = 0, level_ = 0, part_ = 1, opcode_ = 0, checkClocks_ = 0;
    bool locked_ = false, checkPending_ = false;
    uint32_t checkFirst_ = 0;
};
} // namespace openosc::decoding::protocols
