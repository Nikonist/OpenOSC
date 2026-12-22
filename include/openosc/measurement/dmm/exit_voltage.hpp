#pragma once
#include "openosc/measurement/dmm/function.hpp"
#include <cstdint>

namespace openosc::dmm {
// Leaving the DMM screen from the Ohm key group (resistance, continuity, diode, capacitance; GitHub
// #691). The DMM controller keeps its group while its supply is off, so the input it leaves in that
// group stays on the resistance source and loads a circuit the scope probes through the same point.
// The V key goes first: the controller stays powered beside the scope until a packet shows a function
// outside the group, or DeadlineMs after the key, and only then loses its supply. The user's saved
// function is not changed: the next DMM entry selects it again.
// No hardware here: DataAccess sends the key, feeds the packets and cuts the supply.
class ExitToVoltage {
public:
    static constexpr uint32_t DeadlineMs = 2500; // From the key: past it the supply goes all the same.
    // The reading shown when the DMM is left: the Ohm group needs the V key first. Unknown, or no reading
    // yet, does not (nothing tells it from V).
    static bool needed(const Result &latest) {
        return latest.sequence && Functions::identify(latest) != Function::Unknown &&
               Functions::group(Functions::identify(latest)) == CommandGroup::ResistanceGroup;
    }
    void begin() { state_ = State::KeyOwed; }
    bool active() const { return state_ != State::Idle; }
    bool keyOwed() const { return state_ == State::KeyOwed; }
    void sent(uint32_t nowMs) { state_ = State::Waiting; deadline_ = nowMs + DeadlineMs; }
    // A packet after the key: true once it shows a known function outside the Ohm group. The controller
    // can show the old function for a while after a key (FunctionSelector), and Unknown is neither.
    bool settled(const Result &packet) const {
        if (state_ != State::Waiting) return false;
        const auto function = Functions::identify(packet);
        return function != Function::Unknown && Functions::group(function) != CommandGroup::ResistanceGroup;
    }
    bool expired(uint32_t nowMs) const { return state_ == State::Waiting && int32_t(nowMs - deadline_) >= 0; }
    void end() { state_ = State::Idle; }

private:
    enum class State : uint8_t { Idle, KeyOwed, Waiting };
    State state_ = State::Idle;
    uint32_t deadline_ = 0;
};
} // namespace openosc::dmm
