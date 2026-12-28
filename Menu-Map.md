OpenOSC menus and panels on one page. The options below include changes through [v0.24.7](https://github.com/bve/OpenOSC/releases/tag/v0.24.7). Each branch shows how to get there, and values in `[ ]` are the choices of a row. Moving through menus is described in [[Controls]]. A shorter task list is in [Menu shortcuts](https://github.com/bve/OpenOSC/blob/main/docs/MENU_SHORTCUTS.md).

- `→` marks a sub-page.
- `(703)` and `(706)` mark rows that exist on one model only.
- Rows marked *action* run when you press **MENU**.
- **Keys & tips → Key guide** in Settings shows what each key does in the instrument you came from, including holds and your own shortcuts.

Since 0.23.27 the instrument menus are grouped by task. If you know an older path, the [Moved settings](#moved-settings) table shows where it went.

<a name="settings-hold-menu-for-1-s"></a>

## Settings (hold MENU)

**F1** and **F2** step through the pages of rows. On the top level, **F3** opens the language list. **F4** returns to the row you came from.

```
Settings
├── Display →
│   ├── Brightness ........................ 10–100 %
│   ├── Menu contrast ..................... [Theme | High contrast]
│   ├── Status bar →
│   │   ├── Top bar counter ............... [Off | FPS | Sample rate]
│   │   ├── Battery ....................... [Icon | Volts | Percent]
│   │   └── Clock indicator ............... [Off | On]  L/M/H profile letter in the Scope top bar
│   └── Appearance →
│       ├── Theme →
│       │   ├── Reload theme JSON ......... action
│       │   └── Use built-in theme ........ action
│       ├── Scope layout .................. opens the Scope layout editor
│       ├── Scope colors .................. opens the Scope color editor
│       ├── DMM appearance ................ opens the DMM appearance editor
│       ├── Reading digits size ........... [Normal | Large]
│       └── Generator layout .............. order of the generator screen's blocks
├── Files & USB →
│   ├── Screenshots ....................... screenshot viewer
│   ├── Waveforms ......................... saved captures, F3 deletes the selected file
│   ├── Recovery / USB files .............. action, restarts into Recovery
│   ├── USB →
│   │   ├── USB controller ................ [Disabled | Enabled | Auto]
│   │   └── USB Remote .................... action
│   ├── Storage ........................... storage size, file system, free space
│   ├── Reload settings JSON .............. action
│   └── Clear files →
│       ├── Clear screenshots ............. action (asks first)
│       ├── Clear waveforms ............... action (asks first)
│       ├── DMM CSV logs .................. action (asks first)
│       └── Saved sessions ................ action (asks first)
├── Device →
│   ├── Performance →
│   │   ├── Run mode ...................... [CPU 200 MHz ADC 100 | CPU 250 MHz ADC 125 | CPU 280 MHz ADC 140 | CPU 360 MHz ADC 90]
│   │   ├── Interleave CH1 ................ [Off | On: CH1 alone | Auto: CH1, 10/25 ns]  (703)
│   │   │                                   [Off | On: CH1 alone | Auto: factory rules]  (706)
│   │   ├── Record memory ................. [64K | 128K | 256K | 512K total points]
│   │   └── Restart device ................ action
│   ├── Power →
│   │   ├── Backlight timeout ............. [Off | 30 s | 60 s | 120 s]
│   │   ├── Idle backlight ................ [Off | 5 % | 10 % | 15 % | 20 % | 25 %]
│   │   ├── Auto power off ................ [Off | 15 min | 30 min | 60 min]
│   │   ├── Wake on measurement ........... [Off | DMM | Scope | Both]
│   │   ├── Power-off hold ................ [1 s | 1.5 s | 2 s]
│   │   ├── Generator →
│   │   │   ├── Generator at startup ...... [Off | Restore last]
│   │   │   └── 1 kHz reference ........... [Off | On]  automatic probe compensation square
│   │   └── Battery correction →
│   │       ├── Battery gain .............. −10.0 to +10.0 %, 0.1 % steps
│   │       └── Battery offset ............ −250 to +250 mV, 5 mV steps
│   ├── About ............................. version, model, libraries
│   ├── Storage ........................... storage size, file system, free space
│   ├── Memory ............................ RAM, application flash, GUI heap now and at peak
│   ├── Scope calibration →
│   │   ├── Hardware zero (PWM) ........... action
│   │   ├── Software zero ................. action
│   │   ├── Gain →
│   │   │   ├── Channel ................... [CH1 | CH2]
│   │   │   ├── V/div ..................... 20 mV … 10 V
│   │   │   ├── Probe ..................... shown, the channel's probe
│   │   │   ├── Reference at tip .......... number, 1 mV resolution
│   │   │   ├── Reference step ............ [1 mV | 10 mV | 100 mV | 1 V | 10 V]
│   │   │   ├── Expected span ............. shown
│   │   │   ├── Gain in force ............. shown
│   │   │   ├── Factory gain .............. shown, CH1 and CH2
│   │   │   ├── Start measurement ......... action
│   │   │   ├── Match to other channel .... wizard, both channels on one square wave
│   │   │   └── Use factory gain .......... action
│   │   ├── Interleave offset ............. action, measure with CH1 grounded  (703)
│   │   ├── Interleave gain & timing ...... wizard, sine tones on CH1  (703)
│   │   ├── Interleave offset →  (706)
│   │   │   ├── Offset .................... ±16 codes, 0.1 steps
│   │   │   ├── In force, Saved ........... shown
│   │   │   ├── Start measurement ......... action, CH1 grounded
│   │   │   ├── Save ...................... action
│   │   │   ├── Cancel .................... action
│   │   │   └── Reset to factory .......... action
│   │   ├── Reload calibration JSON ....... action
│   │   └── Use factory zero .............. action
│   └── Restore settings .................. action (asks first)
├── Wireless Module ....................... the module's own menu
├── Language .............................. English and the second language of the installed package
├── Keys & tips →
│   ├── Scope shortcuts →
│   │   ├── AUTO key ...................... [Quick: tap setup | Classic: hold setup]
│   │   ├── AUTO vertical offset .......... [Auto | Keep 0 V]
│   │   ├── F2 hold ....................... shortcut, default Home view
│   │   ├── F4 hold ....................... shortcut, default Cursor settings
│   │   ├── Keep zoom ..................... [Off | On]
│   │   ├── Pan direction ................. [Move view | Move waveform]
│   │   ├── Invert scale keys ............. [Off | On]
│   │   ├── Swap CH1/CH2 .................. [Off | On]
│   │   ├── F1 hold ....................... shortcut, default Probe / MATH
│   │   └── F3 hold ....................... shortcut, default Pretrigger + Level 50%
│   ├── DMM function keys ................. opens Measurement → Function keys
│   ├── Left key in menus ................. [Back | Step]
│   ├── Adjustment pop-ups ................ [Off | DMM | Scope | Both]
│   ├── Tooltips →
│   │   ├── Usage tips .................... [Off | On]
│   │   ├── Action unavailable ............ [Off | On]
│   │   ├── Progress ...................... [Off | On]
│   │   ├── Completions ................... [Off | On]
│   │   ├── Advisory warnings ............. [Off | On]
│   │   └── Critical alerts ............... always on
│   └── Key guide ......................... each key tapped and held, for the instrument you came from
└── Plugins → ............................. STM32 and GD32H737
    ├── File .............................. .OPL files in /openosc/PLUGINS
    ├── Enable / Disable .................. local confirmation to enable
    ├── View / Send to generator .......... depends on the plugin
    ├── Allow actions ..................... for plugins that request actions
    ├── Capture ........................... video capture presets
    ├── Parameters ........................ up to 12 for API 0.2 block plugins
    ├── Name
    ├── Input ............................. select CH1 or CH2 for an API 0.2 Scope plugin
    └── Save .............................. remember settings and channel
```

**Storage** appears in both Files & USB and Device. **Back** returns to the page you opened it from. See [[Settings Menu]], [[Performance Profiles]], [[Calibration]], [[USB and Remote Mode]] and the [Wireless Module guide](https://github.com/bve/OpenOSC/wiki/Mod-ESP32-C3-Wireless-Module).

Assign **Protocol decoder** to any F1–F4 hold shortcut to open the decoder menu directly. See [Scope shortcuts](https://github.com/bve/OpenOSC/wiki/Settings-Menu#scope-shortcuts).

See [[Writing a Plugin]] to build your own plugin and [[Plugins]] to load it on the instrument.

## Oscilloscope

In the Channel, Trigger and Analyze menus the bottom keys offer shortcuts while you browse the rows.

| Open menu | F1 | F2 | F3 | F4 |
| --- | --- | --- | --- | --- |
| Channel | Measurements | Probe ratio | Settings | Back |
| Trigger | Measurements | Set trigger level to 50% | Settings | Back |
| Analyze | Measurements | Cursor settings | Settings | Back |
| Analyze → Display | | Cursor settings | | Back |

**F3** opens Settings from the top level of Channel, Trigger or Analyze. On a sub-page such as **Trace** or **Timing** it has no shortcut.

<a name="channel-panel-f1-or-f2-then-menu"></a>

### Channel (F1 or F2, then MENU)

Hold **F1** to open the **Probe** list directly. When MATH is shown, F1 or F2 can also select the MATH trace. MENU or a held F1 then opens **Analyze → Display → MATH**.

```
CHANNEL
├── Channel ............................... [CH1 | CH2]
├── Enabled ............................... [Off | On]  shows the record points each channel gets
├── Coupling .............................. [DC | AC]
├── Type .................................. [Voltage | Current]
├── Probe ................................. [1:1 | 10:1 | 20:1 | 50:1 | 100:1 | 200:1 | 500:1 | 1000:1 | 10000:1]
│                                           or [100 | 10 | 1 mV/A] for Current
├── Scale / div ........................... 20 mV … 10 V, multiplied by the probe ratio
├── Analog zero ........................... 0–160, hardware zero for the next captures
├── Invert ................................ [Off | On]
├── Trace →
│   ├── CHn visible ....................... [Off | On]
│   ├── Trace brightness .................. 10–100 %
│   ├── Density ........................... [Off | Colors | Mono | Phosphor | Phosphor auto | Phosphor soft]
│   ├── Density duration .................. [Auto | 0.1 s | 0.2 s | 0.3 s | 1 s | 3 s]  (Colors)
│   └── Density color ..................... [Channel | color swatches]  (Mono and the Phosphor modes)
└── Digital adjustments →
    ├── CHn digital gain .................. 1 %, 25 %, 50 %, 75 %, then 100 % … 6400 %
    └── CHn digital offset ................ moves only the drawn trace
```

<a name="trigger-panel-f3-then-menu"></a>

### Trigger (F3, then MENU)

The first F3 press selects the Trigger card. Further presses cycle **Auto**, **Normal** and **Single**. On the card ↑/↓ adjust the level and ←/→ adjust pretrigger. Hold F3 to set pretrigger to 50 % and the level to the signal midpoint when a completed capture is available.

```
TRIGGER
├── Source ................................ [CH1 | CH2]
├── Type .................................. [Edge | Pulse width | Runt | Rise/fall time | Video]
├── Edge / Polarity / Slope ............... [Rising | Falling], [Positive | Negative] or [Rise | Fall]
├── Level or High level ................... number
├── Low level ............................. number  (Runt and Rise/fall time)
├── Trigger 50% ........................... action
├── Mode .................................. [Auto | Normal | Single]
├── Noise reject .......................... [Off | On]
├── Holdoff ............................... Off or 100 µs to 10 s
├── Pretrigger ............................ 0–100 %, 2.5 % steps
├── Center trigger ........................ action, trigger mark to the centre and pretrigger 50 %
├── Rearm Single .......................... action
├── Timing →  (Pulse width, Runt, Rise/fall time)
│   ├── Time .............................. [Less than | More than | Between | Outside | Any (Runt)]
│   ├── Lower limit ....................... number  (More than, Between, Outside)
│   └── Upper limit ....................... number  (Less than, Between, Outside)
└── Video →  (Video)
    ├── Standard .......................... [PAL/SECAM | NTSC]
    ├── Sync on ........................... [Any field | Field 1 | Field 2 | Any line | Line]
    └── Line .............................. line number  (Sync on Line)
```

Trigger types and limits are explained in [Scope trigger types](https://github.com/bve/OpenOSC/blob/main/docs/SCOPE_TRIGGERS.md).

### Zoom & pan (hold AUTO in Quick mode)

In Y-T or Y-T+FFT with a captured record, ↑/↓ zoom the visible window and ←/→ pan. F4 returns to the previous card and keeps the adjusted view, with `ZOOM` or `PAN` shown on the plot. Hold F2 to reset the view. The same settings are in **Analyze → Display → Zoom & pan**.

### Analyze (F4, or MENU from the Cursor card)

With cursors on, F4 selects the next cursor line, and MENU on the Cursor card opens Analyze.

```
ANALYZE
├── Display →
│   ├── View .............................. [Y-T | X-Y | FFT | Y-T+FFT | Waterfall]
│   ├── Trace →
│   │   ├── Trace style ................... [Vectors | Points | Envelope]
│   │   ├── Samples ....................... [Peak | HD mean | Auto (HD/Peak)]
│   │   ├── Interpolation ................. [Linear | Sinc | Spline]
│   │   ├── Average ....................... [1 | 4 | 16 | 64]
│   │   ├── Peak hold ..................... [Off | On]
│   │   └── Glow .......................... [Off | On]
│   ├── Grid →
│   │   ├── Grid .......................... [Full | Major | Axes | None]
│   │   ├── Square grid ................... [Off | On]  10 × 6 square divisions
│   │   └── Grid brightness ............... 0–100 %
│   ├── MATH →
│   │   ├── MATH .......................... [Off | CH1+CH2 | CH1-CH2]
│   │   └── MATH coupling ................. [DC | Remove DC]
│   ├── Zoom & pan →
│   │   ├── Zoom .......................... [1x | 2x | 4x … 256x]  Zoom & pan can also show factors below 1x
│   │   ├── Horizontal position ........... −1000 to +1000 thousandths of the record (←/→ 1, ↑/↓ 25)
│   │   ├── Center trigger ................ action
│   │   └── Reset pan ..................... action
│   ├── Layout ............................ order of the waveform, the readouts and the soft keys
│   ├── Colors ............................ color schemes and custom RGB per element
│   ├── FFT settings →
│   │   ├── FFT source .................... [Off | CH1 | CH2]  enabled channels only
│   │   ├── FFT window .................... [Rectangular | Hann | Hamming | Blackman]
│   │   ├── FFT scale ..................... [Linear | dBFS]
│   │   ├── FFT remove DC ................. [Off | On]
│   │   ├── FFT full rate ................. [Off | On]
│   │   ├── FFT averages .................. [Off | 4 | 16 | 64]
│   │   └── THD ........................... [Off | On]
│   ├── Cursor settings →
│   │   ├── Channel ....................... [CH1 | CH2]
│   │   ├── Time cursors .................. [Off | On]  (Frequency cursors in FFT)
│   │   ├── Voltage cursors ............... [Off | On]  (Level cursors in FFT)
│   │   ├── Cursor A time, Cursor B time .. position in thousandths of the plot
│   │   └── Cursor a level, Cursor b level
│   └── History →
│       ├── Persistence ................... [0 ms | 250 ms | 500 ms | 1000 ms | 5000 ms | 10000 ms | Infinite]
│       ├── Channel ....................... [CH1 | CH2]
│       ├── Capture CHn reference ......... action
│       └── Clear history and reference ... action
├── Acquisition →
│   ├── Time / div ........................ 10 ns … 20 s
│   ├── Record memory ..................... [64K | 128K | 256K | 512K total points]
│   ├── Deep memory ....................... [Longer record | Higher sample rate]
│   ├── Rolling ........................... [Off | Auto]
│   ├── Interleave CH1 .................... same choices as Settings → Device → Performance
│   ├── Captured .......................... shown, sample count per channel
│   └── Sample rate ....................... shown, rate of the last capture
├── Measurements →
│   ├── Channel ........................... [CH1 | CH2]  selects whose readouts the rows edit
│   ├── CHn readout 1–4 ................... [Frequency | Peak to peak | RMS | Period | Mean | Minimum | Maximum |
│   │                                        AC RMS | Duty | Pulses (rising edges) | Off | Hardware frequency / FCNT |
│   │                                        Amplitude (Top - Bottom) | Top (robust high) | Bottom (robust low)]
│   ├── Measure over ...................... [Screen (visible window, fast) | Full record (every point)]
│   ├── Short window f/T .................. [Off | From the counter]
│   └── Frequency counter →
│       ├── Counter ....................... [Off | CH1 | CH2]
│       ├── Readings averaged ............. [1 | 3 | 10]
│       ├── Decimals ...................... [Auto | 2 | 3 | 4 | 5 | 6]
│       ├── Clock correction .............. ±1000 ppm
│       ├── No edges counted .............. [No signal | Trace f (~)]
│       └── CH1 below 5 kHz ............... [Gate | Timed edges]
├── Cursors ............................... [Off | Time | Level | Time+Level]  (Frequency in FFT)
├── FFT spectrum .......................... action, shows the FFT  (FFT settings in an FFT view)
├── Rearm Single .......................... action
├── Save waveform →
│   ├── Save CSV.gz ....................... action
│   ├── Save RAW.gz ....................... action
│   └── Waveforms ......................... saved captures
├── Position & reset →
│   ├── Reset pan ......................... action
│   ├── Center channels ................... action
│   ├── Center trigger .................... action
│   ├── Trigger 50% ....................... action
│   └── Reset zoom & pan .................. action, follows the F2 hold setting
├── Decoder → ............................. see below
└── Bode (FRA) → .......................... frequency response sweep
```

For sweep setup, wiring and the gain and phase plots, see [[Bode Analyzer]].

With the default shortcut, hold **F4** to open **Cursor settings** directly. **Back** returns to the Cursor card with Time A selected, or Level a when only voltage cursors are on. [Cursor controls](https://github.com/bve/OpenOSC/wiki/Oscilloscope#cursors)

### Decoder (Analyze → Decoder)

**Protocol** chooses the decoder. Its own settings follow, then the thresholds, the view and the export. The protocols, their rows and the table controls are described in [[Protocol Decoders]].

## Multimeter (MENU)

From the measurement screen, **MENU** then **F1** opens **Logging**, and **MENU** then **F2** changes the reading size.

```
MEASUREMENT
├── Range ................................. [Auto | Manual]  (None or Unknown where the function has no range)
├── Hold → ................................ Manual, Delayed, Stable or Auto capture of a reading
├── Relative .............................. [Off | On]
├── Display ............................... [Primary | Statistics | Trend | Analog]
├── Logging →
│   ├── Session log → ..................... start or stop a session, interval or event mode, duration
│   ├── CSV logging ....................... [Off | On]
│   ├── Saved sessions .................... browse session graphs
│   ├── DMM CSV logs ...................... read samples, page through or delete completed logs
│   └── Serial 115200 ..................... [Off | On]  (703)
├── Statistics →
│   ├── Show statistics ................... [Off | On]
│   └── Reset statistics .................. action
├── Alerts →
│   ├── Voltage warning → ................. warning thresholds
│   └── Diode tones ....................... [Off | On]  needs the Wireless Module  (703)
├── Temperature →
│   ├── Sensor ............................ [Thermocouple | Pt100 | Pt200 | Pt500 | Pt1000 | Pt2000]
│   ├── Thermocouple type ................. [B | E | J | K | N | R | S | T]
│   ├── Junction source ................... [Manual | MCU at startup | MCU live]
│   ├── Manual junction ................... −50.0 … 100.0 °C
│   ├── Lead resistance ................... 0–2.55 Ω for a platinum RTD
│   ├── Temp offset ....................... −10.0 to +10.0 °C
│   └── Temp units ........................ [°C | °F]
├── 4-20 mA loop → ........................ current-loop scaling, presets and NE43 limits
├── Current clamp ......................... voltage-to-current scaling
├── dBm reference ......................... ten presets from 4 to 600 Ω or Custom
├── Custom dBm ref. ....................... 1–9999 Ω
├── QC check → ............................ test limits and log files
├── Appearance →
│   ├── Base colors, Base digits
│   ├── Customize → ....................... element colors, fonts and presets
│   ├── Reading digits size ............... [Normal | Large]
│   ├── Layout → .......................... order of the screen's blocks
│   ├── Bar graph ......................... [Off | On]
│   └── Bar scale unit
└── Function keys →
    ├── Remember function ................. [Off | On]
    └── F2 priority ....................... [Default | Resistance | Continuity | Diode | Capacitance]
```

Details are in [[Multimeter]], [DMM session logging](https://github.com/bve/OpenOSC/blob/main/docs/DMM_SESSION_LOGGING.md) and [DMM current loop](https://github.com/bve/OpenOSC/blob/main/docs/DMM_CURRENT_LOOP.md).

## Signal generator

**F1** opens **WAVEFORM**, **F2** or **MENU** opens the frequency or sample-rate editor, **F3** opens **PARAMETERS** and **F4** switches the output.

```
WAVEFORM (F1)
├── Wave .................................. [Sine | Square | Triangle | Half sine | Positive sine | Sawtooth | Arbitrary]
├── Duty .................................. square only
├── Level (703) / Amplitude (706)
├── Frequency ............................. shown, edit with F2  (Sample rate with Arbitrary)
└── AWG file → ............................ load a CSV table from /openosc/AWG

PARAMETERS (F3)
├── Level (703) / Amplitude (706)
├── Duty
├── Preset ................................ [10 Hz | 50 Hz | 100 Hz | 500 Hz | 1 kHz | 2 kHz | 5 kHz | Reference 1kHz (703)]
├── Frequency
├── Output settings →  (703)
│   ├── Square out ........................ [Factory: DAC <1kHz | PWM always]
│   ├── DAC min ........................... codes, steps of 25
│   └── DAC max ........................... codes, steps of 25
└── Layout → .............................. order of the Frequency, Preview and Buttons blocks
```

Details are in [[Signal Generator]].

## Recovery (hold F2 while the device starts)

```
OPENOSC RECOVERY
├── UPDATE FIRMWARE ....................... choose a file in /openosc/UPDATE/, CONFIRM
│   ├── DELETE UPDATE FILE? ............... [KEEP | DELETE]  KEEP is selected
│   └── START APPLICATION? ................ CONFIRM is selected
├── VIEW CALIBRATION ...................... built-in calibration data, read only
├── BACKUP FACTORY BOOT ................... copy of the boot block to /openosc/BACKUP/
├── CHECK / REPAIR FAT .................... report, then repair options
├── START APPLICATION ..................... CONFIRM
├── POWER OFF
└── FORMAT EXTERNAL DISK .................. CONFIRM, all files are lost
```

A successful installation asks whether to delete the update file. **MENU** keeps it because **KEEP** is selected. **F3** deletes the file, and **F2** or **F4** keeps it. The start prompt follows with **CONFIRM** selected. If the file cannot be deleted, the start prompt shows **CANNOT DELETE UPDATE FILE**. An update with `scripts/scpi_flash.py` keeps the file and starts the firmware without a prompt. Since 0.23.27 **FORMAT EXTERNAL DISK** stands apart from the other actions and is shown in red.

Details and screenshots are in [[Recovery]].

## Moved settings

| Before 0.23.27 | Now |
| --- | --- |
| Settings → Display → Top bar counter, Battery, Clock indicator | Settings → Display → Status bar |
| Settings → Display → Scope shortcuts, Pan direction, Swap CH1/CH2 | Settings → Keys & tips → Scope shortcuts |
| Settings → Display → Left key in menus, Tooltips, Adjustment pop-ups | Settings → Keys & tips |
| Settings → Display → Generator layout, Reading digits size | Settings → Display → Appearance |
| Settings → Display → DMM: remember function | Measurement → Function keys → Remember function |
| Settings → Files & USB → USB controller, USB Remote | Settings → Files & USB → USB |
| Settings → Files & USB → Clear screenshots, Clear waveforms | Settings → Files & USB → Clear files |
| Settings → Device → Power → Generator at startup | Settings → Device → Power → Generator |
| Settings → Device → Power → Battery gain, Battery offset | Settings → Device → Power → Battery correction |
| Channel → Trace brightness, Density | Channel → Trace |
| Analyze → Display → Section → View, Capture rendering … | Analyze → Display → View, Trace, Grid, MATH, Zoom & pan, FFT settings, Cursor settings, History |
| Analyze → Display → Frequency counter | Analyze → Measurements → Frequency counter |
| Analyze → Layout, Analyze → Colors | Analyze → Display → Layout and Colors, also Settings → Display → Appearance |
| Analyze → Save waveform CSV.gz, RAW.gz | Analyze → Save waveform |
| Analyze → Center channels, Reset pan, Trigger 50% | Analyze → Position & reset |
| Generator → Parameters → Square out, DAC min, DAC max | Generator → Parameters → Output settings (703) |
