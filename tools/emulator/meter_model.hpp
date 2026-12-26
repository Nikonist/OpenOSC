#pragma once
#include "openosc/data/units.hpp"
#include "openosc/measurement/dmm/ranges.hpp"
#include "openosc/measurement/dmm/result.hpp"
#include "openosc/measurement/dmm/scale.hpp"
#include <cmath>
#include <cstdio>

// The emulator's multimeter: one function as the DMM controller of the selected board would report it.
namespace openosc::emulator {
struct Mode {
    const char *name;
    dmm::Kind kind;
    dmm::Function function;
    const char *unit; // Of a function without ranges; the others take their range's.
    double initial;   // SI.
};
inline constexpr Mode Modes[] = {
    {"V DC", dmm::Kind::Dc, dmm::Function::VoltageDc, "V", 12.345},
    {"V AC", dmm::Kind::Ac, dmm::Function::VoltageAc, "V", 230.1},
    {"Ohm", dmm::Kind::Resistance, dmm::Function::Resistance, "Ohm", 10600},
    {"Continuity", dmm::Kind::Continuity, dmm::Function::Continuity, "Ohm", 12.3},
    {"Diode", dmm::Kind::Diode, dmm::Function::Diode, "V", 0.612},
    {"Capacitance", dmm::Kind::Capacitance, dmm::Function::Capacitance, "F", 10e-9},
    {"A DC", dmm::Kind::Dc, dmm::Function::CurrentDc, "A", 1.234},
    {"mV DC", dmm::Kind::Dc, dmm::Function::MillivoltsDc, "mV", 0.1234},
};
inline constexpr unsigned ModeCount = sizeof Modes / sizeof *Modes;
enum ModeIndex { VDc, VAc, Ohm, Continuity, Diode, Capacitance, ADc, MvDc };

// The reading of `si` in the board's own range for it (dmm::Ranges): that range's unit and decimals, so the
// digits, the range readout and the bar graph agree. A value above the last range is OL in that range.
inline dmm::Result reading(const Mode &mode, double si, bool overload) {
    dmm::Result r;
    r.sequence = 1;
    r.kind = mode.kind;
    unsigned count = 0, index = 0;
    const auto *ranges = dmm::Ranges::list(mode.function, count);
    if (count && si != 0 && !dmm::Ranges::choose(mode.function, std::fabs(si), index)) {
        index = count - 1;
        overload = true;
    }
    r.range = count ? dmm::RangeMode::Auto : dmm::RangeMode::Unknown;
    std::snprintf(r.unit, sizeof r.unit, "%s", count ? ranges[index].unit : mode.unit);
    std::snprintf(r.rawUnit, sizeof r.rawUnit, "%s", r.unit);
    NumericValue one; // Of the shown unit, in SI.
    UnitParser::parse("1", r.unit, one);
    r.currentInput = one.quantity == Quantity::Current;
    const double shown = si / one.si, magnitude = std::fabs(shown);
    unsigned decimals = 4;
    if (count) decimals = ranges[index].decimals;
    else while (decimals > 1 && magnitude * std::pow(10, decimals) >= dmm::BoardScale.fullScale) --decimals;
    if (count) r.decimals = uint8_t(decimals); // OL keeps the decimals of its range, as the controller's packet does.
    const double counts = std::round(magnitude * std::pow(10, decimals));
    if (overload || !std::isfinite(counts) || counts > 99999) {
        std::snprintf(r.mainText, sizeof r.mainText, "OL");
        r.primary = {0, one.quantity, DataStatus::Overload};
        return r;
    }
    std::snprintf(r.mainText, sizeof r.mainText, "%.*f", int(decimals), shown);
    r.decimals = uint8_t(decimals);
    r.rawMagnitude = uint32_t(counts);
    r.primary = {si, one.quantity, DataStatus::Ok};
    return r;
}
} // namespace openosc::emulator
