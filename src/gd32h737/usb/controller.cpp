#include "openosc/gd32h737/usb/controller.hpp"
#include "openosc/gd32h737/usb/clock.hpp"
#include "openosc/platform/board.hpp"
#include <algorithm>
#include <iterator>
#include <cstring>

// USBHS0 shares the register layout of the Synopsys OTG core: the CMSIS register types and the
// standard bit definitions apply. GD32-specific fields (GUSBCS PHY selection, GCCFG power and
// the device speed code) are defined here (GD32H73x_75x User Manual section 49.7).
namespace openosc::gd32::usb {
Controller controller;
namespace {
constexpr uintptr_t Base = 0x40040000U;
constexpr IRQn_Type Line = IRQn_Type(77); // USBHS0_IRQn: the slot of OTG_HS_IRQn.
constexpr uint32_t EmbeddedFsPhy = 1U << 6, EmbeddedHsPhy = 1U << 5; // USBHS_GUSBCS
constexpr uint32_t PhyPowerOn = 1U << 16;                            // USBHS_GCCFG (VDEN stays 0)
constexpr uint32_t FullSpeed = 1U;                                    // USBHS_DCFG.DS, embedded PHY
constexpr uint32_t RxFifoWords = 256, Ep0TxWords = 64;
constexpr uint32_t TxWords[Controller::Endpoints] = {Ep0TxWords, 128, 16, 128};
// GRXSTSP packet status.
constexpr uint32_t OutData = 2, SetupData = 6;

USB_OTG_GlobalTypeDef *global() { return reinterpret_cast<USB_OTG_GlobalTypeDef *>(Base); }
USB_OTG_DeviceTypeDef *device() { return reinterpret_cast<USB_OTG_DeviceTypeDef *>(Base + USB_OTG_DEVICE_BASE); }
USB_OTG_INEndpointTypeDef *in(uint8_t ep) {
    return reinterpret_cast<USB_OTG_INEndpointTypeDef *>(Base + USB_OTG_IN_ENDPOINT_BASE + ep * USB_OTG_EP_REG_SIZE);
}
USB_OTG_OUTEndpointTypeDef *out(uint8_t ep) {
    return reinterpret_cast<USB_OTG_OUTEndpointTypeDef *>(Base + USB_OTG_OUT_ENDPOINT_BASE + ep * USB_OTG_EP_REG_SIZE);
}
volatile uint32_t &fifo(uint8_t ep) { return *reinterpret_cast<volatile uint32_t *>(Base + USB_OTG_FIFO_BASE + ep * USB_OTG_FIFO_SIZE); }
volatile uint32_t &powerClock() { return *reinterpret_cast<volatile uint32_t *>(Base + USB_OTG_PCGCCTL_BASE); }

bool waitClear(volatile uint32_t &r, uint32_t bits) {
    for (uint32_t i = 0; i < 200000U; ++i)
        if (!(r & bits)) return true;
    return false;
}
bool waitSet(volatile uint32_t &r, uint32_t bits) {
    for (uint32_t i = 0; i < 200000U; ++i)
        if (r & bits) return true;
    return false;
}
} // namespace

bool Controller::initialize(ControllerEvents &events, bool interrupt, uint32_t priority) {
    shutdown();
    events_ = &events;
    interrupt_ = interrupt;
    for (auto &s : in_) s = {};
    for (auto &s : out_) s = {};
    std::fill(std::begin(stalledIn_), std::end(stalledIn_), false);
    std::fill(std::begin(stalledOut_), std::end(stalledOut_), false);
    if (!Clock::supplyReady() || !Clock::enable()) return false;
    initialized_ = true;
    auto *g = global();
    auto *d = device();
    g->GAHBCFG &= ~USB_OTG_GAHBCFG_GINT;
    g->GUSBCFG = (g->GUSBCFG & ~EmbeddedHsPhy) | EmbeddedFsPhy;
    if (!waitSet(g->GRSTCTL, USB_OTG_GRSTCTL_AHBIDL)) return false;
    g->GRSTCTL |= USB_OTG_GRSTCTL_CSRST;
    if (!waitClear(g->GRSTCTL, USB_OTG_GRSTCTL_CSRST) || !waitSet(g->GRSTCTL, USB_OTG_GRSTCTL_AHBIDL)) return false;
    // No VBUS sensing (as on the STM32 build): the B-session is overridden valid.
    g->GCCFG = PhyPowerOn;
    g->GOTGCTL |= USB_OTG_GOTGCTL_BVALOEN | USB_OTG_GOTGCTL_BVALOVAL;
    g->GUSBCFG = (g->GUSBCFG & ~(USB_OTG_GUSBCFG_FHMOD | USB_OTG_GUSBCFG_FDMOD)) | USB_OTG_GUSBCFG_FDMOD;
    Board::delay(25); // The forced mode takes effect after 25 ms (USBHS_GUSBCS.FDM).
    powerClock() = 0;
    d->DCTL |= USB_OTG_DCTL_SDIS;
    d->DCFG = (d->DCFG & ~(USB_OTG_DCFG_DSPD | USB_OTG_DCFG_PFIVL | USB_OTG_DCFG_DAD)) | FullSpeed;
    g->GRXFSIZ = RxFifoWords;
    uint32_t start = RxFifoWords;
    g->DIEPTXF0_HNPTXFSIZ = (TxWords[0] << 16) | start;
    start += TxWords[0];
    for (unsigned i = 1; i < Endpoints; ++i) {
        g->DIEPTXF[i - 1] = (TxWords[i] << 16) | start;
        start += TxWords[i];
    }
    flushTx(0x10);
    flushRx();
    d->DIEPMSK = 0;
    d->DOEPMSK = 0;
    d->DAINTMSK = 0;
    d->DAINT = 0xFFFFFFFFU;
    d->DIEPEMPMSK = 0;
    for (uint8_t ep = 0; ep < Endpoints; ++ep) {
        in(ep)->DIEPCTL = (in(ep)->DIEPCTL & USB_OTG_DIEPCTL_EPENA) ? (USB_OTG_DIEPCTL_EPDIS | USB_OTG_DIEPCTL_SNAK) : 0;
        in(ep)->DIEPTSIZ = 0;
        in(ep)->DIEPINT = 0xFFU;
        out(ep)->DOEPCTL = (out(ep)->DOEPCTL & USB_OTG_DOEPCTL_EPENA) ? (USB_OTG_DOEPCTL_EPDIS | USB_OTG_DOEPCTL_SNAK) : 0;
        out(ep)->DOEPTSIZ = 0;
        out(ep)->DOEPINT = 0xFFU;
    }
    d->DIEPMSK = USB_OTG_DIEPMSK_XFRCM;
    d->DOEPMSK = USB_OTG_DOEPMSK_XFRCM | USB_OTG_DOEPMSK_STUPM;
    g->GINTSTS = 0xBFFFFFFFU;
    g->GINTMSK = USB_OTG_GINTMSK_USBRST | USB_OTG_GINTMSK_ENUMDNEM | USB_OTG_GINTMSK_USBSUSPM |
                 USB_OTG_GINTMSK_WUIM | USB_OTG_GINTMSK_IEPINT | USB_OTG_GINTMSK_OEPINT | USB_OTG_GINTMSK_RXFLVLM;
    g->GAHBCFG |= USB_OTG_GAHBCFG_GINT;
    NVIC_ClearPendingIRQ(Line);
    if (interrupt) {
        NVIC_SetPriority(Line, NVIC_EncodePriority(NVIC_GetPriorityGrouping(), priority, 0));
        NVIC_EnableIRQ(Line);
    } else {
        NVIC_DisableIRQ(Line);
    }
    return true;
}

void Controller::connect(bool on) {
    if (!initialized_) return;
    if (on) device()->DCTL &= ~USB_OTG_DCTL_SDIS;
    else device()->DCTL |= USB_OTG_DCTL_SDIS;
}

void Controller::shutdown() {
    // Registers only: also for a core this image never set up (an earlier image's, at boot). The
    // AHB reset clears GCCFG.PWRON and DCTL, so the PHY and its D+ pull-up go off with it.
    Clock::disable();
    NVIC_DisableIRQ(Line);
    NVIC_ClearPendingIRQ(Line); // Anything raised before the reset.
    initialized_ = false;
}

void Controller::flushTx(uint32_t number) {
    auto *g = global();
    g->GRSTCTL = USB_OTG_GRSTCTL_TXFFLSH | (number << USB_OTG_GRSTCTL_TXFNUM_Pos);
    waitClear(g->GRSTCTL, USB_OTG_GRSTCTL_TXFFLSH);
}
void Controller::flushRx() {
    auto *g = global();
    g->GRSTCTL = USB_OTG_GRSTCTL_RXFFLSH;
    waitClear(g->GRSTCTL, USB_OTG_GRSTCTL_RXFFLSH);
}

void Controller::armSetup() {
    out(0)->DOEPTSIZ = (3U << USB_OTG_DOEPTSIZ_STUPCNT_Pos) | (1U << USB_OTG_DOEPTSIZ_PKTCNT_Pos) | 24U;
}

bool Controller::open(uint8_t ep, EndpointType type, uint16_t packet) {
    const uint8_t n = ep & 0x7F;
    if (!initialized_ || !n || n >= Endpoints) return false;
    const uint32_t control = (packet & USB_OTG_DIEPCTL_MPSIZ) | (uint32_t(type) << USB_OTG_DIEPCTL_EPTYP_Pos) |
                             USB_OTG_DIEPCTL_SD0PID_SEVNFRM | USB_OTG_DIEPCTL_USBAEP;
    if (ep & 0x80) {
        in_[n] = {nullptr, 0, packet};
        stalledIn_[n] = false;
        in(n)->DIEPCTL = control | (uint32_t(n) << USB_OTG_DIEPCTL_TXFNUM_Pos) | USB_OTG_DIEPCTL_SNAK;
        device()->DAINTMSK |= 1U << n;
    } else {
        out_[n] = {nullptr, 0, 0, packet};
        stalledOut_[n] = false;
        out(n)->DOEPCTL = control | USB_OTG_DOEPCTL_SNAK;
        device()->DAINTMSK |= 1U << (16 + n);
    }
    return true;
}

void Controller::close(uint8_t ep) {
    const uint8_t n = ep & 0x7F;
    if (!initialized_ || !n || n >= Endpoints) return;
    if (ep & 0x80) {
        // No wait for EPDISD: this also runs in the interrupt (bus reset, deconfiguration).
        auto *e = in(n);
        if (e->DIEPCTL & USB_OTG_DIEPCTL_EPENA) e->DIEPCTL |= USB_OTG_DIEPCTL_SNAK | USB_OTG_DIEPCTL_EPDIS;
        e->DIEPCTL &= ~(USB_OTG_DIEPCTL_USBAEP | USB_OTG_DIEPCTL_MPSIZ | USB_OTG_DIEPCTL_TXFNUM | USB_OTG_DIEPCTL_EPTYP);
        e->DIEPINT = 0xFFU;
        device()->DAINTMSK &= ~(1U << n);
        device()->DIEPEMPMSK &= ~(1U << n);
        flushTx(n);
        in_[n].remaining = 0;
    } else {
        auto *e = out(n);
        e->DOEPCTL = e->DOEPCTL & USB_OTG_DOEPCTL_EPENA ? USB_OTG_DOEPCTL_SNAK | USB_OTG_DOEPCTL_EPDIS : 0;
        e->DOEPCTL &= ~USB_OTG_DOEPCTL_USBAEP;
        e->DOEPINT = 0xFFU;
        device()->DAINTMSK &= ~(1U << (16 + n));
        out_[n].data = nullptr;
    }
}

void Controller::stall(uint8_t ep) {
    const uint8_t n = ep & 0x7F;
    if (!initialized_ || n >= Endpoints) return;
    if (ep & 0x80) {
        if (!(in(n)->DIEPCTL & USB_OTG_DIEPCTL_EPENA) && n) in(n)->DIEPCTL &= ~USB_OTG_DIEPCTL_EPDIS;
        in(n)->DIEPCTL |= USB_OTG_DIEPCTL_STALL;
        stalledIn_[n] = n != 0;
    } else {
        if (!(out(n)->DOEPCTL & USB_OTG_DOEPCTL_EPENA) && n) out(n)->DOEPCTL &= ~USB_OTG_DOEPCTL_EPDIS;
        out(n)->DOEPCTL |= USB_OTG_DOEPCTL_STALL;
        stalledOut_[n] = n != 0;
        if (!n) armSetup();
    }
}

void Controller::clearStall(uint8_t ep) {
    const uint8_t n = ep & 0x7F;
    if (!initialized_ || n >= Endpoints) return;
    if (ep & 0x80) {
        in(n)->DIEPCTL &= ~USB_OTG_DIEPCTL_STALL;
        if (n) in(n)->DIEPCTL |= USB_OTG_DIEPCTL_SD0PID_SEVNFRM; // DATA0 after a cleared halt.
        stalledIn_[n] = false;
    } else {
        out(n)->DOEPCTL &= ~USB_OTG_DOEPCTL_STALL;
        if (n) out(n)->DOEPCTL |= USB_OTG_DOEPCTL_SD0PID_SEVNFRM;
        stalledOut_[n] = false;
    }
}

bool Controller::stalled(uint8_t ep) const {
    const uint8_t n = ep & 0x7F;
    if (n >= Endpoints) return false;
    return ep & 0x80 ? stalledIn_[n] : stalledOut_[n];
}

bool Controller::transmit(uint8_t ep, const uint8_t *data, uint32_t size) {
    const uint8_t n = ep & 0x7F;
    if (!initialized_ || n >= Endpoints || (!n && size > ControlPacket) || size > 0x7FFFFU) return false;
    auto &s = in_[n];
    auto *e = in(n);
    if (n && (e->DIEPCTL & USB_OTG_DIEPCTL_EPENA)) return false;
    s.data = data;
    s.remaining = size;
    const uint32_t packets = size ? (size + s.packet - 1) / s.packet : 1;
    e->DIEPTSIZ = (packets << USB_OTG_DIEPTSIZ_PKTCNT_Pos) | size;
    e->DIEPCTL |= USB_OTG_DIEPCTL_CNAK | USB_OTG_DIEPCTL_EPENA;
    if (size) device()->DIEPEMPMSK |= 1U << n;
    return true;
}

bool Controller::receive(uint8_t ep, uint8_t *data, uint32_t size) {
    const uint8_t n = ep & 0x7F;
    if (!initialized_ || n >= Endpoints || (!n && size > ControlPacket)) return false;
    auto &s = out_[n];
    s.data = data;
    s.size = size;
    s.count = 0;
    const uint32_t packets = n ? std::max<uint32_t>(1, (size + s.packet - 1) / s.packet) : 1;
    auto *e = out(n);
    if (n) e->DOEPTSIZ = (packets << USB_OTG_DOEPTSIZ_PKTCNT_Pos) | (packets * s.packet);
    else e->DOEPTSIZ = (3U << USB_OTG_DOEPTSIZ_STUPCNT_Pos) | (1U << USB_OTG_DOEPTSIZ_PKTCNT_Pos) | ControlPacket;
    e->DOEPCTL |= USB_OTG_DOEPCTL_CNAK | USB_OTG_DOEPCTL_EPENA;
    return true;
}

void Controller::setAddress(uint8_t address) {
    if (!initialized_) return;
    auto *d = device();
    d->DCFG = (d->DCFG & ~USB_OTG_DCFG_DAD) | ((uint32_t(address) << USB_OTG_DCFG_DAD_Pos) & USB_OTG_DCFG_DAD);
}

uint32_t Controller::frame() const {
    return initialized_ ? (device()->DSTS & USB_OTG_DSTS_FNSOF) >> USB_OTG_DSTS_FNSOF_Pos : 0;
}
bool Controller::addressed() const { return initialized_ && (device()->DCFG & USB_OTG_DCFG_DAD); }
void Controller::globalOutNak(bool on) {
    if (initialized_) device()->DCTL |= on ? USB_OTG_DCTL_SGONAK : USB_OTG_DCTL_CGONAK;
}
bool Controller::globalOutNakEffective() const { return initialized_ && (global()->GINTSTS & USB_OTG_GINTSTS_BOUTNAKEFF); }
bool Controller::outCompletionPending(uint8_t ep) const {
    return initialized_ && ep < Endpoints && (out(ep)->DOEPINT & USB_OTG_DOEPINT_XFRC);
}
bool Controller::inBusy(uint8_t ep) const {
    return initialized_ && ep < Endpoints && (in(ep)->DIEPCTL & USB_OTG_DIEPCTL_EPENA);
}

void Controller::readPacket(uint32_t status) {
    const uint8_t n = status & USB_OTG_GRXSTSP_EPNUM;
    const uint32_t bytes = (status & USB_OTG_GRXSTSP_BCNT) >> USB_OTG_GRXSTSP_BCNT_Pos;
    const uint32_t kind = (status & USB_OTG_GRXSTSP_PKTSTS) >> USB_OTG_GRXSTSP_PKTSTS_Pos;
    uint8_t *target = nullptr;
    uint32_t room = 0;
    if (kind == SetupData) {
        target = setup_;
        room = sizeof setup_;
    } else if (kind == OutData && n < Endpoints && out_[n].data) {
        target = out_[n].data + out_[n].count;
        room = out_[n].size - out_[n].count;
    }
    for (uint32_t i = 0; i < bytes; i += 4) {
        const uint32_t word = fifo(0);
        if (i < room) std::memcpy(target + i, &word, std::min<uint32_t>(4, room - i));
    }
    if (kind == OutData && n < Endpoints) out_[n].count += std::min(bytes, room);
}

void Controller::fillFifo(uint8_t n) {
    auto &s = in_[n];
    auto *e = in(n);
    while (s.remaining) {
        const uint32_t length = std::min<uint32_t>(s.remaining, s.packet);
        const uint32_t words = (length + 3) / 4;
        if ((e->DTXFSTS & USB_OTG_DTXFSTS_INEPTFSAV) < words) return;
        for (uint32_t i = 0; i < length; i += 4) {
            uint32_t word = 0;
            std::memcpy(&word, s.data + i, std::min<uint32_t>(4, length - i));
            fifo(n) = word;
        }
        s.data += length;
        s.remaining -= length;
    }
    device()->DIEPEMPMSK &= ~(1U << n);
}

void Controller::outInterrupt() {
    auto *d = device();
    const uint32_t endpoints = (d->DAINT & d->DAINTMSK) >> 16;
    for (uint8_t n = 0; n < Endpoints; ++n) {
        if (!(endpoints & (1U << n))) continue;
        auto *e = out(n);
        const uint32_t flags = e->DOEPINT & d->DOEPMSK;
        e->DOEPINT = flags;
        if (flags & USB_OTG_DOEPINT_XFRC) {
            const uint32_t count = out_[n].count;
            out_[n].data = nullptr;
            events_->dataOut(n, count);
        }
        if (flags & USB_OTG_DOEPINT_STUP) {
            const SetupPacket packet{setup_[0], setup_[1], uint16_t(setup_[2] | setup_[3] << 8),
                                     uint16_t(setup_[4] | setup_[5] << 8), uint16_t(setup_[6] | setup_[7] << 8)};
            // A new SETUP ends the previous control transfer: an IN completion of it must not
            // complete the reply about to be queued.
            in(0)->DIEPINT = USB_OTG_DIEPINT_XFRC;
            d->DIEPEMPMSK &= ~1U;
            in_[0].remaining = 0;
            armSetup();
            events_->setup(packet);
        }
    }
}

void Controller::inInterrupt() {
    auto *d = device();
    const uint32_t endpoints = d->DAINT & d->DAINTMSK & 0xFFFFU;
    for (uint8_t n = 0; n < Endpoints; ++n) {
        if (!(endpoints & (1U << n))) continue;
        auto *e = in(n);
        const uint32_t empty = (d->DIEPEMPMSK >> n) & 1U;
        const uint32_t flags = e->DIEPINT & (d->DIEPMSK | (empty << 7));
        if (flags & USB_OTG_DIEPINT_XFRC) {
            e->DIEPINT = USB_OTG_DIEPINT_XFRC;
            d->DIEPEMPMSK &= ~(1U << n);
            in_[n].remaining = 0;
            events_->dataIn(n);
        }
        if (flags & USB_OTG_DIEPINT_TXFE) fillFifo(n);
    }
}

void Controller::busReset() {
    auto *d = device();
    d->DCTL &= ~USB_OTG_DCTL_RWUSIG;
    flushTx(0x10);
    for (uint8_t n = 0; n < Endpoints; ++n) {
        in(n)->DIEPINT = 0xFFU;
        in(n)->DIEPCTL &= ~USB_OTG_DIEPCTL_STALL;
        out(n)->DOEPINT = 0xFFU;
        out(n)->DOEPCTL = (out(n)->DOEPCTL & ~USB_OTG_DOEPCTL_STALL) | USB_OTG_DOEPCTL_SNAK;
        in_[n].remaining = 0;
        out_[n].data = nullptr;
        stalledIn_[n] = stalledOut_[n] = false;
    }
    d->DAINT = 0xFFFFFFFFU;
    d->DAINTMSK = 0x00010001U;
    d->DIEPEMPMSK = 0;
    d->DCFG &= ~USB_OTG_DCFG_DAD;
    armSetup();
    events_->busReset();
}

void Controller::service() {
    if (!initialized_ || !events_) return;
    auto *g = global();
    const uint32_t pending = g->GINTSTS & g->GINTMSK;
    if (!pending) return;
    if (pending & USB_OTG_GINTSTS_RXFLVL) {
        g->GINTMSK &= ~USB_OTG_GINTMSK_RXFLVLM;
        while (g->GINTSTS & USB_OTG_GINTSTS_RXFLVL) readPacket(g->GRXSTSP);
        g->GINTMSK |= USB_OTG_GINTMSK_RXFLVLM;
    }
    // OUT before IN: a SETUP retires the previous control transfer's IN completion first.
    if (pending & USB_OTG_GINTSTS_OEPINT) outInterrupt();
    if (pending & USB_OTG_GINTSTS_IEPINT) inInterrupt();
    if (pending & USB_OTG_GINTSTS_USBRST) {
        g->GINTSTS = USB_OTG_GINTSTS_USBRST;
        busReset();
    }
    if (pending & USB_OTG_GINTSTS_ENUMDNE) {
        g->GINTSTS = USB_OTG_GINTSTS_ENUMDNE;
        in(0)->DIEPCTL &= ~USB_OTG_DIEPCTL_MPSIZ; // 64 bytes.
        g->GUSBCFG = (g->GUSBCFG & ~USB_OTG_GUSBCFG_TRDT) | (6U << USB_OTG_GUSBCFG_TRDT_Pos);
        device()->DCTL |= USB_OTG_DCTL_CGINAK;
    }
    if (pending & USB_OTG_GINTSTS_USBSUSP) {
        g->GINTSTS = USB_OTG_GINTSTS_USBSUSP;
        events_->suspend();
    }
    if (pending & USB_OTG_GINTSTS_WKUINT) {
        g->GINTSTS = USB_OTG_GINTSTS_WKUINT;
        device()->DCTL &= ~USB_OTG_DCTL_RWUSIG;
        events_->resume();
    }
    if (pending & USB_OTG_GINTSTS_MMIS) g->GINTSTS = USB_OTG_GINTSTS_MMIS;
}
} // namespace openosc::gd32::usb
