#pragma once
#include <cstdint>

// Bench-only UI pacing for GD32H737 A/B runs. Build the application with
// -DOPENOSC_GD32H737_FPS_TRIALS=1. A debugger then selects the pacing in
// openosc_fps_trials (DTCM) while the application runs. Other builds use
// their fixed intervals with no control block.
#if defined(OPENOSC_GD32H737_FPS_TRIALS)
#if !defined(OPENOSC_GD32H737)
#error "OPENOSC_GD32H737_FPS_TRIALS is a GD32H737 bench build"
#endif
#if defined(OPENOSC_APPLICATION)
#define OPENOSC_FPS_TRIALS_ACTIVE 1
#endif
#endif

namespace openosc {
#ifdef OPENOSC_FPS_TRIALS_ACTIVE
// The debugger clears `key`, writes the requested values, then writes `key`.
// The firmware validates the whole request on every use. An invalid request
// falls back to the defaults and reports Rejected.
struct FpsTrialControl {
    static constexpr uint32_t Key = 0x31535046; // "FPS1" in memory order.
    // scopeMs Follow: the live Y-T trace follows the drawing (TracePacing), which is the default
    // here and what the production image does. 13-16: that fixed interval.
    static constexpr uint32_t Follow = 0;
    enum Status : uint32_t { Defaults = 0, Applied = 1, Rejected = 2 };
    uint32_t key, scopeMs, idleMs;                  // Written by the debugger.
    uint32_t status, appliedScopeMs, appliedIdleMs; // Written by the firmware.
    uint32_t idleRuns;                              // Render idle callbacks run.
};
#endif
class FpsTrials {
public:
    // Reference intervals for the trial image and the other Scope views.
    static constexpr uint32_t ScopeMs = 16, IdleMs = 1;
#ifdef OPENOSC_FPS_TRIALS_ACTIVE
    static constexpr uint32_t MinimumScopeMs = 13;
    static uint32_t scopeIntervalMs();
    static bool followsDrawing();
    static uint32_t idleIntervalMs();
    static void idleRan();
#else
    static constexpr uint32_t scopeIntervalMs() {
#ifdef OPENOSC_GD32H737
        return 13;
#else
        return ScopeMs;
#endif
    }
    // The GD32H737's live Y-T trace takes each accepted record once its last frame is drawn
    // (TracePacing). scopeIntervalMs() then paces a view that waits for a record or a redraw.
    static constexpr bool followsDrawing() {
#ifdef OPENOSC_GD32H737
        return true;
#else
        return false;
#endif
    }
    static constexpr uint32_t idleIntervalMs() {
        return IdleMs;
    }
#endif
};
} // namespace openosc

#ifdef OPENOSC_FPS_TRIALS_ACTIVE
extern "C" volatile openosc::FpsTrialControl openosc_fps_trials;
#endif
