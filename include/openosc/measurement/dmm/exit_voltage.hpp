#pragma once
#include "openosc/measurement/dmm/function.hpp"
#include <cstdint>

namespace openosc::dmm {
// Powering down in the Ohm group can leave the DMM input loading a shared probe point (#691).
// Keep power until the controller reports V or the deadline passes. The saved function stays intact.
class ExitToVoltage {
public:
    static constexpr uint32_t DeadlineMs = 2500; // From the key: past it the supply goes all the same.
    // A quick return to Scope can precede the first packet of this DMM session.
    static bool needed(const Result &latest, uint64_t activatedAtUs = 0) {
        return latest.sequence && latest.timestampUs >= activatedAtUs &&
               Functions::group(Functions::identify(latest)) == CommandGroup::ResistanceGroup;
    }
    void begin(uint32_t nowMs) { deadline_ = nowMs + DeadlineMs; active_ = true; }
    bool active() const { return active_; }
    // The controller may still report the previous function for several packets.
    bool settled(const Result &packet) const {
        return active_ && Functions::group(Functions::identify(packet)) == CommandGroup::Voltage;
    }
    bool expired(uint32_t nowMs) const { return active_ && int32_t(nowMs - deadline_) >= 0; }
    void end() { active_ = false; }

private:
    bool active_ = false;
    uint32_t deadline_ = 0;
};
} // namespace openosc::dmm
