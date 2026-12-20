# Menu shortcuts

Hold **MENU** to open **Settings**. Choose **Keys & tips → Key guide** to see what
each key does in the active instrument, including long presses and your assigned shortcuts.

Tap **MODE** to switch between Scope and DMM. Hold **MODE** to open GEN.
From GEN, tap for Scope or hold for DMM.

Press **HOLD + MODE** together on the Scope or DMM screen to open
[Recorder](RECORDER.md). It plots a measurement over time and can save it as CSV.

Under **Settings → Display → Status bar**, set **Battery** to volts or percent.
**Battery color** changes the digits in all three instruments. **Default** uses
the screen's usual color. The low-battery warning keeps its alert color.

## While browsing a menu

| Open menu | F1 | F2 | F3 | F4 |
| --- | --- | --- | --- | --- |
| Channel | Measurements | Probe ratio | Settings | Back |
| Trigger | Measurements | Set trigger level to 50% | Settings | Back |
| Analyze | Measurements | Cursor settings | Settings | Back |
| Measurement (DMM) | Logging | Reading digits size | Settings | Back |
| Settings, top level | Previous page | Next page | Language | Back |

The bottom of the screen shows the keys available now. In a choice list, **MENU** accepts
the highlighted option and **F4** cancels. The **<** mark identifies the current value.

## Scope

Press **MENU** with Scale or Position selected to edit the channel. With Trigger selected,
**MENU** opens the trigger controls. **F4** opens **Analyze** from the standard waveform view.
When cursors are active, **F4** selects a cursor line and **MENU** opens Analyze from that line.

With **Position** selected, use **Left** and **Right** to pan the trace. On a
time trace, **D** keeps showing the same delay as the horizontal position
pop-up. Negative values show an earlier part of the record, positive values a
later part. **D 0** means the original view, even if the trigger was set away
from the center.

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

In the generator, **F1** opens Wave, **F2** sets frequency or sample rate, and **F3** opens
Parameters. On ZT703S, **Parameters → Output settings** contains the square output and DAC limits.
On the main generator screen **F4** switches the output on or off.

## Common settings

| Task | Path from Settings |
| --- | --- |
| Change layouts, colors or theme | Display → Appearance |
| Configure Scope key assignments | Keys & tips → Scope shortcuts |
| Check the module's connection | Wireless Module → IPv4 address |
| Set the performance profile | Device → Performance |
| Access calibration | Device → Scope calibration |
| Open USB controls | Files & USB → USB |
| Review files for removal | Files & USB → Clear files |
