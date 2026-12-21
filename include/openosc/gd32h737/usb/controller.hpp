#pragma once
#include <cstdint>

namespace openosc::gd32::usb {
// A USB control request as it arrives in a SETUP packet (USB 2.0 section 9.3).
struct SetupPacket {
    uint8_t requestType, request;
    uint16_t value, index, length;
};

enum class EndpointType : uint8_t { Control = 0, Isochronous = 1, Bulk = 2, Interrupt = 3 };

// What the controller reports, from Controller::service() (the interrupt, or Recovery's poll).
class ControllerEvents {
public:
    virtual void busReset() = 0;
    virtual void setup(const SetupPacket &packet) = 0;
    virtual void dataOut(uint8_t ep, uint32_t size) = 0; // An OUT transfer completed with `size` bytes.
    virtual void dataIn(uint8_t ep) = 0;                 // An IN transfer completed.
    virtual void suspend() = 0;
    virtual void resume() = 0;
protected:
    ~ControllerEvents() = default;
};

// USBHS0 of the GD32H737 as a full-speed device on its embedded FS PHY (the dedicated DP/DM pins
// in the PA11/PA12 positions). A Synopsys-compatible core driven in slave mode: the CPU moves
// every packet through the FIFOs, so no buffer needs DMA-capable memory or cache maintenance.
// Endpoints 0..3. IN transfers of any length up to 64 KiB (EP0: one packet each); OUT transfers
// up to the size given to receive().
class Controller {
public:
    static constexpr unsigned Endpoints = 4;
    static constexpr uint16_t ControlPacket = 64;
    // Clocks, resets and initializes the core in device mode with D+ released (soft disconnect).
    // `interrupt`: the USBHS0 line runs service() at `priority`; otherwise the caller polls it.
    bool initialize(ControllerEvents &events, bool interrupt, uint32_t priority);
    // Pulls D+ up (true) or releases it (false); the core stays configured.
    void connect(bool on);
    // The core reset, its PHY and clock off, the line disabled (UsbCore::powerOff).
    void shutdown();
    bool initialized() const { return initialized_; }
    void service();
    bool open(uint8_t ep, EndpointType type, uint16_t packet);
    void close(uint8_t ep);
    void stall(uint8_t ep);
    void clearStall(uint8_t ep);
    bool stalled(uint8_t ep) const;
    bool transmit(uint8_t ep, const uint8_t *data, uint32_t size);
    bool receive(uint8_t ep, uint8_t *data, uint32_t size);
    void setAddress(uint8_t address);
    uint32_t frame() const;    // The last SOF's frame number (11 bits).
    bool addressed() const;    // A non-zero device address is set.
    // Global OUT NAK (USBTMC split transactions): request, effective, pending OUT completion and
    // an IN endpoint still holding a transfer. Register accesses only.
    void globalOutNak(bool on);
    bool globalOutNakEffective() const;
    bool outCompletionPending(uint8_t ep) const;
    bool inBusy(uint8_t ep) const;

private:
    struct InState {
        const uint8_t *data = nullptr;
        uint32_t remaining = 0;
        uint16_t packet = ControlPacket;
    };
    struct OutState {
        uint8_t *data = nullptr;
        uint32_t size = 0, count = 0;
        uint16_t packet = ControlPacket;
    };
    void readPacket(uint32_t status);
    void fillFifo(uint8_t ep);
    void outInterrupt();
    void inInterrupt();
    void busReset();
    void armSetup();
    void flushTx(uint32_t fifo);
    void flushRx();
    ControllerEvents *events_ = nullptr;
    InState in_[Endpoints];
    OutState out_[Endpoints];
    alignas(4) uint8_t setup_[8]{};
    bool stalledIn_[Endpoints]{}, stalledOut_[Endpoints]{};
    bool initialized_ = false, interrupt_ = false;
};
extern Controller controller;
} // namespace openosc::gd32::usb
