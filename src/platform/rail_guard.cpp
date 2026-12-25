#ifdef OPENOSC_APPLICATION
#include "openosc/platform/rail_guard.hpp"
#include "openosc/platform/board.hpp"
#include "openosc/platform/interrupts.hpp"
#include "stm32h7xx_hal.h"
#include "stm32h7xx_ll_adc.h"

namespace openosc {
namespace {
constexpr uint32_t RailInput = 14, ReferenceInput = 19; // VBAT / 4 and VREFINT.
constexpr uint32_t InternalInputs = ADC_CCR_VBATEN | ADC_CCR_VREFEN;
constexpr uint32_t Priority = 15; // The lowest: only the foreground code waits.
// Eight conversions of 2.5 + 8.5 cycles at BatteryMonitor's 16 MHz make one result in 5.5 us, which
// averages out the pickup of the converters' clocks.
constexpr uint32_t OversamplingLog2 = 3, ConversionsPerMs = 181;
constexpr uint32_t ReviewMs = 100, RetryMs = 1000, StepTimeoutMs = 5;
constexpr uint32_t HoldConversions = 16; // The longest hold, about 90 us.
constexpr uint32_t HysteresisMv = 15;
constexpr uint32_t ChainUs = 20, ChainedHolds = 8;

volatile uint32_t resume = 0;    // The reading that ends a hold.
volatile uint32_t held = 0;      // Conversions passed in holds since the last review.
volatile bool starved = false;   // Holds followed each other: off until the next review.
uint32_t endedAt = 0, chained = 0; // The handler's own.

template <class Done> bool wait(Done done) {
    for (const uint32_t start = Board::milliseconds(); !done();)
        if (Board::milliseconds() - start > StepTimeoutMs) return false;
    return true;
}
} // namespace

void RailGuard::run(uint32_t now, bool wanted) {
    if (!wanted) { if (running_) stop(); release(); return; }
    if (running_) { review(now); return; }
    if (int32_t(now - retryAt_) < 0 || !available()) return;
    running_ = start();
    if (!running_) { stop(); retryAt_ = now + RetryMs; }
    reviewedAt_ = Board::milliseconds();
}

bool RailGuard::available() {
    return __HAL_RCC_ADC12_IS_CLK_ENABLED() && (ADC2->CR & ADC_CR_DEEPPWD) && !(ADC1->CR & ADC_CR_ADEN);
}

bool RailGuard::start() {
    SET_BIT(ADC12_COMMON->CCR, InternalInputs); // Writable only while no converter is enabled.
    inputs_ = true;
    CLEAR_BIT(ADC2->CR, ADC_CR_DEEPPWD);
    ADC2->CR = ADC_CR_ADVREGEN | (ADC1->CR & ADC_CR_BOOST);
    HAL_Delay(1); // The regulator and the internal inputs.
    SET_BIT(ADC2->CR, ADC_CR_ADCAL);
    if (!wait([] { return !(ADC2->CR & ADC_CR_ADCAL); })) return false;
    ADC2->ISR = ADC_ISR_ADRDY;
    SET_BIT(ADC2->CR, ADC_CR_ADEN);
    if (!wait([] { return bool(ADC2->ISR & ADC_ISR_ADRDY); })) return false;
    ADC2->CFGR = ADC_CFGR_JQDIS;
    ADC2->CFGR2 = ADC_CFGR2_ROVSE | ((1U << OversamplingLog2) - 1U) << ADC_CFGR2_OVSR_Pos | OversamplingLog2 << ADC_CFGR2_OVSS_Pos;
    ADC2->SMPR2 = 1U << ADC_SMPR2_SMP14_Pos | 6U << ADC_SMPR2_SMP19_Pos;
    ADC2->PCSEL = 1U << RailInput | 1U << ReferenceInput;
    ADC2->SQR1 = ReferenceInput << ADC_SQR1_SQ1_Pos;
    // The last run's result, still there: it would pass for the reference's, or as an overrun keep it out.
    (void)LL_ADC_REG_ReadConversionData32(ADC2);
    ADC2->ISR = ADC_ISR_EOC | ADC_ISR_OVR;
    SET_BIT(ADC2->CR, ADC_CR_ADSTART);
    if (!wait([] { return bool(ADC2->ISR & ADC_ISR_EOC); })) return false;
    reference_ = ADC2->DR;
    if (!reference_ || !*VREFINT_CAL_ADDR || *VREFINT_CAL_ADDR == UINT16_MAX) return false;
    ADC2->SQR1 = RailInput << ADC_SQR1_SQ1_Pos;
    level_ = {};
    watch();
    return true;
}

void RailGuard::watch() const {
    const auto reading = [this](uint32_t mv) { return RailLevel::reading(mv, reference_, *VREFINT_CAL_ADDR); };
    halt();
    ADC2->CFGR = ADC_CFGR_JQDIS | ADC_CFGR_CONT | ADC_CFGR_OVRMOD | ADC_CFGR_AWD1EN | ADC_CFGR_AWD1SGL | RailInput << ADC_CFGR_AWD1CH_Pos;
    ADC2->LTR1 = reading(level_.millivolts()) << OversamplingLog2; // Compared before the oversampler's shift.
    ADC2->HTR1 = ADC_HTR_HT;
    ADC2->ISR = ADC_ISR_AWD1 | ADC_ISR_EOC;
    ADC2->IER = ADC_IER_AWD1IE;
    resume = reading(level_.millivolts() + HysteresisMv);
    held = 0; starved = false; chained = 0;
    Interrupts::attach(ADC_IRQn, hold, Priority);
    SET_BIT(ADC2->CR, ADC_CR_ADSTART);
}

void RailGuard::halt() {
    Interrupts::detach(ADC_IRQn);
    if (!(ADC2->CR & ADC_CR_ADSTART)) return;
    SET_BIT(ADC2->CR, ADC_CR_ADSTP);
    wait([] { return !(ADC2->CR & ADC_CR_ADSTP); });
}

void RailGuard::review(uint32_t now) {
    const uint32_t elapsed = now - reviewedAt_;
    if (!starved && elapsed < ReviewMs) return;
    reviewedAt_ = now;
    if (level_.review(held, elapsed * ConversionsPerMs, starved) || starved) watch();
    else held = 0;
}

void RailGuard::hold() {
    // Holds without a pause between them would leave the foreground code no time at all.
    chained = DWT->CYCCNT - endedAt < SystemCoreClock / 1000000 * ChainUs ? chained + 1 : 0;
    if (chained >= ChainedHolds) { starved = true; NVIC_DisableIRQ(ADC_IRQn); return; }
    (void)LL_ADC_REG_ReadConversionData32(ADC2); // The next result is one that began after the step.
    for (uint32_t n = 0; n < HoldConversions; ++n) {
        while (!(ADC2->ISR & ADC_ISR_EOC)) {}
        held = held + 1;
        if (ADC2->DR >= resume) break;
    }
    ADC2->ISR = ADC_ISR_AWD1;
    (void)ADC2->ISR; // Cleared before the return, or the handler runs again.
    NVIC_ClearPendingIRQ(ADC_IRQn);
    endedAt = DWT->CYCCNT;
}

void RailGuard::stop() {
    halt();
    ADC2->IER = 0;
    if (ADC2->CR & ADC_CR_ADEN) {
        SET_BIT(ADC2->CR, ADC_CR_ADDIS);
        wait([] { return !(ADC2->CR & ADC_CR_ADEN); });
    }
    CLEAR_BIT(ADC2->CR, ADC_CR_ADVREGEN);
    SET_BIT(ADC2->CR, ADC_CR_DEEPPWD);
    running_ = false;
}

void RailGuard::release() {
    if (!inputs_ || (ADC1->CR & ADC_CR_ADEN)) return;
    inputs_ = false;
    // McuTemperature may have ADC2 by now: it needs the reference and switches it off itself.
    CLEAR_BIT(ADC12_COMMON->CCR, ADC2->CR & ADC_CR_DEEPPWD ? InternalInputs : ADC_CCR_VBATEN);
}
} // namespace openosc
#endif
