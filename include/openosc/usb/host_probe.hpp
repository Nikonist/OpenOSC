#pragma once
#include <cstdint>

namespace openosc::usb {
// Recovery polls the full-speed bus in the foreground. With VBUS sensing disabled,
// a long suspend looks like an unplug. Allow a quiet detach only on an idle disk
// with no outstanding write error. Always detach USB before local FAT access.
class HostProbe {
public:
    static constexpr uint32_t GraceMs = 250; // Also let the eject CSW reach the host.
    static constexpr uint32_t MaxGapMs = 100; // A long pause in polling proves nothing.

    void sample(uint32_t now, uint32_t frame, uint32_t activity, bool idle, bool ejected, bool writesOk) {
        const auto next = !idle || !writesOk ? Candidate::None : ejected ? Candidate::Eject : Candidate::Quiet;
        // After START STOP UNIT, SOFs and host status polls may continue indefinitely.
        // Otherwise even one new SOF or transfer restarts the entire quiet interval.
        if (next != candidate_ || (next == Candidate::Quiet &&
            (frame != frame_ || activity != activity_ || now - last_ > MaxGapMs))) {
            since_ = now;
        }
        candidate_ = next;
        last_ = now;
        frame_ = frame;
        activity_ = activity;
    }

    bool released() const { return candidate_ != Candidate::None && last_ - since_ >= GraceMs; }

private:
    enum class Candidate : uint8_t { None, Eject, Quiet };
    Candidate candidate_ = Candidate::None;
    uint32_t since_ = 0, last_ = 0, frame_ = 0, activity_ = 0;
};
} // namespace openosc::usb
