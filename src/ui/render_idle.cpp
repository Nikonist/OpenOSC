#include "openosc/ui/render_idle.hpp"
#include "openosc/ui/fps_trials.hpp"
#include "lvgl.h"

#ifdef OPENOSC_FPS_TRIALS_ACTIVE
// Zeroed with .bss in DTCM: the default pacing until a debugger writes the key.
extern "C" {
__attribute__((used)) volatile openosc::FpsTrialControl openosc_fps_trials{};
}
#endif

namespace openosc {
namespace {
RenderIdle::Callback callback = nullptr;
void *owner = nullptr;
uint32_t previous = 0;
bool running = false;
#if defined(OPENOSC_GD32H737) && !defined(OPENOSC_GD32H737_FPS_TRIALS)
uint32_t idleInterval = FpsTrials::IdleMs;
#endif

#ifdef OPENOSC_FPS_TRIALS_ACTIVE
struct Pacing { uint32_t scopeMs, idleMs; };
Pacing pacing() {
    auto &control = openosc_fps_trials;
    Pacing result{FpsTrialControl::Follow, FpsTrials::IdleMs};
    uint32_t status = FpsTrialControl::Defaults;
    if (control.key == FpsTrialControl::Key) {
        const uint32_t scope = control.scopeMs, idle = control.idleMs;
        const bool fixed = scope >= FpsTrials::MinimumScopeMs && scope <= FpsTrials::ScopeMs;
        const bool valid = (fixed || scope == FpsTrialControl::Follow) && (idle == 1 || idle == 2 || idle == 4);
        if (valid) result = {scope, idle};
        status = valid ? FpsTrialControl::Applied : FpsTrialControl::Rejected;
    }
    control.status = status;
    control.appliedScopeMs = result.scopeMs;
    control.appliedIdleMs = result.idleMs;
    return result;
}
#endif
} // namespace

#ifdef OPENOSC_FPS_TRIALS_ACTIVE
// Following: the production interval for a view that waits for a record or a redraw.
uint32_t FpsTrials::scopeIntervalMs() {
    const uint32_t scope = pacing().scopeMs;
    return scope == FpsTrialControl::Follow ? MinimumScopeMs : scope;
}
bool FpsTrials::followsDrawing() { return pacing().scopeMs == FpsTrialControl::Follow; }
uint32_t FpsTrials::idleIntervalMs() { return pacing().idleMs; }
void FpsTrials::idleRan() { openosc_fps_trials.idleRuns = openosc_fps_trials.idleRuns + 1; }
#endif

void RenderIdle::install(Callback function, void *context) {
    callback = function; owner = context; previous = 0;
}
void RenderIdle::remove(void *context) {
    if (owner == context) { callback = nullptr; owner = nullptr; }
}
#if defined(OPENOSC_GD32H737) && !defined(OPENOSC_GD32H737_FPS_TRIALS)
void RenderIdle::setLowRateScope(bool active) {
    idleInterval = active ? 4 : FpsTrials::IdleMs;
}
#endif

void RenderIdle::run(uint32_t now) {
#if !defined(OPENOSC_GD32H737) || defined(OPENOSC_GD32H737_FPS_TRIALS)
    const uint32_t idleInterval = FpsTrials::idleIntervalMs();
#endif
    if (!callback || running || uint32_t(now - previous) < idleInterval) return;
#ifdef OPENOSC_FPS_TRIALS_ACTIVE
    FpsTrials::idleRan();
#endif
    previous = now;
    running = true;
    callback(owner, now);
    running = false;
}
} // namespace openosc

extern "C" void openosc_render_idle(void) { openosc::RenderIdle::run(lv_tick_get()); }
