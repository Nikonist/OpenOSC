#pragma once
#include "openosc/measurement/dmm/function.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace openosc::dmm {
// QC check: a pass/fail decision on the multimeter reading against limits, made by Nikonist.
//
// QC is turned on for the function the user is in (a hold of that mode's key), and its limits belong to
// that function: a 1 kOhm resistor check is not applied to a voltage reading. They are given as a nominal
// value with a tolerance, or as Min and Max values, each taken from a live reading (SI units: volts,
// amperes, ohms, farads, degrees Celsius). The check is made on the reading the screen
// shows; with REL it is the absolute reading, not the difference.
//
// A verdict is announced once a part has settled (QcTracker): the same verdict on a few consecutive steady
// readings. Lifting the probes (an open circuit, a missing reading, a value near zero) makes the next part
// a new check (one beep, one counted and logged row).
enum class QcMode : uint8_t { Tolerance, Limits, Count };
enum class QcVerdict : uint8_t { None, Pass, Fail };

struct QcSettings {
    static constexpr uint16_t MinimumTolerancePermille = 1, MaximumTolerancePermille = 500;
    // The tolerance choices of the menu, in tenths of a percent.
    static constexpr uint16_t Tolerances[] = {1, 2, 5, 10, 20, 50, 100, 200, 500};
    static constexpr unsigned ToleranceCount = sizeof Tolerances / sizeof *Tolerances;
    bool enabled = false;
    bool beep = true;
    QcMode mode = QcMode::Tolerance;
    Function function = Function::Unknown; // The limits are for this function; Unknown: none set yet.
    uint16_t tolerancePermille = 50;       // 5.0 %
    double nominal = 0, low = 0, high = 0; // SI.
    bool nominalSet = false, lowSet = false, highSet = false; // Each value taken by the user.

    // The limits in force, lower <= upper. False without a function or without the values the mode needs
    // (Min and Max may be taken in either order).
    bool bounds(double &lower, double &upper) const {
        if (function == Function::Unknown) return false;
        if (mode == QcMode::Limits) {
            if (!lowSet || !highSet || !std::isfinite(low) || !std::isfinite(high)) return false;
            lower = std::min(low, high); upper = std::max(low, high);
            return true;
        }
        if (!nominalSet || !std::isfinite(nominal)) return false;
        // A zero nominal has no relative window: a window of one tolerance in the function's own smallest unit.
        const double window = std::max(std::fabs(nominal) * tolerancePermille / 1000.0, nominal == 0 ? smallestUnit(function) * tolerancePermille / 10.0 : 0.0);
        lower = nominal - window; upper = nominal + window;
        return true;
    }
    // A step that is small against any usual reading of the function, for the zero case and for the editor.
    static double smallestUnit(Function f) {
        switch (f) {
        case Function::Resistance: case Function::Continuity: return 0.1;
        case Function::Capacitance: return 1e-12;
        case Function::CurrentDc: case Function::CurrentAc: case Function::CurrentLoop: return 1e-6;
        case Function::MilliampsDc: case Function::MilliampsAc: return 1e-7;
        case Function::MillivoltsDc: case Function::MillivoltsAc: return 1e-5;
        case Function::Temperature: return 0.1;
        default: return 1e-4;
        }
    }
    bool valid() const {
        return mode < QcMode::Count && tolerancePermille >= MinimumTolerancePermille && tolerancePermille <= MaximumTolerancePermille &&
               unsigned(function) <= unsigned(Function::Unknown) && std::isfinite(nominal) && std::isfinite(low) && std::isfinite(high);
    }
    bool operator==(const QcSettings &o) const {
        return enabled == o.enabled && beep == o.beep && mode == o.mode && function == o.function && tolerancePermille == o.tolerancePermille &&
               nominal == o.nominal && low == o.low && high == o.high && nominalSet == o.nominalSet && lowSet == o.lowSet && highSet == o.highSet;
    }
    bool operator!=(const QcSettings &o) const { return !(*this == o); }
    // The method, tolerance, values and beep back to what they were at first; the check stays on its function.
    void reset() {
        const bool on = enabled;
        const Function f = function;
        *this = QcSettings();
        enabled = on; function = f;
    }
};

