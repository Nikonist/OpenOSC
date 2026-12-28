Run a sensor conversion, inspect a Scope capture or create a generator waveform by copying a single `.OPL` file to the instrument. **Hold MENU → Plugins** opens the plugin panel on the second page of Settings.

> [!IMPORTANT]
> Use [OpenOSC v0.24.7](https://github.com/bve/OpenOSC/releases/tag/v0.24.7) for API 0.2 on the ZT703S and ZT706S. The same `.OPL` files work on STM32 and GD32H737. For a converted instrument, follow the [GD32 build instructions](https://github.com/bve/OpenOSC/wiki/Mod-GD32H737-MCU-Replacement#build-the-images). Recovery only transfers files.

[Install a plugin](#install-a-plugin) · [Ten examples](#ten-examples) · [Controls](#controls) · [Troubleshooting](#troubleshooting) · [[Writing a Plugin]]

## Downloads

The wiki hosts these optional downloads separately from the firmware. Use the examples ZIP to try a plugin or the SDK ZIP to build your own.

| Plugin API 0.2 | What's inside |
| --- | --- |
| [Ten ready-to-use plugins](https://raw.githubusercontent.com/wiki/bve/OpenOSC/downloads/plugins/dab723a8/OpenOSC-Plugin-Examples-v0.2.zip) | A folder named `openosc/PLUGINS` with ten compiled `.OPL` files. No compiler needed. |
| [Developer SDK](https://raw.githubusercontent.com/wiki/bve/OpenOSC/downloads/plugins/dab723a8/OpenOSC-Plugin-SDK-v0.2.zip) | C headers, source code for all ten examples, the command-line tool and offline documentation. |
| [SHA-256 checksums](https://raw.githubusercontent.com/wiki/bve/OpenOSC/downloads/plugins/dab723a8/SHA256SUMS) | Check both ZIPs against the downloads for [this SDK revision](https://github.com/bve/OpenOSC/tree/v0.24.7/sdk/plugins). |

API 0.2 also runs 0.1 packages. If you use v0.24.6 on STM32, stay with the [five original examples](https://raw.githubusercontent.com/wiki/bve/OpenOSC/downloads/plugins/67979656/OpenOSC-Plugin-Examples-v0.1.zip) and the [0.1 SDK](https://raw.githubusercontent.com/wiki/bve/OpenOSC/downloads/plugins/67979656/OpenOSC-Plugin-SDK-v0.1.zip).

> [!WARNING]
> **OpenOSC is in active development.** I tested the examples on a computer and used synthetic inputs on a ZT703S with STM32 and a ZT706S with GD32H737 during development. I also ran the tube digits from SPI flash on the GD32H737 ZT706S. Check readings against a known input.

## Install a plugin

1. Unzip the [example pack](https://raw.githubusercontent.com/wiki/bve/OpenOSC/downloads/plugins/dab723a8/OpenOSC-Plugin-Examples-v0.2.zip). Start with `PRESSURE.OPL` to convert a DC voltage into a second reading in bar.
2. Hold **MENU**, then choose **Plugins**. Opening the panel creates `/openosc/PLUGINS/` on SPI flash. Press **F4** to leave the panel before transferring files.
3. Use one of the transfer methods below. Copy the individual `.OPL` files into the folder. The ZIP stays on the computer.
4. In **Settings → Plugins → File**, select `PRESSURE.OPL`. The instrument checks the file and shows its settings.
5. Choose **Enable**. Check the name, revision and ID in the confirmation. Move from **Cancel** to **Enable** and press **MENU on the instrument**.
6. Choose **View**, then select **DC V** on the DMM. With the default settings, a reading of **2.500 V** gives **5.00 bar** below the original reading.

| Transfer method | Steps |
| --- | --- |
| USB drive | Open **Settings → Files & USB → Recovery / USB files**. On the computer, open `openosc/PLUGINS` on the [[Recovery]] drive, copy the files, eject the drive and start the application. See [USB precautions](https://github.com/bve/OpenOSC/wiki/USB-and-Remote-Mode). |
| Optional [Wireless Module](https://github.com/bve/OpenOSC/wiki/Mod-ESP32-C3-Wireless-Module) | In the web admin, open **Files**, select `/openosc/PLUGINS` and upload the files. If Scope is rolling or waiting for a trigger, press **HOLD** first. |

One plugin runs at a time. **Disable** stops it. Close the panel before removing its file. After a restart, select and enable it again. For a 0.2 plugin, use **Save** to keep the numeric settings and input channel for that package. A new package starts with its own defaults. Capture presets and permissions always start off.

On GD32H737 the browser and active plugins use the second display buffer. You may see tearing or a brief pause during screenshot transfers. Disable the plugin and close the browser to use the image viewer and double buffering again.

<a id="five-examples"></a>

## Ten examples

The links open the C source and the matching `plugin.json`. Both models use the same files.

| File and source | Input | Try this |
| --- | --- | --- |
| [PRESSURE.OPL](https://github.com/bve/OpenOSC/tree/v0.24.7/sdk/plugins/examples/pressure) | DMM, DC V | Set the input and output endpoints for your sensor. The defaults map 0.5–4.5 V to 0–10 bar. Outside that range the result is blank. |
| [NTC.OPL](https://github.com/bve/OpenOSC/tree/v0.24.7/sdk/plugins/examples/ntc) | DMM, resistance | Enter the nominal resistance at 25 °C in **kΩ** and the beta value in kelvin. With 10 kΩ and 3950 K, a reading of 10 kΩ gives 25.0 °C. |
| [CONTINUITY.OPL](https://github.com/bve/OpenOSC/tree/v0.24.7/sdk/plugins/examples/continuity) | DMM, continuity | Choose a threshold in Ω. Set **Signal 0-3** to 0 for off, 1 for yellow, 2 for white or 3 for a top band. |
| [TUBES.OPL](https://github.com/bve/OpenOSC/tree/v0.24.7/sdk/plugins/examples/tubes) | DMM, digits | Adjust **Glow %** and **Unlit wires %**. The instrument still draws the signs, decimal point and units. |
| [MAP.OPL](https://github.com/bve/OpenOSC/tree/v0.24.7/sdk/plugins/examples/map) | Scope | Stack timed slices, or set **Records** to 1 for one row per capture with the newest at the bottom. Set **Align trigger** to 1 to align the rows. |
| [MASK.OPL](https://github.com/bve/OpenOSC/tree/v0.24.7/sdk/plugins/examples/mask) | Scope | Compare captures with a reference. Adjust the margin in codes and columns. Press **F3** to learn a new reference. |
| [COLOUR.OPL](https://github.com/bve/OpenOSC/tree/v0.24.7/sdk/plugins/examples/colour) | Scope | Inspect composite video. **F3** cycles through greyscale, fast colour and high quality. |
| [BARS.OPL](https://github.com/bve/OpenOSC/tree/v0.24.7/sdk/plugins/examples/bars) | Generator | Generate one repeating monochrome video test line. Choose steps, a ramp, bursts or white. The signal has no field sync or colour carrier. |
| [CVBS.OPL](https://github.com/bve/OpenOSC/tree/v0.24.7/sdk/plugins/examples/cvbs) | Scope, CH1 | Inspect a composite video recording with PAL or NTSC timing. The preview shows brightness and reports line and field rates. |
| [HARMONICS.OPL](https://github.com/bve/OpenOSC/tree/v0.24.7/sdk/plugins/examples/harmonics) | Generator | Create a sine with a third harmonic. Change **Level %** from 10 to 20, inspect the preview, then use **Send to generator** with the output off. |

### Visual continuity and tube digits

| Yellow contact indication in the simulator | Tube digits on a ZT706S with GD32H737 |
| --- | --- |
| ![Continuity at 8.4 ohms](https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/plugins/continuity.png) | ![Nixie tube digits on the meter](https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/plugins/tubes-gd32.png) |

Continuity follows live resistance even during HOLD. The default cue appears below 50 Ω. The DMM chip reports resistance separately from its beeper, so the visual cue may appear slightly later.

### Read a Scope picture

| MAP · 1,050 Hz sine with 1 ms rows | CVBS · PAL test pattern |
| --- | --- |
| ![Diagonal bands show a change in phase from row to row](https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/plugins/map.png) | ![PAL luminance steps, bright on the left and dark on the right](https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/plugins/pal.png) |

These images come from the SDK's synthetic signals. [Reproduce them on a computer](https://github.com/bve/OpenOSC/wiki/Writing-a-Plugin#try-the-examples).

**MAP** in slice mode reads each row from left to right. The next row starts one interval later. A repeating signal aligned to that interval forms vertical bands. Here the sine advances by 1.05 cycles per row, so the bands slope.

**CVBS** needs 6–30 MS/s and at least 22 ms of signal. For a first test, try a 512K record at 10–12.5 MS/s and press **HOLD**. The plugin needs two field starts to estimate the field rate. With only one, you can get a picture and a line rate while **V** stays blank. Strong noise or a record close to 22 ms can give an incorrect result. This is a monochrome preview of a capture.

### Mask testing and colour video

| A synthetic sine within the mask | Synthetic PAL colour bars |
| --- | --- |
| ![White signal within cyan limits](https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/plugins/mask.png) | ![Decoded PAL colour bars](https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/plugins/pal-colour.png) |

**MASK** learns the first complete capture. White samples are inside the band and red ones are outside. To use a stored trace instead, set **Use REF** to 1. The plugin looks for the on-screen reference and then for `MASK.REF` beside `MASK.OPL`. [Create a reference on a computer](https://github.com/bve/OpenOSC/blob/v0.24.7/docs/PLUGINS.md#test-a-signal-against-a-mask).

Set **HOLD on fail** to 1 to stop on a failure. For a log, choose 1 for failures or 2 for all checks. Confirm **Allow actions** on the instrument before opening **View**. Permissions end when you leave the picture. Only complete captures count. An incoming record can interrupt the previous one in RUN.

**COLOUR** accepts 6–36 MS/s. Use **Capture** to try a temporary 512K record at 2 ms/div for a field or 500 µs/div for detailed timing. The preview falls back to monochrome when the rate cannot resolve the colour carrier. [Video settings](https://github.com/bve/OpenOSC/blob/v0.24.7/docs/PLUGINS.md#inspect-video).

## Controls

| Where | Action |
| --- | --- |
| Settings | Press **MENU** on a parameter to edit it. Use **Left/Right** for fine changes or **Up/Down** for larger steps. Press **MENU** to keep the edit or **F4** to cancel. |
| DMM | **View** returns to the meter. Scalar plugins follow the displayed value, including HOLD. QC takes priority over the plugin line. |
| Scope | **View** opens the picture. **F1** selects a parameter, the arrows adjust it and **F2** switches between fit and full screen. **F3** sends a key event when supported. **MENU** returns to the panel. **F4** goes back one step. |
| Generator | **Send to generator** loads the table as an arbitrary waveform. Confirm on the instrument. The output stays off. Check the rate and level before turning it on. |

**Enable**, **Allow actions**, **Save** and **Send to generator** require a local key. On a GD32H737 ZT703S, the generator has PWM output only. You can preview the point count but cannot send the table.

Plugins receive data through the host. They have no direct access to hardware, networking or files. Choose sources you trust. A checksum detects file damage but cannot identify the author.

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| No Plugins entry | Check the second page of Settings. Use v0.24.7 on both processors or v0.24.6 on STM32 with API 0.1. |
| Missing file | Use the exact folder `/openosc/PLUGINS/`. The list holds 32 files. Keep names short, use the `.OPL` extension and reopen the panel. |
| Wrong API version | Upgrade to v0.24.7 for API 0.2, or use the 0.1 examples with v0.24.6 on STM32. |
| Enable or Send to generator is refused | Press **MENU** on the instrument itself. Remote key commands cannot confirm either action. |
| No DMM value | Select the required function, turn off REL and check the input range. Disable QC if it occupies the result line. |
| No picture or the record changes too fast | Enable the channel named on the plugin panel, capture again and press **HOLD**. |
| Instruction limit exceeded | The host stopped the plugin. Share the input record, settings and plugin revision with the author. The SDK reports the busiest step. |

For the tool, API and your first C example, continue with [[Writing a Plugin]].
