## Requirements

- [PlatformIO](https://platformio.org/) (CLI or the IDE extension).
- Python 3 (comes with PlatformIO).

PlatformIO installs the pinned platform and GCC toolchain on the first build. The STM32 project uses the libraries in `vendor/`.

The first STM32 application build also downloads the WAMR sources. [scripts/plugin_runtime.py](https://github.com/bve/OpenOSC/blob/main/scripts/plugin_runtime.py) pins the revision and verifies the archive SHA-256. For an offline build, put the matching `wamr-2.4.6.tar.gz` in `.pio/plugin_runtime/` before running PlatformIO. Recovery and the GD32H737 application omit this runtime.

## Build

For a board fitted with a **GD32H737VMT6**, use the [GD32H737 build targets and first-install procedure](https://github.com/bve/OpenOSC/wiki/Mod-GD32H737-MCU-Replacement#build-the-images).

```sh
pio run                              # all four environments
pio run -e recovery -e firmware      # ZT703S only
pio run -e zt706s_recovery -e zt706s_firmware   # ZT706S only
```

| Environment | Model | Output |
| --- | --- | --- |
| `recovery` | ZT703S | `.pio/build/recovery/OpenOSC-Recovery-ZT703S.ZTK` |
| `firmware` | ZT703S | `.pio/build/firmware/OpenOSC-Firmware-ZT703S.OSC` |
| `zt706s_recovery` | ZT706S | `.pio/build/zt706s_recovery/OpenOSC-Recovery-ZT706S.ZTK` |
| `zt706s_firmware` | ZT706S | `.pio/build/zt706s_firmware/OpenOSC-Firmware-ZT706S.OSC` |

Each build folder also has `firmware.bin` and `firmware.elf`. The firmware `.bin` carries a board marker and is accepted by Recovery as well. The ZT706S environments extend the ZT703S ones and change only the board.

The version comes from the `VERSION` file in the repository root.

### Languages and release packages

A default `pio run` includes all current instrument languages except Persian. Release images use English alone or English and one additional language. To build one of those images, set `OPENOSC_RELEASE_LANGUAGE` for the command, for example `OPENOSC_RELEASE_LANGUAGE=ru pio run -e firmware` on Linux or macOS. See [Images and languages](https://github.com/bve/OpenOSC/blob/main/docs/TRANSLATING.md#images-and-languages) for language codes, fonts and the Persian build.

From the repository root, run the following commands to build the installable files with the built-in OpenOSC Panel and verify the checksums.

```sh
python3 scripts/build_firmware.py --panel
cd "build/releases/v$(cat VERSION)/assets"
sha256sum --check ../SHA256SUMS
```

The script fetches the Panel bundle. Use `--panel-tag` with a release tag to select a specific Panel version. The [GitHub Actions workflow](https://github.com/bve/OpenOSC/actions/workflows/build.yml) builds packages without `--panel`. Its **OpenOSC-firmware** artifact includes a checksum manifest.

For the Wireless Module alone, use `python3 scripts/build_firmware.py --esp32-only --panel`. Both chips share [src/esp32](https://github.com/bve/OpenOSC/tree/main/src/esp32). See [build and install](https://github.com/bve/OpenOSC/blob/main/src/esp32/README.md#build-and-install) for the module outputs.

## Board definitions

`config/boards/<model>.json` is the single source of board parameters used by both C++ and Python. After changing one, regenerate the derived files:

```sh
python3 scripts/generate_board_config.py
```

This updates `boards/<model>.json` and `include/openosc/board/generated/<model>.hpp`. The build stops with an error if they are out of date.

## Packaging

| Script | Does |
| --- | --- |
| `scripts/build.py` | PlatformIO hook: build flags, board defines, packaging after linking |
| `sdk/plugins/osc-plugin.mjs` | Builds and tests individual `.OPL` packages from C with Node.js, clang and wasm-ld. See [[Writing a Plugin]]. |
| `scripts/package_image.py` | Wraps the firmware into an `.OSC` package (1 KiB header, CRC trailer) for Recovery |
| `scripts/bin_to_ztk.py` | Packs Recovery into the `.ZTK` container accepted by the device's USB update mode |

## Installing a build

Copy the `.OSC` to `/openosc/UPDATE/` in [[Recovery]] and install it, as described in [[Updating]]. Recovery itself is installed like in [[Installation]].

<a name="reproducible-builds"></a>

## Verification

Run `pio test -e native`, `pio test -e native_zt706s` and `pio test -e native_ui` to exercise the host tests. Use `python3 scripts/test_ui_screens.py` to check the main screens in every language. Published hashes apply to the packaged downloads. When comparing a local build, match the commit, toolchain, language selection and Panel bundle.

## Third-party components

The STM32 applications include the classic interpreter from [WebAssembly Micro Runtime 2.4.6](https://github.com/bve/OpenOSC/blob/main/vendor/wamr/README.md). Include its [license](https://github.com/bve/OpenOSC/blob/main/vendor/wamr/LICENSE) when redistributing these application images.

The STM32 [vendor directory](https://github.com/bve/OpenOSC/tree/main/vendor) contains STM32CubeH7 components (CMSIS, HAL and USB Device), CMSIS-DSP, FatFs, zlib, LVGL and ArduinoJson. The interface uses IBM Plex Sans, Noto Sans Mono, Noto Sans SC, Noto Sans KR and Vazirmatn. See [font sources and licenses](https://github.com/bve/OpenOSC/blob/main/docs/TRANSLATING.md#fonts).

The optional Wireless Module builds against ESP-IDF and includes [Arm CMSIS-DAP](https://github.com/bve/OpenOSC/tree/main/src/esp32/main/swd/arm). Each dependency retains its own license.
