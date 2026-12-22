#pragma once
#include "openosc/board/current.hpp"
#include <array>
#include <cstdint>

namespace openosc {
// Settings > Keys & tips > Scope shortcuts on the waveform screen.
struct ScopeKeys {
    // Quick: a tap starts Auto Setup (or cancels it), a 2 s hold enters Zoom & Pan. Classic: a tap
    // resets the pan (or cancels Auto Setup), a 2 s hold starts Auto Setup.
    enum class Auto : uint8_t { Quick, Classic, Count };
    enum Function : uint8_t { F1, F2, F3, F4, FunctionCount };
    // Interleave stays last so the UI and remote settings can omit it on boards without the control.
    // Recorder opens the Recorder with one key (GitHub #681). HOLD + MODE opens it whatever is assigned.
    enum class Shortcut : uint8_t {
        Probe, Coupling, Home, ZoomPan, Midpoint, Cursors, Measurements, Acquisition, RecordMemory, Recorder, Interleave, Count
    };
    static constexpr std::array<Shortcut, FunctionCount> Defaults{
        Shortcut::Probe, Shortcut::Home, Shortcut::Midpoint, Shortcut::Cursors};
    Auto automatic = Auto::Quick;
    std::array<Shortcut, FunctionCount> holds = Defaults;
    // Share one byte so the four assignments fit the existing Preferences stack budget.
    constexpr ScopeKeys() : keepZoom(false), invertScale(false), keepOffset(false), channelMenuCycle(false), allScaleSteps(false) {}
    bool keepZoom : 1; // Keep the horizontal zoom through Auto Setup and HOLD timebase changes.
    bool invertScale : 1; // Up and Right select smaller divisions on the Scale card (#317).
    // Auto Setup's vertical offset (#348). Auto: it centres each waveform. Keep 0 V: each enabled channel
    // keeps its zero line where it was and Auto Setup only scales V/div around it.
    bool keepOffset : 1;
    bool channelMenuCycle : 1; // Short MENU cycles Channel, Coupling and common Probe ratios (#595).
    // V/div keys (#649): off steps 1-2-5 (VoltageRanges::step), on also stops at 40 mV and 2.5 V.
    bool allScaleSteps : 1;
    static constexpr unsigned shortcutCount() {
        return unsigned(board::Current::Features.interleaveControl() ? Shortcut::Count : Shortcut::Interleave);
    }
    static constexpr bool available(Shortcut s) { return unsigned(s) < shortcutCount(); }
    Shortcut destination(unsigned key) const { return available(holds[key]) ? holds[key] : Defaults[key]; }
    bool valid() const {
        for (const auto shortcut : holds) if (!available(shortcut)) return false;
        return automatic < Auto::Count;
    }
    bool operator==(const ScopeKeys &o) const {
        return automatic == o.automatic && holds == o.holds && keepZoom == o.keepZoom &&
               invertScale == o.invertScale && keepOffset == o.keepOffset && channelMenuCycle == o.channelMenuCycle &&
               allScaleSteps == o.allScaleSteps;
    }
};
} // namespace openosc
