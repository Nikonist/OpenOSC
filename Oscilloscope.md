> [!CAUTION]
> The USB port is not isolated from the measurement inputs. Be careful when you measure while the device is connected to a computer. See [[USB and Remote Mode]].

Two channels, 20 mV/div to 10 V/div, 10 ns/div to 20 s/div, with Auto, Normal and Single trigger, qualified and video triggers, measurements, cursors, FFT, FFT waterfall, X-Y, MATH, density grading and [[Protocol Decoders]]. Every menu is listed in the [[Menu Map]].

Use the [SDK](https://github.com/bve/OpenOSC/wiki/Writing-a-Plugin) to build a level map, mask test or composite video preview. Load your build in **Settings → Plugins**. API 0.2 supports both input channels on STM32 and GD32H737. [Scope examples](https://github.com/bve/OpenOSC/wiki/Plugins#read-a-scope-picture)

## Keys

| Key | Short press | Hold |
| --- | --- | --- |
| **F1 Scale** | Select Scale. ↑/↓ change V/div, ←/→ change time/div. Press F1 again to switch between enabled channels, and to MATH when it is shown | Open **Probe** for the selected channel, or the MATH settings when MATH is selected |
| **F2 Position** | Select Position. ↑/↓ move the selected trace, ←/→ pan. Press F2 again to switch between enabled channels | **Home view** by default. Centre both channel zero levels and reset zoom and pan. Can be set to **Reset zoom & pan** to keep the channel zero positions |
| **F3 Trigger** | Select Trigger. Press F3 again to cycle **Auto → Normal → Single**. ↑/↓ adjust the level and ←/→ adjust pretrigger | Set pretrigger to 50 % and set the level to the signal midpoint when a completed capture is available |
| **F4 Analyze / Cursor** | Open **Analyze** when cursors are off. With cursors on, select a cursor or step to the next one | Open the configured menu, **Cursor settings** by default |
| **MENU** | Open the menu of the selected card. Channel from Scale or Position, Trigger from Trigger, Analyze from Cursor, MATH when MATH is selected | Settings |
| **HOLD** | Run / Stop | Save a screenshot |
| **AUTO** | **Quick** (default) starts Auto Setup. **Classic** resets pan. In either mode a tap cancels Auto Setup while it is running | **Quick** opens Zoom & pan. **Classic** starts Auto Setup. Hold until the 2 s progress bar completes |
| **REL** | Show the next readouts page | Power off |

Tap **MODE** to open the multimeter or hold it for 1 s to open the generator. See [[Controls]].

At the top level of **Channel**, **Trigger** and **Analyze**, **F1** opens Measurements and **F3** opens Settings. **F2** opens the Probe list in Channel, sets the trigger level to 50 % in Trigger and opens Cursor settings in Analyze. **F4** goes back.

See [Scope shortcuts](https://github.com/bve/OpenOSC/wiki/Settings-Menu#scope-shortcuts) for the AUTO, F2 and F4 settings, **Keep zoom**, **Pan direction**, **Invert scale keys** and **Swap CH1/CH2**. The trigger source is selected in the Trigger menu. If you change trigger mode while stopped, it takes effect on the next RUN and the held record stays on screen.

**Pan direction** chooses whether ←/→ move the view or the waveform in time views. In Position and Zoom & pan, a tap moves the visible window by one division. A held key doubles the step every eight repeats, up to 8×. Panning back from either end can return to the original trigger position. The **PAN** label clears when the view returns to that position.

With **Invert scale keys** on, Up and Right select a smaller V/div and time/div, so the waveform grows in the direction of the key.

In **HOLD**, use Scale to set the next V/div and time/div. A calibrated held trace is redrawn at the chosen scale with the same samples. When Normal or Single is in WAIT, the previous trace follows the new V/div, time/div, vertical position and horizontal shift in the same way, until the next trigger brings a new record. Firmware v0.24.4 keeps the previous V/div on the trace until then and shows the next one in the title of the Scale card.

If acquisition reuses the only record slot (for example at 512K points on the ZT703S), the samples of the previous trace are gone. The drawn trace is then moved and stretched on the screen, so enlarging it shows no extra detail. The FFT, X-Y and Eye views need the samples and change with the next record.

### Auto Setup

In **Quick**, tap AUTO and release to start. In **Classic**, hold AUTO until the 2 s progress bar completes. Releasing during the progress bar cancels the hold action.

Auto Setup chooses V/div for each enabled channel, a timebase that shows a few periods and an Edge trigger in Auto mode at the middle of the signal. A rising or falling slope you selected for an Edge trigger is kept. It does not change coupling, probe ratio or pretrigger. With **Settings → Keys & tips → Scope shortcuts → AUTO vertical offset → Keep 0 V**, each channel keeps its 0 V line where you placed it and only V/div changes around it. **Auto** (default) centres the signals.

Successful Auto Setup resets zoom and pan. With **Keep zoom** on it resets only the pan. While Auto Setup is running, a tap on AUTO, **F4** or **HOLD** cancels it and restores the previous acquisition settings, view and any held record. Changing V/div or time/div from Scale also cancels Auto Setup, then applies the requested step. If no usable signal is found, a message explains why and the previous setup is restored.

### Zoom & Pan

With a captured record in **Y-T** or **Y-T+FFT**, hold AUTO in **Quick** mode to open **Zoom & pan**. ↑/↓ change the size of the visible window around the reference point, and ←/→ move it according to **Pan direction**. The zoom factor can be below 1×, for example `1/2x`. The acquisition timebase stays at its selected value. The same controls are also in **Analyze → Display → Zoom & pan**.

- **F4** returns to the previous card and keeps your work on the current view. **F1**, **F2** and **F3** select their cards. MENU opens the previous card's menu.
- The plot continues to show `ZOOM` or `PAN` after you leave Zoom & pan while the view is adjusted.
- A zoom-out step requires the full requested span to fit in the record. If a later capture is shorter than the active zoomed-out view, `ZOOM all` indicates that the whole record is visible.
- **Hold F2** to apply your configured reset. The view returns to 1× at the selected time/div and the horizontal position returns to the trigger reference.
- In HOLD, **Zoom & pan** only changes the view of the held record. RUN restores the working view. Adjustments made with **Position** or **Horizontal position** and an explicit F2 reset also update the working view.
- X-Y, standalone FFT, Waterfall, Roll and the decoder table have their own controls.

<a name="channel-panel-menu"></a>

## Channel menu (MENU)

Select Scale or Position, then press MENU. The first page holds the input. **Trace** and **Digital adjustments** are sub-pages.

| Row | |
| --- | --- |
| Channel | CH1 or CH2 |
| Enabled | On or Off. The value shows how many record points each channel gets |
| Coupling | DC or AC |
| Type | Voltage or Current |
| Probe | For voltage, 1:1, 10:1, 20:1, 50:1, 100:1, 200:1, 500:1, 1000:1 or 10000:1 |
| Scale / div | V/div for a voltage probe or A/div for a current probe |
| Analog zero | Hardware zero position 0–160 for new captures. In HOLD it applies after RUN |
| Invert | Draw the channel upside down |
| Trace → | **CHn visible**, **Trace brightness**, **Density** and its duration or color |
| Digital adjustments → | **CHn digital gain** and **CHn digital offset**. They change only the drawn trace. The record and the trigger stay unchanged |

For a **current clamp**, set **Type → Current** and select **100, 10 or 1 mV/A** under **Probe**. Match the sensitivity printed on the clamp. For example, 200 mV at 100 mV/A represents 2 A. Trigger levels and measurements on this channel also use amperes. [SCPI current probe settings](https://github.com/bve/OpenOSC/blob/v0.24.7/docs/SCPI_DESKTOP.md#current-probes)

Changing the sensitivity of a current clamp immediately rescales a held capture, measurements, cursors and exports. The recorded samples stay the same. For a 100 mV signal, 1 mV/A gives 100 A, 10 mV/A gives 10 A and 100 mV/A gives 1 A. This also applies while waiting for another trigger.

**Hold F1** to open the probe list directly, or press **F2** in the Channel menu. The Position card abbreviates 10000:1 as **X10K**. The factor scales V/div, trigger levels, measurements and cursors. The hardware input limits still apply.

**Settings → Keys & tips → Scope shortcuts → Swap CH1/CH2** exchanges the on-screen channel labels, colors and measurement columns. The Channel and Trigger menus show both the display and physical input numbers while swapped. Captures, SCPI, calibration and decoder wiring use the physical input numbers.

**Trace brightness** is adjustable from 10–100 % for each channel. **Analyze → Display → Grid → Grid brightness** adjusts the grid from 0–100 %. Both step by 10 % and default to 100 %. Trace brightness also applies to Density, Phosphor, Glow, Persistence, Peak hold and the X-Y trace (CH1). Channel labels and trigger markers keep their contrast.

**Digital gain** has presets of 1 %, 25 %, 50 %, 75 %, then 25 % steps from 100 % to 6400 %. 100 % is unity. If a custom theme has an in-between value, stepping snaps to the next preset in the direction you pressed.

## Trigger

**WAIT** with **NO DATA** means that Normal or Single has yet to capture a matching event. In the time view, use the visible guides to adjust level and position before the first capture. To see a free-running trace, press **F3** to select Trigger, press **MENU** and choose **Mode → Auto**.

![Trigger guides before the first capture on a ZT703S](https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/scope/trigger-wait-v0247.png)

With Trigger selected, press **MENU**. The first page sets **Source**, **Type**, the edge, polarity or slope, the level or levels, **Trigger 50%**, **Mode** (**Auto / Normal / Single**), **Noise reject** (on by default), **Holdoff**, **Pretrigger**, **Center trigger** and **Rearm Single**. The last row opens **Timing** for the qualified types or **Video** for the video trigger.

The trigger level keeps its voltage when you change V/div or the channel position. If a smaller V/div puts that voltage off the grid, the level waits at the edge and returns when you widen the range again. **Trigger 50%** on a signal centred on zero gives exactly 0 V. Hold ↑ or ↓ on the Trigger card to accelerate the level step up to 8×. An explicitly selected 0 V stays aligned as you change the channel position or V/div. SCPI reports the calibrated comparator threshold.

When the level reaches either limit, the level arrow at the right edge pulses for 0.5 s. A small warning triangle stays next to it until you move away from the limit. A fresh press against the limit repeats the pulse. The **Level** row shows `(min)` or `(max)` at the corresponding limit.

**Holdoff** keeps the next pulse in a burst from triggering a new record too soon. Press **F3**, then **MENU**, and select **Holdoff**. For 1 ms bursts starting every 5 ms, try 2 ms. Choose **Off** (the default) or 100 µs to 10 s. A computer can set the same interval with `TRIG:HOLD 2ms` and read it with `TRIG:HOLD?`. [Timing and limits](https://github.com/bve/OpenOSC/blob/v0.24.7/docs/SCOPE_TRIGGERS.md#holdoff)

After a completed **Single**, selecting **Auto** or **Normal** in the Trigger menu starts acquisition immediately. Cycling modes with **F3** keeps the captured trace.

**Pretrigger** is the percentage of the record captured before the trigger. With the Trigger card selected, ←/→ change it by one percentage point per press and five per held repeat, within 0–100 %. In the menu it steps by 2.5 %. Right reserves more samples before the trigger in either **Pan direction** setting. In HOLD or after a completed Single, the new value applies to the next acquisition. Roll has its own continuous capture. The trigger time marker sits over the top edge of the grid.

**Center trigger** puts the trigger mark in the middle of the grid, clears the pan and sets Pretrigger to 50 %. It is in the Trigger menu, in **Analyze → Position & reset** and in **Analyze → Display → Zoom & pan**. In HOLD it centres the displayed record and prepares the next capture. To adjust the pan numerically, use **Analyze → Display → Zoom & pan → Horizontal position**. The value is in thousandths of the record, from −1000 to +1000. ←/→ step by 1, ↑/↓ by 25, and holding ←/→ speeds up to 25.

- **Between samples.** When the trace is drawn between samples (Y-T or Y-T+FFT, zoomed in), it is placed where the drawn curve crosses the trigger level. Fast signals such as 20 MHz at 100 MS/s then stay still from frame to frame. The samples and the exported data are unchanged.
- **Auto on a flat signal.** Auto accepts an edge only close to the real trigger event. A noise crossing far from it leaves the frame free-running, so a flat trace stays still.
- **First edge.** Normal and Single edge triggers use the first confirmed crossing after arming. This keeps fast bursts after a quiet interval aligned.

See the [trigger level screenshot comparison](https://github.com/bve/OpenOSC/wiki/Trigger-Level-Screenshot-Comparison) for the 1 kHz square wave across interpolation and noise rejection settings.

### Pulse, runt and transition triggers

**Type** offers **Edge**, **Pulse width**, **Runt**, **Rise/fall time** and **Video**. The qualified types set polarity or slope and one or two voltage levels on the first page. **Timing** sets the time condition **Less than**, **More than**, **Between** or **Outside**, and **Any** for Runt, with a lower and an upper limit from 1 ns to 1 s.

A complete pulse or transition must be present in the capture. Normal and Single rearm after a rejected candidate. With **Pulse width → More than** in Normal mode, the scope can also trigger at the end of an idle interval that began before the buffered samples, for example on the first edge of a 1-Wire transaction. [Trigger types, limits and SCPI](https://github.com/bve/OpenOSC/blob/main/docs/SCOPE_TRIGGERS.md)

### Video trigger

Choose **Type → Video** for composite video sync, then open **Video**. Select **PAL/SECAM** or **NTSC** under **Standard**. The **Sync on** choices are **Any field**, **Field 1**, **Field 2**, **Any line** and **Line**. Set **Line** to the line number when using the last choice.

Use negative polarity for standard composite sync and set the trigger level between the sync tips and blanking. Video triggering needs at least 1 MS/s. At fast timebases, a field or numbered-line trigger can lower the sample rate to fit the sync search window in the record. [Video trigger guide](https://github.com/bve/OpenOSC/blob/main/docs/SCOPE_TRIGGERS.md#video)

### Synchronizing with a logic analyzer

For a low-voltage circuit with a common ground, you can use an edge on an analog signal as a timing marker. In a digitally controlled amplifier, keep CH1 on the analog input and CH2 on the output. Tap the CH1 signal in parallel with a high-impedance comparator. Set the comparator threshold to the scope's edge-trigger level and connect its logic output to a spare input on the logic analyzer. Use a logic level the analyzer accepts.

Arm both devices on the same edge. Give the analyzer enough pretrigger history to capture any digital activity that precedes it. On the PC, align the scope's trigger point with the comparator edge in the logic capture. The comparator delay and each device's sample interval limit the accuracy. USB and Wi-Fi arrival times are suitable for coarse coordination. A dedicated trigger input or output requires a hardware connection and firmware support. [Discussion #235](https://github.com/bve/OpenOSC/discussions/235)

## Cursors

1. Hold **F4** with the default **Cursor settings** shortcut, or press **F2** in Analyze. Select the channel and enable **Time cursors**, **Voltage cursors** or both. **Analyze → Cursors** also switches them as Off, Time, Level or Time+Level.
2. Press **F4** for **Back**. The Cursor card opens on **Time A**, or **Level a** when only voltage cursors are on.
3. Use ←/→ to move time or frequency cursors and ↑/↓ to move level cursors. Tap **F4** to select the next enabled line. **MENU** opens Analyze.

The footer shows the time or frequency at A and B and the level at a and b. The differences remain on the plot. Press **REL** to change footer pages. In time view, zero is the trigger point or the newest sample in Roll.

Cursors work in Y-T, FFT and Y-T+FFT. Standalone FFT labels the first frequency cursor **Freq A**. The **Cursors** color in **Analyze → Display → Colors** applies to both cursor pairs, their labels and the delta readouts.

## Analyze (F4)

When F4 shows **Cursor**, press MENU from the Cursor card to open Analyze.

| Row | What it does |
| --- | --- |
| Display → | **View**, then the pages **Trace**, **Grid**, **MATH**, **Zoom & pan**, **Layout**, **Colors**, **FFT settings**, **Cursor settings** and **History** |
| Acquisition → | Time/div, record memory, deep memory, Roll, Interleave CH1, and the captured length and sample rate of the last record |
| Measurements → | Up to four readouts **per channel**, **Measure over**, **Short window f/T** and the **Frequency counter** page |
| Cursors | Off, Time, Level or Time+Level (Frequency in FFT). Shows Δt, 1/Δt or ΔV |
| FFT spectrum | Switches to FFT on the selected channel and opens **FFT settings**. In an FFT view the row is named **FFT settings** |
| Rearm Single | Arm the trigger for a new single capture |
| Save waveform → | **Save CSV.gz** and **Save RAW.gz** stream the current record to `/openosc/CAPTURES`. **Waveforms** opens the saved files. See [[Screenshots and Captures]] |
| Position & reset → | **Reset pan**, **Center channels**, **Center trigger**, **Trigger 50%** and **Reset zoom & pan**. The last one does what your F2 hold does |
| Decoder → | [[Protocol Decoders]] |
| Bode (FRA) | Gain and phase of a circuit against frequency ([[Bode Analyzer]]) |

### Display

| Page | Rows |
| --- | --- |
| View | Y-T, X-Y, FFT, Y-T+FFT or Waterfall |
| Trace | **Trace style** (Vectors, Points, Envelope), **Samples** (Peak, HD mean, Auto (HD/Peak)), **Interpolation** (Linear, Sinc, Spline), **Average** (1, 4, 16, 64), **Peak hold**, **Glow** |
| Grid | **Grid** (Full, Major, Axes, None), **Square grid**, **Grid brightness** |
| MATH | **MATH** (Off, CH1+CH2, CH1-CH2) and **MATH coupling** (DC or Remove DC) |
| Zoom & pan | **Zoom**, **Horizontal position**, **Center trigger**, **Reset pan** |
| Layout | Order of the waveform, the readouts and the soft keys |
| Colors | Color schemes Current, High contrast, Daylight and Amber, or custom colors per element |
| FFT settings | **FFT source**, **FFT window**, **FFT scale**, **FFT remove DC**, **FFT full rate**, **FFT averages**, **THD** |
| Cursor settings | **Channel**, **Time cursors**, **Voltage cursors** and the four cursor positions |
| History | **Persistence**, **Channel**, **Capture CHn reference**, **Clear history and reference** |

**MATH** identifies its trace on the plot, for example **MATH 1+2** or **MATH 1-2**. The label uses the displayed channel numbers and sits below the frequency counter overlay when visible. **MATH N/A** means the trace is unavailable, for example when an input is off. When MATH is shown, F1 and F2 can select it, ↑/↓ on the Scale card change its scale and MENU opens its page.

## FFT

Choose an enabled channel in **Analyze → Display → FFT settings → FFT source**, or use **Analyze → FFT spectrum**. Choose **Off** to return to Y-T. To overlay the spectrum on the time trace, choose **Y-T+FFT** under **Analyze → Display → View**.

| Row | |
| --- | --- |
| FFT window | Rectangular, Hann (default), Hamming or Blackman |
| FFT scale | Linear or dBFS (default) |
| FFT remove DC | On by default |
| FFT full rate | **Off** (default) spans the whole record for finer frequency steps. **On** transforms consecutive samples around the trigger at the full sample rate for the highest frequency range |
| FFT averages | Off, or a running power mean of 4, 16 or 64 spectra |
| THD | Shows harmonic distortion in **FFT** and **Y-T+FFT**, from H2 up to H5 as far as the spectrum reaches. A dash means the estimate is unavailable |

The transform uses up to 2048 points. `WAV:SPEC?` returns the spectrum over SCPI.

In FFT, triangles mark the harmonics included in THD, THD+N or SINAD, from H2 up to H5. If the markers are too close together, zoom in. The markers appear only when the corresponding measurement has a value.

### FFT waterfall

**Analyze → Display → View → Waterfall** shows the FFT over time. Each displayed record adds one row of colors, with frequency from left to right. New rows are written from the top down, and a white sweep line marks where the next row goes. When the plot is full, the oldest rows are replaced in place. With dBFS, colors run from black at −80 dBFS through blue, cyan, green, yellow and red to white at 0 dBFS.

The strip below the rows shows the frequency at the edges, the source, coupling, window and transform length. The footer shows the peak frequency and the span of one division. **FFT settings** and **Zoom & pan** apply to the waterfall. Changing a setting that alters the frequency axis or the colors clears the rows. **HOLD** freezes them, and a Single capture adds one row.

The time between rows follows the acquisition, so the vertical axis has no time labels. The waterfall has no cursors or THD readout. [Waterfall guide](https://github.com/bve/OpenOSC/blob/main/docs/SCOPE_WATERFALL.md)

## Square grid

The default grid has 10 × 8 divisions. **Analyze → Display → Grid → Square grid** fits 10 × 6 complete square divisions, each 29 × 29 pixels, centred on the horizontal axis. This grid also applies to standalone FFT. **Grid** and **Grid brightness** apply to both layouts.

- Y-T keeps ten time divisions. The plot height covers six times the selected V/div, compared with eight on the default grid.
- X-Y uses ten CH1 divisions across and six CH2 divisions up, each at its channel's V/div.
- Trigger level limits and Auto Setup use the six-division height.
- **Screen** measurements use the same plotted columns as the waveform, so switching grids can slightly change a screen-based reading. Switching grids clears persistence, peak hold and the reference trace.
- The choice is saved in the theme on orderly power-off, restart or Recovery entry. [Theme key](https://github.com/bve/OpenOSC/wiki/Files-on-the-Device#grid)

| Square grid (simulator) | Waterfall with two tones on ZT703S |
| --- | --- |
| <a href="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/instrument-guide/grid-preview.png"><img src="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/instrument-guide/grid-preview.png" width="320" alt="Square grid (simulator)"></a> | <a href="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/instrument-guide/waterfall.png"><img src="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/instrument-guide/waterfall.png" width="320" alt="Waterfall with two tones on ZT703S"></a> |

<a name="persistence-density-glow-and-history"></a>

## Density, Phosphor, Persistence and History

**Channel → Trace → Density** grades the trace of each channel by how often samples land on each pixel. It works in Y-T and Y-T+FFT.

| Density | |
| --- | --- |
| Off | The ordinary trace (default) |
| Colors | Color grades by hit frequency over time. **Density duration** fades older traces after 0.1, 0.2, 0.3, 1 or 3 s, even while waiting for a trigger. **Auto** follows Persistence, with 1 s when Persistence is off |
| Mono | Brightness of the channel color, or of a swatch chosen under **Density color** |
| Phosphor | Brightness within one acquisition. Brighter parts show where more samples landed. On a pulse train the longer of the two levels appears brighter |
| Phosphor auto | Switches to the ordinary trace when individual cycles are easy to see |
| Phosphor soft | Emphasizes the centre of a noisy band and keeps outliers faintly visible. On square waves it highlights the two levels and keeps the transitions faint |

The Phosphor modes also use **Density color**. **HD mean** samples or frame averaging take priority over Phosphor. To compare modes, press **HOLD** and change Density on the same acquisition. [Phosphor discussion](https://github.com/bve/OpenOSC/discussions/610)

- **Persistence** (**Analyze → Display → History**). Earlier frames fade in three brightness steps by age and disappear after the chosen time, in Y-T and X-Y. The trail keeps fading while no new frames arrive. HOLD freezes the accumulated view. **Infinite** keeps the trail until **Clear history and reference**.
- **Glow** (**Analyze → Display → Trace**) draws a soft halo around the trace in Y-T and X-Y. It costs some speed.
- **Capture CHn reference** and **Clear history and reference** confirm the action with a message. A reference that cannot be taken says why, for example *Reference needs a visible Y-T channel*.

| Phosphor on ZT703S, 103 kHz sine | Phosphor soft on ZT703S, 103 kHz sine |
| --- | --- |
| <a href="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/instrument-guide/phosphor.png"><img src="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/instrument-guide/phosphor.png" width="320" alt="Phosphor on ZT703S, 103 kHz sine"></a> | <a href="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/instrument-guide/phosphor-soft.png"><img src="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/instrument-guide/phosphor-soft.png" width="320" alt="Phosphor soft on ZT703S, 103 kHz sine"></a> |

## Readouts

The footer shows two measurements per channel by default, frequency and Vpp. With two channels on, tap **REL** to reach readouts 3–4 if configured. With one channel on, it can show all four readouts on one page. Each value keeps its place, and the unit prefix changes only after a clear change of the value.

In **Analyze → Measurements**, choose **Channel**, then pick each of its four readouts from Frequency, Peak to peak, RMS, Period, Mean, Minimum, Maximum, AC RMS, Duty, Pulses (rising edges), Hardware frequency / FCNT, Amplitude (Top - Bottom), Top (robust high), Bottom (robust low) or Off. **Measure over** chooses **Screen** (the visible window, fast) or **Full record** (every point).

- **FC** is the live hardware frequency counter. It keeps updating in HOLD. `FCf` means the count was filtered (bounce or narrow pulses removed), and `FC?` means the count is not confirmed.
- **f~ / T~** are estimated from the spectrum of the record when there are fewer than eight points per period.
- A value that cannot be measured is shown as missing.

**Short window f/T → From the counter** can fill in frequency and period when a window contains fewer than four periods and cannot measure its own frequency. It needs a settled hardware count close to the time of the record. A less certain count is marked with `~`. Duty and pulse count still come from the waveform. The default is **Off**. [SCPI measurement fields](https://github.com/bve/OpenOSC/blob/main/docs/SCPI_DESKTOP.md#measurements)

## Frequency counter overlay

**Analyze → Measurements → Frequency counter** shows the hardware counter over the waveform.

| Row | |
| --- | --- |
| **Counter** | Off (default), CH1 or CH2 |
| **Readings averaged** | 1, 3 or 10 settled readings |
| **Decimals** | Auto (default) or 2–6 decimal places for settled readings |
| **Clock correction** | ±1000 ppm, to match the counter to a reference |
| **No edges counted** | **No signal** (default) or **Trace f (~)**. If a clean hardware count reports zero edges, a recent waveform sampled at 80 MS/s or more can supply its edge-derived frequency to the overlay and the FC readout. The estimate is marked `~`. SCPI counter commands still return the hardware reading |
| **CH1 below 5 kHz** | **Gate** (default) or **Timed edges**. Timed edges measures the interval between edges for slow signals on the physical CH1 input, improving resolution. It returns to gated counting for fast, missing or noisy edges. CH2 uses gated counting. With **Swap CH1/CH2** on, the menu shows the label assigned to the physical CH1 input |

In **Auto**, the displayed precision follows the count and averaging. A fixed choice applies to the overlay and **FC** readout. The footer can show fewer places if space is tight. The counting mode determines the measurement resolution.

## Roll mode and record depth

With **Rolling → Auto** in **Analyze → Acquisition**, **Auto** trigger and an Edge trigger, timebases of 200 ms/div and slower run in continuous **Roll** mode. The newest samples fill the rightmost part of the plot. Completed columns keep their samples as the trace scrolls.

Set the budget with **Analyze → Acquisition → Record memory** or **Settings → Device → Performance → Record memory**. The choices are 64K, 128K, 256K and 512K points across all enabled channels. Two enabled channels share the budget equally. The **Enabled** row of the Channel menu shows each channel's share.

**Analyze → Acquisition → Deep memory** controls how extra memory beyond 64K is used.

- **Longer record** (default) captures a longer time span at the selected time/div so you can pan farther. A longer capture takes more time to complete.
- **Higher sample rate** uses the extra memory to increase sample rate where possible, up to the hardware limit.

The status bar shows the displayed capture's budget. A label such as `<512K` means the record used fewer points than the 512K budget. At fast timebases, the capture plan can reserve some memory for DMA. **Analyze → Acquisition → Captured** shows the exact sample count per channel and the number of channels. **Sample rate** shows the rate of that capture. Roll and imported records show their stored length in the status bar.

The strip beside the label shows the portion of the record on screen and the trigger position. In HOLD, the label and strip follow the held record even if you change the budget for the next acquisition.

![Scope record overview showing a capture shorter than its 512K budget](https://raw.githubusercontent.com/bve/OpenOSC/main/.github/images/scope.png)

## Performance profile

The sample rate depends on the [[profile|Performance Profiles]], 100, 125, 140 or 90 MS/s per channel.

**Interleave CH1** doubles the CH1 sample rate when CH1 is the only channel, up to 200, 250, 280 or 180 MS/s. It is in **Analyze → Acquisition** and in **Settings → Device → Performance**. On the ZT703S it is experimental and **Off** by default, and **Auto** runs at 10 and 25 ns/div. On the ZT706S **Auto** keeps the factory rules and is the default ([[Performance Profiles]]).
