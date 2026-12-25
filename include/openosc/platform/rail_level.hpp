#pragma once
#include <cstdint>

namespace openosc {
// The level below which RailGuard holds the foreground code back, in millivolts of the 3.3 V rail.
// It follows the share of time spent holding: an instrument whose rail stays lower gets a lower level
// instead of a slow interface.
class RailLevel {
public:
    // On the bench ZT703S the PHY's detector lets go at about 2.9 V, and the rail averages 2.95 V.
    static constexpr uint32_t HighestMv = 2925, LowestMv = 2800;
    static constexpr uint32_t DownMv = 10, UpMv = 5;
    static constexpr uint32_t BusyPermille = 100, QuietPermille = 40; // The usual share is about 20.
    uint32_t millivolts() const { return level_; }
    // After a review period: `held` of `total` conversions passed in holds; `starved`, the holds
    // followed each other without a pause. True when the level changed.
    bool review(uint32_t held, uint32_t total, bool starved) {
        const uint32_t before = level_, share = total ? uint32_t(uint64_t(held) * 1000 / total) : 0;
        if (starved || share > BusyPermille) level_ = level_ > LowestMv + DownMv ? level_ - DownMv : LowestMv;
        else if (share < QuietPermille) level_ = level_ + UpMv < HighestMv ? level_ + UpMv : HighestMv;
        return level_ != before;
    }
    // The reading of a quarter of `mv` in 16 bits, from the reading of the internal reference and its
    // factory calibration at 3.3 V.
    static constexpr uint32_t reading(uint32_t mv, uint32_t reference, uint32_t factoryReference) {
        return uint32_t(uint64_t(mv) * reference * 65535 / (uint64_t(4 * 3300) * factoryReference));
    }
private:
    uint32_t level_ = HighestMv;
};
} // namespace openosc
