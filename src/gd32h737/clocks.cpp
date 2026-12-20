// The GD32H737 build's ClockControl and the HAL_RCC frequency queries the shared STM32 HAL drivers call.
// Direct RCU / PMU register access (GD32H73x_75x user manual, chapters 5 and 6; GD32H737xx datasheet
// tables 4-5, 4-6 and 4-26 to 4-28). The STM32 RCC macros of the exported HAL header are not used: the
// RCU shares the RCC's address and nothing else.
#if defined(OPENOSC_GD32H737) && OPENOSC_GD32H737
#include "openosc/platform/board.hpp"
#include "openosc/platform/clocks.hpp"
#include "openosc/gd32h737/clocks.hpp"

namespace openosc {
namespace {
using Register = volatile uint32_t;
constexpr uintptr_t RcuBase = 0x58024400u, PmuBase = 0x58005800u;
Register &rcu(uint32_t offset) { return *reinterpret_cast<Register *>(RcuBase + offset); }
Register &pmu(uint32_t offset) { return *reinterpret_cast<Register *>(PmuBase + offset); }
uint32_t field(uint32_t value, unsigned shift, unsigned width) { return value >> shift & ((1u << width) - 1u); }
uint32_t place(uint32_t value, unsigned shift, unsigned width) { return (value & ((1u << width) - 1u)) << shift; }
uint32_t mask(unsigned shift, unsigned width) { return ((1u << width) - 1u) << shift; }

namespace Rcu {
constexpr uint32_t Ctl = 0x00, Pll0 = 0x04, Cfg0 = 0x08, Apb4En = 0x4C, BdCtl = 0x70, PllAddCtl = 0x80, Pll1 = 0x84,
                   Pll2 = 0x88, Cfg1 = 0x8C, PllAll = 0x98, Pll0Fra = 0x9C, AddCtl0 = 0xC0, AddCtl1 = 0xC4,
                   UsbClkCtl = 0xD4, PllUsbCfg = 0xD8, Cfg5 = 0xF0;
constexpr uint32_t PllRegister[3] = {Pll0, Pll1, Pll2}, PllFraction[3] = {Pll0Fra, Pll0Fra + 4, Pll0Fra + 8};
// RCU_CTL
constexpr uint32_t HxtalEn = 1u << 16, HxtalStable = 1u << 17, HxtalBypass = 1u << 18, Irc64mEn = 1u << 30,
                   Irc64mStable = 1u << 31;
constexpr uint32_t pllEnable(unsigned pll) { return 1u << (24 + 2 * pll); }
constexpr uint32_t pllStable(unsigned pll) { return 1u << (25 + 2 * pll); }
// RCU_PLLADDCTL: Q dividers at 8 x pll, the outputs' enables at 23 + 3 x pll (Q, R, P).
constexpr unsigned qShift(unsigned pll) { return 8 * pll; }
constexpr uint32_t qOn(unsigned pll) { return 1u << (23 + 3 * pll); }
constexpr uint32_t rOn(unsigned pll) { return 1u << (24 + 3 * pll); }
constexpr uint32_t pOn(unsigned pll) { return 1u << (25 + 3 * pll); }
constexpr uint32_t outputsOf(unsigned pll) { return qOn(pll) | rOn(pll) | pOn(pll); }
// RCU_PLLx: PSC 0-5 (the divider itself), N 6-14 (N - 1), P 16-22 and R 24-30 (divider - 1).
constexpr uint32_t PllStabilitySource = 1u << 31, FractionOn = 1u << 15;
// RCU_PLLALL: each PLL's input range (bits 4 x pll) and narrow VCO (4 x pll + 2), the common source at 16.
constexpr unsigned PllSourceShift = 16;
constexpr uint32_t SourceIrc64mDiv = 0, SourceLpirc4m = 1, SourceHxtal = 2, Range4To8MHz = 2;
// RCU_CFG0
constexpr unsigned ScsShift = 0, ScssShift = 2, AhbShift = 4, Apb1Shift = 10, Apb2Shift = 13, Apb4Shift = 24,
                   Apb3Shift = 27;
constexpr uint32_t ScsIrc64mDiv = 0, ScsHxtal = 1, ScsLpirc4m = 2, ScsPll0P = 3;
constexpr uint32_t ApbHalf = 4; // APBxPSC 0b100: CK_AHB / 2.
// RCU_CFG1
constexpr unsigned Usart0Shift = 0, PerShift = 14, Pll2RDivShift = 16, Usart1Shift = 18, Usart2Shift = 20,
                   Usart5Shift = 22;
constexpr uint32_t TimerSel = 1u << 24;
// RCU_ADDCTL0 / RCU_ADDCTL1
constexpr uint32_t Ck48mIrc48m = 1u << 0, Pll48mPll2P = 1u << 1, Irc48mEn = 1u << 16, Irc48mStable = 1u << 17;
constexpr uint32_t Lpirc4mStable = 1u << 1, UsbPll0En = 1u << 28, UsbPll0Stable = 1u << 29;
constexpr unsigned Irc64mDivShift = 16;
// RCU_USBCLKCTL (USBHS0) and RCU_PLLUSBCFG (PLLUSBHS0)
constexpr uint32_t Usbhs0Sel60M = 1u << 1, UsbPll0Irc48m = 1u << 3, Usbhs0SoftwareSelect = 1u << 4;
constexpr unsigned Usbhs048mShift = 5, Usbhs0PscShift = 16, UsbPredvShift = 0, UsbDvShift = 4, UsbMfShift = 8;
constexpr uint32_t Usb48mFromUsbPll = 1;
// RCU_CFG5, RCU_BDCTL, RCU_APB4EN
constexpr unsigned Spi3Shift = 12;
constexpr uint32_t LxtalStable = 1u << 1, PmuEn = 1u << 4;
} // namespace Rcu
namespace Pmu {
constexpr uint32_t Ctl2 = 0x10, Ctl3 = 0x14;
// PMU_CTL2 supply: BYPASS, LDOEN, DVSEN, DVSCFG and DVSVC. The board feeds VCORE from the internal LDO
// (the two 2.2 uF VCORE capacitors of the STM32H7B0's VCAP pins): PMU_LDO_SUPPLY.
constexpr uint32_t Bypass = 1u << 0, LdoEn = 1u << 1, SupplyMask = 0x3Fu, CoreReady = 1u << 16; // CTL3 VOVRF.
} // namespace Pmu

constexpr uint32_t Irc64m = 64000000u, Irc48m = 48000000u, Lpirc4m = 4000000u, Lxtal = 32768u, Hxtal = HSE_VALUE;
// Datasheet table 4-5 (VDD 2.3 to 3.6 V) and the user manual's PLL limits.
constexpr uint32_t SysMaximum = 600000000u, AhbMaximum = 300000000u, Apb1Maximum = 150000000u,
                   Apb2Maximum = 300000000u;
constexpr uint64_t VcoMinimum = 192000000u, VcoMaximum = 836000000u; // Wide VCO (PLLxVCOSEL 0), 2-16 MHz in.
constexpr uint32_t ReferenceDivider = 5, Reference = Hxtal / ReferenceDivider;
static_assert(Hxtal == 25000000u, "ZT703S/ZT706S: 25 MHz crystal (HSE_VALUE)");
static_assert(Hxtal % ReferenceDivider == 0 && Reference >= 4000000u && Reference <= 8000000u, "PLL reference in PLLxRNG 4-8 MHz");

// A profile's PLL0: CK_PLL0P = Reference x N / P with the VCO as high as the wide range allows (least jitter,
// datasheet table 4-26). The shared run modes time the ADC clock (TIM1) and its reads (TIM3) at the core
// clock, so CK_AHB must equal CK_SYS: a core above AhbMaximum has no valid profile here (360 MHz would leave
// the timers at 180 MHz), and selectPerformance refuses it. All APB buses run at CK_AHB / 2 as on the
// STM32H7B0 (TIMERSEL 0: the timers then run at CK_AHB).
struct Pll0Plan {
    uint32_t n = 0, p = 0;
    constexpr bool valid() const { return n != 0; }
};
constexpr Pll0Plan pll0Plan(uint32_t hz) {
    if (!hz || hz > AhbMaximum || hz > SysMaximum) return {};
    for (uint32_t p = 128; p >= 1; --p) {
        const uint64_t vco = uint64_t(hz) * p;
        if (vco > VcoMaximum || vco < VcoMinimum || vco % Reference) continue;
        const uint64_t n = vco / Reference;
        if (n >= 9 && n <= 512) return {uint32_t(n), p};
    }
    return {};
}
static_assert(AhbMaximum / 2 <= Apb1Maximum && AhbMaximum / 2 <= Apb2Maximum, "APB at CK_AHB / 2 within limits");
static_assert(pll0Plan(RunModes[0].coreHz).valid(), "The default profile must run on the GD32H737");
static_assert(pll0Plan(200000000u).n == 160 && pll0Plan(200000000u).p == 4, "200 MHz: 800 MHz VCO / 4");
static_assert(pll0Plan(280000000u).n == 112 && pll0Plan(280000000u).p == 2, "280 MHz: 560 MHz VCO / 2");
static_assert(!pll0Plan(360000000u).valid(), "360 MHz exceeds CK_AHB 300 MHz with the timers at the core clock");

// PLL2 for the TLI pixel clock (the STM32 build's LCD 20 MHz): 5 MHz x 96 = 480 MHz, R / 12 = 40 MHz,
// PLL2RDIV / 2 = 20 MHz. Its Q (480 / 10 = 48 MHz) is set but not enabled.
constexpr uint32_t Pll2N = 96, Pll2P = 10, Pll2Q = 10, Pll2R = 12, Pll2RDivCode = 0; // PLL2RDIV 00: / 2.
constexpr uint64_t Pll2Vco = uint64_t(Reference) * Pll2N;
static_assert(Pll2Vco >= VcoMinimum && Pll2Vco <= VcoMaximum, "PLL2 wide VCO range");
static_assert(Pll2Vco % (Pll2R * 2) == 0 && Pll2Vco / Pll2R / 2 == 20000000u, "TLI pixel clock 20 MHz");
// PLLUSBHS0 for USBHS0's 48 MHz: HXTAL / 5 = 5 MHz (its input 4-30 MHz) x 96 = 480 MHz (its only VCO,
// datasheet table 4-28; also the embedded PHY's 60 MHz source), USBHS0DV / 10 (code 4) = 48 MHz.
constexpr uint32_t UsbPredv = 5, UsbMf = 96, UsbDvCode = 4;
constexpr uint32_t UsbPllInput = Hxtal / UsbPredv, UsbPllOutput = UsbPllInput * UsbMf;
static_assert(Hxtal % UsbPredv == 0 && UsbPllInput >= 4000000u && UsbPllInput <= 30000000u, "PLLUSBHS0 input range");
static_assert(UsbMf >= 16 && UsbMf <= 127 && UsbPllOutput == 480000000u, "PLLUSBHS0 runs at 480 MHz");
static_assert(UsbPllOutput / (2 * (UsbDvCode + 1)) == 48000000u, "USBHS0 needs exactly 48 MHz");

uint32_t irc64mDiv() {
    return rcu(Rcu::Ctl) & Rcu::Irc64mStable ? Irc64m >> field(rcu(Rcu::AddCtl1), Rcu::Irc64mDivShift, 2) : 0;
}
uint32_t lpirc4m() { return rcu(Rcu::AddCtl1) & Rcu::Lpirc4mStable ? Lpirc4m : 0; }
uint32_t hxtal() { return rcu(Rcu::Ctl) & Rcu::HxtalStable ? Hxtal : 0; }
uint32_t irc48m() { return rcu(Rcu::AddCtl0) & Rcu::Irc48mStable ? Irc48m : 0; }
uint32_t lxtal() { return rcu(Rcu::BdCtl) & Rcu::LxtalStable ? Lxtal : 0; }
uint32_t pllSource() {
    switch (field(rcu(Rcu::PllAll), Rcu::PllSourceShift, 2)) {
    case Rcu::SourceIrc64mDiv: return irc64mDiv();
    case Rcu::SourceLpirc4m: return lpirc4m();
    case Rcu::SourceHxtal: return hxtal();
    default: return 0;
    }
}
// CK_PLLxVCO = source / PSC x (N + FRAN / 8192).
uint32_t pllVco(unsigned pll) {
    const uint32_t value = rcu(Rcu::PllRegister[pll]), fraction = rcu(Rcu::PllFraction[pll]);
    const uint32_t psc = field(value, 0, 6), n = field(value, 6, 9) + 1;
    const uint32_t fran = fraction & Rcu::FractionOn ? field(fraction, 0, 13) : 0;
    if (!psc || n < 9) return 0;
    return uint32_t(uint64_t(pllSource()) * (uint64_t(n) * 8192u + fran) / (uint64_t(psc) * 8192u));
}
uint32_t ahbDivider(uint32_t psc) { return psc < 8 ? 1u : psc < 12 ? 2u << (psc - 8) : 64u << (psc - 12); }
uint32_t apbDivider(uint32_t psc) { return psc < 4 ? 1u : 2u << (psc - 4); }
uint32_t timerClock(uint32_t ahb, uint32_t apbPsc, uint32_t apb) {
    if (rcu(Rcu::Cfg1) & Rcu::TimerSel) return apbPsc <= 5 ? ahb : 4 * apb;
    return apbPsc <= 4 ? ahb : 2 * apb;
}

// A bounded wait: the tick when it runs, a spin count when it does not (it is set up afterwards at startup).
template <class Ready> bool waitUntil(Ready ready, uint32_t ms, bool service = false) {
    const uint32_t start = HAL_GetTick();
    for (uint32_t spins = 0; !ready(); ++spins) {
        if (service) Board::service();
        if (HAL_GetTick() - start > ms || spins > ms * 400000u) return ready();
    }
    return true;
}
// SystemCoreClock and SystemD2Clock as the RCU runs, SysTick retimed to them.
void publish() {
    const auto tree = gd32h737::ClockTree::read();
    SystemCoreClock = tree.sys;
    SystemD2Clock = tree.ahb;
    HAL_InitTick(TICK_INT_PRIORITY);
}
// Every APB bus at CK_AHB / 2 with CK_AHB = CK_SYS: <= 150 MHz up to a 300 MHz core.
void busPrescalers() {
    auto &cfg0 = rcu(Rcu::Cfg0);
    const uint32_t fields = mask(Rcu::AhbShift, 4) | mask(Rcu::Apb1Shift, 3) | mask(Rcu::Apb2Shift, 3) |
                            mask(Rcu::Apb3Shift, 3) | mask(Rcu::Apb4Shift, 3);
    cfg0 = (cfg0 & ~fields) | place(Rcu::ApbHalf, Rcu::Apb1Shift, 3) | place(Rcu::ApbHalf, Rcu::Apb2Shift, 3) |
           place(Rcu::ApbHalf, Rcu::Apb3Shift, 3) | place(Rcu::ApbHalf, Rcu::Apb4Shift, 3);
    rcu(Rcu::Cfg1) &= ~Rcu::TimerSel;
}
bool selectSystemClock(uint32_t scs) {
    auto &cfg0 = rcu(Rcu::Cfg0);
    cfg0 = (cfg0 & ~mask(Rcu::ScsShift, 2)) | place(scs, Rcu::ScsShift, 2);
    return waitUntil([&] { return field(rcu(Rcu::Cfg0), Rcu::ScssShift, 2) == scs; }, 5);
}
bool irc64mOn() {
    rcu(Rcu::Ctl) |= Rcu::Irc64mEn;
    return waitUntil([] { return (rcu(Rcu::Ctl) & Rcu::Irc64mStable) != 0; }, 5);
}
bool hxtalOn(bool service) {
    auto &ctl = rcu(Rcu::Ctl);
    if ((ctl & (Rcu::HxtalEn | Rcu::HxtalStable | Rcu::HxtalBypass)) == (Rcu::HxtalEn | Rcu::HxtalStable)) return true;
    if (ctl & Rcu::HxtalBypass) { // A crystal, not a clock input: HXTALBPS only changes with HXTAL off.
        if (field(rcu(Rcu::Cfg0), Rcu::ScssShift, 2) == Rcu::ScsHxtal) return false;
        ctl &= ~Rcu::HxtalEn;
        if (!waitUntil([] { return !(rcu(Rcu::Ctl) & Rcu::HxtalStable); }, 5)) return false;
        ctl &= ~Rcu::HxtalBypass;
    }
    ctl |= Rcu::HxtalEn;
    return waitUntil([] { return (rcu(Rcu::Ctl) & Rcu::HxtalStable) != 0; }, 100, service);
}
bool pllOff(unsigned pll) {
    rcu(Rcu::Ctl) &= ~Rcu::pllEnable(pll);
    return waitUntil([pll] { return !(rcu(Rcu::Ctl) & Rcu::pllStable(pll)); }, 5);
}
bool pllOn(unsigned pll) {
    rcu(Rcu::Ctl) |= Rcu::pllEnable(pll);
    return waitUntil([pll] { return (rcu(Rcu::Ctl) & Rcu::pllStable(pll)) != 0; }, 5); // Lock <= 500 us.
}
// The PLLs' common source (HXTAL) and `pll`'s 4-8 MHz input on the wide VCO; with `pll` off. The source
// is shared: it changes only while every PLL is off.
bool pllInput(unsigned pll) {
    auto &all = rcu(Rcu::PllAll);
    if (field(all, Rcu::PllSourceShift, 2) != Rcu::SourceHxtal) {
        if (rcu(Rcu::Ctl) & (Rcu::pllEnable(0) | Rcu::pllEnable(1) | Rcu::pllEnable(2))) return false;
        all = (all & ~mask(Rcu::PllSourceShift, 2)) | place(Rcu::SourceHxtal, Rcu::PllSourceShift, 2);
    }
    all = (all & ~mask(4 * pll, 3)) | place(Rcu::Range4To8MHz, 4 * pll, 2);
    return true;
}
// `pll` (off) to Reference x n with P, Q and R dividers; only the outputs in `outputs` enabled.
void pllDividers(unsigned pll, uint32_t n, uint32_t p, uint32_t q, uint32_t r, uint32_t outputs) {
    auto &value = rcu(Rcu::PllRegister[pll]);
    value = (value & Rcu::PllStabilitySource) | place(ReferenceDivider, 0, 6) | place(n - 1, 6, 9) |
            place(p - 1, 16, 7) | place(r - 1, 24, 7);
    rcu(Rcu::PllFraction[pll]) = 0; // Integer N.
    auto &add = rcu(Rcu::PllAddCtl);
    add = (add & ~(mask(Rcu::qShift(pll), 7) | Rcu::outputsOf(pll))) | place(q - 1, Rcu::qShift(pll), 7) | outputs;
}
bool pll0Running(const Pll0Plan &plan) {
    const uint32_t value = rcu(Rcu::Pll0);
    return (rcu(Rcu::Ctl) & Rcu::pllStable(0)) && (rcu(Rcu::PllAddCtl) & Rcu::pOn(0)) &&
           field(rcu(Rcu::PllAll), Rcu::PllSourceShift, 2) == Rcu::SourceHxtal && field(value, 0, 6) == ReferenceDivider &&
           field(value, 6, 9) + 1 == plan.n && field(value, 16, 7) + 1 == plan.p && !(rcu(Rcu::Pll0Fra) & Rcu::FractionOn);
}
bool supplyFromLdo() {
    rcu(Rcu::Apb4En) |= Rcu::PmuEn;
    if (!(rcu(Rcu::Apb4En) & Rcu::PmuEn)) return false; // Read back: the PMU clock is on before its registers.
    auto &ctl2 = pmu(Pmu::Ctl2);
    if ((ctl2 & Pmu::SupplyMask) != Pmu::LdoEn) ctl2 = (ctl2 & ~Pmu::SupplyMask) | Pmu::LdoEn;
    // LDOVS stays at its reset 0.9 V: GigaDevice's own 600 MHz setup runs there, the profiles here at most 300 MHz.
    return waitUntil([] { return (pmu(Pmu::Ctl3) & Pmu::CoreReady) != 0; }, 100, true);
}
// Peripheral kernel clocks the shared drivers assume: every USART on its APB, SPI3 (STM32 SPI4) on APB2,
// CK_PER on IRC64MDIV, CK_48M (TRNG) on IRC48M.
void kernelClocks() {
    auto &cfg1 = rcu(Rcu::Cfg1);
    cfg1 &= ~(mask(Rcu::Usart0Shift, 2) | mask(Rcu::Usart1Shift, 2) | mask(Rcu::Usart2Shift, 2) |
              mask(Rcu::Usart5Shift, 2) | mask(Rcu::PerShift, 2) | Rcu::TimerSel);
    rcu(Rcu::Cfg5) &= ~mask(Rcu::Spi3Shift, 3);
    rcu(Rcu::AddCtl0) |= Rcu::Ck48mIrc48m;
}
} // namespace

namespace gd32h737 {
ClockTree ClockTree::read() {
    ClockTree t;
    const uint32_t cfg0 = rcu(Rcu::Cfg0);
    switch (field(cfg0, Rcu::ScssShift, 2)) {
    case Rcu::ScsIrc64mDiv: t.sys = irc64mDiv(); break;
    case Rcu::ScsHxtal: t.sys = hxtal(); break;
    case Rcu::ScsLpirc4m: t.sys = lpirc4m(); break;
    default: t.sys = Clocks::pllOutput(0, 'P'); break;
    }
    t.ahb = t.sys / ahbDivider(field(cfg0, Rcu::AhbShift, 4));
    const uint32_t p1 = field(cfg0, Rcu::Apb1Shift, 3), p2 = field(cfg0, Rcu::Apb2Shift, 3);
    t.apb1 = t.ahb / apbDivider(p1);
    t.apb2 = t.ahb / apbDivider(p2);
    t.apb3 = t.ahb / apbDivider(field(cfg0, Rcu::Apb3Shift, 3));
    t.apb4 = t.ahb / apbDivider(field(cfg0, Rcu::Apb4Shift, 3));
    t.timerApb1 = timerClock(t.ahb, p1, t.apb1);
    t.timerApb2 = timerClock(t.ahb, p2, t.apb2);
    return t;
}
uint32_t Clocks::pllOutput(unsigned pll, char output) {
    if (pll > 2 || !(rcu(Rcu::Ctl) & Rcu::pllStable(pll))) return 0;
    const uint32_t value = rcu(Rcu::PllRegister[pll]), add = rcu(Rcu::PllAddCtl);
    uint32_t divider;
    switch (output) {
    case 'P': if (!(add & Rcu::pOn(pll))) return 0; divider = field(value, 16, 7) + 1; break;
    case 'Q': if (!(add & Rcu::qOn(pll))) return 0; divider = field(add, Rcu::qShift(pll), 7) + 1; break;
    case 'R': if (!(add & Rcu::rOn(pll))) return 0; divider = field(value, 24, 7) + 1; break;
    default: return 0;
    }
    return pllVco(pll) / divider;
}
uint32_t Clocks::tli() { return pllOutput(2, 'R') / (2u << field(rcu(Rcu::Cfg1), Rcu::Pll2RDivShift, 2)); }
uint32_t Clocks::usbhs0() {
    const uint32_t control = rcu(Rcu::UsbClkCtl);
    switch (field(control, Rcu::Usbhs048mShift, 2)) {
    case 0: return pllOutput(0, 'R');
    case 1: {
        if (!(rcu(Rcu::AddCtl1) & Rcu::UsbPll0Stable)) return 0;
        const uint32_t config = rcu(Rcu::PllUsbCfg), predv = field(config, Rcu::UsbPredvShift, 4);
        const uint32_t mf = field(config, Rcu::UsbMfShift, 7), dv = 2 * (field(config, Rcu::UsbDvShift, 3) + 1);
        const uint32_t input = control & Rcu::UsbPll0Irc48m ? irc48m() : hxtal();
        return predv && mf >= 16 ? uint32_t(uint64_t(input) / predv * mf / dv) : 0;
    }
    case 2: return pllOutput(1, 'Q') / (field(control, Rcu::Usbhs0PscShift, 3) + 1);
    default: return irc48m();
    }
}
bool Clocks::usbhs0On48MHz() {
    const uint32_t control = rcu(Rcu::UsbClkCtl);
    return (control & Rcu::Usbhs0SoftwareSelect) && !(control & Rcu::Usbhs0Sel60M) && usbhs0() == 48000000u;
}
uint32_t Clocks::spi3() {
    switch (field(rcu(Rcu::Cfg5), Rcu::Spi3Shift, 3)) {
    case 0: return ClockTree::read().apb2;
    case 1: return pllOutput(1, 'Q');
    case 2: return pllOutput(2, 'Q');
    case 3: return irc64mDiv();
    case 4: return lpirc4m();
    case 5: return hxtal();
    default: return 0;
    }
}
uint32_t Clocks::usart(unsigned index) {
    const auto tree = ClockTree::read();
    unsigned shift;
    switch (index) {
    case 0: shift = Rcu::Usart0Shift; break;
    case 1: shift = Rcu::Usart1Shift; break;
    case 2: shift = Rcu::Usart2Shift; break;
    case 5: shift = Rcu::Usart5Shift; break;
    case 3: case 4: case 6: case 7: return tree.apb1; // UART3/4/6/7: APB1, no selection.
    default: return 0;
    }
    switch (field(rcu(Rcu::Cfg1), shift, 2)) {
    case 0: return index == 0 || index == 5 ? tree.apb2 : tree.apb1;
    case 1: return tree.ahb;
    case 2: return lxtal();
    default: return irc64mDiv();
    }
}
uint32_t Clocks::clock48() {
    const uint32_t control = rcu(Rcu::AddCtl0);
    if (control & Rcu::Ck48mIrc48m) return irc48m();
    return control & Rcu::Pll48mPll2P ? pllOutput(2, 'P') : pllOutput(0, 'Q');
}
} // namespace gd32h737

bool ClockControl::configure(bool keepBootDisplay) {
    if (!supplyFromLdo()) return false;
    if (!irc64mOn()) return false;
    // CK_IRC64MDIV at 64 MHz (CK_PER, the fallback): off CK_SYS while it changes.
    if (field(rcu(Rcu::Cfg0), Rcu::ScssShift, 2) != Rcu::ScsIrc64mDiv)
        rcu(Rcu::AddCtl1) &= ~mask(Rcu::Irc64mDivShift, 2);
    if (!hxtalOn(true)) return false;
    rcu(Rcu::AddCtl0) |= Rcu::Irc48mEn;
    if (!waitUntil([] { return (rcu(Rcu::AddCtl0) & Rcu::Irc48mStable) != 0; }, 10, true)) return false;
    kernelClocks();
    if (!selectPerformance(0)) return false;
    const auto tree = gd32h737::ClockTree::read();
    using gd32h737::Clocks;
    if (Clocks::spi3() != tree.apb2 || Clocks::usart(2) != tree.apb1 ||
        Clocks::usart(5) != tree.apb2 || Clocks::clock48() != 48000000u) return false;
#ifdef OPENOSC_APPLICATION
    // Recovery has already configured PLL2 if it handed us a live logo.
    if (!keepBootDisplay && !configureDisplayClock()) return false;
#else
    (void)keepBootDisplay;
#endif
    return true;
}
bool ClockControl::configureDisplayClock() {
    if (!hxtalOn(false)) return false;
    // TLI: PLL2R / PLL2RDIV. A PLL2 already running this plan (Recovery's live logo) is kept as it is.
    const uint32_t value = rcu(Rcu::Pll2);
    const bool pll2Ready = (rcu(Rcu::Ctl) & Rcu::pllStable(2)) && (rcu(Rcu::PllAddCtl) & Rcu::rOn(2)) &&
                           field(rcu(Rcu::PllAll), Rcu::PllSourceShift, 2) == Rcu::SourceHxtal &&
                           field(value, 0, 6) == ReferenceDivider && field(value, 6, 9) + 1 == Pll2N &&
                           field(value, 24, 7) + 1 == Pll2R && field(rcu(Rcu::Cfg1), Rcu::Pll2RDivShift, 2) == Pll2RDivCode &&
                           !(rcu(Rcu::PllFraction[2]) & Rcu::FractionOn);
    if (!pll2Ready) {
        if (!pllOff(2) || !pllInput(2)) return false;
        pllDividers(2, Pll2N, Pll2P, Pll2Q, Pll2R, Rcu::rOn(2));
        auto &cfg1 = rcu(Rcu::Cfg1);
        cfg1 = (cfg1 & ~mask(Rcu::Pll2RDivShift, 2)) | place(Pll2RDivCode, Rcu::Pll2RDivShift, 2);
        if (!pllOn(2)) return false;
    }
    return gd32h737::Clocks::tli() == 20000000u;
}
bool gd32h737::Clocks::configureUsb() {
    // USBHS0 48 MHz from PLLUSBHS0 (HXTAL), selected by software (USBHS0SWEN, USBHS0SEL 48M).
    const uint32_t usbConfig = place(UsbPredv, Rcu::UsbPredvShift, 4) | place(UsbDvCode, Rcu::UsbDvShift, 3) |
                               place(UsbMf, Rcu::UsbMfShift, 7);
    const uint32_t usbFields = mask(Rcu::UsbPredvShift, 4) | mask(Rcu::UsbDvShift, 3) | mask(Rcu::UsbMfShift, 7);
    auto &addCtl1 = rcu(Rcu::AddCtl1);
    auto &usbClock = rcu(Rcu::UsbClkCtl);
    const bool usbReady = (addCtl1 & Rcu::UsbPll0Stable) && !(usbClock & Rcu::UsbPll0Irc48m) &&
                          (rcu(Rcu::PllUsbCfg) & usbFields) == usbConfig;
    if (!usbReady) {
        addCtl1 &= ~Rcu::UsbPll0En;
        if (!waitUntil([] { return !(rcu(Rcu::AddCtl1) & Rcu::UsbPll0Stable); }, 5)) return false;
        usbClock &= ~Rcu::UsbPll0Irc48m;
        auto &config = rcu(Rcu::PllUsbCfg);
        config = (config & ~usbFields) | usbConfig;
        addCtl1 |= Rcu::UsbPll0En;
        if (!waitUntil([] { return (rcu(Rcu::AddCtl1) & Rcu::UsbPll0Stable) != 0; }, 5)) return false; // <= 150 us.
    }
    usbClock = (usbClock & ~(mask(Rcu::Usbhs048mShift, 2) | Rcu::Usbhs0Sel60M)) |
               place(Rcu::Usb48mFromUsbPll, Rcu::Usbhs048mShift, 2) | Rcu::Usbhs0SoftwareSelect;
    return usbhs0On48MHz();
}
uint32_t ClockControl::activeMode() {
    if (field(rcu(Rcu::Cfg0), Rcu::ScssShift, 2) != Rcu::ScsPll0P) return RunModeCount;
    const auto tree = gd32h737::ClockTree::read();
    // A profile's timers run at its core clock (RunMode: TIM1 and TIM3 at coreHz).
    if (tree.ahb != tree.sys || tree.timerApb1 != tree.sys || tree.timerApb2 != tree.sys) return RunModeCount;
    for (uint32_t mode = 0; mode < RunModeCount; ++mode)
        if (RunModes[mode].coreHz == tree.sys) return mode;
    return RunModeCount;
}
// PLL0 retimed through CK_IRC64MDIV. RunMode::flashLatency has no counterpart: the GD32H7 FMC inserts its
// own wait states (no latency field; GigaDevice's 600 MHz setup sets none). TCM needs a wait state above
// 350 MHz (datasheet table 4-6, SYSCFG_SRAMCFG1): no profile here exceeds 300 MHz. USBHS0 (PLLUSBHS0),
// the TLI (PLL2), CK_PER and CK_48M do not depend on PLL0.
bool ClockControl::selectPerformance(uint32_t mode) {
    if (mode >= RunModeCount) return false;
    const Pll0Plan plan = pll0Plan(RunModes[mode].coreHz);
    if (!plan.valid()) return false; // Above CK_AHB's 300 MHz: not offered on this MCU, nothing changes.
    if (field(rcu(Rcu::Cfg0), Rcu::ScssShift, 2) == Rcu::ScsPll0P && pll0Running(plan) && activeMode() == mode) {
        if (SystemCoreClock != RunModes[mode].coreHz) publish();
        return true;
    }
    ++changes_; // Whatever follows (the target, CK_IRC64MDIV after a failure): activeMode() is read again.
    // CK_IRC64MDIV first, under the prescalers in force; the profile's prescalers then hold there too.
    bool ok = irc64mOn() && selectSystemClock(Rcu::ScsIrc64mDiv);
    if (ok) {
        busPrescalers();
        ok = hxtalOn(false) && pllOff(0) && pllInput(0);
    }
    if (ok) {
        pllDividers(0, plan.n, plan.p, 2, 2, Rcu::pOn(0));
        ok = pllOn(0) && selectSystemClock(Rcu::ScsPll0P);
    }
    publish();
    return ok && SystemCoreClock == RunModes[mode].coreHz && activeMode() == mode;
}
} // namespace openosc

// The shared HAL drivers' clock queries (stm32h7xx_hal_rcc.c is not in this build): the RCU's actual
// frequencies. PCLK1 and PCLK2 are the APB1 and APB2 the USARTs, SPI3 and the timers sit on.
extern "C" {
uint32_t HAL_RCC_GetSysClockFreq(void) { return openosc::gd32h737::ClockTree::read().sys; }
uint32_t HAL_RCC_GetHCLKFreq(void) {
    const auto tree = openosc::gd32h737::ClockTree::read();
    SystemD2Clock = tree.ahb;
    return tree.ahb;
}
uint32_t HAL_RCC_GetPCLK1Freq(void) { return openosc::gd32h737::ClockTree::read().apb1; }
uint32_t HAL_RCC_GetPCLK2Freq(void) { return openosc::gd32h737::ClockTree::read().apb2; }
}
#endif
