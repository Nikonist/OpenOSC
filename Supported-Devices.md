OpenOSC supports two models. Each has its own build; an image for one model is rejected on the other.

| | ZT703S | ZT706S |
| --- | --- | --- |
| Status | Main development and test device | Supported with a separate firmware image |
| Oscilloscope | 2 channels; CH1 interleave Off/On (experimental) | 2 channels; CH1 interleave Off/On/Auto |
| Multimeter scale | 25,000 counts | 66,000 counts |
| Signal generator | Built-in DAC output; square also by PWM | External generator module, up to 10 MHz (sine) |
| Generator level | DAC level profiles (Low, High, Custom codes) | Amplitude in volts, 0.1 V steps |
| Files | `ZT703S` in the file name | `ZT706S` in the file name |
| [Wireless Module](https://github.com/bve/OpenOSC/wiki/Mod-ESP32-C3-Wireless-Module) | ESP32-C3 or ESP32-S3 | ESP32-C3 or ESP32-S3 |

Screen, storage (16 MiB external Flash), keys and most of the hardware are the same. The model is chosen at build time.

The [v0.24.5 pre-release](https://github.com/bve/OpenOSC/releases/tag/v0.24.5) was tested on a ZT703S. ZT706S verification for this build was offline. See [[Releases and Versioning]] for package differences.

## Which file do I need?

Look at the label on your device and download the files with that model in the name. Recovery checks the model before installing and refuses a file for the other model.

If you replaced the original MCU with a **GD32H737VMT6**, build the files for your modified board using the [GD32H737 installation guide](https://github.com/bve/OpenOSC/wiki/Mod-GD32H737-MCU-Replacement).

The STM32 development builds for both models support [[Plugins]]. The GD32H737 build omits the plugin engine.

## Clones

Check which board your device uses before choosing a file. A similar case or screen does not establish compatibility. If the model is unclear, ask in [Discussions](https://github.com/bve/OpenOSC/discussions) before installing.

If something does not work on a clone, please [open an issue](https://github.com/bve/OpenOSC/issues/new/choose) and name the device model from its label.

## Testing on ZT706S

If you own a ZT706S, reports are especially valuable, even "everything works". Share your results in [Discussions](https://github.com/bve/OpenOSC/discussions) or an [issue](https://github.com/bve/OpenOSC/issues/new/choose).
