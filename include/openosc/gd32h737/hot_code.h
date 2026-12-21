#pragma once

/* Keep these routines out of line so the linker can place their instructions
 * in dedicated executable AXI SRAM. Other targets use their usual placement. */
#if defined(OPENOSC_GD32H737) && defined(OPENOSC_APPLICATION)
#ifdef OPENOSC_GD32_FLASH_HOT_CODE
#define OPENOSC_GD32_HOT_CODE(name) __attribute__((noinline))
#else
#define OPENOSC_GD32_HOT_CODE(name) __attribute__((noinline, section(".gd32_text." name)))
#endif
#else
#define OPENOSC_GD32_HOT_CODE(name)
#endif
