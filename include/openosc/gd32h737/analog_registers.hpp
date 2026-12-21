#pragma once
// GD32H737 analog clocks and ADC registers (GD32H73x_75x User Manual, chapters 6 and 20). The DAC
// matches the STM32H7 DAC1 layout at the same base address, so only its RCU enable lives here.
#include <cstdint>

namespace openosc::gd32::analog {
inline volatile uint32_t &reg(uintptr_t address) { return *reinterpret_cast<volatile uint32_t *>(address); }

namespace rcu {
constexpr uintptr_t Base = 0x58024400;
constexpr uintptr_t Ctl = Base + 0x00;
constexpr uintptr_t Apb1En = Base + 0x40;
constexpr uintptr_t Apb2En = Base + 0x44;
constexpr uintptr_t Cfg1 = Base + 0x8C;
constexpr uintptr_t Cfg3 = Base + 0x94;
constexpr uint32_t Irc64mStable = 1U << 31;   // RCU_CTL.IRC64MSTB
constexpr uint32_t DacEnable = 1U << 29;      // RCU_APB1EN.DACEN
constexpr uint32_t Adc0Enable = 1U << 8;      // RCU_APB2EN.ADC0EN
constexpr uint32_t Adc2Enable = 1U << 10;     // RCU_APB2EN.ADC2EN
constexpr uint32_t PerSelMask = 3U << 14;     // RCU_CFG1.PERSEL: 00 = CK_IRC64MDIV
constexpr uint32_t Adc01SelMask = 3U << 26;   // RCU_CFG3.ADC01SEL
constexpr uint32_t Adc01SelPer = 2U << 26;    // CK_PER
constexpr uint32_t Adc2SelMask = 3U << 28;    // RCU_CFG3.ADC2SEL
constexpr uint32_t Adc2SelPer = 2U << 28;     // CK_PER

inline void enable(uintptr_t enableRegister, uint32_t bits) {
    reg(enableRegister) |= bits;
    const uint32_t readBack = reg(enableRegister); // Orders the enable before the first peripheral access.
    (void)readBack;
}

// CK_PER from IRC64M, as the STM32 build takes CKPER from HSI. The ADC kernel clocks follow it.
// False while IRC64M is not running: an ADC without its kernel clock never finishes a conversion.
inline bool selectPeripheralClock() {
    if (!(reg(Ctl) & Irc64mStable)) return false;
    if (reg(Cfg1) & PerSelMask) reg(Cfg1) &= ~PerSelMask;
    return true;
}
} // namespace rcu

// One ADC instance. Offsets from chapter 20.7.
class Adc {
public:
    explicit constexpr Adc(uintptr_t base) : base_(base) {}
    volatile uint32_t &stat() const { return reg(base_ + 0x00); }
    volatile uint32_t &ctl0() const { return reg(base_ + 0x04); }
    volatile uint32_t &ctl1() const { return reg(base_ + 0x08); }
    volatile uint32_t &rsq0() const { return reg(base_ + 0x24); }   // RL: sequence length - 1.
    volatile uint32_t &rsq8() const { return reg(base_ + 0x44); }   // First slot: RSMP0 and RSQ0.
    volatile uint32_t &rdata() const { return reg(base_ + 0x64); }
    volatile uint32_t &ovsampctl() const { return reg(base_ + 0x80); }
    volatile uint32_t &syncctl() const { return reg(base_ + 0x304); } // ADC0 and ADC2 only.

    static constexpr uint32_t StatEoc = 1U << 1;
    static constexpr uint32_t Ctl0Dres12Adc01 = 1U << 24; // ADC0/1: 01 = 12 bits.
    static constexpr uint32_t Ctl0Dres12Adc2 = 0;          // ADC2: 00 = 12 bits.
    static constexpr uint32_t Ctl1On = 1U << 0;
    static constexpr uint32_t Ctl1Calibrate = 1U << 2;
    static constexpr uint32_t Ctl1ResetCalibration = 1U << 3;
    static constexpr uint32_t Ctl1TemperatureSensor = 1U << 23; // ADC2 only (TSVEN1).
    static constexpr uint32_t Ctl1OffsetCalibration = 1U << 27; // ADC0/1 only (CALMOD).
    static constexpr uint32_t Ctl1SoftwareStart = 1U << 30;
    static constexpr uint32_t SyncDiv4 = 2U << 20; // ADCCK = /4, ADCSCK = 0: asynchronous kernel clock.
    static constexpr uint32_t SyncClockMask = 0xFFU << 16;

    // A single-channel routine sequence with its sample time code (cycles = code + 3.5 on ADC0/1,
    // + 2.5 on ADC2).
    void single(uint32_t channel, uint32_t sampleCode) const {
        rsq0() = 0;
        rsq8() = ((sampleCode & 0x3FFU) << 5) | (channel & 0x1FU);
    }
    // Write 0 to clear (rc_w0): only EOC is cleared, the other flags keep their state.
    void clearEndOfConversion() const { stat() = ~StatEoc; }

private:
    uintptr_t base_;
};

inline constexpr Adc Adc0{0x40012400};
inline constexpr Adc Adc2{0x40012C00};
} // namespace openosc::gd32::analog