class QcCheck {
public:
    // The verdict of one reading: None when QC is off, the limits are not set, the function differs,
    // or the reading is not a valid value (OL, no data).
    static QcVerdict verdict(const QcSettings &settings, Function function, bool validReading, double si) {
        double lower, upper;
        if (!settings.enabled || !validReading || function == Function::Unknown || function != settings.function || !settings.bounds(lower, upper)) return QcVerdict::None;
        if (!std::isfinite(si)) return QcVerdict::None;
        return si >= lower && si <= upper ? QcVerdict::Pass : QcVerdict::Fail;
    }
};

// The settling of a check (see the top): fed the verdict and the value of each reading, answers once per part.
//
// A part counts once its readings are steady: the same verdict on PassConfirm (FailConfirm) consecutive new
// readings, each within band() of the one before (a reading still moving, as the probes touch, slide or
// are lifted, starts the count again). FAIL waits a little longer than PASS, so a passing transient does not
// count as a bad part.
//
// Once a part is counted the check is locked until the probes are lifted: an invalid reading (OL, no data)
// or an idle() one, a value near zero against the limits (an open voltage or current input). So the
// reading falling away as the probes leave a part that passed is never counted as a FAIL, whatever it
// shows on the way down. A floating input (mV) that never comes near zero is no new part either; only
// after a FAIL may a steady PASS at another value count without an idle reading between (the next part).
class QcTracker {
public:
    static constexpr uint8_t PassConfirm = 3; // About a second at the DMM's three readings a second.
    static constexpr uint8_t FailConfirm = 5;
    // An open input: below a fifth of the smaller limit's magnitude. Not for limits around zero, where only
    // an invalid reading tells that the probes are off.
    static bool idle(double si, double lower, double upper) {
        if (lower <= 0 && upper >= 0) return false;
        return std::fabs(si) < std::min(std::fabs(lower), std::fabs(upper)) / 5;
    }
    // How far one steady reading may be from the one before: a quarter of the window, at least 0.2 % of the value.
    static double band(double si, double lower, double upper) {
        return std::max((upper - lower) / 4, std::fabs(si) / 500);
    }
    // `fresh`: a reading not seen before (each counts once). `si` and the limits: as QcCheck::verdict saw them.
    // Returns the verdict to announce, None when there is nothing new to announce.
    QcVerdict update(QcVerdict now, bool fresh, double si, double lower, double upper) {
        if (now == QcVerdict::None) { reset(); return QcVerdict::None; }
        if (!fresh) return QcVerdict::None;
        if (idle(si, lower, upper)) { reset(); return QcVerdict::None; } // The probes are off: ready for the next part.
        const double step = band(si, lower, upper);
        if (now != candidate_ || count_ == 0 || std::fabs(si - last_) > step) { candidate_ = now; count_ = 0; }
        last_ = si;
        if (count_ < 255) ++count_;
        if (count_ < (now == QcVerdict::Pass ? PassConfirm : FailConfirm)) return QcVerdict::None;
        if (locked_ && !(lockedVerdict_ == QcVerdict::Fail && now == QcVerdict::Pass && std::fabs(si - lockedValue_) > step))
            return QcVerdict::None; // The part already counted.
        locked_ = true; lockedVerdict_ = now; lockedValue_ = si;
        return now;
    }
    void reset() { candidate_ = lockedVerdict_ = QcVerdict::None; count_ = 0; locked_ = false; last_ = lockedValue_ = 0; }
    // A part has been counted and the probes are still on it.
    bool settled() const { return locked_; }
    QcVerdict candidate() const { return candidate_; }

private:
    QcVerdict candidate_ = QcVerdict::None, lockedVerdict_ = QcVerdict::None;
    uint8_t count_ = 0;
    bool locked_ = false;
    double last_ = 0, lockedValue_ = 0;
};

} // namespace openosc::dmm
