#pragma once
#include "openosc/ui/scope/options.hpp"

namespace openosc::plot {
// With both axes enabled, optional paired control lets F4 select A or B (#630).
// Left/Right move time (frequency in FFT) and Up/Down move level.
class CursorControl {
public:
    static bool available(const Options &options);
    static void cycleMode(CursorOptions &cursors, int direction); // Off, Time, Level, both.
    static const char *lineName(CursorLine line, bool spectrum);
    static bool pairs(const CursorOptions &cursors) { return cursors.paired && cursors.time && cursors.voltage; }
    // Movement and highlighting use the same selection.
    static bool moves(CursorLine focus, CursorLine line);
    static CursorLine first(const CursorOptions &cursors);
    static CursorLine following(CursorLine line, const CursorOptions &cursors);
    void enter(const CursorOptions &cursors);
    void next(const CursorOptions &cursors);
    void leave() { line_ = CursorLine::None; }
    // Reconcile focus after changing the visible axes or switching paired control.
    void sync(const CursorOptions &cursors);
    CursorLine line() const { return line_; }
    // Return the physical line for the adjustment popup, or None at a limit.
    // If both axes moved, show the horizontal adjustment.
    CursorLine move(CursorOptions &cursors, int horizontal, int vertical, bool fine, unsigned width, unsigned height) const;

private:
    CursorLine line_ = CursorLine::None;
};
} // namespace openosc::plot
