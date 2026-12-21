#pragma once
#include "openosc/i18n/text.hpp"
#include <cstdint>

namespace openosc {
class Filesystem;
// Guard the STM32 overclock (360 MHz) and the GD32 experimental 600/150 profile.
// A fault or stall at startup resets the instrument. Record the attempt on the external
// volume before switching clocks so a saved setting cannot cause a reset loop.
// Confirm after stable operation, or mark a deliberate exit before confirmation.
// A pending marker survives until the default profile has been saved successfully.
class BootGuard {
public:
    // Clear: both names missing, or the current file "ok"/"stopped". Pending: the current file
    // "starting", invalid or oversized, or only the previous name present (power lost between the
    // writer's renames), whatever it holds. Unreadable: no volume or a storage error.
    enum class State : uint8_t { Clear, Pending, Unreadable };
    // The settings' run mode, saved through the normal settings file.
    class Setting {
    public:
        virtual bool saveRunMode(uint32_t mode) = 0; // True only when settings.json was written.
    protected:
        ~Setting() = default;
    };
    struct Start {
        uint32_t mode;        // The profile to select now.
        bool armed;           // The guarded mode was armed. BootConfirmation confirms it later.
        TextId notice;        // What the UI says once it starts, in the language then in force (Count: nothing).
    };
    explicit BootGuard(Filesystem &fs) : fs_(fs) {}
    State read();
    bool arm();
    bool confirm();
    bool stop();
    // The boot's profile for the saved `requested` one.
    // - Clear: arm and use the requested profile. On failure use the default for this boot.
    // - Pending: save the default profile first. Only
    //   clear the marker after the save succeeds so a failed save keeps the fallback.
    // - Unreadable: use the default for this boot only and leave storage alone.
    Start start(uint32_t requested, Setting &setting);

private:
    bool write(const char *text);
    Filesystem &fs_;
};

// When a running guarded profile is confirmed: StableMs of the main loop on it, healthy (UI and the
// measurement backend started), then confirm() once; a failed write is retried every RetryMs while
// the profile still runs. Leaving the profile ends the wait (the marker stays: not confirmed).
class BootConfirmation {
public:
    static constexpr uint32_t StableMs = 15000, RetryMs = 30000;
    void armed(uint32_t now) { waiting_ = true; at_ = now + StableMs; }
    bool waiting() const { return waiting_; }
    // True when confirm() is due now.
    bool due(uint32_t now, bool guardedRuns, bool healthy) {
        if (!waiting_) return false;
        if (!guardedRuns) { waiting_ = false; return false; }
        return healthy && int32_t(now - at_) >= 0;
    }
    void written(bool ok, uint32_t now) { if (ok) waiting_ = false; else at_ = now + RetryMs; }
    void cancel() { waiting_ = false; } // A deliberate exit (BootGuard::stop) or the profile left.
    // A run-mode change from `previous` to `active`: true (and the wait ended) when it left an
    // unconfirmed guarded profile, so BootGuard::stop() is due. Leaving a confirmed one: nothing.
    bool left(uint32_t previous, uint32_t active, uint32_t guarded) {
        if (!waiting_ || previous != guarded || active == guarded) return false;
        waiting_ = false;
        return true;
    }

private:
    bool waiting_ = false;
    uint32_t at_ = 0;
};

// After a refused restart, remount the volume before resuming clock users and USB.
// If shutdown stopped the guard, rearm it or switch to the default profile first.
class RefusedRestart {
public:
    class Steps {
    public:
        virtual bool mount() = 0;           // The volume again; false: no volume (measurements still run).
        virtual bool guardedRuns() = 0;     // The guarded profile is running.
        virtual bool arm() = 0;             // BootGuard::arm.
        virtual bool retimeSafe() = 0;      // Switch to the default profile while users are stopped.
        virtual bool resumeUsers() = 0;     // DataAccess::resume.
        virtual void startUsb() = 0;        // On the clock that runs now.
    protected:
        ~Steps() = default;
    };
    enum class Guard : uint8_t { Untouched, Armed, Safe, SafeFailed };
    struct Result { bool resumed; Guard guard; };
    static Result resume(bool stopped, Steps &steps) {
        const bool mounted = steps.mount();
        Guard guard = Guard::Untouched;
        if (stopped && steps.guardedRuns())
            guard = mounted && steps.arm() ? Guard::Armed : steps.retimeSafe() ? Guard::Safe : Guard::SafeFailed;
        const bool resumed = steps.resumeUsers();
        steps.startUsb();
        return {resumed, guard};
    }
};
} // namespace openosc
