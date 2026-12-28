Run a sensor conversion, inspect a Scope capture or create a generator waveform by copying a single `.OPL` file to the instrument. **Hold MENU → Plugins** opens the plugin panel on the second page of Settings.

> [!IMPORTANT]
> **Firmware support starts with [commit 67979656](https://github.com/bve/OpenOSC/commit/679796560fd574b859ad7a1d195b15b20c8d5274) on `main`** for the STM32 ZT703S and ZT706S. The published v0.24.5 pre-release predates this change. Look for **Settings → Plugins** on the instrument. See [[Building]] for a development build. The GD32H737 application and Recovery do not run plugins.

[Install a plugin](#install-a-plugin) · [Five examples](#five-examples) · [Controls](#controls) · [Troubleshooting](#troubleshooting) · [[Writing a Plugin]]

## Downloads

| Plugin API 0.1 | What's inside |
| --- | --- |
| [Five ready-to-use plugins](https://raw.githubusercontent.com/wiki/bve/OpenOSC/downloads/plugins/67979656/OpenOSC-Plugin-Examples-v0.1.zip) | A folder named `openosc/PLUGINS` with five compiled `.OPL` files. No compiler needed. |
| [Developer SDK](https://raw.githubusercontent.com/wiki/bve/OpenOSC/downloads/plugins/67979656/OpenOSC-Plugin-SDK-v0.1.zip) | The C headers, all five examples with source code, the command-line tool and offline documentation. |
| [SHA-256 checksums](https://raw.githubusercontent.com/wiki/bve/OpenOSC/downloads/plugins/67979656/SHA256SUMS) | Check the two ZIPs against the files published for [this SDK revision](https://github.com/bve/OpenOSC/tree/679796560fd574b859ad7a1d195b15b20c8d5274/sdk/plugins). |

> [!WARNING]
> OpenOSC is in active development. I checked file transfer, selection, editing and rejection of remote confirmation on a ZT703S. I ran the five examples on its processor in a separate test program. I tested the full plugin workflow in software for both models. I have yet to confirm activation with a physical key or test the plugins on ZT706S hardware.

## Install a plugin

1. Unzip the [example pack](https://raw.githubusercontent.com/wiki/bve/OpenOSC/downloads/plugins/67979656/OpenOSC-Plugin-Examples-v0.1.zip). Start with `PRESSURE.OPL` to convert a DC voltage into a second reading in bar.
2. Hold **MENU**, then choose **Plugins**. Opening the panel creates `/openosc/PLUGINS/` on SPI flash. Press **F4** to leave the panel before transferring files.
3. Use one of the transfer methods below. Copy the individual `.OPL` files into the folder. The ZIP stays on the computer.
4. In **Settings → Plugins → File**, select `PRESSURE.OPL`. The instrument checks the file and shows its settings.
5. Choose **Enable**. Check the name, revision and ID in the confirmation. Move from **Cancel** to **Enable** and press **MENU on the instrument**.
6. Choose **View**, then select **DC V** on the DMM. With the default settings, a reading of **2.500 V** gives **5.00 bar** below the original reading.

| Transfer method | Steps |
| --- | --- |
| USB drive | Open **Settings → Files & USB → Recovery / USB files**. On the computer, open `openosc/PLUGINS` on the [[Recovery]] drive, copy the files, eject the drive and start the application. See [USB precautions](https://github.com/bve/OpenOSC/wiki/USB-and-Remote-Mode). |
| Optional [Wireless Module](https://github.com/bve/OpenOSC/wiki/Mod-ESP32-C3-Wireless-Module) | In the web admin, open **Files**, select `/openosc/PLUGINS` and upload the files. If Scope is rolling or waiting for a trigger, press **HOLD** first. |

Only one plugin runs at once. **Disable** stops it. To remove it, close the panel and delete its file using the same transfer method. After a restart the files remain on the instrument. Select and enable a plugin again to use it with its default settings.

## Five examples

The links open the C source and the matching `plugin.json`. Both models use the same files.

| File and source | Input | Try this |
| --- | --- | --- |
| [PRESSURE.OPL](https://github.com/bve/OpenOSC/tree/679796560fd574b859ad7a1d195b15b20c8d5274/sdk/plugins/examples/pressure) | DMM, DC V | Set the input and output endpoints for your sensor. The defaults map 0.5–4.5 V to 0–10 bar. Outside that range the result is blank. |
| [NTC.OPL](https://github.com/bve/OpenOSC/tree/679796560fd574b859ad7a1d195b15b20c8d5274/sdk/plugins/examples/ntc) | DMM, resistance | Enter the nominal resistance at 25 °C in **kΩ** and the beta value in kelvin. With 10 kΩ and 3950 K, a reading of 10 kΩ gives 25.0 °C. |
| [MAP.OPL](https://github.com/bve/OpenOSC/tree/679796560fd574b859ad7a1d195b15b20c8d5274/sdk/plugins/examples/map) | Scope, CH1 | Stack consecutive time slices. Set both time fields to zero for automatic spacing. For a 64 µs line, set **Row ms** to 0 and **Row plus us** to 64. |
| [CVBS.OPL](https://github.com/bve/OpenOSC/tree/679796560fd574b859ad7a1d195b15b20c8d5274/sdk/plugins/examples/cvbs) | Scope, CH1 | Inspect a composite video recording with PAL or NTSC timing. The preview shows brightness and reports line and field rates. |
| [HARMONICS.OPL](https://github.com/bve/OpenOSC/tree/679796560fd574b859ad7a1d195b15b20c8d5274/sdk/plugins/examples/harmonics) | Generator | Create a sine with a third harmonic. Change **Level %** from 10 to 20, inspect the preview, then use **Send to generator** with the output off. |

### Read a Scope picture

| MAP · 1,050 Hz sine with 1 ms rows | CVBS · PAL test pattern |
| --- | --- |
| ![Diagonal bands show a change in phase from row to row](https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/plugins/map.png) | ![PAL luminance steps, bright on the left and dark on the right](https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/plugins/pal.png) |

These images come from the SDK's synthetic signals. [Reproduce them on a computer](https://github.com/bve/OpenOSC/wiki/Writing-a-Plugin#try-the-examples).

**MAP** reads each row from left to right. The next row starts one interval later. A repeating signal aligned to that interval forms vertical bands. Here the sine advances by 1.05 cycles per row, so the bands slope.

**CVBS** needs 6–30 MS/s and at least 22 ms of signal. For a first test, try a 512K record at 10–12.5 MS/s and press **HOLD**. The plugin needs two field starts to estimate the field rate. With only one, you can get a picture and a line rate while **V** stays blank. Strong noise or a record close to 22 ms can give an incorrect result. This is a monochrome preview of a capture.

## Controls

| Where | Action |
| --- | --- |
| Settings | Press **MENU** on a parameter to edit it. Use **Left/Right** for fine changes or **Up/Down** for larger steps. Press **MENU** to keep the edit or **F4** to cancel. |
| DMM | **View** returns to the meter. The plugin follows the displayed value, including HOLD. QC takes priority over the plugin line. |
| Scope | **View** opens the picture. **F1** selects a parameter, the arrows adjust it and **F2** switches between fit and full screen. **MENU** returns to the panel. **F4** goes back one step. |
| Generator | **Send to generator** loads the table as an arbitrary waveform. Confirm on the instrument. The output stays off. Check the rate and level before turning it on. |

A plugin receives only the selected measurement or channel, or a request to create a table. It has no direct access to hardware, networking or files. Use plugins from sources you trust and check results against a known input. A valid checksum detects file damage but cannot identify the author.

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| No Plugins entry | Check the application build and the MCU. A version string alone cannot distinguish the v0.24.5 download from a later development build. |
| Missing file | Use the exact folder `/openosc/PLUGINS/`. The list holds 32 files. Keep names short, use the `.OPL` extension and reopen the panel. |
| Wrong API version | Use the SDK matching your firmware and rebuild from source. Both API version numbers must match. |
| Enable or Send to generator is refused | Press **MENU** on the instrument itself. Remote key commands cannot confirm either action. |
| No DMM value | Select the required function, turn off REL and check the input range. Disable QC if it occupies the result line. |
| No picture or the record changes too fast | Enable the channel named on the plugin panel, capture again and press **HOLD**. |
| Instruction limit exceeded | The host stopped the plugin. Share the input record, settings and plugin revision with the author. The SDK reports the busiest step. |

For the tool, API and your first C example, continue with [[Writing a Plugin]].
