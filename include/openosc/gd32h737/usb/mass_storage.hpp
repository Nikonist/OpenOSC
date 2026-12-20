#pragma once
#include "openosc/gd32h737/usb/device.hpp"
#include "openosc/storage/block_device.hpp"

namespace openosc::gd32::usb {
// Recovery's USB disk: Mass Storage Bulk-Only Transport (Bulk-OUT 0x01, Bulk-IN 0x81) with the
// SCSI block commands a host needs for one LUN over BlockDevice. The host owns the medium
// (MediaOwner::Host) and writes through. Errors follow the STM32 build: a failed command with
// data stalls Bulk-IN (and Bulk-OUT for host writes) and its CSW follows CLEAR_FEATURE; an
// invalid CBW stalls both until a Bulk-Only Mass Storage Reset.
class MassStorage final : public Function {
public:
    void attach(BlockDevice *disk);
    bool idle() const { return state_ == State::Idle; }
    bool ejected() const { return ejected_; }
    bool writesOk() const { return writesOk_; }

    const uint8_t *deviceDescriptor() const override;
    const uint8_t *configuration(uint16_t &size) const override;
    const char *string(uint8_t index) const override;
    bool hasEndpoint(uint8_t address) const override { return address == 0x01 || address == 0x81; }
    bool configure(bool on) override;
    Reply request(const SetupPacket &packet) override;
    void haltCleared(uint8_t ep) override;
    void dataIn(uint8_t ep) override;
    void dataOut(uint8_t ep, uint32_t size) override;

private:
    enum class State : uint8_t { Idle, DataIn, DataOut, LastIn, Status, Error };
    static constexpr uint32_t BufferBytes = 4096;
    bool ready() const;
    void receiveCommand();
    void command();
    void sendData(const uint8_t *data, uint32_t size);
    void sendStatus(uint8_t status);
    void fail(uint8_t key, uint8_t asc);
    bool transferCheck(uint32_t lba, uint32_t blocks);
    void readChunk();
    void receiveChunk();
    BlockDevice *disk_ = nullptr;
    volatile State state_ = State::Idle;
    struct {
        uint32_t tag = 0, length = 0;
        uint8_t flags = 0, lun = 0, size = 0;
        uint8_t block[16]{};
    } cbw_;
    uint32_t residue_ = 0, lba_ = 0, blocks_ = 0, chunk_ = 0;
    uint8_t senseKey_ = 0, senseCode_ = 0;
    bool ejected_ = false, locked_ = false, writesOk_ = true, statusAfterClear_ = false;
    alignas(4) uint8_t buffer_[BufferBytes]{};
    alignas(4) uint8_t csw_[13]{};
};
} // namespace openosc::gd32::usb
