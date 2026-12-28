> [!WARNING]
> **OpenOSC is in active development.** I tested this experimental modification on one ZT706S. I checked the ZT703S build offline only.
>
> Replacing the microcontroller requires fine-pitch soldering and an SWD programmer. A lifted pad or a solder bridge can permanently damage the instrument. **The standard release files are incompatible with the replacement MCU.**

The **GigaDevice GD32H737VMT6** replaces the original STM32H7B0 in the 100-pin footprint. It gives OpenOSC a choice of CPU speeds from 400 to 600 MHz. The display, analog front end and external ADC stay on the board.

[Build instructions](#build-the-images) · [First installation](#replace-and-program-the-mcu) · [Updates](#first-start-and-later-updates) · [Performance measurements](#clock-profiles-and-measured-performance)

| Instrument | What changes at the GEN jack |
| --- | --- |
| **ZT706S** | The separate generator module stays in use. I tested square waves and arbitrary waveform playback on the modified instrument. |
| **ZT703S** | The board routes GEN to PA6. On this MCU that pin supports a PWM square wave and the reference signal only. The stock wiring loses DAC waveforms, arbitrary playback and Bode sweeps. |

<a href="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/gd32h737/gd32h737vmt6.jpg"><img src="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/gd32h737/gd32h737vmt6.jpg" width="720" alt="GD32H737VMT6 soldered between the metal shield and the display ribbon connector, with the 25 MHz crystal below it"></a>

*Installed GD32H737VMT6. The crystal marked 25.000 MHz is directly below the chip. Select the photo for a full-size view.*

## Before removing the original MCU

1. Check the board revision and the part marking. The OpenOSC target expects a **GD32H737VMT6** in LQFP100 with 3840 KiB of flash, a 25 MHz crystal and the internal LDO. Compare the [STM32H7B0 pinout](https://www.st.com/resource/en/datasheet/stm32h7b0vb.pdf#page=36) with [GigaDevice's LQFP100 pin definitions, table 2-5](https://www.gd32mcu.com/data/documents/datasheet/GD32H737xx%20Datasheet_Rev1.9.pdf#page=52). Check the two core supply capacitors at pins 48 and 73, labelled VCAP on the STM32 and VCORE on the GD32.
2. Build the files below and confirm that your programmer supports the **GD32H737 flash controller**. Locate the SWD pads and identify pin 1 on the board before lifting the original chip.
3. Plan for recalibration. The original MCU holds the factory calibration record. With a blank replacement, OpenOSC starts with fallback values. Keep the original chip if you may want to return to the stock firmware.

## Build the images

From v0.24.7 the **About** screen shows GD32H737VMT6. Both GD32 builds load the same [[Plugins]] as STM32. Running a plugin uses the second display buffer. On ZT703S, PWM output cannot play arbitrary waveform tables.

The [release downloads](https://github.com/bve/OpenOSC/releases) currently contain instrument images for the original boards only. Install [PlatformIO and Python](https://github.com/bve/OpenOSC/wiki/Building) and run the commands for **one model** from the root of the [OpenOSC source tree](https://github.com/bve/OpenOSC). Use the English build for the first installation so it needs no external font pack.

**ZT706S**

```sh
OPENOSC_RELEASE_LANGUAGE=en pio run -e zt706s_gd32h737_recovery -e zt706s_gd32h737_firmware
python3 scripts/gd32_install.py zt706s
```

**ZT703S**

```sh
OPENOSC_RELEASE_LANGUAGE=en pio run -e zt703s_gd32h737_recovery -e zt703s_gd32h737_firmware
python3 scripts/gd32_install.py zt703s
```

The [image builder](https://github.com/bve/OpenOSC/blob/main/scripts/gd32_install.py) prints the path to the first-install HEX file. It only creates a file on your computer. The HEX places Recovery at `0x08000000` and the application at `0x08040000`, leaving the board data area between them untouched.

## Replace and program the MCU

1. Disconnect all probes, test leads, USB and charging cables. Switch the instrument off and disconnect the battery before soldering. Remove the original MCU, inspect the pads and align pin 1 of the GD32 with the board marking. Check all four rows under magnification for bridges and open joints. Check for shorted supply rails before applying power.
2. Connect a GD32-capable SWD probe using the board's **SWDIO** (PA13, pin 72), **SWCLK** (PA14, pin 76), GND and the probe's target voltage reference. Keep the target powered throughout reset, programming and verification. A blank MCU cannot hold the instrument's power latch on.
3. Select **GD32H737VMT6** in the programmer. Check that the chip boots from main flash and uses the [default shared SRAM layout](https://github.com/bve/OpenOSC/blob/main/src/esp32/gd32h737-swd.cfg). Load the matching HEX from the build above, program the addressed regions and verify the result. The STM32 flash driver and the factory `.ZTK` update process are incompatible with this chip.
4. Reset the instrument. The GD32 boots directly into OpenOSC Recovery, which starts the application. Hold **F2** at power-on to open the Recovery menu. If the application is missing or invalid, Recovery stays open.

### Using a Wireless Module instead of a wired probe

An ESP32-C3 or ESP32-S3 running the OpenOSC [Wireless Module](https://github.com/bve/OpenOSC/wiki/Mod-ESP32-C3-Wireless-Module) can also program a blank GD32. Disconnect any other probe. Follow the [standalone probe instructions](https://github.com/bve/OpenOSC/blob/main/src/esp32/README.md#recover-an-instrument-that-cannot-start-openosc) and use OpenOCD with CMSIS-DAP TCP support on a trusted network.

Join the module's Wi-Fi network. For a ZT706S with a blank chip, run the following from the same source tree. If several probes share the name `openosc.local`, use the target module's IP address. For the other model, use `zt703s`.

```sh
python3 scripts/gd32_swd.py zt706s --host openosc.local --first-install
```

The [Wireless SWD installer](https://github.com/bve/OpenOSC/blob/main/scripts/gd32_swd.py) reads the Recovery BIN and application OSC directly from the build folders. It checks the target and requires blank destination ranges. If a check fails, stop and confirm the chip, memory configuration and installed firmware before proceeding.

## First start and later updates

Start at **400/100**. Check the keys, display, power switch, USB disk and both channels with a known low-voltage signal. Check the trigger, multimeter and generator, then verify [zero and gain calibration](https://github.com/bve/OpenOSC/wiki/Calibration) before relying on readings.

For an application update, rebuild the matching firmware target. Hold **F2** at startup, copy the `.OSC` below to `/openosc/UPDATE/` on the Recovery USB disk, safely eject the drive and select **UPDATE FIRMWARE**. The first-install HEX is only for initial programming.

| Model | Application file relative to the repository root |
| --- | --- |
| ZT706S | `.pio/build/zt706s_gd32h737_firmware/OpenOSC-Firmware-ZT706S-GD32H737.OSC` |
| ZT703S | `.pio/build/zt703s_gd32h737_firmware/OpenOSC-Firmware-ZT703S-GD32H737.OSC` |

## Clock profiles and measured performance

Select **Settings → Device → Performance → Run mode**. The first number is the CPU clock in MHz. The second is the maximum sample rate per channel in MS/s. The actual rate depends on the timebase and channel settings.

| Profile | Per channel | CH1 interleaved |
| --- | ---: | ---: |
| 400/100 | 100 MS/s | 200 MS/s |
| 500/125 | 125 MS/s | 250 MS/s |
| 480/120 | 120 MS/s | 240 MS/s |
| 560/140 | 140 MS/s | 280 MS/s |
| 600/150 | 150 MS/s | 300 MS/s |

The four faster profiles can drive the [MXT2088](https://datasheet4u.com/download_new.php?id=1549517#page=3) above its nominal 100 MS/s. I saw waveform distortion at 150 MS/s. Use **400/100** as the reference when checking signal quality. The 600/150 startup guard needs writable storage. A reset before it confirms stable operation can return the instrument to 400/100.

On the same modified ZT706S I measured the [eye diagram](https://github.com/bve/OpenOSC/blob/main/docs/EYE_DIAGRAM.md) for 30 seconds per profile. GEN supplied a 10 kHz square wave to CH1. Both runs used 64K samples at 12.5 MS/s, a two-bit window, a medium mask and one-second history.

| CPU | Captures/s | Eye updates/s | LCD updates/s |
| --- | ---: | ---: | ---: |
| 400 MHz | 16.60 | 9.56 | 14.81 |
| 600 MHz | 25.01 | 14.95 | 18.77 |

At 600 MHz the eye diagram processed **56% more records per second**. The LCD can refresh between records, so its FPS counter can show a higher number.
