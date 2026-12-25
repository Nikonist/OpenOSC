#pragma once
#include "swd_check.hpp"
#include <cstddef>
#include <cstdint>

namespace openosc::companion {
class DapProbe {
public:
    static constexpr size_t PacketSize = 512;
    static constexpr unsigned PacketCount = 4; // That the host may send ahead of their responses.
    void reserve();
    SwdCheck checkTarget();
    void disconnect();
    bool detachTarget();
    void release();
    size_t execute(uint8_t *request, size_t size, uint8_t *response);
private:
    bool usedDebugPort_ = false;
};
}
