# Menu shortcuts

Hold **MENU** to open **Settings**. Choose **Keys & tips → Key guide** to see what
each key does in the active instrument, including long presses and your assigned shortcuts.

Tap **MODE** to switch between Scope and DMM. Hold **MODE** to open GEN.
From GEN, tap for Scope or hold for DMM.

Press **HOLD + MODE** together on the Scope or DMM screen to open
[Recorder](RECORDER.md). It plots a measurement over time and can save it as CSV.
In Scope, **Keys & tips → Scope shortcuts** can also assign Recorder to a held
F1, F2, F3 or F4.

Under **Settings → Display → Status bar**, set **Battery** to volts or percent.
**Battery color** changes the digits in all three instruments. **Default** uses
the screen's usual color. The low-battery warning keeps its alert color.

## While browsing a menu

| Open menu | F1 | F2 | F3 | F4 |
| --- | --- | --- | --- | --- |
| Channel | Measurements | Probe ratio | Settings | Back |
| Trigger | Measurements | Set trigger level to 50% | Settings | Back |
| Analyze | Measurements | Cursor settings | Settings | Back |
| Analyze → Display | Settings of the view shown (FFT, Y-T+FFT, Waterfall: the FFT settings), where F4 returns to the waveform; empty for other views | Cursor settings | Settings | Back |
| Measurement (DMM) | Logging | Reading digits size | Settings | Back |
| Settings, top level | Previous page | Next page | Language | Back |

The bottom of the screen shows the keys available now. In a choice list, **MENU** accepts
the highlighted option and **F4** cancels. The **<** mark identifies the current value.

## Scope

Press **MENU** with Scale or Position selected to edit the channel. With Trigger selected,
**MENU** opens the trigger controls. **F4** opens **Analyze** from the standard waveform view.
When cursors are active, **F4** selects a cursor line and **MENU** opens Analyze from that line.

With **Scale** selected, **Up** and **Down** step through the standard
1–2–5 V/div sequence. To include 40 mV/div and 2.5 V/div (400 mV/div and
25 V/div with a ×10 probe), hold **MENU** and choose **Keys & tips → Scope
shortcuts → V/div steps → All**. Both ranges remain available in the channel
menu and through SCPI.

With **Position** selected, use **Left** and **Right** to pan the trace.
**D** shows the time offset from the original view. Negative values indicate
an earlier part of the record and positive values a later part. Under
**Analyze → Display → Zoom & pan → Delay label (D)**, choose **Auto** (default)
to show the label only while shifted, **Off** to hide it, or **Always on**
to show **D 0** in the original view. The trigger can be off center at **D 0**.

To see individual samples, select **Analyze → Display → Trace → Trace style →
Points** and zoom in until the samples are separated. Each dot marks a captured
sample at its time position. Choose **Vectors** to connect samples using the
selected interpolation. When several samples share a column, the sample
reduction setting still applies.

| Task | Path from Analyze |
| --- | --- |
| Set record memory or interleaving | Acquisition |
| Change grid style or brightness | Display → Grid |
| Configure FFT or the [waterfall](SCOPE_WATERFALL.md) | Display → FFT settings |
| Change persistence or capture a reference | Display → History |
| Move or center traces | Position & reset |
| Save a waveform | Save waveform → Save CSV.gz or Save RAW.gz |
| Set up a decoder | Decoder → Protocol, then Protocol settings |
| Configure a frequency sweep | Bode (FRA) → Drive or Sampling |

To browse saved waveforms, open **Settings → Files & USB → Waveforms**.

## Multimeter and generator

From the DMM screen press **MENU**, **F1**, **MENU** to open [Session log](DMM_SESSION_LOGGING.md).
Select **Start session** to record. Open **MENU → Hold** to set up reading capture.

For direct access to continuity, choose **MENU → Function keys → F2 priority → Continuity**.
The priority applies when entering the F2 group from another function group. Further F2
presses cycle as usual. Choose **Default** to follow the **Remember function** setting.

In Generator, **Wave (F1)** selects a shape or an [AWG file](AWG.md). **F2** sets the frequency
or sample rate. **Params (F3)** opens the controls for the selected shape. On a ZT703S with a DAC,
open **Params → [Sweep / Burst](GENERATOR_SWEEP_BURST.md)** to program the output. Choose
**Level → Custom** to edit **DAC min** and **DAC max**. On the main screen **Output (F4)**
switches the output on or off.

## Common settings

| Task | Path from Settings |
| --- | --- |
| Change layouts, colors or theme ([Themes](THEMES.md)) | Display → Appearance |
| Configure Scope key assignments | Keys & tips → Scope shortcuts |
| Check the module's connection | Wireless Module → IPv4 address |
| Set the performance profile | Device → Performance |
| Access calibration | Device → Scope calibration |
| Open USB controls | Files & USB → USB |
| Review files for removal | Files & USB → Clear files |
