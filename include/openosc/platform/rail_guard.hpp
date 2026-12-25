#pragma once
#include "openosc/platform/rail_level.hpp"

namespace openosc {
// Keeps a load step of the foreground code from pulling the 3.3 V rail below what the USB PHY needs
// (usb::ClockPolicy). ADC2 converts a quarter of the rail (the VBAT input) without a pause, and its
// analog watchdog interrupts at RailLevel. The handler has the lowest priority and only waits for the
// rail to recover: the foreground code stands still for some tens of microseconds, every other
// interrupt runs on. ADC2 has one user at a time: McuTemperature takes it while the guard is off.
class RailGuard {
public:
    // Every main loop pass, with whether the guard is wanted now. ADC2 is free after run(.., false).
    void run(uint32_t now, bool wanted);
private:
    static bool available(); // Both converters are off, and ADC2 has no other user.
    bool start();
    void stop();
    void release();     // The internal inputs, once BatteryMonitor's converter is off too.
    void review(uint32_t now);
    void watch() const; // Restarts the conversions with the watchdog at the level.
    static void halt(); // Ends the conversions.
    static void hold(); // The watchdog's interrupt.
    RailLevel level_;
    uint32_t reference_ = 0; // The internal reference's reading.
    uint32_t reviewedAt_ = 0, retryAt_ = 0;
    bool running_ = false, inputs_ = false;
};
} // namespace openosc
