#ifdef OPENOSC_APPLICATION
#include "openosc/platform/mcu_temperature.hpp"
#include "openosc/platform/board.hpp"
#include "openosc/gd32h737/analog_registers.hpp"

namespace openosc {
namespace {
namespace analog = gd32::analog;
constexpr uint32_t PeriodMs = 1000;
constexpr uint32_t TimeoutMs = 25;
constexpr uint32_t CleanupTimeoutMs = 5;
constexpr uint32_t SensorChannel = 18;  // ADC2_IN18: VSENSE (TSVEN1).
constexpr uint32_t SampleCode = 300;    // 302.5 clocks at 16 MHz = 18.9 us, above tS_temp = 17.1 us.
constexpr uint32_t Oversampling = 16;   // Summed without a shift: 16 x 12 bits fit RDATA[15:0].
constexpr int32_t CalLowTemp = 25, CalHighTemp = -40; // TS_CAL1, TS_CAL2 (datasheet table 4-49).
const analog::Adc &adc = analog::Adc2;

// Factory raw 12-bit readings at VREFP = 3.3 V. The sensor voltage falls as the die warms, so the
// -40 °C value is the larger one. Without a VREFINT calibration value the sum is taken at the
// board's VREFP, the condition of the factory values.
std::optional<int16_t> temperatureReading(uint32_t sum) {
    const int32_t calLow = *reinterpret_cast<const volatile uint16_t *>(0x1FF0F7C0);
    const int32_t calHigh = *reinterpret_cast<const volatile uint16_t *>(0x1FF0F7C2);
    if (!sum || sum >= Oversampling * 0x0FFFU || !calLow || calHigh > 0x0FFF || calHigh <= calLow) return {};
    const int32_t span = (calHigh - calLow) * int32_t(Oversampling);
    const int32_t delta = (int32_t(sum) - calLow * int32_t(Oversampling)) * (CalHighTemp - CalLowTemp) * 10;
    const int32_t rounded = delta + (delta < 0 ? -span / 2 : span / 2);
    const int32_t deciC = CalLowTemp * 10 + rounded / span;
    if (deciC < -550 || deciC > 1500) return {};
    return int16_t(deciC);
}

// ADC2 is independent of ADC0 (the battery): its own kernel clock selection and prescaler.
bool startAdc() {
    if (!analog::rcu::selectPeripheralClock()) return false;
    adc.ctl1() = 0;
    auto &cfg3 = analog::reg(analog::rcu::Cfg3);
    if ((cfg3 & analog::rcu::Adc2SelMask) != analog::rcu::Adc2SelPer)
        cfg3 = (cfg3 & ~analog::rcu::Adc2SelMask) | analog::rcu::Adc2SelPer;
    analog::rcu::enable(analog::rcu::Apb2En, analog::rcu::Adc2Enable);
    adc.syncctl() = (adc.syncctl() & ~analog::Adc::SyncClockMask) | analog::Adc::SyncDiv4;
    adc.ovsampctl() = ((Oversampling - 1) << 16) | 1U; // OVSR, OVSS = 0, OVSEN.
    adc.ctl0() = analog::Adc::Ctl0Dres12Adc2;
    adc.single(SensorChannel, SampleCode);
    adc.ctl1() = analog::Adc::Ctl1On | analog::Adc::Ctl1TemperatureSensor;
    return true;
}
} // namespace

std::optional<int16_t> McuTemperature::captureStartup() {
    const uint32_t start = Board::milliseconds();
    do {
        poll(Board::milliseconds(), true);
        if (state_ == State::Stopping || state_ == State::Idle) break;
        Board::service();
    } while (Board::milliseconds() - start < TimeoutMs);

    const auto reading = reading_;
    const uint32_t cleanupStart = Board::milliseconds();
    do {
        poll(Board::milliseconds(), false);
        if (state_ == State::Off) break;
        Board::service();
    } while (Board::milliseconds() - cleanupStart < CleanupTimeoutMs);
    return reading;
}

// Clearing ADCON aborts a conversion or calibration and powers the ADC down; TSVEN1 goes with it.
bool McuTemperature::stop() {
    if (analog::reg(analog::rcu::Apb2En) & analog::rcu::Adc2Enable) adc.ctl1() = 0;
    return true;
}

std::optional<int16_t> McuTemperature::poll(uint32_t now, bool enabled) {
    if (!enabled) {
        reading_.reset();
        if (state_ == State::Off || state_ == State::Idle || stop()) state_ = State::Off;
        else state_ = State::Stopping;
        return {};
    }
    const uint32_t elapsed = now - startedAt_;
    if (elapsed >= PeriodMs + TimeoutMs) reading_.reset();
    switch (state_) {
    case State::Off: case State::Idle:
        if (state_ == State::Idle && elapsed < PeriodMs) break;
        if (startAdc()) {
            state_ = State::Starting;
        } else {
            reading_.reset();
            state_ = State::Idle;
        }
        startedAt_ = now;
        break;
    case State::Starting:
        // A two-tick wait guarantees at least 1 ms for the ADC power-up and the sensor.
        if (elapsed >= 2) {
            adc.ctl1() |= analog::Adc::Ctl1Calibrate;
            state_ = State::Calibrating;
        }
        break;
    case State::Calibrating:
        if (!(adc.ctl1() & analog::Adc::Ctl1Calibrate)) {
            adc.clearEndOfConversion();
            adc.ctl1() |= analog::Adc::Ctl1SoftwareStart;
            state_ = State::Measuring;
        }
        break;
    case State::Measuring:
        if (adc.stat() & analog::Adc::StatEoc) {
            reading_ = temperatureReading(adc.rdata() & 0xFFFFU);
            state_ = State::Stopping;
        }
        break;
    case State::Enabling: // The STM32 ADRDY step; ADCON alone powers this ADC up.
    case State::Stopping:
        if (stop()) state_ = State::Idle;
        break;
    }
    if (state_ >= State::Starting && state_ <= State::Measuring && now - startedAt_ >= TimeoutMs) {
        reading_.reset();
        state_ = State::Stopping;
    }
    return reading_;
}
} // namespace openosc
#endif
