#pragma once
#include <algorithm>
#include <cstdint>

namespace openosc::scope {
// The holdoff that runs from an accepted trigger (TriggerSettings::holdoffUs, GitHub #377): how much
// of it is left when the next capture starts. Real time, whatever the sample rate and the time
// between captures: the core's cycle counter, with the millisecond count to tell its wraps apart.
class TriggerHoldoff {
public:
    // A moment on both clocks and the core clock its cycles were counted at.
    struct Stamp { uint32_t cycles = 0, milliseconds = 0, clockHz = 0; };
    // A trigger was accepted `leadNs` before `event` (negative: after it).
    void accept(const Stamp &event, int64_t leadNs) { from_ = event; leadNs_ = leadNs; running_ = true; }
    // A new acquisition: its first trigger waits for no earlier one.
    void restart() { running_ = false; }
    // Nanoseconds of `holdoffUs` left at `now`: 0 once it is over, then until the next accept().
    uint64_t remaining(uint32_t holdoffUs, const Stamp &now) {
        if (!running_) return 0;
        const int64_t whole = int64_t(holdoffUs) * 1000, passed = int64_t(elapsed(from_, now)) + leadNs_;
        if (passed >= whole) { running_ = false; return 0; } // The clocks may wrap from here on.
        return uint64_t(std::min(whole, whole - passed));
    }
    // Nanoseconds from one stamp to a later one, up to the millisecond count's own wrap (49 days).
    static uint64_t elapsed(const Stamp &from, const Stamp &to) {
        constexpr uint32_t Second = 1000000000;
        const uint32_t milliseconds = to.milliseconds - from.milliseconds;
        // The core clock changed in between: whole milliseconds, less the one just begun.
        if (!to.clockHz || from.clockHz != to.clockHz) return milliseconds ? uint64_t(milliseconds - 1) * 1000000 : 0;
        const uint32_t part = to.cycles - from.cycles;
        const uint64_t coarse = uint64_t(milliseconds) * to.clockHz / 1000;
        const uint64_t wraps = coarse > part ? (coarse - part + (1ULL << 31)) >> 32 : 0;
        const uint64_t cycles = part + (wraps << 32);
        return cycles / to.clockHz * Second + cycles % to.clockHz * Second / to.clockHz;
    }

private:
    Stamp from_;
    int64_t leadNs_ = 0;
    bool running_ = false;
};
} // namespace openosc::scope
