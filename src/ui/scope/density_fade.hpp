#pragma once
#include <cstdint>
#if defined(__ARM_FEATURE_DSP)
#include <arm_acle.h>
#endif

namespace openosc::plot::density {
inline uint32_t subtractLanes(uint32_t nibbles,uint32_t ticks) {
#if defined(__ARM_FEATURE_DSP)
    return __uqsub8(nibbles,ticks);
#else
    // Each byte holds one nibble. The guard bit prevents borrows across bytes and
    // remains set exactly where the difference is non-negative.
    constexpr uint32_t Guard=0x80808080U;
    const uint32_t difference=(nibbles|Guard)-ticks;
    return difference&(((difference&Guard)>>7)*15);
#endif
}
constexpr uint32_t LowNibbles=0x0f0f0f0fU, Lanes=0x01010101U;
inline uint32_t fadeWord(uint32_t word,uint32_t ticks) {
    return subtractLanes(word&LowNibbles,ticks) | (subtractLanes((word>>4)&LowNibbles,ticks)<<4);
}
} // namespace openosc::plot::density
