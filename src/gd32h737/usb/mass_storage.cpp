#ifndef OPENOSC_APPLICATION
#include "openosc/gd32h737/usb/mass_storage.hpp"
#include "openosc/board/current.hpp"
#include "openosc/platform/board.hpp"
#include "openosc/usb/usb_device.hpp"
#include <algorithm>
#include <cstring>

namespace openosc::gd32::usb {
namespace {
constexpr uint8_t In = 0x81, Out = 0x01;
constexpr uint32_t CbwSignature = 0x43425355U, CswSignature = 0x53425355U;
constexpr uint8_t Passed = 0, Failed = 1, PhaseError = 2;
// Sense keys and additional sense codes (SPC-4).
constexpr uint8_t NotReady = 0x02, MediumError = 0x03, IllegalRequest = 0x05, DataProtect = 0x07;
constexpr uint8_t InvalidCommand = 0x20, AddressOutOfRange = 0x21, InvalidField = 0x24, WriteProtected = 0x27,
                  MediumNotPresent = 0x3A, ReadError = 0x11, WriteFault = 0x03;

// Development VID/PID shared with the application; the product strings tell the modes apart.
const uint8_t deviceDescriptor_[] = {18, 1, 0x00, 0x02, 0, 0, 0, 64, 0x83, 0x04, 0x2a, 0x57, 0x00, 0x01, 1, 2, 3, 1};
const uint8_t configuration_[] = {
    9, 2, 32, 0, 1, 1, 4, 0xC0, 50,
    9, 4, 0, 0, 2, 0x08, 0x06, 0x50, 5,
    7, 5, In, 2, 64, 0, 0,
    7, 5, Out, 2, 64, 0, 0,
};
static_assert(sizeof configuration_ == 32);
const uint8_t inquiry[36] = {
    0, 0x80, 2, 2, 31, 0, 0, 0,
    'O', 'p', 'e', 'n', 'O', 'S', 'C', ' ',
    'R', 'e', 'c', 'o', 'v', 'e', 'r', 'y', ' ', 'F', 'l', 'a', 's', 'h', ' ', ' ',
    '0', '1', '0', '0',
};
uint32_t big32(const uint8_t *p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
uint32_t little32(const uint8_t *p) { return uint32_t(p[3]) << 24 | uint32_t(p[2]) << 16 | uint32_t(p[1]) << 8 | p[0]; }
void putBig32(uint8_t *p, uint32_t v) { p[0] = uint8_t(v >> 24); p[1] = uint8_t(v >> 16); p[2] = uint8_t(v >> 8); p[3] = uint8_t(v); }
void putLittle32(uint8_t *p, uint32_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); p[2] = uint8_t(v >> 16); p[3] = uint8_t(v >> 24); }
} // namespace

void MassStorage::attach(BlockDevice *disk) {
    disk_ = disk;
    writesOk_ = true;
}
bool MassStorage::ready() const { return disk_ && disk_->owner() == MediaOwner::Host; }

const uint8_t *MassStorage::deviceDescriptor() const { return deviceDescriptor_; }
const uint8_t *MassStorage::configuration(uint16_t &size) const {
    size = sizeof configuration_;
    return configuration_;
}
const char *MassStorage::string(uint8_t index) const {
    switch (index) {
    case 1: return "OpenOSC";
    case 2: return board::Current::RecoveryProduct;
    case 4: return "Recovery MSC";
    case 5: return "External Flash";
    default: return nullptr;
    }
}

bool MassStorage::configure(bool on) {
    if (!on) {
        controller.close(In);
        controller.close(Out);
        state_ = State::Idle;
        return true;
    }
    if (!controller.open(In, EndpointType::Bulk, 64) || !controller.open(Out, EndpointType::Bulk, 64)) return false;
    ejected_ = locked_ = statusAfterClear_ = false;
    senseKey_ = senseCode_ = 0;
    receiveCommand();
    return true;
}

Reply MassStorage::request(const SetupPacket &p) {
    if ((p.requestType & 31) != 1 || p.index != 0) return Reply::stall();
    const uint8_t type = (p.requestType >> 5) & 3;
    if (type == 0) { // GET_INTERFACE / SET_INTERFACE: one alternate setting.
        if (p.request == 10 && p.length == 1) {
            buffer_[0] = 0;
            return Reply::send(buffer_, 1);
        }
        if (p.request == 11 && !p.value && !p.length) return Reply::status();
        return Reply::stall();
    }
    if (type != 1) return Reply::stall();
    if (p.request == 0xFF && p.requestType == 0x21 && !p.value && !p.length) { // Bulk-Only Mass Storage Reset.
        statusAfterClear_ = false;
        controller.clearStall(In);
        controller.clearStall(Out);
        receiveCommand();
        return Reply::status();
    }
    if (p.request == 0xFE && p.requestType == 0xA1 && !p.value && p.length == 1) { // Get Max LUN.
        static const uint8_t lun = 0;
        return Reply::send(&lun, 1);
    }
    return Reply::stall();
}

void MassStorage::haltCleared(uint8_t ep) {
    if (state_ == State::Error) { // Invalid CBW: only a reset recovers (BOT 6.6.1).
        controller.stall(In);
        controller.stall(Out);
        return;
    }
    if (ep == In && statusAfterClear_) {
        statusAfterClear_ = false;
        sendStatus(Failed);
    }
}

void MassStorage::receiveCommand() {
    state_ = State::Idle;
    controller.receive(Out, buffer_, 31);
}

void MassStorage::sendStatus(uint8_t status) {
    putLittle32(csw_, CswSignature);
    putLittle32(csw_ + 4, cbw_.tag);
    putLittle32(csw_ + 8, residue_);
    csw_[12] = status;
    controller.transmit(In, csw_, sizeof csw_);
    receiveCommand(); // The next CBW may follow its CSW at once.
}

void MassStorage::sendData(const uint8_t *data, uint32_t size) {
    const uint32_t length = std::min(size, cbw_.length);
    if (!(cbw_.flags & 0x80) || !length) { // No data phase the host asked for.
        sendStatus(cbw_.length ? PhaseError : Passed);
        return;
    }
    if (data != buffer_) std::memcpy(buffer_, data, length);
    residue_ = cbw_.length - length;
    chunk_ = 0;
    state_ = State::LastIn;
    controller.transmit(In, buffer_, length);
}

void MassStorage::fail(uint8_t key, uint8_t asc) {
    senseKey_ = key;
    senseCode_ = asc;
    if (!cbw_.length) {
        sendStatus(Failed);
        return;
    }
    // Stall the data phase; the CSW follows the host's CLEAR_FEATURE(Bulk-IN).
    if (!(cbw_.flags & 0x80)) controller.stall(Out);
    controller.stall(In);
    statusAfterClear_ = true;
    state_ = State::Status;
}

bool MassStorage::transferCheck(uint32_t lba, uint32_t blocks) {
    if (!ready() || ejected_) {
        fail(NotReady, MediumNotPresent);
        return false;
    }
    if (uint64_t(lba) + blocks > disk_->sectorCount()) {
        fail(IllegalRequest, AddressOutOfRange);
        return false;
    }
    if (cbw_.length != blocks * disk_->sectorSize() || disk_->sectorSize() > BufferBytes) {
        senseKey_ = IllegalRequest;
        senseCode_ = InvalidField;
        if (!(cbw_.flags & 0x80) && cbw_.length) controller.stall(Out);
        if (cbw_.length) {
            controller.stall(In);
            statusAfterClear_ = true;
            state_ = State::Status;
        } else sendStatus(blocks ? PhaseError : Passed);
        return false;
    }
    lba_ = lba;
    blocks_ = blocks;
    residue_ = cbw_.length;
    return true;
}

void MassStorage::readChunk() {
    const uint32_t size = disk_->sectorSize();
    const uint32_t count = std::min(blocks_, BufferBytes / size);
    usbHostClaimed = true;
    if (!disk_->read(lba_, count, buffer_, MediaOwner::Host)) {
        fail(MediumError, ReadError);
        return;
    }
    boot_diagnostics.usbReads += count;
    lba_ += count;
    blocks_ -= count;
    chunk_ = count * size;
    state_ = blocks_ ? State::DataIn : State::LastIn;
    controller.transmit(In, buffer_, chunk_);
}

void MassStorage::receiveChunk() {
    const uint32_t count = std::min(blocks_, BufferBytes / disk_->sectorSize());
    chunk_ = count * disk_->sectorSize();
    state_ = State::DataOut;
    controller.receive(Out, buffer_, chunk_);
}

void MassStorage::command() {
    const uint8_t *c = cbw_.block;
    residue_ = cbw_.length;
    const auto good = [&] { senseKey_ = senseCode_ = 0; };
    switch (c[0]) {
    case 0x00: // TEST UNIT READY
        if (!ready() || ejected_) return fail(NotReady, MediumNotPresent);
        good();
        return sendStatus(cbw_.length ? PhaseError : Passed);
    case 0x03: { // REQUEST SENSE
        uint8_t sense[18]{};
        sense[0] = 0x70;
        sense[2] = senseKey_;
        sense[7] = 10;
        sense[12] = senseCode_;
        senseKey_ = senseCode_ = 0;
        return sendData(sense, std::min<uint32_t>(sizeof sense, c[4]));
    }
    case 0x12: { // INQUIRY
        if (c[1] & 1) { // EVPD: the supported pages page only.
            if (c[2]) return fail(IllegalRequest, InvalidField);
            static const uint8_t pages[] = {0, 0, 0, 1, 0};
            return sendData(pages, std::min<uint32_t>(sizeof pages, c[3] << 8 | c[4]));
        }
        good();
        return sendData(inquiry, std::min<uint32_t>(sizeof inquiry, c[3] << 8 | c[4]));
    }
    case 0x1A: { // MODE SENSE(6)
        const uint8_t data[4] = {3, 0, uint8_t(ready() && disk_->readOnly(MediaOwner::Host) ? 0x80 : 0), 0};
        return sendData(data, std::min<uint32_t>(sizeof data, c[4]));
    }
    case 0x5A: { // MODE SENSE(10)
        const uint8_t data[8] = {0, 6, 0, uint8_t(ready() && disk_->readOnly(MediaOwner::Host) ? 0x80 : 0), 0, 0, 0, 0};
        return sendData(data, std::min<uint32_t>(sizeof data, c[7] << 8 | c[8]));
    }
    case 0x1B: { // START STOP UNIT
        const uint8_t action = c[4] & 3;
        if (locked_ && action == 2) return fail(IllegalRequest, InvalidField);
        if (action == 2) ejected_ = true;
        else if (action == 1) ejected_ = false;
        good();
        return sendStatus(cbw_.length ? PhaseError : Passed);
    }
    case 0x1E: // PREVENT ALLOW MEDIUM REMOVAL
        locked_ = c[4] & 1;
        good();
        return sendStatus(cbw_.length ? PhaseError : Passed);
    case 0x23: { // READ FORMAT CAPACITIES
        if (!ready() || ejected_) return fail(NotReady, MediumNotPresent);
        uint8_t data[12]{};
        data[3] = 8;
        putBig32(data + 4, disk_->sectorCount());
        putBig32(data + 8, disk_->sectorSize());
        data[8] = 2; // Formatted media.
        return sendData(data, std::min<uint32_t>(sizeof data, c[7] << 8 | c[8]));
    }
    case 0x25: { // READ CAPACITY(10)
        if (!ready() || ejected_) return fail(NotReady, MediumNotPresent);
        uint8_t data[8];
        putBig32(data, disk_->sectorCount() - 1);
        putBig32(data + 4, disk_->sectorSize());
        return sendData(data, sizeof data);
    }
    case 0x28: case 0xA8: { // READ(10), READ(12)
        const uint32_t blocks = c[0] == 0x28 ? uint32_t(c[7] << 8 | c[8]) : big32(c + 6);
        if (!(cbw_.flags & 0x80) && cbw_.length) {
            controller.stall(Out);
            return sendStatus(PhaseError);
        }
        if (!transferCheck(big32(c + 2), blocks)) return;
        good();
        if (!blocks) return sendStatus(Passed);
        return readChunk();
    }
    case 0x2A: case 0xAA: { // WRITE(10), WRITE(12)
        const uint32_t blocks = c[0] == 0x2A ? uint32_t(c[7] << 8 | c[8]) : big32(c + 6);
        if ((cbw_.flags & 0x80) && cbw_.length) {
            controller.stall(In);
            return sendStatus(PhaseError);
        }
        if (!transferCheck(big32(c + 2), blocks)) return;
        if (disk_->readOnly(MediaOwner::Host)) return fail(DataProtect, WriteProtected);
        good();
        if (!blocks) return sendStatus(Passed);
        return receiveChunk();
    }
    case 0x2F: // VERIFY(10): the medium is read back by the host when it needs to.
        if (!ready() || ejected_) return fail(NotReady, MediumNotPresent);
        good();
        return sendStatus(cbw_.length ? PhaseError : Passed);
    case 0x35: // SYNCHRONIZE CACHE(10)
        if (!ready()) return fail(NotReady, MediumNotPresent);
        writesOk_ = disk_->sync();
        if (!writesOk_) return fail(MediumError, WriteFault);
        good();
        return sendStatus(cbw_.length ? PhaseError : Passed);
    default:
        return fail(IllegalRequest, InvalidCommand);
    }
}

void MassStorage::dataOut(uint8_t ep, uint32_t size) {
    if (ep != Out) return;
    if (state_ == State::Idle) {
        cbw_.tag = little32(buffer_ + 4);
        cbw_.length = little32(buffer_ + 8);
        cbw_.flags = buffer_[12];
        cbw_.lun = buffer_[13];
        cbw_.size = buffer_[14];
        if (size != 31 || little32(buffer_) != CbwSignature || cbw_.lun || !cbw_.size || cbw_.size > 16) {
            state_ = State::Error;
            controller.stall(In);
            controller.stall(Out);
            return;
        }
        std::memcpy(cbw_.block, buffer_ + 15, 16);
        command();
        return;
    }
    if (state_ != State::DataOut) return;
    const uint32_t sectorSize = disk_->sectorSize();
    const uint32_t count = chunk_ / sectorSize;
    usbHostClaimed = true;
    if (size != chunk_ || !ready() || !disk_->write(lba_, count, buffer_, MediaOwner::Host)) {
        writesOk_ = false;
        senseKey_ = MediumError;
        senseCode_ = WriteFault;
        if (blocks_ > count) controller.stall(Out);
        return sendStatus(Failed);
    }
    boot_diagnostics.usbWrites += count;
    lba_ += count;
    blocks_ -= count;
    residue_ -= chunk_;
    if (blocks_) receiveChunk();
    else sendStatus(Passed);
}

void MassStorage::dataIn(uint8_t ep) {
    // Completion carries the endpoint number, without the IN direction bit.
    if (ep != (In & 0x7f)) return;
    switch (state_) {
    case State::DataIn:
        residue_ -= chunk_;
        readChunk();
        return;
    case State::LastIn:
        residue_ -= chunk_;
        chunk_ = 0;
        sendStatus(Passed);
        return;
    default:
        return;
    }
}
} // namespace openosc::gd32::usb

