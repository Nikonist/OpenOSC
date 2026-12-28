```
OpenOSC/
├── VERSION                 firmware version
├── platformio.ini          build environments
├── config/boards/          board parameters (source of truth)
├── boards/                 generated board files for PlatformIO
├── ld/                     linker scripts (application, recovery)
├── scripts/                build hooks and packaging
├── sdk/plugins/            plugin authoring tools, C helpers and ten examples
├── include/openosc/        headers, same structure as src/
├── src/                    sources
└── vendor/                 third-party code (do not edit)
```

## `src/`

| Folder | Contents |
| --- | --- |
| `main.cpp`, `recovery/` | Recovery: menu, update, backup, FAT check and repair, format |
| `update/` | Image validation, CRC, internal Flash programming (used by Recovery) |
| `startup/` | Vector table, startup, hand-off between images |
| `platform/` | Board init, clocks, power, input pins, interrupts, watchdog, stack guard |
| `application/` | The firmware's controller: keys, panels, actions per instrument, saving, Remote mode |
| `instrument/` | `DataAccess`: ownership of capture, meter and generator; polling |
| `acquisition/` | ADC clocking, capture, frames, Auto Setup, frequency counter |
| `measurement/dmm/` | Multimeter packet decoder, function and range control, HOLD modes, statistics |
| `generator/` | Waveform tables and outputs (ZT703S DAC/PWM, ZT706S module) |
| `decode/` | [[Protocol Decoders]]: settings, jobs, protocol state machines, CSV export |
| `plugin/` | [[Plugins]] on STM32 and GD32H737. Catalog, package reader, DMM and Scope inputs, generator tables and the WebAssembly runtime |
| `dsp/` | Signal processing helpers |
| `esp32/` | ESP32-C3 and ESP32-S3 Wireless Module applications, module Recovery and web interface |
| `i18n/` | Instrument translations and text formatting. Edit `locales/` at the repository root for translations. |
| `scpi/` | SCPI parser, engine and command groups |
| `usb/` | USB device, descriptors, USBTMC/CDC instrument, mass storage (Recovery) |
| `ui/` | LVGL views, screens, components, editors (panels), fonts |
| `settings/` | Preferences and theme JSON, workspaces |
| `storage/` | External Flash driver, FAT, directories, atomic JSON files |
| `calibration/` | Oscilloscope zero, gain and interleave corrections |
| `data/` | CSV/RAW writers, units, number formatting |
| `screenshot/` | PNG and BMP screenshot support |
| `display/` | Low-level display for Recovery |
| `input/` | Key gestures (press, hold, repeat) |

The firmware and the desktop tool share [include/openosc/plugin/abi.h](https://github.com/bve/OpenOSC/blob/main/include/openosc/plugin/abi.h). See [[Writing a Plugin]] for the manifest, entry points and desktop tests.

## `include/openosc/board/`

`zt703s.hpp`, `zt706s.hpp` (pins and features), `current.hpp` (selects the board from `OPENOSC_BOARD`) and `generated/` (from `config/boards/`).

## `vendor/`

| Folder | Component |
| --- | --- |
| `hal`, `cmsis`, `usb` | Microcontroller HAL, CMSIS headers, USB device library |
| `cmsis_dsp` | DSP library (FFT) |
| `zlib` | Compression for saved captures |
| `fatfs` | FatFs file system |
| `lvgl` | LVGL 9.6 graphics library |
| `arduinojson` | ArduinoJson 6.21 |

Each component keeps its own license file.
