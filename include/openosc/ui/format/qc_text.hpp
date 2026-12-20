#pragma once
#include "openosc/data/decimal.hpp"
#include "openosc/measurement/dmm/function.hpp"
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>

namespace openosc::ui {
// The QC check's values as text, made by Nikonist: an SI value of a function with its unit and an
// engineering prefix ("1.050 kΩ", "4.700 nF", "12.00 mA"), and the editor's step for it (a hundredth
// of the value's own decade: three significant digits).
class QcText {
public:
    enum class Unit : uint8_t { Volt, Ampere, Ohm, Farad, Celsius };
    static Unit unit(dmm::Function function) {
        using F = dmm::Function;
        switch (function) {
        case F::Resistance: case F::Continuity: return Unit::Ohm;
        case F::Capacitance: return Unit::Farad;
        case F::CurrentDc: case F::CurrentAc: case F::MilliampsDc: case F::MilliampsAc: case F::CurrentLoop: return Unit::Ampere;
        case F::Temperature: return Unit::Celsius;
        default: return Unit::Volt;
        }
    }
    // The prefix a mode's values keep (an index of value()'s prefixes), or -1 where it follows the value:
    // V and A modes show V and A, mV and mA modes mV and mA (as the mode key chose), Ω and F the prefix
    // that fits, as the meter's own autoranging does.
    static int fixed(dmm::Function function) {
        using F = dmm::Function;
        switch (function) {
        case F::VoltageDc: case F::VoltageAc: case F::CurrentDc: case F::CurrentAc: return 4;
        case F::MillivoltsDc: case F::MillivoltsAc: case F::MilliampsDc: case F::MilliampsAc: return 3;
        default: return -1;
        }
    }
    // "1.050 kΩ", "4.700 nF", "12.00 mA", "0.4987 V", "21.5 °C": three significant digits (four below 1 in a
    // fixed unit), in integer arithmetic only
    // (Decimal::fixed): the firmware links newlib-nano without float printf, where "%.3f" prints nothing and
    // a value would be left as its unit alone.
    static void value(dmm::Function function, double si, char *output, size_t capacity) {
        if (!capacity) return;
        output[0] = 0;
        if (function == dmm::Function::Unknown || !std::isfinite(si)) { std::snprintf(output, capacity, "--"); return; }
        static constexpr const char *Symbols[] = {"V", "A", "Ω", "F", "°C"};
        const Unit u = unit(function);
        char number[32];
        if (u == Unit::Celsius) {
            if (!Decimal::fixed(si, 1, number, sizeof number)) { std::snprintf(output, capacity, "--"); return; }
            std::snprintf(output, capacity, "%s %s", number, Symbols[unsigned(u)]);
            return;
        }
        static constexpr const char *Prefixes[] = {"p", "n", "µ", "m", "", "k", "M", "G"};
        const double magnitude = std::fabs(si);
        const int fixedGroup = fixed(function);
        if (fixedGroup >= 0) { // The unit of the mode in use: V in V, mV in mV, A in A, mA in mA, whatever the value.
            const double scaled = magnitude / std::pow(10.0, 3.0 * (fixedGroup - 4));
            const unsigned places = scaled >= 100 ? 1 : scaled >= 10 ? 2 : scaled >= 1 ? 3 : 4;
            if (!Decimal::fixed(si < 0 ? -scaled : scaled, places, number, sizeof number)) { std::snprintf(output, capacity, "--"); return; }
            std::snprintf(output, capacity, "%s %s%s", number, Prefixes[fixedGroup], Symbols[unsigned(u)]);
            return;
        }
        int group = 4; // The empty prefix.
        if (magnitude > 0) {
            group = int(std::floor(std::log10(magnitude) / 3.0)) + 4;
            group = group < 0 ? 0 : group > 7 ? 7 : group;
        }
        double scaled = magnitude / std::pow(10.0, 3.0 * (group - 4));
        while (group < 7 && scaled >= 1000) { ++group; scaled /= 1000; } // log10 is not exact at the powers of 1000.
        while (group > 0 && magnitude > 0 && scaled < 1) { --group; scaled *= 1000; }
        // Three significant digits of the value as rounded: 999.96 is 1.000 of the next prefix, 9.9996 is 10.00.
        const auto rounded = [](double v, unsigned places) { const double f = std::pow(10.0, places); return std::floor(v * f + .5) / f; };
        unsigned decimals = scaled >= 100 ? 1 : scaled >= 10 ? 2 : 3;
        const double shown = rounded(scaled, decimals);
        if (shown >= 1000 && group < 7) { ++group; scaled /= 1000; decimals = 3; }
        else decimals = shown >= 100 ? 1 : shown >= 10 ? 2 : 3;
        if (!Decimal::fixed(si < 0 ? -scaled : scaled, decimals, number, sizeof number)) { std::snprintf(output, capacity, "--"); return; }
        std::snprintf(output, capacity, "%s %s%s", number, Prefixes[group], Symbols[unsigned(u)]);
    }
    // An SI value for the log file ("1003.5", "4.7e-9"): up to nine significant digits, no trailing zeros,
    // plain where it reads well and with an exponent beyond; integer arithmetic only, like value().
    static void plain(double si, char *output, size_t capacity) {
        if (!capacity) return;
        output[0] = 0;
        if (!std::isfinite(si) || si == 0) { std::snprintf(output, capacity, "0"); return; }
        const double magnitude = std::fabs(si);
        char text[48];
        if (magnitude >= 1e-3 && magnitude < 1e9) {
            int decimals = 8 - int(std::floor(std::log10(magnitude)));
            decimals = decimals < 0 ? 0 : decimals > 9 ? 9 : decimals;
            if (Decimal::fixed(si, unsigned(decimals), text, sizeof text)) {
                size_t length = std::strlen(text);
                if (std::strchr(text, '.')) {
                    while (length > 1 && text[length - 1] == '0') text[--length] = 0;
                    if (text[length - 1] == '.') text[--length] = 0;
                }
                std::snprintf(output, capacity, "%s", text);
                return;
            }
        }
        if (!Decimal::number(si, text, sizeof text, 9)) std::snprintf(text, sizeof text, "0");
        std::snprintf(output, capacity, "%s", text);
    }
    // One step of the editor at `si`: a hundredth of its decade, never below the function's smallest unit.
    static double step(dmm::Function function, double si) {
        double smallest = 1e-4;
        switch (function) {
        case dmm::Function::Resistance: case dmm::Function::Continuity: smallest = 0.1; break;
        case dmm::Function::Capacitance: smallest = 1e-12; break;
        case dmm::Function::CurrentDc: case dmm::Function::CurrentAc: case dmm::Function::CurrentLoop: smallest = 1e-6; break;
        case dmm::Function::MilliampsDc: case dmm::Function::MilliampsAc: smallest = 1e-7; break;
        case dmm::Function::MillivoltsDc: case dmm::Function::MillivoltsAc: smallest = 1e-5; break;
        case dmm::Function::Temperature: smallest = 0.1; break;
        default: break;
        }
        const double magnitude = std::fabs(si);
        if (!(magnitude > 0)) return smallest;
        const double decade = std::pow(10.0, std::floor(std::log10(magnitude)) - 2);
        return decade > smallest ? decade : smallest;
    }
};
} // namespace openosc::ui
