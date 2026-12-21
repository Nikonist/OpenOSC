#pragma once
#include <cstdint>

namespace openosc::gd32h737 {
// The GD32H737 clock tree (RCU) as it runs: every frequency is read back from the RCU registers, so it
// reports what the hardware does (0: the clock is off, not stable or its source is not known).
// GD32H737xx datasheet table 4-5: CK_SYS <= 600 MHz, AHB/AXI <= 300 MHz, APB2 <= 300 MHz, APB1/3/4
// <= 150 MHz. Timers (RCU_CFG1 TIMERSEL = 0) run at CK_AHB while their APB prescaler is 1 or 2, else at
// twice CK_APBx.
struct ClockTree {
    uint32_t sys = 0, ahb = 0, apb1 = 0, apb2 = 0, apb3 = 0, apb4 = 0, timerApb1 = 0, timerApb2 = 0;
    static ClockTree read();
};
class Clocks {
public:
    // TLI (STM32 LTDC) pixel clock: CK_PLL2R / PLL2RDIV.
    static uint32_t tli();
    // USBHS0's 48 MHz clock (RCU_USBCLKCTL USBHS048MSEL), and whether USBHS0 runs from it (USBHS0SWEN
    // with USBHS0SEL 48M) rather than from the embedded PHY's 60 MHz.
    static bool configureUsb();
    static uint32_t usbhs0();
    static bool usbhs0On48MHz();
    // SPI3 (the STM32 SPI4 at 0x40013400): RCU_CFG5 SPI3SEL.
    static uint32_t spi3();
    // The kernel clock of GD USART/UART `index` (0..7; the STM32 USARTn/UARTn is GD index n - 1):
    // USART0/1/2/5 by their USARTxSEL in RCU_CFG1, UART3/4/6/7 from their APB1.
    static uint32_t usart(unsigned index);
    // The CK_48M of TRNG (RCU_ADDCTL0 CK48MSEL / PLL48MSEL).
    static uint32_t clock48();
    // A PLL's outputs (pll 0..2, output 'P', 'Q' or 'R'), 0 when the PLL or that output is off.
    static uint32_t pllOutput(unsigned pll, char output);
};
} // namespace openosc::gd32h737
