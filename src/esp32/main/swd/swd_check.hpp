#pragma once
#include <cstdint>

namespace openosc::companion {
// One atomic snapshot shared by the controller and HTTP tasks. No target data is published.
struct SwdCheck {
    enum class Stage : uint8_t { Idle, Id, Port, Cpu, Options, Protected, Ready };
    Stage stage = Stage::Idle;
    enum : uint8_t { ClockLow = 1, ClockHigh = 2, DataLow = 4, DataHigh = 8, Sampled = 16 };
    uint8_t pins = 0;
    static constexpr unsigned Attempts = 4, Unused = 15;
    uint16_t replies = 0xffff;

    void record(unsigned attempt, unsigned response) {
        const unsigned shift = attempt * 4;
        replies = (replies & ~(15u << shift)) | ((response & 15u) << shift);
    }
    unsigned response(unsigned attempt) const { return (replies >> (attempt * 4)) & 15u; }
};
static_assert(sizeof(SwdCheck) == 4);
}
