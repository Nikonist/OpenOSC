Hold **MENU** for 1 s to open Settings. Choices apply when selected. Press **MENU** to keep a numeric edit or **F4** to cancel it. Settings are saved when you switch the device off, restart it or enter Recovery. While changes wait to be saved, the status line shows *Saved at power-off* or explains a storage problem. [[Controls]]

The top level spans two pages. From v0.24.7, STM32 and GD32H737 builds include **Plugins** after **Keys & tips**. **F1** and **F2** move between the pages, **F3** opens the language list and **F4** closes Settings.

| Row | What it holds |
| --- | --- |
| [Display](#display) | Brightness, menu contrast, status bar, appearance of each instrument |
| [Files & USB](#files--usb) | Screenshots, waveforms, Recovery, USB, storage, clearing files |
| [Device](#device) | Performance, power, About, storage, memory, calibration, restoring defaults |
| [Wireless Module](#language-and-wireless-module) | The optional ESP32 module |
| [Language](#language-and-wireless-module) | The interface language |
| [Keys & tips](#keys--tips) | Scope shortcuts, DMM function keys, menu keys, pop-ups, tooltips and the key guide |
| [[Plugins]] | Load an `.OPL` file, enable it locally, change its parameters or view the result |

Settings opened from a menu return to that menu. Rows that moved in 0.23.27 are listed in [Moved settings](https://github.com/bve/OpenOSC/wiki/Menu-Map#moved-settings).

**Plugin settings** stay in memory until you unload the plugin. For API 0.2, select **Save** to reuse the same settings and channel next time. Enable the plugin again after restarting. **Allow actions** lasts until you leave its picture. See the [plugin controls](https://github.com/bve/OpenOSC/wiki/Plugins#controls).

## Uptime

The header shows `Up HH:MM:SS`. It counts the time since the firmware started and updates every second while you read the menu. A restart starts the count again.

![Settings header showing the time since startup](https://raw.githubusercontent.com/bve/OpenOSC/main/.github/images/settings-uptime.png)

## Display

| Row | |
| --- | --- |
| Brightness | 10–100 % in 5 % steps |
| Menu contrast | **Theme** (default) or **High contrast** |
| Status bar → Top bar counter | Off, FPS (default) or the sample rate in the status bar |
| Status bar → Battery | Icon, estimated voltage (**Volts**) or estimated charge (**Percent**). See [Battery display](#battery-display) |
| Status bar → Clock indicator | Off (default) or On. Shows the letter of the running profile in the oscilloscope top bar, **L** 200/100, **B** 250/125, **M** 280/140, **H** 360/90 |
| Appearance → Theme → Reload theme JSON | Re-read `/openosc/UI/theme.json` after editing it on a computer |
| Appearance → Theme → Use built-in theme | Back to the built-in look |
| Appearance → Scope layout | Order of the waveform, the readouts and the soft keys. Same editor as **Analyze → Display → Layout** |
| Appearance → Scope colors | Color schemes and custom colors per element. Same editor as **Analyze → Display → Colors** |
| Appearance → DMM appearance | Colors, fonts and presets of the multimeter |
| Appearance → Reading digits size | **Normal** keeps the DMM unit alongside the digits. **Large** (default) puts it above the digits |
| Appearance → Generator layout | Order of the generator screen's blocks |

### Menu contrast

Choose **Settings → Display → Menu contrast → High contrast** for black menus, white text and an outlined selection. **Theme** uses the theme colors. This option applies to instrument menus, choice lists and the screenshot browser.

<img src="https://raw.githubusercontent.com/bve/OpenOSC/v0.21.18/.github/images/menu-high-contrast.png" width="320" alt="High-contrast menu with a black background, white text and a cyan selection outline">

### Battery display

**Percent** estimates charge from battery voltage, with 4.20 V mapped to 100 %. During charging, **Icon** shows `+` and the text modes normally show `CHG`. **Percent** shows `100%` if the voltage estimate reaches that point. [Charging FAQ](https://github.com/bve/OpenOSC/wiki/FAQ#battery-charging)

Use **Settings → Device → Power → Battery correction** to match the display to a reference voltage measurement. **Battery gain** corrects the slope by −10.0 to +10.0 % in 0.1 % steps, and **Battery offset** adds −250 to +250 mV in 5 mV steps. ↑/↓ take ten steps at once. The correction changes Volts, Percent and the icon's bars. Automatic low-battery shutdown uses the factory scale.

## Files & USB

| Row | |
| --- | --- |
| Screenshots | Built-in screenshot viewer ([[Screenshots and Captures]]) |
| Waveforms | Browse saved captures by name and size. F3 deletes the selected file after confirmation |
| Recovery / USB files | Restart into [[Recovery]], which shows the storage as a USB drive |
| USB → USB controller | Enabled (default), Disabled or Auto. [[USB and Remote Mode]] |
| USB → USB Remote | Let a computer control the device ([[USB and Remote Mode]]) |
| Storage | External Flash size, file system state, free space |
| Reload settings JSON | Re-read `settings.json` after editing it on a computer |
| Clear files → | **Clear screenshots**, **Clear waveforms**, **DMM CSV logs** and **Saved sessions**. Each asks for confirmation with **Cancel** selected. F4 stops a running deletion partway |

## Device

| Row | |
| --- | --- |
| Performance → Run mode | [[Performance Profiles]]. The choices name the CPU clock and the ADC maximum, 200/100, 250/125, 280/140 and 360/90. The clock changes at once and the choice is saved at power-off |
| Performance → Interleave CH1 | **Off**, **On: CH1 alone** or **Auto**. On the ZT703S Auto runs at 10 and 25 ns/div and the default is Off. On the ZT706S Auto follows the factory rules and is the default. The row shows whether interleaving is active or what it waits for, for example **CH2 on** or **Roll** |
| Performance → Record memory | 64K, 128K, 256K or 512K total points across the enabled channels. [Actual captured length](https://github.com/bve/OpenOSC/wiki/Oscilloscope#roll-mode-and-record-depth) |
| Performance → Restart device | Restart |
| Power → Backlight timeout | Off, 30 s, 60 s or 120 s |
| Power → Idle backlight | The dimmed level, Off or 5–25 % |
| Power → Auto power off | Switch off after 15, 30 or 60 min of inactivity. An active USB host, generator output or recording keeps the device on. Charging from a supply without a data host allows the timer to run |
| Power → Wake on measurement | Off (default), DMM, Scope or Both. [Wake criteria](#wake-on-measurement) |
| Power → Power-off hold | How long to hold REL/Power to switch off, 1 s, 1.5 s or 2 s (default) |
| Power → Generator → Generator at startup | **Off** (default) or **Restore last**. The row shows whether the next start turns the output on. An arbitrary waveform always starts with the output off |
| Power → Generator → 1 kHz reference | On (default) or Off. The automatic 1 kHz probe compensation square while the Scope is shown and the generator output is off. [Probe calibration output](https://github.com/bve/OpenOSC/wiki/Signal-Generator#probe-calibration-output) |
| Power → Battery correction | **Battery gain** and **Battery offset**. See [Battery display](#battery-display) |
| About | Firmware version, model, controller and library versions. GD32 builds show GD32H737VMT6. |
| Storage | External Flash size, file system state, free space |
| Memory | Static RAM and application flash use, and the GUI heap now and at its peak |
| Scope calibration | Zero, gain and interleave calibration. The ZT706S has an **Interleave offset** page with a manual offset and **Start measurement**. [[Calibration]] |
| Restore settings | Back to default settings (asks first) |

### Wake on measurement

**Settings → Device → Power → Wake on measurement** can treat certain measurements as activity. A qualifying event restores the working backlight level and restarts the idle power-off timer while the instrument is on.

- **DMM** uses a confirmed live reading that changes by at least 10 % of the current range. A range change sets a new reference. The dedicated mV modes are excluded.
- **Scope** uses a genuine trigger that produces a new record in Auto, Normal or Single. An Auto timeout, a forced capture or Roll does not count.
- **Both** selects these rules for the instrument currently on screen.

## Keys & tips

| Row | |
| --- | --- |
| Scope shortcuts → | AUTO, the holds and the scale keys of the oscilloscope. See [Scope shortcuts](#scope-shortcuts) |
| DMM function keys | Opens **Measurement → Function keys** with **Remember function** and **F2 priority**. [Remembering functions](https://github.com/bve/OpenOSC/wiki/Multimeter#remembering-functions) |
| Left key in menus | **Back** (default) or **Step**. See [[Controls]] |
| Adjustment pop-ups | Off (default), DMM, Scope or Both. A short pop-up with the new Scope value or DMM function |
| Tooltips → | Which kinds of notices to show. See [Tooltips](#tooltips) |
| Key guide | Each key tapped and held in the instrument you opened Settings from. Read only |

### Scope shortcuts

These choices work with either soft-key layout and are saved in the device settings.

| Row | Default | Other choices |
| --- | --- | --- |
| AUTO key | **Quick: tap setup**. Tap for Auto Setup, hold 2 s for Zoom & pan | **Classic: hold setup**. Tap to reset pan, hold 2 s for Auto Setup. A tap in either mode cancels a running Auto Setup |
| AUTO vertical offset | **Auto**. Auto Setup centres each waveform | **Keep 0 V**. Each channel keeps its 0 V line and Auto Setup only scales V/div around it |
| F2 hold | **Home view** | Choose a Scope shortcut |
| F4 hold | **Cursor settings** | Choose a Scope shortcut |
| Keep zoom | **Off** | **On** keeps the horizontal zoom through Auto Setup and timebase changes in HOLD |
| Pan direction | **Move view** | **Move waveform**. What ←/→ move in time views |
| Invert scale keys | **Off** | **On**. Up and Right select a smaller V/div and time/div on the Scale card |
| Swap CH1/CH2 | **Off** | **On** swaps the on-screen channel labels, colors and measurement columns |
| F1 hold | Probe / MATH | Choose a Scope shortcut |
| F3 hold | Pretrigger + Level 50% | Choose a Scope shortcut |

All four hold shortcuts share the same choices, including probe selection, coupling, home view, zoom and pan, trigger midpoint, cursors, measurements, acquisition, record memory, Recorder and Interleave CH1 where available. From v0.24.6, you can also assign **Protocol decoder** to any of the four keys. Hold the key on the waveform screen to open the decoder menu. Press **F4** to return.

**Acquisition** opens the timebase, memory and interleave controls. With **Cursor settings**, pressing **Back** returns to the oscilloscope with the first enabled cursor selected. [Oscilloscope keys](https://github.com/bve/OpenOSC/wiki/Oscilloscope#keys)

### Tooltips

In **Settings → Keys & tips → Tooltips**, switch **Usage tips**, **Action unavailable**, **Progress**, **Completions** and **Advisory warnings** on or off individually. All five are on by default. **Critical alerts** are always on.

Settings are stored in `/openosc/SETTINGS/settings.json`, with a copy in `/openosc/SETCOPY/` ([[Files on the Device]]).

## Language and Wireless Module

Choose **Language** on the top level, or press **F3** there, to switch the interface language. Each firmware file in the release's localized ZIP adds one language to English, for example `OpenOSC-Firmware-ZT703S-v0.23.31-en-de.OSC`. Install the file for your model and language. A matching Recovery installs the localized font pack from the firmware package. [Translating](https://github.com/bve/OpenOSC/blob/main/docs/TRANSLATING.md)

Open **Wireless Module** to manage the optional ESP32-C3 or ESP32-S3 module. [Wireless Module guide](https://github.com/bve/OpenOSC/wiki/Mod-ESP32-C3-Wireless-Module)
