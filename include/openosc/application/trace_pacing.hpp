#pragma once
#include <cstdint>

namespace openosc {
// Paces the live trace by the drawing itself. A record passes three states that are kept apart:
// - accepted: the instrument's trigger inspection passed it (DataAccess::scopeFrameSequence());
// - projected: the view reduced it for LVGL and invalidated the trace (projected());
// - drawn: LVGL painted that projection into a framebuffer and handed it to the panel (follow()).
// A record accepted after the projected one is taken as soon as that projection is drawn. Each
// record taken gets a frame of its own, and the records accepted during a draw collapse into the
// newest one. All of it runs in the main loop on what the capture and the display report there.
// A display that draws nothing for StallMs (a panel restart that keeps failing) hands the pacing
// back to the caller's interval until it presents a frame again: the view keeps seeing records,
// which a one-slot capture needs before it reuses its memory.
class TracePacing {
public:
    static constexpr uint32_t StallMs = 100; // Past the panel's own flip timeout (FrameFlip::TimeoutMs).
    // The view projected `sequence` while the display had handed `presented` frames to the panel.
    void projected(uint32_t sequence, uint32_t presented, uint32_t now) {
        sequence_ = sequence; presented_ = presented; at_ = now; owed_ = true;
    }
    // The display now: the projection is drawn once a frame was presented after it, or once no
    // invalidation is left for LVGL to draw (`refreshOwed` false).
    void follow(uint32_t presented, bool refreshOwed, uint32_t now) {
        if (!owed_) return;
        if (presented != presented_ || !refreshOwed) owed_ = stalled_ = false;
        else if (uint32_t(now - at_) >= StallMs) stalled_ = true;
    }
    // The projection is still LVGL's to draw: the view keeps it until its frame is presented.
    bool pending() const { return owed_ && !stalled_; }
    // True once per accepted record that is newer than the projected one, whose frame is drawn:
    // the view takes it now. A record the view then cannot take is left to the caller's interval.
    bool next(uint32_t accepted) {
        if (owed_ || accepted == offered_ || int32_t(accepted - sequence_) <= 0) return false;
        offered_ = accepted;
        return true;
    }

private:
    uint32_t sequence_ = 0, offered_ = 0, presented_ = 0, at_ = 0;
    bool owed_ = false, stalled_ = false;
};
} // namespace openosc
