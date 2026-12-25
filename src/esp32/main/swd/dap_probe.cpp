#include "dap_probe.hpp"
#include "openosc/companion/debug_access.hpp"
#include "DAP_config.h"
#include "dap_limits.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <algorithm>

namespace openosc::companion {
static_assert(DapProbe::PacketSize == DAP_PACKET_SIZE && DapProbe::PacketCount == DAP_PACKET_COUNT);
namespace {
constexpr uint32_t Ap = DAP_TRANSFER_APnDP, Read = DAP_TRANSFER_RnW;
constexpr uint32_t Csw = 0, Tar = 4, Drw = 12; // MEM-AP bank 0
constexpr uint32_t PowerRequest = 0x50000000, PowerAck = 0xa0000000;
constexpr uint32_t Cpuid = 0xe000ed00, Dhcsr = 0xe000edf0, Demcr = 0xe000edfc, FpCtrl = 0xe0002000;
constexpr uint32_t DebugKey = 0xa05f0000, DebugEnabled = 1, Halt = 2, MaskInterrupts = 8, Halted = 1u << 17;
constexpr uint32_t VectorCatch = 0x7f1;

uint8_t exchange(uint32_t command, uint32_t &word) {
    for (unsigned attempt = 0; attempt < 16; ++attempt) {
        const uint8_t ack = SWD_Transfer(command, &word);
        if (ack != DAP_TRANSFER_WAIT) return ack;
        vTaskDelay(1);
    }
    return DAP_TRANSFER_WAIT;
}

bool transfer(uint32_t command, uint32_t &word) { return exchange(command, word) == DAP_TRANSFER_OK; }
bool write(uint32_t command, uint32_t word) { return transfer(command, word); }

// Use the regular line reset itself to check the ESP pads. This does not test
// continuity to the MCU. Only drive SWDIO during the host-owned sequence.
void checkedLineReset(SwdCheck &check) {
    constexpr uint8_t high[] = {0xff,0xff,0xff,0xff,0xff,0xff,0xff};
    SWJ_Sequence(sizeof high * 8, high);
    check.pins = SwdCheck::Sampled;
    if (PIN_SWCLK_TCK_IN()) check.pins |= SwdCheck::ClockHigh;
    if (PIN_SWDIO_IN()) check.pins |= SwdCheck::DataHigh;
    PIN_SWDIO_OUT(0);
    PIN_SWCLK_TCK_CLR();
    PIN_DELAY_SLOW(DAP_Data.clock_delay);
    if (PIN_SWCLK_TCK_IN()) check.pins |= SwdCheck::ClockLow;
    if (PIN_SWDIO_IN()) check.pins |= SwdCheck::DataLow;
    PIN_SWCLK_TCK_SET();
    PIN_DELAY_SLOW(DAP_Data.clock_delay);
    constexpr uint8_t idle = 0;
    SWJ_Sequence(7, &idle);
}

// Arm ADIv5 B4/B5, LSB first. Try a direct reset and both dormant entry
// paths before giving up the pins. Do not repeat AP operations or flash writes.
bool identify(SwdCheck &check) {
    constexpr uint8_t selectSwd[] = {0xff,0xff,0xff,0xff,0xff,0xff,0xff, 0x9e,0xe7,
                                     0xff,0xff,0xff,0xff,0xff,0xff,0xff, 0};
    constexpr uint8_t fromJtag[] = {0xff,0x75,0x77,0x77,0x67};
    constexpr uint8_t fromSwd[] = {0xff,0xff,0xff,0xff,0xff,0xff,0xff, 0xbc,0xe3};
    constexpr uint8_t wake[] = {0xff, 0x92,0xf3,0x09,0x62,0x95,0x2d,0x85,0x86,
                                0xe9,0xaf,0xdd,0xe3,0xa2,0x0e,0xbc,0x19, 0xa0,0xf1,0xff};
    check.stage = SwdCheck::Stage::Id;
    for (unsigned i = 0; i < SwdCheck::Attempts; ++i) {
        if (!i) {
            SWJ_Sequence(sizeof selectSwd * 8, selectSwd);
        } else {
            if (i == 1) {
                constexpr uint32_t hz = 100000;
                constexpr uint8_t slow[] = {ID_DAP_SWJ_Clock, uint8_t(hz), uint8_t(hz >> 8), uint8_t(hz >> 16), 0};
                uint8_t result[2];
                DAP_ExecuteCommand(slow, result);
            } else {
                if (i == 2) SWJ_Sequence(sizeof fromJtag * 8, fromJtag);
                else SWJ_Sequence(sizeof fromSwd * 8, fromSwd);
                SWJ_Sequence(sizeof wake * 8, wake);
            }
            checkedLineReset(check);
        }
        uint32_t id = 0;
        const auto ack = exchange(DP_IDCODE | Read, id);
        check.record(i, ack);
        if (ack == DAP_TRANSFER_OK && (id & 1u) && id != UINT32_MAX) return true;
    }
    return false;
}

// Use system memory through MEM-AP 0 on both Cortex-M7 targets.
class DebugMemory {
public:
    bool attach(SwdCheck &check) const {
        DAP_Setup();
        PORT_SWD_SETUP();
        if (!identify(check)) return false;
        check.stage = SwdCheck::Stage::Port;
        if (!write(DP_ABORT, 0x1e) || !write(DP_SELECT, 0) || !write(DP_CTRL_STAT, PowerRequest)) return false;
        for (unsigned attempt = 0; attempt < 25; ++attempt) {
            uint32_t status;
            if (!transfer(DP_CTRL_STAT | Read, status)) return false;
            if ((status & PowerAck) == PowerAck) {
                uint32_t csw;
                // Keep the AP's protection attributes. Use single, non-incrementing word accesses.
                return transfer(Ap | Csw | Read, csw) && transfer(DP_RDBUFF | Read, csw) &&
                       write(Ap | Csw, (csw & ~0x37u) | 0x80000002u);
            }
            vTaskDelay(1);
        }
        return false;
    }
    bool readWord(uint32_t address, uint32_t &word) const {
        return write(Ap | Tar, address) && transfer(Ap | Drw | Read, word) && transfer(DP_RDBUFF | Read, word);
    }
    bool writeWord(uint32_t address, uint32_t word) const {
        return write(Ap | Tar, address) && write(Ap | Drw, word) && transfer(DP_RDBUFF | Read, word);
    }
};

bool clearDebug(const DebugMemory &memory) {
    uint32_t cpu, status;
    SwdCheck check;
    if (!memory.attach(check) || !memory.readWord(Cpuid, cpu) || !DebugAccess::cortexM7(cpu) ||
        !memory.readWord(Dhcsr, status)) return false;
    if (!(status & DebugEnabled)) return true;
    if (status & Halted) {
        // Disable the debugger's hardware breakpoints and vector catch before resuming.
        uint32_t demcr;
        if (!memory.writeWord(FpCtrl, 2) || !memory.readWord(Demcr, demcr) ||
            !memory.writeWord(Demcr, demcr & ~VectorCatch) ||
            ((status & MaskInterrupts) && !memory.writeWord(Dhcsr, DebugKey | DebugEnabled | Halt)) ||
            !memory.writeWord(Dhcsr, DebugKey | DebugEnabled)) return false;
        for (unsigned attempt = 0; attempt < 25 && (status & Halted); ++attempt) {
            vTaskDelay(1);
            if (!memory.readWord(Dhcsr, status)) return false;
        }
        if (status & Halted) return false;
    }
    return memory.writeWord(Dhcsr, DebugKey) && memory.readWord(Dhcsr, status) && !(status & DebugEnabled);
}
}

void DapProbe::reserve() {
    gpio_config_t pins{};
    pins.pin_bit_mask = (1ull << COMPANION_SWCLK) | (1ull << COMPANION_SWDIO);
    pins.mode = GPIO_MODE_INPUT;
    gpio_config(&pins);
    gpio_ll_matrix_out_default(&GPIO, COMPANION_SWDIO);
    gpio_pullup_en(gpio_num_t(COMPANION_SWDIO));
    PIN_SWCLK_TCK_SET();
    gpio_set_direction(gpio_num_t(COMPANION_SWCLK), GPIO_MODE_INPUT_OUTPUT);
    gpio_set_level(gpio_num_t(COMPANION_NRST), 1);
    pins.pin_bit_mask = 1ull << COMPANION_NRST;
    pins.mode = GPIO_MODE_INPUT_OUTPUT_OD;
    pins.pull_up_en = GPIO_PULLUP_ENABLE;
    gpio_config(&pins);
    DAP_Setup();
}

void DapProbe::disconnect() { DAP_Setup(); }

SwdCheck DapProbe::checkTarget() {
    DebugMemory memory;
    SwdCheck check;
    uint32_t cpu, options;
    if (memory.attach(check)) {
        check.stage = SwdCheck::Stage::Cpu;
        if (memory.readWord(Cpuid, cpu) && DebugAccess::cortexM7(cpu)) {
            check.stage = SwdCheck::Stage::Options;
            if (memory.readWord(DebugAccess::Options, options))
                check.stage = DebugAccess::unprotected(options) ? SwdCheck::Stage::Ready : SwdCheck::Stage::Protected;
        }
    }
    disconnect();
    return check;
}

bool DapProbe::detachTarget() {
    if (!usedDebugPort_) return true;
    const bool released = clearDebug(DebugMemory{});
    disconnect();
    if (released) usedDebugPort_ = false;
    return released;
}

void DapProbe::release() {
    PORT_OFF();
    gpio_reset_pin(gpio_num_t(COMPANION_SWCLK));
    gpio_set_pull_mode(gpio_num_t(COMPANION_SWCLK), GPIO_PULLDOWN_ONLY);
    gpio_reset_pin(gpio_num_t(COMPANION_SWDIO));
    gpio_reset_pin(gpio_num_t(COMPANION_NRST));
}

size_t DapProbe::execute(uint8_t *request, size_t size, uint8_t *response) {
    if (!dapFits(request, size, PacketSize)) {
        response[0] = ID_DAP_Invalid;
        return 1;
    }
    if (request[0] == ID_DAP_SWJ_Clock) {
        const uint32_t clock = uint32_t(dap16(request + 1)) | uint32_t(dap16(request + 3)) << 16;
        if (clock) {
            const auto bounded = std::clamp<uint32_t>(clock, 50000, 2000000);
            for (unsigned i = 0; i < 4; ++i) request[1 + i] = bounded >> (8 * i);
        }
    }
    if (request[0] == ID_DAP_TransferConfigure) {
        // Bound pathological WAIT/match bursts so the network and watchdog can keep running.
        const auto retries = std::min<unsigned>(dap16(request + 2), 128);
        const auto matches = std::min<unsigned>(dap16(request + 4), 32);
        request[2] = retries; request[3] = 0;
        request[4] = matches; request[5] = 0;
    }
    const auto written = DAP_ExecuteCommand(request, response) & 0xffff;
    if ((request[0] == ID_DAP_Transfer || request[0] == ID_DAP_TransferBlock) && written >= 3 && response[1])
        usedDebugPort_ = true;
    PIN_SWCLK_TCK_SET();
    // Only single-command packets are accepted by this transport.
    if (request[0] == ID_DAP_Info && request[1] == DAP_ID_CAPABILITIES && written >= 3)
        response[2] &= ~(1u << 4);
    return written;
}
}
