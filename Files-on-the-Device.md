OpenOSC keeps all its files on the device's 16 MiB external Flash (larger chips: [[Larger NOR Flash|Mod-Larger-NOR-Flash]]), in a FAT file system, under `/openosc`. The microcontroller's internal Flash holds only the firmware. Open [[Recovery]] to see the storage as a USB drive on a computer.

| Folder | Contents |
| --- | --- |
| `UPDATE/` | Firmware files (`.OSC`) waiting to be installed by [[Recovery]] |
| `BOOT.RGB` | Optional [startup image](#custom-startup-image) directly inside `/openosc/` |
| `FONTS/` | Language font pack installed by Recovery with a bilingual application |
| `SETTINGS/` | `settings.json`: all settings; `boot.json`: startup safety record |
| `SETCOPY/` | A copy of `settings.json`, written when the settings are saved |
| `UI/` | `theme.json` and its icons |
| `CALIBRATION/` | Your oscilloscope corrections ([[Calibration]]) |
| `SCREENSHOTS/` | `SCRnnnnn-XXXXXXXX.PNG` screenshots. The viewer also opens earlier BMP files |
| `CAPTURES/` | Waveforms as `CAPnnnnn.CSV.GZ` and `CAPnnnnn.RAW.GZ`. **Files & USB → Waveforms** also lists and deletes earlier `.CSV` and `.RAW` exports. [[Screenshots and Captures]] |
| `LOGS/` | `DMMnnnnn.CSV` live logs and `SESnnnnn.CSV` session logs |
| `DECODE/` | `DECnnnnn.CSV` decoded events |
| `FRA/` | `FRAnnnnn.CSV` Bode sweeps |
| `AWG/` | Single-column CSV tables for arbitrary waveform generation on both models. [[Signal Generator]] |
| `PLUGINS/` | Up to 32 visible `.OPL` files on both processors. Place a mask reference beside its package as `MASK.REF`. See [[Plugins]]. |
| `BACKUP/` | The boot block backup made in Recovery |

Close the plugin panel before changing files in `/openosc/PLUGINS/`. An uploaded file runs only after you select it and confirm **Enable** at the instrument.

## Custom startup image

The application can show your own 320 × 240 image. From the [repository](https://github.com/bve/OpenOSC) root, use Python with Pillow 9.1 or later to convert a PNG or JPEG.

```sh
python3 scripts/make_boot_splash.py my-image.png
```

1. Open [[Recovery]] with **F2** at startup or **Settings → Files & USB → Recovery / USB files**.
2. Copy the generated file to **`/openosc/BOOT.RGB`**. The converter fits the image to the display, pads unused space with black and packages the RGB565 pixels for verification.
3. Safely eject the USB drive and start the application.

The built-in dark Signal splash appears while the disk starts. The application replaces it once the file passes verification. If the disk or file is unreadable or validation fails, the built-in splash stays. Delete `BOOT.RGB` to restore the default. Recovery keeps its own startup screen.

## Editing JSON files

`settings.json` and `theme.json` are plain JSON and can be edited on a computer. After copying them back, use **Settings → Files & USB → Reload settings JSON** or **Settings → Display → Appearance → Theme → Reload theme JSON**, or restart.

- Missing keys get their default values.
- Settings and the theme are saved when you switch the device off, restart it or enter Recovery.
- A damaged `settings.json` is renamed to `.bad`. OpenOSC then loads its previous version, the copy in `SETCOPY/` or that copy's previous version, and uses defaults only when none of them is valid. A storage error stops the load, and the file stays as it is.
- A damaged `theme.json` is renamed to `.bad` and replaced with defaults.
- OpenOSC keeps recent writes in a 4 KiB RAM cache and writes them out on an orderly power-off, when a file is closed and after a quiet period. Plain waveform captures and multimeter logs can keep their `.TMP` name after a write error. Compressed waveform saves remove the temporary archive if they run out of space. Multimeter logs sync every 60 s.
- Writes are atomic: the previous version is kept as `*.previous.json` until the new one is complete.

The oscilloscope shortcuts are in `settings.json` under `scope.keys`:

| Key | Values |
| --- | --- |
| `auto` | `quick`, `classic` |
| `f1_hold`, `f2_hold`, `f3_hold`, `f4_hold` | All four keys accept the same actions. Use `decoder` for the protocol decoder. Read the list with `SYST:SET:KEYS? "scope.keys.f1_hold"`. |

The trigger holdoff is stored in `scope.trigger.holdoff_us` in microseconds. An omitted value means Off.

For a 10000:1 probe, the selected channel under `scope.channels` has `probe_numerator: 10000` and `probe_denominator: 1`. The working zoom in `theme.json` is stored as the ratio of `plot.zoom` to `plot.zoom_out`, and the horizontal position as `plot.pan_ppb`.

In STOP, use **Position** to move a channel or **Horizontal position** to shift the trace. RUN keeps those adjustments. Changes made in **Zoom & pan** only affect the held view. The samples stay unchanged.

From 0.21.7, a customized Bode setup is stored under `scope.bode` in `settings.json`. Frequency choices are in Hz, with `"limit"` for the generator's current limit. With no Bode section, OpenOSC uses the default sweep setup. [[Bode Analyzer]]

The battery display correction is stored in `settings.json` as `power.battery_gain_permille` (−100 to 100) and `power.battery_offset_mv` (−250 to 250). Both default to 0. `display.tooltips_off` is a mask of the hidden tooltip categories. A value of 0, the default, shows all categories. The category switches are available in [[Settings Menu]].

<a name="settings-added-in-the-0220-pre-release"></a>

### Acquisition, power and USB

| File | Key | Values |
| --- | --- | --- |
| `settings.json` | `scope.measure_short_window_counter` | Boolean. Default `false` |
| `settings.json` | `power.wake` | `"off"` (default), `"dmm"`, `"scope"`, `"both"` |
| `settings.json` | `usb.controller` | `"disabled"`, `"enabled"` (default), `"auto"` |
| `theme.json` | `plot.counter.estimate` | `0` for No signal (default), `1` for Trace f (~) |
| `theme.json` | `plot.counter.timed` | `0` for Gate (default), `1` for Timed edges |

Before loading older firmware, save an **Enabled** or **Disabled** USB controller choice if you have been using **Auto**. [Downgrade instructions](https://github.com/bve/OpenOSC/wiki/Updating#settings-are-kept)

<a name="theme-key-added-in-the-02210-pre-release"></a>

### Grid

| File | Key | Values |
| --- | --- | --- |
| `theme.json` | `plot.square_grid` | `true` for the 10 × 6 [square grid](https://github.com/bve/OpenOSC/wiki/Oscilloscope#square-grid). Written only while the option is on. A theme without the key uses the default 10 × 8 grid |

<a name="settings-added-in-the-02211-pre-release"></a>

### Video, DMM and frequency counter

| File | Key | Values |
| --- | --- | --- |
| `settings.json` | `scope.trigger.type` | Adds `"video"` |
| `settings.json` | `scope.trigger.video_standard` | `"pal"` (default, also used for SECAM) or `"ntsc"` |
| `settings.json` | `scope.trigger.video_event` | `"any_field"` (default), `"field_1"`, `"field_2"`, `"any_line"` or `"line"` |
| `settings.json` | `scope.trigger.video_line` | 1–625 for PAL/SECAM or 1–525 for NTSC. Default 1 |
| `settings.json` | `meter.remember_function` | Boolean. Default `false`. Written only while on |
| `settings.json` | `meter.trend_span_s` | 10, 30, 60, 120, 300, 600, 1800 or 3600 seconds. Default 60 |
| `theme.json` | `plot.counter.decimals` | 2–6 decimal places. A theme without the key uses Auto |

Longer DMM trend windows of 3, 6, 12 and 24 hours use `meter.trend_span_long_s`. The shorter field stays compatible with older firmware.

### Density duration

| File | Key | Values |
| --- | --- | --- |
| `theme.json` | `plot.channels[].density_duration_ms` | 100, 200, 300, 1000 or 3000 for the channel's color density. An omitted key uses Auto |

## If the file system is damaged

[[Recovery]] can check and repair FAT (**CHECK / REPAIR FAT**) and, as a last resort, format the storage (**FORMAT EXTERNAL DISK**, which deletes all files including your calibration files).

### Plugin files

**Save** stores the numeric settings and input channel of a 0.2 package in `/openosc/SETTINGS`. Plugins start disabled after a restart. With **Allow actions** confirmed, a plugin can request a result log in `/openosc/LOGS/OPLnnnnn.CSV`. The firmware limits plugin logs to 256 KiB per boot.
