**OpenOSC** brings a two-channel oscilloscope, multimeter and signal generator to the **ZT703S** and **ZT706S**. The optional Wireless Module adds browser control, Wi-Fi and Bluetooth LE.

[**Install OpenOSC**](https://github.com/bve/OpenOSC/wiki/Installation) · [Update an instrument](https://github.com/bve/OpenOSC/wiki/Updating) · [Screenshot gallery](https://github.com/bve/OpenOSC/wiki/Screenshot-Gallery) · [Troubleshooting](https://github.com/bve/OpenOSC/wiki/Troubleshooting)

> [!WARNING]
> **OpenOSC is in active development.** I tested the English and Simplified Chinese v0.24.6 applications on a ZT703S with an ESP32-C3. I checked the ZT706S application, both Recovery images and both Wireless Module packages offline.

> [!CAUTION]
> **The USB port is not isolated from the measurement inputs.** While the device is connected to a computer, the probe ground and the inputs are tied to the computer's USB ground. Measuring a circuit with another ground potential, such as mains-powered equipment, a car or anything not floating, can short that potential through the device and the computer: it can damage both and is dangerous. For such measurements, unplug the USB cable and run on battery, or use a USB isolator. Never measure mains voltages with the USB cable connected.

## Current versions

| Choose | What's included |
| --- | --- |
| [Stable v0.23.32](https://github.com/bve/OpenOSC/releases/tag/v0.23.32) | Includes file protection at startup and separate packages for ESP32-C3 and ESP32-S3. |
| [Pre-release v0.24.6](https://github.com/bve/OpenOSC/releases/tag/v0.24.6) | [[Plugins]] on STM32, Trigger Holdoff, current clamps in Scope, FFT harmonic markers and platinum temperature probes. |
| [Development branch](https://github.com/bve/OpenOSC/tree/main) | Latest source changes. See [[Building]] to compile the firmware. |

See [[Releases and Versioning]] for downloads and build differences.

## Getting started

1. Identify your model in [[Supported Devices]]. For a first installation follow [[Installation]]. If Recovery is already installed, start with [[Updating]].
2. Hold **MENU** for **Settings**. Open **Keys & tips → Key guide** for the active instrument. Press **F4** to go back.
3. Use [[Controls]] for key assignments or [[Menu Map]] to find a setting. If you used the old menus, see [Moved settings](https://github.com/bve/OpenOSC/wiki/Menu-Map#moved-settings). Press **F3** at the top of Settings to choose an installed language.

## Instruments

| Guide | Tasks |
| --- | --- |
| [[Oscilloscope]] | Trigger, measure, zoom, compare reference traces, use Phosphor or follow a spectrum in the FFT waterfall |
| [[Protocol Decoders]] | Select a bus, read packet details and save events to CSV |
| [[Bode Analyzer]] | Sweep a circuit and inspect gain, phase and margins |
| [[Multimeter]] | Measure a 4–20 mA loop, use a thermocouple or platinum RTD, log readings and review sessions |
| [[Signal Generator]] | Set up a waveform or play an arbitrary sample table |
| [[Plugins]] | Install a sensor conversion, inspect a signal map or video capture and generate a custom waveform |

## Device

- [[Settings Menu]] · [[Performance Profiles]] · [[Calibration]]
- [[Screenshots and Captures]] · [[Files on the Device]] · [Custom startup image](https://github.com/bve/OpenOSC/wiki/Files-on-the-Device#custom-startup-image)
- [[Recovery]] · [[FAQ]] · [[Hardware Mods]]

## PC connection

- [[USB and Remote Mode]] · [[SCPI Reference]] · [[Third-Party Applications]]
- [ESP32-C3 and ESP32-S3 Wireless Module](https://github.com/bve/OpenOSC/wiki/Mod-ESP32-C3-Wireless-Module) for both instruments

## Help

[[Troubleshooting]] · [Discussions](https://github.com/bve/OpenOSC/discussions) · [Report a bug](https://github.com/bve/OpenOSC/issues/new/choose)

## Contributors

- [[Contributing]] · [[Building]] · [[Architecture Overview]] · [[Source Layout]] · [[Memory and Flash Layout]] · [[Adding a Protocol Decoder]] · [[Writing a Plugin]] · [[Releases and Versioning]]

## Support the project

See [[Support the project]] for donation links and ways to help with testing.

## Links

[Releases](https://github.com/bve/OpenOSC/releases) · [Discussions](https://github.com/bve/OpenOSC/discussions) · [Issues](https://github.com/bve/OpenOSC/issues/new/choose)
