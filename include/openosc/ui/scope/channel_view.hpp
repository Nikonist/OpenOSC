#pragma once
#include "openosc/i18n/text.hpp"

namespace openosc::plot {
// Settings > Keys & tips > Scope shortcuts > Swap CH1/CH2: which on-screen slot shows each input in the
// Scope view. A slot carries the label, number, colour and footer place; the input keeps its samples,
// ranges, probe, coupling, visibility, offsets, trigger, measurements and every function's routing
// (X-Y, FFT, math, decoders). `input` and `slot` are 0 for CH1 and 1 for CH2.
struct ChannelView {
    bool swapped = false;
    constexpr unsigned slot(unsigned input) const { return (input & 1U) ^ (swapped ? 1U : 0U); }
    constexpr unsigned input(unsigned slot) const { return (slot & 1U) ^ (swapped ? 1U : 0U); }
    constexpr unsigned number(unsigned input) const { return slot(input) + 1; }
    const char *inputLabel(unsigned input) const { // Swapped: "CH1 (input 2)" in the language in force.
        if (swapped) return tr(input ? TextId::ChannelSwappedInput2 : TextId::ChannelSwappedInput1);
        return input ? "CH2" : "CH1";
    }
    constexpr bool operator==(const ChannelView &other) const { return swapped == other.swapped; }
    constexpr bool operator!=(const ChannelView &other) const { return swapped != other.swapped; }
};
} // namespace openosc::plot
