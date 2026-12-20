#include "openosc/decode/protocols/i3c.hpp"

namespace openosc::decoding::protocols {
namespace {
// A whole SCL half period under this many points: the unit is FsLow (MinPointsPerBit a clock period).
constexpr uint32_t MinHalfPeriod = (MinPointsPerBit + 1) / 2;
constexpr uint8_t RiseInUnit = 1u << 0, FallInUnit = 1u << 1, FragmentLow = 1u << 2;
constexpr uint32_t TypeMask = 15u << 8;
constexpr uint8_t HdrFirst = 0x20, HdrLast = 0x27; // ENTHDR0..7: the bus continues in HDR mode x.
constexpr uint8_t HdrExitFalls = 4;                 // SDA falls while SCL is low that make the HDR exit.
} // namespace
// The common command codes of MIPI I3C Basic: broadcast 0x00-0x7F, direct 0x80-0xFE.
const char *I3cDecoder::cccName(unsigned code) {
    switch (code) {
    case 0x00: case 0x80: return "ENEC";
    case 0x01: case 0x81: return "DISEC";
    case 0x02: case 0x82: return "ENTAS0";
    case 0x03: case 0x83: return "ENTAS1";
    case 0x04: case 0x84: return "ENTAS2";
    case 0x05: case 0x85: return "ENTAS3";
    case 0x06: case 0x86: return "RSTDAA";
    case 0x07: return "ENTDAA";
    case 0x08: return "DEFTGTS";
    case 0x09: case 0x89: return "SETMWL";
    case 0x0A: case 0x8A: return "SETMRL";
    case 0x0B: return "ENTTM";
    case 0x0C: return "SETBUSCON";
    case 0x12: case 0x92: return "ENDXFER";
    case 0x20: return "ENTHDR0";
    case 0x21: return "ENTHDR1";
    case 0x22: return "ENTHDR2";
    case 0x23: return "ENTHDR3";
    case 0x24: return "ENTHDR4";
    case 0x25: return "ENTHDR5";
    case 0x26: return "ENTHDR6";
    case 0x27: return "ENTHDR7";
    case 0x28: case 0x98: return "SETXTIME";
    case 0x29: return "SETAASA";
    case 0x2A: case 0x9A: return "RSTACT";
    case 0x2B: return "DEFGRPA";
    case 0x2C: case 0x9C: return "RSTGRPA";
    case 0x2D: case 0x9D: return "MLANE";
    case 0x87: return "SETDASA";
    case 0x88: return "SETNEWDA";
    case 0x8B: return "GETMWL";
    case 0x8C: return "GETMRL";
    case 0x8D: return "GETPID";
    case 0x8E: return "GETBCR";
    case 0x8F: return "GETDCR";
    case 0x90: return "GETSTATUS";
    case 0x91: return "GETACCCR";
    case 0x93: return "SETBRGTGT";
    case 0x94: return "GETMXDS";
    case 0x95: return "GETCAPS";
    case 0x96: return "SETROUTE";
    case 0x97: return "D2DXFER";
    case 0x99: return "GETXTIME";
    case 0x9B: return "SETGRPA";
    default: return nullptr;
    }
}
const char *I3cDecoder::hdrModeName(unsigned mode) {
    static constexpr const char *names[] = {"DDR", "TSP", "TSL", "BT"};
    return mode < 4 ? names[mode] : nullptr;
}
bool I3cDecoder::configure(const I3cOptions &options) {
    options_ = options;
    configured_ = options.valid();
    return configured_;
}
void I3cDecoder::start(ResultSet &result, int level) {
    writer_.reset();
    queue_.reset(options_.windowPoints, options_.sclChannel);
    sclRise_ = sclFall_ = byteFirst_ = fragmentFirst_ = fragmentLast_ = 0;
    shift_ = dataBytes_ = 0;
    bits_ = daaBits_ = hdrFalls_ = 0;
    type_ = Private; frameCcc_ = 0xFF;
    for (auto &k : known_) k = 0;
    sda_ = scl_ = -1;
    lastSda_ = sclHigh_ = 0; sdaSeen_ = false;
    phase_ = Phase::Idle;
    fragment_ = fragmentAmbiguous_ = seenCondition_ = daa_ = pendingRepeated_ = pendingUnknown_ = false;
    pendingIndex_ = pendingRise_ = heldIndex_ = 0; pendingFlags_ = 0; pendingBit_ = heldBit_ = -1;
    unit_ = 0;
    initialLevel(0, level);
    result.initialLevel = int8_t(level);
}
void I3cDecoder::initialLevel(uint8_t channel, int level) {
    const int8_t value = int8_t(level < 0 ? -1 : level ? 1 : 0);
    if (channel == options_.sdaChannel) sda_ = value;
    if (channel == options_.sclChannel) scl_ = value;
}
void I3cDecoder::feed(const Transition *transitions, unsigned count, ResultSet &result) {
    if (!configured_) return;
    CoincidenceQueue::Item item;
    for (unsigned i = 0; i < count; ++i) {
        if (queue_.full() && queue_.pop(item, CoincidenceQueue::Pop::Full)) process(item, result);
        queue_.push(transitions[i]);
        while (queue_.pop(item, CoincidenceQueue::Pop::Ready)) process(item, result);
    }
}
void I3cDecoder::process(const CoincidenceQueue::Item &item, ResultSet &result) {
    if (item.t.channel == options_.sclChannel) clock(item.t, item.ambiguous, result);
    else if (item.t.channel == options_.sdaChannel) data(item.t, item.ambiguous, result);
}
void I3cDecoder::mark(uint16_t flags, ResultSet &result) {
    if (phase_ == Phase::Pending) pendingFlags_ |= flags; // For the message still to begin.
    else if (phase_ != Phase::Idle) writer_.edit(result).flags |= flags;
}
void I3cDecoder::lowRate(ResultSet &result) {
    if (phase_ != Phase::Idle) mark(FsLow, result);
    else if (fragment_) unit_ |= FragmentLow;
}
void I3cDecoder::clock(const Transition &t, bool ambiguous, ResultSet &result) {
    const int8_t level = int8_t(t.level ? 1 : 0);
    if (scl_ < 0) scl_ = int8_t(level ^ 1);
    if (level == scl_) return;
    scl_ = level;
    const uint8_t falls = hdrFalls_;
    hdrFalls_ = 0; // HDR exit: its SDA falls all within one SCL low.
    if (!level) {
        if ((unit_ & RiseInUnit) && t.index - sclRise_ < MinHalfPeriod) lowRate(result);
        sclHigh_ = t.index - sclRise_;
        sclFall_ = t.index;
        unit_ = uint8_t(phase_ != Phase::Idle || fragment_ ? unit_ | FallInUnit : unit_ & ~FallInUnit);
        return;
    }
    if (phase_ == Phase::Hdr) { // Not decoded: only its exit is looked for.
        sclRise_ = t.index;
        if (falls >= HdrExitFalls) { writer_.end(result, t.index); phase_ = Phase::Idle; unit_ = 0; }
        return;
    }
    if ((unit_ & FallInUnit) && t.index - sclFall_ < MinHalfPeriod) lowRate(result);
    sclRise_ = t.index;
    if (phase_ == Phase::Idle) { // Bits without a START: a fragment.
        if (!fragment_) { fragment_ = true; fragmentFirst_ = t.index; fragmentAmbiguous_ = false; unit_ = 0; }
        unit_ |= RiseInUnit;
        fragmentLast_ = t.index;
        fragmentAmbiguous_ |= ambiguous || sda_ < 0;
        return;
    }
    unit_ |= RiseInUnit;
    // SDR data changes right after SCL falls (push-pull hold of a few ns), so at 12.5 MHz an SDA edge is
    // often within the coincidence window (the four-lane read skew) of the SCL edges around it: see
    // highSide(). Only an SDA edge nearer this rise than the fall on its other side is of unknown order.
    bool unsure = sda_ < 0;
    int bit = sda_ > 0 ? 1 : 0;
    if (ambiguous) {
        const Transition *next = queue_.pending(options_.sdaChannel, t.index);
        if (next) {
            const Side side = highSide(next->index, t.index, queue_.pending(options_.sclChannel, t.index));
            if (side != Side::NextData) unsure = true;
            if (side == Side::LateData) bit = next->level ? 1 : 0; // This bit's data, read after the rise.
        }
        if (sdaSeen_ && lastSda_ >= sclFall_ && t.index - lastSda_ <= lastSda_ - sclFall_) unsure = true;
    }
    if (unsure) mark(Ambiguous, result);
    if (phase_ == Phase::Pending) {
        if (pendingBit_ < 0) { pendingBit_ = int8_t(bit); pendingRise_ = t.index; return; }
        begin(result);
        byteFirst_ = pendingRise_; shift_ = uint16_t(pendingBit_); bits_ = 1;
    }
    if (phase_ == Phase::Daa) { daaRise(bit, t.index, result); return; }
    if (!bits_) byteFirst_ = t.index;
    shift_ = uint16_t((shift_ << 1) | unsigned(bit));
    if (++bits_ < 9) return;
    if (phase_ == Phase::Address) addressByte(result);
    else dataByte(t.index, result);
    bits_ = 0; shift_ = 0;
}
// An SDA edge read while SCL is high (`rise`), within the coincidence window of an SCL edge. SDR data
// changes right after SCL falls; a condition comes later in SCL high. So: nearer the SCL fall after it
// than the rise: the next bit's data read ahead of that fall (NextData). In the first third of the SCL
// high time the last bit had: this bit's data read after the rise (LateData, as I2C takes every such
// edge; also with no high time measured yet). Else a START or STOP (Condition).
// `fall`: the queued SCL edge after the rise, if any in the window.
I3cDecoder::Side I3cDecoder::highSide(uint32_t sda, uint32_t rise, const Transition *fall) const {
    const uint32_t sinceRise = sda - rise;
    if (fall && (fall->index <= sda || fall->index - sda < sinceRise)) return Side::NextData;
    if (!sclHigh_ || sinceRise * 3 < sclHigh_) return Side::LateData;
    return Side::Condition;
}
void I3cDecoder::data(const Transition &t, bool ambiguous, ResultSet &result) {
    const int8_t level = int8_t(t.level ? 1 : 0);
    if (sda_ < 0) sda_ = int8_t(level ^ 1);
    if (level == sda_) return;
    sda_ = level;
    lastSda_ = t.index; sdaSeen_ = true;
    if (phase_ == Phase::Hdr) { // SDA changes while SCL is high too (DDR): never a condition here.
        if (!level && scl_ == 0 && hdrFalls_ < 255) ++hdrFalls_;
        return;
    }
    if (scl_ == 0) return; // A data change while SCL is low.
    if (scl_ < 0) { // SCL's level not known: never a condition.
        if (phase_ != Phase::Idle) mark(Ambiguous, result);
        else if (fragment_) fragmentAmbiguous_ = true;
        return;
    }
    if (ambiguous) {
        const Side side = highSide(t.index, sclRise_, queue_.pending(options_.sclChannel, t.index));
        if (side == Side::NextData) return; // Made right after the SCL fall it was read ahead of: data.
        if (phase_ != Phase::Idle) mark(Ambiguous, result);
        else if (fragment_) fragmentAmbiguous_ = true;
        if (side == Side::LateData) return; // This bit's data, read after its rise (as I2C): no condition.
    }
    condition(t.index, level == 0, result);
}
void I3cDecoder::flushFragment(uint32_t index, ResultSet &result) {
    if (!fragment_) return;
    fragment_ = false;
    DecodeEvent h;
    h.kind = I3cFragment; h.first = fragmentFirst_;
    h.flags = uint16_t((seenCondition_ ? uint16_t(Framing) : uint16_t(DecodeEvent::Cut)) | (fragmentAmbiguous_ ? Ambiguous : 0) |
                       ((unit_ & FragmentLow) ? FsLow : 0));
    h.aux = uint32_t(writer_.nextGroup()) << GroupShift;
    writer_.begin(result, h);
    writer_.end(result, index > fragmentLast_ ? index : fragmentLast_);
}
void I3cDecoder::condition(uint32_t index, bool isStart, ResultSet &result) {
    const bool open = phase_ != Phase::Idle;
    // Clocks before the record's first condition: the bus was inside a message, so this is an Sr. Nothing
    // before it: a START or an Sr, not known (the record may begin inside a frame).
    const bool busy = open || (fragment_ && !seenCondition_), unknown = !busy && !seenCondition_;
    if (phase_ == Phase::Pending) phase_ = Phase::Idle; // A START or Sr with no message: nothing to show.
    else if (open) close(index, isStart ? AuxEndedSr : AuxEndedStop, result);
    else flushFragment(index, result);
    if (isStart) pend(index, busy, unknown);
    else { frameCcc_ = 0xFF; daa_ = false; } // A STOP ends a CCC in effect and ENTDAA.
    seenCondition_ = true;
}
void I3cDecoder::pend(uint32_t index, bool repeated, bool unknown) {
    phase_ = Phase::Pending;
    pendingIndex_ = index; pendingRepeated_ = repeated; pendingUnknown_ = unknown; pendingFlags_ = 0; pendingBit_ = -1;
    if (!repeated) { frameCcc_ = 0xFF; daa_ = false; }
    unit_ = 0;
}
// The message of the pending START or Sr.
void I3cDecoder::begin(ResultSet &result) {
    DecodeEvent h;
    h.kind = I3cMessage; h.first = h.last = pendingIndex_;
    h.format = makeFormat(DecodeEvent::Bytes, 8);
    h.flags = pendingFlags_;
    h.aux = (uint32_t(writer_.nextGroup()) << GroupShift) | (pendingRepeated_ ? AuxBeganSr : 0) |
            (pendingUnknown_ ? AuxStartUnknown : 0);
    writer_.begin(result, h);
    phase_ = Phase::Address;
    bits_ = daaBits_ = 0; shift_ = 0; dataBytes_ = 0; type_ = Private;
    lastNinth_ = parityBad_ = ended_ = afterEnd_ = false;
    zerosBefore_ = onesBefore_ = true;
    heldBit_ = -1;
}
void I3cDecoder::addressByte(ResultSet &result) {
    const unsigned value = shift_ >> 1, address = value >> 1;
    const bool rnw = value & 1u, nack = shift_ & 1u;
    auto &e = writer_.edit(result);
    e.field = address;
    e.aux |= AuxAddressDone | (rnw ? AuxRead : 0);
    const bool repeated = e.aux & AuxBeganSr, unknown = e.aux & AuxStartUnknown;
    if (address == Broadcast) {
        // 7E/R after Sr is an ENTDAA round in SDR (AN5879 shows no other use), even when the ENTDAA CCC
        // before it is not in the record.
        type_ = !rnw ? Ccc : daa_ || repeated || unknown ? Daa : Private;
        if (!rnw) { frameCcc_ = 0xFF; daa_ = false; } // A new 7E/W header ends the CCC before it.
    } else if (unknown) { // START or Sr not known: no IBI or Hot-Join is claimed.
        type_ = Private;
    } else if (!repeated) {
        type_ = address == HotJoinAddress && !rnw ? HotJoin : rnw ? Ibi : Private;
    } else {
        type_ = frameCcc_ != 0xFF && frameCcc_ >= 0x80 ? CccTarget : Private;
    }
    if (nack) {
        e.aux |= AuxAddressNack;
        if (type_ != Daa) e.flags |= NoAck; // 7E/R NACKed: no target is left to assign, the normal end.
    }
    e.aux = (e.aux & ~TypeMask) | uint32_t(type_) << 8;
    if (type_ == CccTarget) e.aux |= AuxCcc | uint32_t(frameCcc_) << 16; // The direct CCC this segment answers.
    if (type_ == CccTarget && !nack && frameCcc_ == RstdaaDirect) forget(address); // Its dynamic address reset.
    phase_ = type_ == Daa && !nack ? Phase::Daa : Phase::Data;
}
void I3cDecoder::dataByte(uint32_t index, ResultSet &result) {
    const uint8_t value = uint8_t(shift_ >> 1);
    const bool ninth = shift_ & 1u;
    writer_.push(result, value, byteFirst_, index);
    auto &e = writer_.edit(result);
    const bool read = e.aux & AuxRead;
    const unsigned address = e.field & 0x7Fu;
    if (dataBytes_) { zerosBefore_ = zerosBefore_ && !lastNinth_; onesBefore_ = onesBefore_ && lastNinth_; }
    lastNinth_ = ninth;
    const bool first = dataBytes_ == 0;
    if (dataBytes_ < 0xFFFF) ++dataBytes_;
    if (read) {
        if (ended_) afterEnd_ = true;
        if (!ninth) { ended_ = true; e.aux |= AuxEndOfData; }
        return;
    }
    const bool tOk = ninth == tBit(value);
    if (!tOk) parityBad_ = true;
    // A private message to an address not known as I3C may be I2C: its parity is judged at its end.
    const bool deferred = (type_ == Private || type_ == Ibi) && !known(address);
    if (!tOk && !deferred) e.flags |= ParityError;
    if (type_ == Ccc && first) {
        e.aux = (e.aux & ~(0xFFu << 16)) | AuxCcc | uint32_t(value) << 16;
        frameCcc_ = value;
        daa_ = value == Entdaa;
        if (value == Rstdaa && tOk) for (auto &k : known_) k = 0;
        // The bus is in HDR even with a bad T-bit (flagged above): the targets that took the CCC have entered it.
        if (value >= HdrFirst && value <= HdrLast) hdr(index, result);
        return;
    }
    // SETDASA (static to dynamic address) and SETNEWDA: the address byte written is the new address.
    if (type_ == CccTarget && first && tOk && (frameCcc_ == Setdasa || frameCcc_ == Setnewda) && !(e.aux & AuxAddressNack)) {
        if (frameCcc_ == Setnewda) forget(address); // The old dynamic address is free.
        learn(value >> 1);
    }
}
// A DAA bit is taken at the next SCL rise: the last rise before an Sr or STOP is that condition's own.
void I3cDecoder::daaRise(int bit, uint32_t index, ResultSet &result) {
    if (heldBit_ >= 0) daaBit(heldBit_, heldIndex_, result);
    heldBit_ = int8_t(bit); heldIndex_ = index;
}
void I3cDecoder::daaBit(int bit, uint32_t index, ResultSet &result) {
    if (daaBits_ >= DaaBits) { if (bits_ < 255) ++bits_; return; } // Clocks after the round's ACK.
    if (daaBits_ % 8 == 0 && daaBits_ < 72) byteFirst_ = index;
    shift_ = uint16_t(((shift_ << 1) | unsigned(bit)) & 0xFFu);
    ++daaBits_;
    if (daaBits_ <= 72 && daaBits_ % 8 == 0) {
        writer_.push(result, shift_, byteFirst_, index);
        if (daaBits_ == 72 && (shift_ & 1u) == parity(shift_ >> 1)) mark(ParityError, result); // Odd parity of the address.
        return;
    }
    if (daaBits_ == DaaBits) { // The target's ACK of the address it was given.
        if (bit) mark(NoAck, result);
        else {
            const auto &e = writer_.edit(result);
            const uint8_t assigned = e.count ? result.pool(uint16_t(e.payload + e.count - 1))[0] : 0;
            if (!(e.flags & ParityError)) learn(assigned >> 1);
        }
        bits_ = 0;
    }
}
void I3cDecoder::hdr(uint32_t index, ResultSet &result) {
    const unsigned mode = frameCcc_ - HdrFirst;
    close(index, AuxEndedHdr, result);
    DecodeEvent h;
    h.kind = I3cHdr; h.first = h.last = index; h.field = mode;
    h.flags = NotChecked;
    h.aux = uint32_t(writer_.nextGroup()) << GroupShift;
    writer_.begin(result, h);
    phase_ = Phase::Hdr;
    hdrFalls_ = 0; unit_ = 0;
}
// A message over 255 bytes: its earlier segments get the type and flags its end decided.
void I3cDecoder::segments(ResultSet &result, uint32_t typeBits, uint16_t flags) {
    // After pool or descriptor exhaustion the writer may only have a private
    // header. The last stored segment can then belong to an earlier message.
    const auto *last = result.lastEvent();
    if (!last || last != &writer_.edit(result) || !(last->flags & DecodeEvent::Continued)) return;
    for (unsigned i = result.count() - 1; i && (result.event(i).flags & DecodeEvent::Continued); --i) {
        auto &e = result.event(i - 1);
        e.aux = (e.aux & ~TypeMask) | typeBits;
        e.flags |= flags;
    }
}
// endBits 0: the record ends inside the message (Cut).
void I3cDecoder::close(uint32_t index, uint32_t endBits, ResultSet &result) {
    const bool hdrNext = endBits == AuxEndedHdr;
    if (phase_ == Phase::Daa && heldBit_ >= 0 && (!endBits || hdrNext)) daaBit(heldBit_, heldIndex_, result); // Cut: a bit.
    heldBit_ = -1;
    auto &e = writer_.edit(result);
    uint16_t flags = endBits ? 0 : uint16_t(DecodeEvent::Cut);
    const bool read = e.aux & AuxRead;
    // The controller ends a read on a T-bit of 1: SDA pulled low while SCL is still high (an Sr).
    const bool aborted = endBits == AuxEndedSr && !bits_ && read && phase_ == Phase::Data && dataBytes_ && lastNinth_;
    if (aborted) e.aux |= AuxAborted;
    // Every Sr / STOP follows one SCL rise of its own (bits_ 1; a DAA round's is dropped by daaRise). None:
    // the last word took the condition's clock as its ninth bit. More: a condition inside a word.
    if (endBits && !hdrNext) {
        if (phase_ == Phase::Daa) { if (daaBits_ < DaaBits || bits_) flags |= Framing; }
        else if (phase_ == Phase::Address || bits_ > 1 || (!bits_ && !aborted)) flags |= Framing;
    }
    if (phase_ == Phase::Data && dataBytes_ && (type_ == Private || type_ == Ibi) && !known(e.field & 0x7Fu) && e.field != Broadcast) {
        // A one-byte read ending in 1 is I2C (a NACK) only when a condition follows: cut, it is just "more".
        const bool legacy = read ? (dataBytes_ >= 2 && zerosBefore_ && !onesBefore_) ||
                                       (dataBytes_ == 1 && lastNinth_ && !aborted && endBits && !hdrNext)
                                 : parityBad_ && zerosBefore_;
        if (legacy) {
            type_ = Legacy;
            if (!read && lastNinth_) flags |= NoAck; // The last byte written was NACKed.
            segments(result, uint32_t(Legacy) << 8, 0);
        } else if (!read && parityBad_) {
            flags |= ParityError;
            segments(result, uint32_t(type_) << 8, ParityError);
        }
    }
    if (type_ != Legacy && read && afterEnd_) flags |= Framing; // Data clocked after the target's T = 0.
    e.aux = (e.aux & ~TypeMask) | uint32_t(type_) << 8 | (endBits & (AuxEndedSr | AuxEndedStop | AuxEndedHdr));
    if (type_ == Daa) e.aux = (e.aux & ~(0xFFu << 16)) | uint32_t(daaBits_) << 16;
    writer_.end(result, index, flags);
    phase_ = Phase::Idle;
    bits_ = 0; shift_ = 0;
}
void I3cDecoder::finish(uint32_t samples, ResultSet &result) {
    if (!configured_) return;
    CoincidenceQueue::Item item;
    while (queue_.pop(item, CoincidenceQueue::Pop::End)) process(item, result);
    if (phase_ == Phase::Pending) { // The record ends right after a START: a message cut.
        begin(result);
        bits_ = pendingBit_ >= 0 ? 1 : 0;
    }
    if (phase_ == Phase::Hdr) writer_.end(result, samples, uint16_t(DecodeEvent::Cut | DecodeEvent::Open));
    else if (phase_ != Phase::Idle) close(samples, 0, result);
    phase_ = Phase::Idle;
    flushFragment(samples, result);
    clampToRecord(result, samples);
}
} // namespace openosc::decoding::protocols
