#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace openosc::plot {
// A channel's own filter (Channel > Filter, docs/SCOPE_MATH.md#channel-filters): MATH's low-pass and
// high-pass (second-order Butterworth) and its mains notch, applied to CH1's or CH2's drawn trace.
enum class FilterKind : uint8_t { Off, LowPass, HighPass, Notch50, Notch60, Count };
// Three bytes, so that both channels fit Theme's padding before its plot options (theme.hpp): SRAM4
// holds three themes and has no byte to spare. The kind is the low nibble of `head`, the decimal
// exponent its high nibble; the cutoff is mantissa x 10^(exponent - 2) Hz, with a mantissa of four
// digits at most (12.34 Hz .. 50.00 MHz). All zero: Off at the default cutoff.
struct ChannelFilter {
    static constexpr double MinimumHz = 10, MaximumHz = 50e6, DefaultHz = 1000;
    uint8_t head = 0, low = 0, high = 0;

    FilterKind kind() const {
        const unsigned k = head & 15U;
        return k < unsigned(FilterKind::Count) ? FilterKind(k) : FilterKind::Off;
    }
    void kind(FilterKind value) { head = uint8_t((head & 0xF0U) | (unsigned(value) & 15U)); }
    bool on() const { return kind() != FilterKind::Off; }
    // Low-pass and high-pass take a cutoff; the notches their mains frequency.
    bool passes() const { return kind() == FilterKind::LowPass || kind() == FilterKind::HighPass; }
    double cutoffHz() const {
        const unsigned mantissa = unsigned(low) | unsigned(high) << 8;
        if (!mantissa || mantissa > 9999) return DefaultHz;
        const double hz = mantissa * std::pow(10.0, int(head >> 4) - 2);
        return hz >= MinimumHz && hz <= MaximumHz ? hz : DefaultHz;
    }
    // Rounded to four significant digits. False (nothing changed) outside MinimumHz .. MaximumHz.
    bool cutoffHz(double hz) {
        if (!(hz >= MinimumHz * 0.99995 && hz <= MaximumHz * 1.00005)) return false;
        int power = int(std::floor(std::log10(hz))) - 3; // A mantissa of 1000 .. 9999.
        long mantissa = std::lround(hz / std::pow(10.0, power));
        if (mantissa >= 10000) { mantissa /= 10; ++power; }
        while (mantissa < 1000) { mantissa *= 10; --power; } // log10 rounding just under a power.
        while (mantissa % 10 == 0 && power < 5) { mantissa /= 10; ++power; } // The shortest form.
        if (power + 2 < 0 || power + 2 > 15) return false;
        head = uint8_t((head & 15U) | unsigned(power + 2) << 4);
        low = uint8_t(mantissa & 255);
        high = uint8_t(mantissa >> 8);
        return true;
    }
    bool operator==(const ChannelFilter &other) const {
        return kind() == other.kind() && cutoffHz() == other.cutoffHz();
    }
    bool operator!=(const ChannelFilter &other) const { return !(*this == other); }
};
struct ChannelFilters {
    ChannelFilter channels[2];
    // Analyze > Display > Show filter details: a filtered channel's tag on the plot names its filter and
    // cutoff (0, the default and every older theme), or is its short mark alone. The seventh byte of
    // Theme's padding.
    uint8_t hideDetails = 0;
    bool any() const { return channels[0].on() || channels[1].on(); }
    bool details() const { return !hideDetails; }
    void details(bool shown) { hideDetails = shown ? 0 : 1; }
    // The same filtering (the tags aside): the traces need no new projection.
    bool sameFiltering(const ChannelFilters &other) const {
        return channels[0] == other.channels[0] && channels[1] == other.channels[1];
    }
    bool operator==(const ChannelFilters &other) const { return sameFiltering(other) && details() == other.details(); }
    bool operator!=(const ChannelFilters &other) const { return !(*this == other); }
};
// A channel's filter in the projection on show: none, applied, or refused (the trace is unfiltered).
enum class FilterState : uint8_t { Off, Applied, Refused };
// The kind's mark on the plot, the same in every language: "LPF", "HPF", "N50", "N60"; empty when Off.
const char *filterMark(FilterKind kind);
// The kind's name in the language in force (MATH's names: "Low-pass", "Notch 50 Hz"); with `cutoff`, a
// low-pass or high-pass followed by its cutoff ("Low-pass 1 kHz").
void describeFilter(const ChannelFilter &filter, char *output, size_t capacity, bool cutoff = true);
// The cutoff alone: "1 kHz", "12.5 kHz", "50 MHz".
void formatCutoff(double hz, char *output, size_t capacity);
static_assert(sizeof(ChannelFilters) == 7 && alignof(ChannelFilters) == 1, "Channel filters live in Theme's padding");
} // namespace openosc::plot
