#pragma once
#include <cstdint>

namespace openosc::dmm {
// The resistance the dBm of an AC voltage reading is referred to (GitHub #747): one of the usual loads
// or the user's own whole ohms. Only the calculation uses it: the meter's input stays as it is.
struct DbmReference {
    static constexpr uint16_t Presets[] = {4, 8, 16, 32, 50, 75, 110, 150, 300, 600};
    static constexpr unsigned PresetCount = sizeof Presets / sizeof *Presets;
    static constexpr uint16_t Default = 50, DefaultCustom = 100, Minimum = 1, Maximum = 9999;
    uint16_t ohms = Default;         // The one in force.
    uint16_t custom = DefaultCustom; // The user's own, kept while a preset is in force.
    static constexpr bool inRange(uint32_t value) { return value >= Minimum && value <= Maximum; }
    // The preset in force, or PresetCount: the user's own.
    constexpr unsigned preset() const {
        unsigned i = 0;
        while (i < PresetCount && Presets[i] != ohms) ++i;
        return i;
    }
    constexpr void choose(unsigned index) { ohms = index < PresetCount ? Presets[index] : custom; }
    constexpr bool valid() const { return inRange(ohms) && inRange(custom); }
    constexpr bool operator==(const DbmReference &other) const { return ohms == other.ohms && custom == other.custom; }
};
static_assert(DbmReference{}.preset() < DbmReference::PresetCount && DbmReference{}.valid());
} // namespace openosc::dmm
