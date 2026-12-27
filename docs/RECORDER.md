# Recorder

Use **Recorder** to follow one measurement over time. From the main Scope
or DMM screen, press **HOLD + MODE** together. Either key may go down first.
Press the second key before the first one triggers its long-press action.
Recorder starts with the current measurement source. Outside the main Scope
and DMM screens, pressing the two keys together runs neither individual action.
If the first key wakes a dark screen, release both keys and press them again.

To open Recorder from Scope with one key, hold **MENU** and choose **Keys & tips →
Scope shortcuts**. Set **F1 hold**, **F2 hold**, **F3 hold** or **F4 hold** to
**Recorder**. **HOLD + MODE** keeps working with any assignment.

Opening Recorder starts a live preview in RAM. Only **Run** creates a file.

The top line shows the battery icon and percentage. They turn red when the
battery is low. On external power the icon shows a plus while the battery
charges. Recording blocks automatic power-off, so check the battery during
long recordings.

If you manually put Scope or DMM on **HOLD**, Recorder preserves the frozen
measurement. You can still browse saved files with **MENU**. To start a new
recording or change the source, press **F4**, release **HOLD** on the
instrument, then press **HOLD + MODE** again. A completed Single acquisition
can be rearmed directly with **Run**.

## Choose a signal

- **F1** cycles through the enabled Scope channels and the multimeter. Configure
  the channels or choose the DMM function on the corresponding instrument first.
  If you reach a source on manual HOLD, **F4** returns to that instrument
  so you can release HOLD without losing the frozen reading on entry.
- **F2** cycles through peak-to-peak voltage (Vpp), frequency (f), duty cycle
  (Duty), RMS voltage (RMS) and mean voltage (Avg). A channel with a current probe reads
  peak-to-peak (Ipp), RMS and mean current in amperes. For DMM, the active function
  determines the reading.
- Hold **F3** for one second to start recording. The badge changes from **LIVE**
  to **REC**. The new graph starts at zero elapsed time. It excludes the preview.
  A tap in **LIVE** only shows a reminder, so watching the preview writes nothing.
- Tap **F3** to finish writing and view the whole recording.
  Tap **MODE** or press **F4** to return to the current source. Hold **MODE**
  to open GEN. If recording is in progress, it finishes saving first. If the write fails, Recorder stays open and shows the error.
- Tap **HOLD** to freeze the graph in **LIVE** or **REC**. A second **HOLD** badge
  appears with a cursor on the newest reading. **Left** and **Right** move it over
  the frozen graph. Hold an arrow to move faster. The large number and the time
  below the grid follow the cursor.
  Recording continues: the count and the elapsed time keep running, and every
  reading still goes to the file. Tap **HOLD** again to return to the current data.

Scope computes the selected measurement over a full acquisition up to about
three times a second. Slow sweeps and trigger waits can reduce the rate.
Scope rows use the time when each record became available. In Single, the recorder
rearms after processing each trigger while recording. In Roll, successive readings
use overlapping snapshots of the rolling buffer as it fills.
The DMM follows incoming readings. Each value stays level until the next
sample. A red mark at the top indicates overload. A red mark at the bottom
indicates missing data, including a source that has been silent for two seconds.
If a host changes a channel's probe type during a recording, its later readings are
missing from the file, which keeps the unit it was started with.
For long Scope acquisitions, the timeout grows to twice the record duration plus one second.
The live graph shows up to the most recent minute. The labels inside the
grid show the highest and lowest readings in the visible interval. A steady
signal has a single label. When the cursor approaches the left edge, the
labels move to the right.

## Inspect a recording

After **F3** stops a recording, or after you open a saved file, the badge shows
**HOLD** alone and the graph covers the file. The time beneath the cursor is
relative to the start of the file.
The large number shows the value at the cursor. If several values fall in the
same column, the display shows their minimum and maximum.

| Key | Action |
| --- | --- |
| Left / Right | Move the cursor. Hold to move faster. |
| Up / Down | Pan toward earlier or later readings. |
| F1 / F2 | Zoom out or in around the cursor. The minimum window is five seconds, or the whole file if shorter. |
| MENU | Fit the full recording. |
| HOLD or F3 | Return to live preview. |

## Manage recordings

From **LIVE**, press **MENU** to browse saved recordings. Use the arrow keys
to select a file.

| Key | Action |
| --- | --- |
| F1, MENU or HOLD | Open the selected recording. |
| F2 | Ask to delete all Recorder files, including interrupted recordings. |
| F3 | Ask to delete the selected recording. |
| F4 or MODE | Return to the preview. |

Check the file name or file count before pressing **F1** to confirm deletion.
Press **F4** or **MODE** to cancel. During **Delete All**, press **F4** to stop.
Files already deleted stay deleted.

**Delete All** covers only the listed `RECnnnnn.CSV` and `RECnnnnn.TMP`
files. DMM logs, saved sessions and other files in the same folder are kept.
Finish any file downloads before deleting recordings.

## Files

Recordings use `/openosc/LOGS/RECnnnnn.CSV`. Lines starting with `#` contain the
source, unit or end summary. The data columns are `time_us,value,status`.
Time is measured in microseconds since recording began. Rows with no usable
value have an empty value field. A sustained error produces a single status
row until the status changes.

The recorder syncs the header at startup, then the data once a minute and each
time the file takes a new cluster, usually 4 or 8 KiB. It stops at 4 MiB or
when space runs low. The instrument verifies the file before renaming it from
`.TMP` to `.CSV`. An interruption may leave a `.TMP` with only the data already
synced. The file list can open its complete rows.

If power is lost during the sync itself, the drive can start read-only with
"Disk read-only. Run Check FAT in Recovery". Run **CHECK / REPAIR FAT** in
Recovery and confirm the repair. It cuts the unfinished file to its last synced
size and frees the space after it.

For interval or event logging in the background, see [DMM session logging](DMM_SESSION_LOGGING.md).
