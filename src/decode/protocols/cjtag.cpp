#include "openosc/decode/protocols/cjtag.hpp"

namespace openosc::decoding::protocols {
namespace {
constexpr uint32_t MinHalfPeriod = (MinPointsPerBit + 1) / 2;
using S = CjtagDecoder::State;
// IEEE 1149.1 TAP controller: the next state for TMS 0 and TMS 1.
constexpr S Next[16][2] = {
    {S::RunTestIdle, S::TestLogicReset}, // Test-Logic-Reset
    {S::RunTestIdle, S::SelectDr},       // Run-Test/Idle
    {S::CaptureDr, S::SelectIr},         // Select-DR-Scan
    {S::ShiftDr, S::Exit1Dr},            // Capture-DR
    {S::ShiftDr, S::Exit1Dr},            // Shift-DR
    {S::PauseDr, S::UpdateDr},           // Exit1-DR
    {S::PauseDr, S::Exit2Dr},            // Pause-DR
    {S::ShiftDr, S::UpdateDr},           // Exit2-DR
    {S::RunTestIdle, S::SelectDr},       // Update-DR
    {S::CaptureIr, S::TestLogicReset},   // Select-IR-Scan
    {S::ShiftIr, S::Exit1Ir},            // Capture-IR
    {S::ShiftIr, S::Exit1Ir},            // Shift-IR
    {S::PauseIr, S::UpdateIr},           // Exit1-IR
    {S::PauseIr, S::Exit2Ir},            // Pause-IR
    {S::ShiftIr, S::UpdateIr},           // Exit2-IR
    {S::RunTestIdle, S::SelectDr},       // Update-IR
};
// The states a TAP can wait in: clocks that stay in one add nothing to a scan.
bool rest(S s) { return s == S::TestLogicReset || s == S::RunTestIdle || s == S::PauseDr || s == S::PauseIr; }
} // namespace

unsigned CjtagDecoder::nextState(unsigned state, unsigned tms) {
    return state < 16 ? unsigned(Next[state][tms & 1u]) : unsigned(Unknown);
}

const char *CjtagDecoder::stateName(unsigned state) {
    static constexpr const char *names[] = {"TLR", "Idle", "SelDR", "CapDR", "ShDR", "Ex1DR", "PsDR", "Ex2DR", "UpdDR",
                                            "SelIR", "CapIR", "ShIR", "Ex1IR", "PsIR", "Ex2IR", "UpdIR"};
    return state < 16 ? names[state] : "?";
}
const char *CjtagDecoder::escapeName(unsigned c) {
    static constexpr const char *names[] = {"none", "custom", "deselection", "selection", "reset"};
    return c <= Reset ? names[c] : "?";
}
const char *CjtagDecoder::formatName(unsigned format) {
    return format == Oscan1 ? "OScan1" : format == Jscan0 ? "JScan0" : nullptr;
}

bool CjtagDecoder::configure(const CjtagOptions &options) {
    options_ = options;
    configured_ = options.valid();
    return configured_;
}

void CjtagDecoder::start(ResultSet &result, int level) {
    const CjtagOptions options = options_;
    const bool configured = configured_;
    *this = CjtagDecoder{};
    options_ = options;
    configured_ = configured;
    queue_.reset(options_.windowPoints, options_.clockChannel);
    initialLevel(0, level);
    result.initialLevel = int8_t(level);
}

void CjtagDecoder::initialLevel(uint8_t channel, int level) {
    const int8_t value = int8_t(level < 0 ? -1 : level ? 1 : 0);
    if (channel == options_.clockChannel) clock_ = value;
    if (channel == options_.dataChannel) data_ = value;
}

void CjtagDecoder::feed(const Transition *transitions, unsigned count, ResultSet &result) {
    if (!configured_) return;
    CoincidenceQueue::Item item;
    for (unsigned i = 0; i < count; ++i) {
        if (queue_.full() && queue_.pop(item, CoincidenceQueue::Pop::Full)) process(item, result);
        queue_.push(transitions[i]);
        while (queue_.pop(item, CoincidenceQueue::Pop::Ready)) process(item, result);
    }
}

void CjtagDecoder::process(const CoincidenceQueue::Item &item, ResultSet &result) {
    const auto &t = item.t;
    const int8_t level = int8_t(t.level != 0);
    if (t.channel == options_.dataChannel) {
        // A TMSC edge while TCKC is high belongs to an escape. One beside a TCKC edge may be the probe
        // driving the next bit at the falling edge: it is not counted.
        if (level != data_ && pending_ && clock_ > 0) {
            if (item.ambiguous) {
                excluded_ = true;
                if (excludedEdges_ < 255) ++excludedEdges_;
            } else if (edges_ < 255) ++edges_;
        }
        data_ = level;
        return;
    }
    if (t.channel != options_.clockChannel || level == clock_) return;
    clock_ = level;
    if (seenEdge_ && t.index - lastEdge_ < MinHalfPeriod) low_ = true;
    lastEdge_ = t.index;
    seenEdge_ = true;
    if (level) { // TMSC is read at the rising edge; the cycle is known at the falling one.
        pending_ = true;
        rise_ = t.index;
        sample_ = data_ > 0;
        sampleFlags_ = uint16_t((item.ambiguous || data_ < 0 ? Ambiguous : 0) | (low_ ? FsLow : 0));
        edges_ = 0;
        excludedEdges_ = 0;
        excluded_ = false;
        low_ = false;
        return;
    }
    if (low_) sampleFlags_ |= FsLow; // A short high phase: this cycle's own bit is in doubt too.
    if (pending_) cycle(t.index, result);
}

void CjtagDecoder::cycle(uint32_t fall, ResultSet &result) {
    pending_ = false;
    const unsigned edges = escapeEdges();
    if (edges >= 2) escape(edges, rise_, fall, result);
    else bit(sample_, rise_, sampleFlags_, result);
}

void CjtagDecoder::escape(unsigned count, uint32_t first, uint32_t last, ResultSet &result) {
    const unsigned even = count & ~1u; // An odd count is read as the even one below it.
    const EscapeClass c = even >= 8 ? Reset : even == 6 ? Selection : even == 4 ? Deselection : Custom;
    // What the escape interrupts ends here.
    const bool activating = mode_ == Mode::Activation;
    if (activating) endActivation(DecodeEvent::Cut, result);
    if (scanOpen_) endScan(state_, scanLast_, DecodeEvent::Cut, result);
    endRegion(result);
    phase_ = 0;
    link(uint32_t(Escape) | uint32_t(c) << 4 | uint32_t(count > 255 ? 255 : count) << 8, 0, first, last,
         uint16_t((excluded_ ? Ambiguous : 0) | (sampleFlags_ & FsLow)), result);
    escaped_ = true;
    switch (c) {
    case Reset: // The TAP.7 controller to Test-Logic-Reset in JScan0.
        afterReset_ = true;
        enter(Mode::Standard);
        followed_ = true;
        state_ = TestLogicReset;
        ones_ = 0;
        clearControl();
        break;
    case Selection:
        enter(Mode::Activation);
        activationBits_ = 0;
        break;
    case Deselection:
        afterReset_ = false;
        enter(Mode::Offline);
        break;
    default: // Custom: no change of the link, except an activation it cut short.
        afterReset_ = false;
        if (activating) enter(Mode::Unknown);
        break;
    }
}

void CjtagDecoder::enter(Mode mode, unsigned format) {
    mode_ = mode;
    if (mode == Mode::Unknown || mode == Mode::Offline || mode == Mode::NotDecoded) followed_ = false;
    format_ = uint8_t(format > 31 ? 31 : format);
    checkPending_ = false;
    checkClocks_ = 0;
    phase_ = 0;
}

void CjtagDecoder::bit(unsigned value, uint32_t index, uint16_t flags, ResultSet &result) {
    switch (mode_) {
    case Mode::Unknown: regionClock(BeforeEscape, index, index, flags, result); return;
    case Mode::Offline: regionClock(Offline, index, index, flags, result); return;
    case Mode::NotDecoded:
        regionClock(format_ == 31 ? UnknownActivation : NotDecoded, index, index, flags, result);
        return;
    case Mode::Activation: activationBit(value, index, flags, result); return;
    case Mode::Standard:
        if (value) afterReset_ = false; // TMS 1 after the reset: the TAP may have left Test-Logic-Reset's path.
        tap(value, 0, 0, false, index, index, flags, result);
        return;
    case Mode::Oscan1: // nTDI, TMS, TDO.
        if (phase_ == 0) { ntdi_ = uint8_t(value); packetFirst_ = index; packetFlags_ = flags; phase_ = 1; return; }
        packetFlags_ |= flags;
        if (phase_ == 1) { tms_ = uint8_t(value); phase_ = 2; return; }
        phase_ = 0;
        tap(tms_, !ntdi_, value, true, packetFirst_, index, packetFlags_, result);
        return;
    }
}

void CjtagDecoder::activationBit(unsigned value, uint32_t index, uint16_t flags, ResultSet &result) {
    if (!activationBits_) { activationFirst_ = index; activationFlags_ = 0; activation_ = 0; }
    activation_ |= uint64_t(value & 1u) << activationBits_;
    activationLast_ = index;
    activationFlags_ |= uint16_t(flags & (Ambiguous | FsLow));
    ++activationBits_;
    const bool longForm = activationBits_ >= 8 && (activation_ & 0xFFu) == 0;
    if (activationBits_ == (longForm ? LongActivationBits : ShortActivationBits)) endActivation(0, result);
}

void CjtagDecoder::endActivation(uint16_t flags, ResultSet &result) {
    const unsigned bits = activationBits_;
    activationBits_ = 0;
    if (!bits) return;
    const unsigned oac = unsigned(activation_ & 15u), ec = unsigned(activation_ >> 4 & 15u);
    const bool longForm = bits >= 8 && oac == 0 && ec == 0;
    const unsigned cp = unsigned(activation_ >> (longForm ? 32 : 8)) & 15u;
    const uint32_t registers = longForm ? uint32_t(activation_ >> 8) & 0xFFFFFFu : 0;
    link(uint32_t(Activation) | oac << 4 | ec << 8 | cp << 12 | uint32_t(bits) << 16, registers, activationFirst_,
         activationLast_, uint16_t(activationFlags_ | flags), result);
    const bool afterReset = afterReset_;
    afterReset_ = false; // Taken by this activation.
    if (flags & DecodeEvent::Cut) return;
    if (!longForm && oac == OacOscan1 && ec == EcOscan1) {
        // Reset, selection and activation are OpenOCD's whole Test-Logic-Reset in OScan1, and a capture
        // of a probe goes on from there. Otherwise the TAP state is known again after five TMS 1.
        enter(Mode::Oscan1);
        state_ = afterReset ? TestLogicReset : Unknown;
        ones_ = 0;
        clearControl();
    } else if (longForm && !registers) { // All zero from Run-Test/Idle: no TAP move.
        const bool followed = followed_;
        enter(Mode::Standard);
        if (!followed) { // The TAP moved unseen (offline, or a format not decoded): its state is not known.
            state_ = Unknown;
            ones_ = 0;
        }
    } else enter(Mode::NotDecoded, 31);
}

void CjtagDecoder::tap(unsigned tms, unsigned tdi, unsigned tdo, bool known, uint32_t first, uint32_t last,
                       uint16_t flags, ResultSet &result) {
    flags &= Ambiguous | FsLow;
    if (checkPending_) { // STFMT to OScan1 in JScan0: the check packet, then OScan1.
        if (state_ == RunTestIdle && !tms) {
            if (!checkClocks_++) checkFirst_ = first;
            if (checkClocks_ == CheckPacketClocks) {
                link(uint32_t(Format) | Oscan1 << 8, 0, checkFirst_, last, flags, result);
                enter(Mode::Oscan1);
            }
            return;
        }
        enter(Mode::NotDecoded, Oscan1); // The switch point was not found.
        regionClock(NotDecoded, first, last, flags, result);
        return;
    }
    if (state_ == Unknown) { // Five TMS 1 reach Test-Logic-Reset from any state.
        ones_ = tms ? uint8_t(ones_ < 5 ? ones_ + 1 : 5) : 0;
        regionClock(Unsynced, first, last, flags, result, known ? 3 : 1);
        if (ones_ >= 5) {
            endRegion(result);
            state_ = TestLogicReset;
            clearControl();
        }
        return;
    }
    const State from = state_, to = Next[from][tms & 1u];
    if (rest(from) && to == from) return; // Waiting in a stable state.
    if (scanOpen_ && (from == UpdateDr || from == UpdateIr) && to == SelectDr) endScan(from, scanLast_, 0, result);
    if (!scanOpen_) openScan(first, from, result);
    scanLast_ = last;
    scanFlags_ |= flags;
    if (from == ShiftDr || from == ShiftIr) {
        if (shifted_ < 0xFFFFu) ++shifted_;
        (from == ShiftDr ? shiftDr_ : shiftIr_) = true;
        if (known) {
            if (!chunkBits_) chunkFirst_ = first;
            chunk_ = uint16_t(chunk_ | (tdi & 1u) << chunkBits_ | (tdo & 1u) << (8 + chunkBits_));
            if (++chunkBits_ == 8) {
                writer_.push(result, chunk_, chunkFirst_, last);
                chunk_ = 0;
                chunkBits_ = 0;
            }
        }
    }
    if (to == CaptureDr) captureDr_ = true;
    if (to == CaptureIr) captureIr_ = true;
    if (to == UpdateDr) updateDr_ = true;
    if (to == SelectIr) selectIr_ = true;
    state_ = to;
    if (to == TestLogicReset || to == RunTestIdle) endScan(to, last, 0, result); // A scan goes on through Pause-xR.
}

void CjtagDecoder::openScan(uint32_t first, State from, ResultSet &result) {
    scanOpen_ = true;
    scanIndex_ = uint16_t(result.count());
    scanStart_ = from;
    captureDr_ = captureIr_ = shiftDr_ = shiftIr_ = updateDr_ = selectIr_ = false;
    shifted_ = 0;
    chunk_ = 0;
    chunkBits_ = 0;
    scanFlags_ = 0;
    DecodeEvent e;
    e.kind = CjtagScan;
    e.first = e.last = first;
    e.field = uint32_t(from) << 16 | uint32_t(mode_ == Mode::Oscan1) << 30;
    e.aux = uint32_t(writer_.nextGroup()) << GroupShift;
    e.format = makeFormat(DecodeEvent::Words16, 16);
    writer_.begin(result, e);
}

void CjtagDecoder::endScan(State end, uint32_t last, uint16_t flags, ResultSet &result) {
    scanOpen_ = false;
    if (chunkBits_) writer_.push(result, chunk_, chunkFirst_, last); // The last bits of a scan, short of 8.
    chunk_ = 0;
    chunkBits_ = 0;
    unsigned t = shiftIr_ ? Ir : shiftDr_ ? Dr : captureIr_ ? Ir : captureDr_ && updateDr_ ? Zbs : Move;
    unsigned shown = locked_ ? level_ : zbs_;
    uint32_t aux = 0;
    bool toJscan0 = false;
    if (!(flags & DecodeEvent::Cut)) {
        if (selectIr_ || end == TestLogicReset) clearControl(); // Leaves the control level.
        else if (t == Zbs && !locked_) {
            if (zbs_ < 7) ++zbs_;
            shown = zbs_;
        } else if (t == Dr && !locked_ && zbs_) { // The scan after the ZBSs locks their count.
            locked_ = true;
            level_ = zbs_;
            shown = level_;
            t = Lock;
        } else if ((t == Zbs || t == Dr) && locked_ && level_ == 2) {
            const unsigned value = t == Zbs ? 0 : shifted_;
            t = Command;
            if (part_ == 1) {
                opcode_ = uint8_t(value > 255 ? 255 : value);
                aux = 1;
                part_ = 2;
            } else {
                aux = 2 | uint32_t(opcode_) << 8;
                part_ = 1;
                if (opcode_ == StoreFormat) {
                    if (mode_ == Mode::Standard && value == Oscan1) { checkPending_ = true; checkClocks_ = 0; }
                    else if (mode_ == Mode::Oscan1 && value == Jscan0) toJscan0 = true;
                    else if (mode_ == Mode::Standard ? value != Jscan0 : value != Oscan1) enter(Mode::NotDecoded, value);
                }
            }
        }
    }
    const uint32_t field = uint32_t(shifted_) | uint32_t(scanStart_) << 16 | uint32_t(end) << 20 |
                           uint32_t(t) << 24 | uint32_t(shown & 7u) << 27;
    DecodeEvent &e = writer_.edit(result);
    const uint32_t group = e.aux & (0xFFu << GroupShift);
    e.field = field | (e.field & (1u << 30));
    e.aux = group | aux;
    writer_.end(result, last, uint16_t(scanFlags_ | flags));
    // A scan of more than 255 elements is stored as several segments: each one carries the whole scan.
    for (unsigned i = scanIndex_; i < result.count(); ++i) {
        DecodeEvent &segment = result.event(i);
        if (segment.kind != CjtagScan || (segment.aux & (0xFFu << GroupShift)) != group) continue;
        segment.field = field | (segment.field & (1u << 30));
        segment.aux = group | aux;
    }
    if (toJscan0) {
        // STFMT 0 in OScan1: back to JScan0. Its check packet is not known in OScan1, so the TAP state is
        // known again after five TMS 1.
        link(uint32_t(Format) | uint32_t(Jscan0) << 8, 0, last, last, 0, result);
        enter(Mode::Standard);
        state_ = Unknown;
        ones_ = 0;
    }
}

void CjtagDecoder::regionClock(RegionReason reason, uint32_t first, uint32_t last, uint16_t flags, ResultSet &result,
                              unsigned clocks) {
    if (regionOpen_ && region_ != reason) endRegion(result);
    if (!regionOpen_) {
        regionOpen_ = true;
        region_ = reason;
        regionFirst_ = first;
        regionClocks_ = 0;
        regionFormat_ = format_;
        // Activity before the record's first escape: its start is not in the record.
        regionFlags_ = reason == BeforeEscape && !escaped_ ? uint16_t(DecodeEvent::Cut) : uint16_t(0);
    }
    regionLast_ = last;
    regionClocks_ = regionClocks_ + clocks < 0xFFFFFFu ? regionClocks_ + clocks : 0xFFFFFFu;
    regionFlags_ |= uint16_t(flags & FsLow);
}

void CjtagDecoder::endRegion(ResultSet &result) {
    if (!regionOpen_) return;
    regionOpen_ = false;
    const uint16_t flags = uint16_t(regionFlags_ | (region_ == NotDecoded || region_ == UnknownActivation ? NotChecked : 0));
    link(uint32_t(Region) | uint32_t(region_) << 4 | uint32_t(region_ == NotDecoded ? regionFormat_ : 0) << 8,
         regionClocks_, regionFirst_, regionLast_, flags, result);
}

void CjtagDecoder::link(uint32_t field, uint32_t aux, uint32_t first, uint32_t last, uint16_t flags, ResultSet &result) {
    DecodeEvent e;
    e.kind = CjtagLink;
    e.first = first;
    e.last = last;
    e.field = field;
    e.aux = uint32_t(writer_.nextGroup()) << GroupShift | (aux & 0xFFFFFFu);
    writer_.begin(result, e);
    writer_.end(result, last, flags);
}

void CjtagDecoder::finish(uint32_t samples, ResultSet &result) {
    if (!configured_) return;
    CoincidenceQueue::Item item;
    while (queue_.pop(item, CoincidenceQueue::Pop::End)) process(item, result);
    if (pending_) { // TCKC high at the record's end: the bit was read; an escape is cut short.
        pending_ = false;
        if (escapeEdges() >= 2) {
            escape(escapeEdges(), rise_, samples, result);
            if (auto *e = result.lastEvent())
                if (e->kind == CjtagLink && link(*e) == Escape) e->flags |= DecodeEvent::Cut;
        } else bit(sample_, rise_, sampleFlags_, result);
    }
    if (mode_ == Mode::Activation) endActivation(DecodeEvent::Cut, result);
    if (scanOpen_) endScan(state_, scanLast_, DecodeEvent::Cut, result);
    endRegion(result);
    clampToRecord(result, samples);
}
} // namespace openosc::decoding::protocols
