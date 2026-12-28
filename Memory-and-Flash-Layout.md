## Internal Flash

| Region | Address | Contents | Written by |
| --- | --- | --- | --- |
| Protected boot block | `0x08000000`–`0x0801FFFF` (128 KiB) | The device's boot code, its calibration data (`0x0801C000`) and device settings | **Never written by OpenOSC** |
| OpenOSC Recovery | `0x08020000`, 128 KiB | Recovery bootloader | The device's USB update mode (`.ZTK`) |
| Firmware package header | `0x08040000`, 1 KiB | Header of the installed `.OSC` | Recovery |
| OpenOSC firmware | `0x08040400` up to `0x08200000` | The application | Recovery |

The calibration data is read at boot and used read-only. Your own oscilloscope corrections are files on the external Flash ([[Calibration]]).

**Rule:** no code may write to `0x08000000`–`0x0801FFFF`. Pull requests that do will not be accepted.

## RAM (firmware)

| Region | Address | Used for |
| --- | --- | --- |
| DTCM | `0x20000000`, ~128 KiB | `.data`, `.bss` and the **main stack** at the top |
| AXI SRAM | `0x24000000`, 1 MiB | Frame buffer, DMA buffers, capture record arena, plot buffers, LVGL heap |
| AHB SRAM | `0x30000000`, 128 KiB | DMA-accessible buffers |
| SRAM4 | `0x38000000`, 32 KiB | JSON workspace for settings, theme and calibration files |
| ITCM | `0x00000400`, 63 KiB | Protocol decoder workspace |

Since v0.24.6, bilingual applications keep external glyphs in a dedicated 6 KiB `.font_cache` in AXI SRAM. The full 60 KiB LVGL heap remains available for drawing. English-only builds omit this cache.

STM32 application builds reserve up to 132 KiB of AXI SRAM in `.plugin_arena`. On GD32H737, that section is limited to 8 KiB. The runtime borrows the second display buffer while the plugin browser is open or a plugin is active. That preserves Scope record length but can cause tearing. Disable the plugin and close the browser to restore double buffering. Each block plugin uses a single 64 KiB WebAssembly page. [Linker script](https://github.com/bve/OpenOSC/blob/v0.24.7/ld/application.ld) · [[Writing a Plugin]]

The main stack is small, a few KiB of headroom on top of `.bss`. **Do not put large buffers on the stack**: use a static buffer in a suitable region (see the JSON workspace in `include/openosc/settings/json_workspace.hpp`). A stack guard above `.bss` resets the device through the watchdog if the stack ever reaches it.

Linker scripts: `ld/application.ld` (firmware) and `ld/recovery.ld`, `ld/recovery_common.ld` (Recovery, which runs from AXI RAM).

## External Flash

The application and Recovery share a FAT volume on SPI NOR. On the 16 MiB device, formatting with current Recovery creates a 14 MiB volume with a [journal outside FAT](https://github.com/bve/OpenOSC/wiki/Recovery#storage-journal). Updating firmware preserves the existing volume. See [[Files on the Device]] for the directory layout.