namespace openosc {
namespace {
gd32::usb::MassStorage massStorage;
gd32::usb::MassStorage &function() { return massStorage; }
} // namespace
void setUsbStorage(BlockDevice *disk) { function().attach(disk); }
bool usbHostWritesOk() { return function().writesOk(); }

bool UsbMassStorage::start() {
    if (active_) return true;
    usbHostClaimed = false;
    usbLastActivity = Board::milliseconds();
    probe_ = {};
    // A previous detach can leave a failed host block pending with MSC already stopped.
    if (disk_.owner() == MediaOwner::Host && !disk_.flush()) return false;
    if (!disk_.setOwner(MediaOwner::Host)) return false; // The cached block first.
    setUsbStorage(&disk_);
    // Recovery polls the controller in thread mode so NOR flash I/O feeds the watchdog.
    if (!gd32::usb::device.start(function(), false, 0)) {
        disk_.setOwner(MediaOwner::Local);
        return false;
    }
    gd32::usb::device.attach();
    active_ = true;
    return true;
}

bool UsbMassStorage::service() {
    if (!active_) return true;
    if (!gd32::usb::controller.initialized()) {
        probe_ = {};
        return false;
    }
    gd32::usb::device.service();
    const bool idle = function().idle();
    if (!usbHostClaimed) return idle;
    probe_.sample(Board::milliseconds(), gd32::usb::controller.frame(), usbLastActivity, idle, function().ejected(),
                  usbHostWritesOk());
    return idle;
}

UsbMassStorage::Stop UsbMassStorage::stop(bool confirmed) {
    if (!active_) return disk_.setOwner(MediaOwner::Local) ? Stop::Done : Stop::Failed;
    const uint32_t start = Board::milliseconds();
    while (true) {
        const bool idle = service();
        // Recheck after every poll, including the final one before detach. A
        // newly configured or resumed host must get the same confirmation.
        if (!confirmed && usbHostClaimed && !probe_.released()) return Stop::Confirm;
        const uint32_t now = Board::milliseconds();
        if (!gd32::usb::controller.initialized()) return Stop::Failed;
        if ((idle && now - usbLastActivity >= 20) || (now - start >= 1000 && !gd32::usb::device.configured())) break;
        if (now - start >= 1000) return Stop::Failed;
        Board::service();
    }
    gd32::usb::device.stop();
    active_ = false;
    usbHostClaimed = false;
    Board::delay(30);
    return disk_.setOwner(MediaOwner::Local) && disk_.sync() ? Stop::Done : Stop::Failed;
}

uint32_t UsbMassStorage::state() const {
    const uint32_t result = active_ ? gd32::usb::device.state() : 0;
    boot_diagnostics.usbState = result;
    return result;
}
} // namespace openosc
#endif
