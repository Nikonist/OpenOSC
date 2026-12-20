#pragma once
#include "openosc/measurement/dmm/function.hpp"
#include "openosc/measurement/dmm/ranges.hpp"
#include "openosc/data/status.hpp"

namespace openosc {
// The DMM range restore owed after entering the DMM (boot or MODE): its function is asked for first,
// then the saved Auto or manual range (MeterRangeMemory) is decided once by serviceInstruments.
// Owed from the entry's accepted request until that one decision (the selection confirmed and no DMM
// command running: the restore is sent if the reading shows the saved function, else dropped with the
// preferences kept), the selection failed (Timeout, HardwareError), the measurement is no longer the
// DMM (GEN over the DMM keeps it), or an explicit DMM command (keys, SCPI) superseded it - so it never
// waits without end and an old restore never lands on a later choice.
// pending() is what *OPC? waits for (InstrumentBackend::busy) between the selection and the restore,
// when no DMM command is running yet; ChainMs bounds the whole chain for its deadline.
class MeterRestore {
public:
    // Only the 66000-count meter can defer a saved AUTO restore (#584).
    static constexpr uint32_t SettleMs = board::Current::Features.dmmCounts == board::DmmCounts::Counts66000
                                         ? dmm::RangeSelector::SettleMs : 0;
    static constexpr uint32_t ChainMs = dmm::FunctionSelector::DeadlineMs + SettleMs + dmm::RangeSelector::DeadlineMs;
    void arm(bool requested) { state_ = requested ? State::Armed : State::Idle; }
    void cancel() { state_ = State::Idle; }
    bool owed() const { return state_ != State::Idle; }
    // Still owed and still able to happen: the DMM measures and its selection has not failed.
    bool pending(bool meterEnabled, DataStatus selection) const {
        return owed() && meterEnabled &&
               (selection == DataStatus::Busy || selection == DataStatus::Ok);
    }
    // A single startup packet without AUTO can trigger an unnecessary AUTO/RANGE hold (#584).
    // Give the ZT706S one more packet before acting on MANUAL. A stalled stream cannot block *OPC?.
    bool due(bool savedAuto, const dmm::Result &result, uint64_t nowUs) {
        if (!owed()) return false;
        if constexpr (SettleMs) {
            if (savedAuto && result.range == dmm::RangeMode::Manual && result.sequence) {
                const auto packet = uint8_t(result.sequence);
                if (state_ == State::Armed) { state_ = State::Confirming; packet_ = packet; }
                if (packet == packet_ && nowUs - result.timestampUs < SettleMs * 1000U) return false;
            }
        }
        cancel();
        return true;
    }

private:
    enum class State : uint8_t { Idle, Armed, Confirming };
    State state_ = State::Idle;
    // At 9600 baud an 18-byte packet takes at least 18 ms. One byte distinguishes all packets in 400 ms.
    uint8_t packet_ = 0;
};
} // namespace openosc
