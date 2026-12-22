#pragma once
#include <cstdint>

namespace openosc::companion {
struct RoamingSettings {
    struct Range {
        int min, max;
        constexpr bool contains(int value) const { return min <= value && value <= max; }
    };
    static constexpr Range Threshold{-90, -50}, Gain{3, 30}, Delay{1, 30}, Interval{15, 255};

    bool enabled = true;
    int threshold = -75, gain = 10, delay = 5, interval = 60;

    constexpr bool valid() const {
        return Threshold.contains(threshold) && Gain.contains(gain) &&
               Delay.contains(delay) && Interval.contains(interval);
    }

    // One NVS value and one atomic update between the web server and the main loop.
    constexpr uint32_t word() const {
        return uint32_t(-threshold) | (enabled ? 0x80u : 0u) | (uint32_t(gain) << 8) |
               (uint32_t(delay) << 16) | (uint32_t(interval) << 24);
    }
    static constexpr RoamingSettings fromWord(uint32_t word) {
        RoamingSettings settings{bool(word & 0x80), -int(word & 0x7f), int((word >> 8) & 255),
                                 int((word >> 16) & 255), int(word >> 24)};
        return settings.valid() ? settings : RoamingSettings{};
    }
};
}
