#ifdef OPENOSC_APPLICATION
#include "openosc/platform/battery_monitor.hpp"
#include "openosc/board/current.hpp"
#include "openosc/gd32h737/analog_registers.hpp"

namespace openosc {
namespace {
namespace analog = gd32::analog;
constexpr uint32_t ChargeMask = board::Current::ChargeStatus.mask();
constexpr uint32_t ExternalMask = GPIO_PIN_9; // PC9: the factory external-power status (not proven VBUS).
constexpr uint32_t BatteryChannel = 4;        // PC4 = ADC01_IN4.
constexpr uint32_t SampleCode = 384;          // 387.5 ADC clocks, as the STM32 build samples PC4.
constexpr uint32_t CalibrationTimeoutMs = 5;
const analog::Adc &adc = analog::Adc0;

bool waitCleared(uint32_t bit) {
    const uint32_t start = HAL_GetTick();
    while (adc.ctl1() & bit)
        if (HAL_GetTick() - start > CalibrationTimeoutMs) return false;
    return true;
}
} // namespace
static_assert(board::Current::ChargeStatus.port == board::Port::C);
bool BatteryMonitor::initialize() {
    GPIO_InitTypeDef gpio{}; // GPIOC is clocked by Board::initialize.
    gpio.Pin=ExternalMask|ChargeMask; gpio.Mode=GPIO_MODE_INPUT; gpio.Pull=GPIO_NOPULL;
    HAL_GPIO_Init(GPIOC,&gpio); // Status lines always remain inputs.
    // ADC0 kernel clock: CK_PER (IRC64M) / 4 = 16 MHz, the STM32 build's HSI / 4.
    if (!analog::rcu::selectPeripheralClock()) return false;
    adc.ctl1() = 0; // The clock source and prescaler change only with the ADC off.
    auto &cfg3 = analog::reg(analog::rcu::Cfg3);
    cfg3 = (cfg3 & ~analog::rcu::Adc01SelMask) | analog::rcu::Adc01SelPer;
    analog::rcu::enable(analog::rcu::Apb2En, analog::rcu::Adc0Enable);
    gpio.Pin=GPIO_PIN_4; gpio.Mode=GPIO_MODE_ANALOG;
    HAL_GPIO_Init(GPIOC,&gpio);
    adc.syncctl() = (adc.syncctl() & ~analog::Adc::SyncClockMask) | analog::Adc::SyncDiv4;
    adc.ovsampctl() = 0;
    adc.ctl0() = analog::Adc::Ctl0Dres12Adc01; // 12-bit, single channel, no scan.
    adc.single(BatteryChannel, SampleCode);
    adc.ctl1() = analog::Adc::Ctl1On | analog::Adc::Ctl1OffsetCalibration; // Software trigger, LSB aligned.
    HAL_Delay(1); // Power-up time (tSU) and the 14 ADC clocks before a calibration.
    adc.ctl1() |= analog::Adc::Ctl1ResetCalibration;
    if (!waitCleared(analog::Adc::Ctl1ResetCalibration)) return false;
    adc.ctl1() |= analog::Adc::Ctl1Calibrate;
    if (!waitCleared(analog::Adc::Ctl1Calibrate)) return false;
    adc.clearEndOfConversion();
    ready_=true;
    return true;
}
// The status lines are read also without a working ADC; only the battery voltage needs it.
// ADC0 stays powered between the 100 ms conversions.
void BatteryMonitor::poll(uint32_t now) {
    if (pending_) {
        if (adc.stat() & analog::Adc::StatEoc) {
            gauge_.sample(uint16_t(adc.rdata() & 0x0FFFU)); // The read clears EOC.
            pending_=false;
        } else if (uint32_t(now-started_)>=5) {
            pending_=false;
        }
    }
    if (int32_t(now-next_)<0 || pending_) return;
    next_=now+100;
    const uint32_t pins=GPIOC->IDR;
    gauge_.digital(pins&ExternalMask,pins&ChargeMask);
    // PC9 can stay high after unplugging USB. Keep the PC4 measurement running in either state.
    if (ready_) {
        adc.clearEndOfConversion();
        adc.ctl1() |= analog::Adc::Ctl1SoftwareStart;
        pending_=true; started_=now;
    }
}
} // namespace openosc
#endif
