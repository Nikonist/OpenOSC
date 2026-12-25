# Scope QC check (mask test)

**Analyze → QC check** checks every new capture of a channel against a tolerance band (a mask) around a
reference waveform, and counts PASS and FAIL. It is for checks the eye cannot keep up with: a rare glitch
over an hour, the same test point on many boards, a waveform drifting while a circuit warms up.

It works in the time view (Y-T, and Y-T+FFT). The band and the counts are drawn over the plot, and every
capture shown while the menu is closed is checked.

## Rows

| Row | What it does |
| --- | --- |
| Check captures | Turns the check on (the reference is taken and the band built) or off. REL/Power (a short press) on the Scope also turns it off. A REF trace the check took (Capture now, Saved file) goes with it; one captured before stays. |
| Channel | CH1 or CH2: the channel whose reference is taken and whose captures are checked. |
| Reference | **Capture now**: the channel's trace on screen when the check starts. **REF trace**: the REF trace already captured. **Saved file**: a waveform saved before with Analyze → Save waveform (CSV or CSV.GZ). In every case the reference becomes the REF trace, drawn behind the channel. |
| File | With Saved file: MENU opens the waveform list (/openosc/CAPTURES); MENU or Right chooses one, F4 goes back. |
| Tolerance | **Divisions** (of the grid), **Percent** (up/down: of the reference's height; left/right: of the screen's width) or **Volts and time** (up/down in volts, left/right in seconds). Volts and time step as the V/div keys do (Settings → V/div steps): 1-2-5, or with All also 2.5 and 4 of each decade (25 mV, 40 mV, 2.5 V ...). |
| Up/down, Left/right | How far a capture may go above and below the reference, and how early or late (left/right widens the band around edges). |
| Check every | **Each capture** (every new capture is checked), or 1, 2, 5, 10, 15, 20, 30 s, 1, 2, 5 or 10 min: only the first new capture after each tick is checked, for a signal watched over hours. The tag on the plot shows the seconds to the next check (`· 7s`). |
| No signal | **Off**, **Count** or **Count as FAIL**: no new capture for the interval, two screens and 2 s more (the signal stopped and the trigger never fired, as in Normal trigger mode) is counted, logged as a NOSIGNAL row and shown in a notice; Count as FAIL also counts a FAIL (and Stop on FAIL holds). Not looked for while the scope is held. The row shows how many so far. |
| End after | Off, 1, 2, 5, 10, 15 or 30 min, 1, 2, 3, 4, 8 or 24 h, or 10, 50, 100, 500, 1000 or 10000 checks: the check then ends by itself (its log gets its end line) with the notice QC: finished. With Check every N s, a time shorter than two intervals is not offered, and each choice shows what it means in the other unit: `100 (17 min)`, `8 h (960)` (every 60 s, 1 min is not offered and 2 min reads `2 min (2)`); a missed tick (No signal counted) is a check too. |
| Stop on FAIL | HOLD at the first capture outside the band: it stays on screen. RUN continues the check. |
| Save failing captures | Off, **CSV.gz** or **RAW.gz** (the record, as Analyze → Save waveform, in /openosc/CAPTURES), or **Screenshot** (the screen as PNG once the failing capture is drawn, band and marks included, as the HOLD screenshot). One save at a time: a FAIL while one is still running is not saved. The Results row shows how many were saved. With Screenshot, Stop on FAIL keeps the failing capture on screen until it is taken. |
| Keep worst only | One file a check: a capture further outside the band (more columns) replaces it; the earlier file is deleted once the new one is saved. |
| Save at most | 1, 5, 10, 25 or 50 files a check, or No limit; later FAILs are only counted and logged. Reset counts starts the limit again (the files stay). |
| Time between saves | Off, 10 s, 1 min or 5 min: a burst of FAILs gives one file. With Check every N s only gaps longer than the interval are offered (the checks are already that far apart), and from 5 min the row is not shown. |
| Log to CSV | Each FAIL is written to /openosc/LOGS/SQC#####.CSV (time, capture number, how many columns were outside, where the first was, the record's sequence), after a header with the channel, the reference and the band; each time the band is built, its rows per screen column with the view's scale (`# band`, `# band_rows`); for each saved capture, its file (`# saved`, and `# deleted` for one Keep worst only replaced); when the check stops, an end line with the captures, PASS, FAIL and saves (also for a check without a FAIL). A new file each check. OpenOSC Log Viewer (v1.2) opens these logs; OpenOSC RAW Viewer (v1.1) draws the band on the saved captures. |
| Log PASS too | With Check every N s and Log to CSV: PASS rows too, each with its margin (`margin_pct`: how close the capture came to the band's edge, in % of the up/down tolerance; 100 as far as it, 0 outside), so the log is a timeline that shows a drift before it fails. |
| Mark failures | The columns where the last failing capture left the band are marked in red. |
| Results | PASS and FAIL counts (and the files saved). |
| Reset counts | PASS and FAIL back to 0. |
| New reference | Takes the reference again from its source and builds the band anew. |

## How it checks

The band is built in the plot's pixels: each screen column of the reference, widened by Left/right to
the neighbouring columns, then by Up/down. A capture passes when every column of its trace is inside;
columns with no reference (outside the record) are not checked. Because the band is in pixels, it follows
what is seen: a change of V/div or time/div moves the trace against the band, as it moves the REF trace.
The band is built again for a new view (a tolerance in volts and time keeps its size in volts and
seconds), but the reference itself stays as it was taken.

A saved file is drawn at the view in use when the check starts: each sample's time from the file's
trigger to a column, its volts to a row. RAW files carry no scale or timing and cannot be the reference;
a CSV saved from an uncalibrated channel has no volts and cannot either.

The settings and the chosen file are kept in /openosc/SETTINGS/scope_qc.json (saved a moment after a
change); the counts, the reference and the check itself start again each time. The check stops when you
leave the Scope or the time view.

## Long runs

A running check keeps the meter on: the idle power-off waits until it ends, as for the DMM logs and the recorder.
The log's header names the interval, No signal and End after (`every_s`, `no_signal`, `end_after_s`,
`end_after_checks`), each row has a `margin_pct` column, NOSIGNAL rows have no capture number, and the end line
counts `no_signal` events.

Choosing another interval sets End after and Time between saves back to Off when it makes them pointless.
