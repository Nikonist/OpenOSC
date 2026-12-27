# Map and Video views

Two scope views draw rows of colors instead of traces, the way the DSO203's MAP mode does:

- **Map** shows a channel's records (or slices of one record) as rows, the level of the signal as a
  color.
- **Video** draws a composite video signal (PAL, SECAM or NTSC) as a television does, in grey or in
  color.

They are the last two entries of **Analyze → Display → View**. Their settings are on two pages of
**Analyze → Display**, **Map settings** and **Video settings**, before **History**.

## Map

The **Map** view shows a channel's records as rows of colors, one row per record. Time runs from left
to right, as in **Y-T**. Each column's color is the level of the trace in that column: black at the
bottom of the plot, then blue, cyan, green, yellow and red, up to white at the top. New rows are
written from the top down, and a white sweep line marks where the next row goes. When the plot is
full, the sweep returns to the top and replaces the oldest rows in place.

A stable, triggered signal draws vertical bands. Jitter bends or blurs them, a drifting frequency
slants them, and a glitch, a missing pulse or a change of amplitude shows as a row of another color.
Many records fit on one screen, so slow changes and rare events are easy to see.

Select **Analyze → Display → View → Map**, or send `DISP:CONT VIEW,6`. The theme stores the view as
`"mode": "map"` in `plot`.

### Reading the plot

The Map shows CH1. When CH1 is off, it shows CH2. The colors follow the plot's vertical scale: the
channel's V/div and position decide which voltage is which color, as they decide where the trace
would be drawn in **Y-T**. Set them so the signal fills most of the plot height to use the whole
color range. A part of the signal above or below the plot takes the top or bottom color.

The strip below the rows shows the channel at the left and the time of one division at the right.
A tick marks each horizontal division when the grid is on, and a taller tick marks the trigger.
The trigger, the pretrigger, **Zoom** and **Pan** place the records on the time axis as in **Y-T**.

Each row comes from one record, so the time between rows follows the acquisition, as in the
[waterfall](SCOPE_WATERFALL.md). The vertical axis therefore has no time labels.

### Map settings

**Analyze → Display → Map settings → Channel** chooses the Map's input: **CH1** (the default) or
**CH2**; when it is off, the other one. The Map keeps its own choice, apart from the Video view's.

**Map rows** chooses what one row is:

- **Records** (the default): each displayed record adds one row, as described above.
- **Slices**: one record is cut into slices one division long, one row each, from the left edge of the
  screen onwards. The whole Map is redrawn as one picture for each record. The time/div and the zoom
  set the length of a slice, and a longer record (more points in the Acquisition settings) gives more
  rows. Each column's color is the mean of its samples, no sweep line is drawn, and the strip shows
  the number of rows and the time each covers, for example `14×200us`.

**Align on trigger** (On by default, shown only for **Slices**) starts each slice at the next crossing
of the trigger level on the trigger's edge, read on the trigger channel. When no crossing is found
near the expected place, the slice starts one division after the previous one. With alignment off,
the slices follow each other at fixed steps, which shows how a signal drifts against the slice length.

From a PC: `DISP:CONT MAPCHANNEL,0|1` (CH1, CH2), `DISP:CONT MAPROWS,0|1` (records, slices) and
`DISP:CONT MAPALIGN,0|1`. The theme stores them as `"map": {"channel": 2, "rows": "slices", "align": false}`,
written only when they differ from the defaults.

## Video

The **Video** view draws a composite video signal as a monochrome television does: one row per video
line, its black level black and its peak white. Select **Analyze → Display → View → Video**, or send
`DISP:CONT VIEW,7`. The theme stores the view as `"mode": "video"`.

It finds the syncs by itself (the trigger does not matter): it measures the line period from them and
starts each row at its own line's sync. A source whose lines are not exactly 64 µs (PAL/SECAM) or
63.6 µs (NTSC), like many game consoles, still gives straight vertical edges. Each row shows the
active part of its line, without the sync and the porches.

The picture fills all the rows. When the record holds the field's vertical sync, the rows show the
field's active lines, as a television does, without the lines of the vertical blanking (their syncs,
teletext and test lines): 288 lines of a 625-line field from its 23rd line, 242 of a 525-line field from
its 21st, 576 (576p) or 480 (480p) at 31 kHz. With fewer rows than lines (the instrument's plot), each
row is the mean of the lines it covers, each weighted by its share: no line is dropped and fine detail
does not alias. With more rows than lines, a row interpolates the two lines around it. Each line's
sync edge is found to a fraction of a sample, where the signal crosses the sync's half level: vertical
edges stand straight, with no jitter of a sample from line to line. When the record holds a whole field
after a vertical sync, the picture starts at the field's first line and stays still from record to
record. A PAL field takes 20 ms, so at 12.5 MS/s use 256K points or
more. A record shorter than a field fills only the rows of the lines it holds, at the field's scale
(the strip then shows, for example, `79/312×63.71us`), and the picture starts wherever the record did.
The strip shows the field's lines and the measured line period, for example `312×63.68us`.

### Video settings

**Analyze → Display → Video settings → Channel** chooses the input decoded: **CH1** (the default) or
**CH2**; when it is off, the other one (one channel is decoded at a time, the picture filling the plot).
With both channels on, the 512K record memory is shared: turning the other channel off gives the decoded
one all of it.

**System** chooses the system: **Auto** (the default), **PAL/SECAM
lines** (625 lines, 64 µs) or **NTSC lines** (525 lines, 63.6 µs). Auto finds it from the signal: the
field's length when the record holds two vertical syncs (312.5 or 262.5 lines), the part of the record
longer than an NTSC field on one side of its sync (625 lines), or a standard line period (64 or
63.56 µs, within 0.1 µs). It keeps what it found while the line period stays; an off-standard period
with no other clue (a game chip's 63.7 µs) counts as PAL from 63.65 µs up.

The line rate is always found from the signal, whatever System says: 15 kHz lines (PAL, SECAM, NTSC and
their 240p/288p) or 31 kHz lines (480p or 576p, as from a PSP's or a DVD player's progressive
component output), whose frame of 525 or 625 lines is drawn whole. Colour stays grey at 31 kHz (a
component Y signal carries no colour burst).

**Scan** chooses how the fields make a picture: **Auto** (the default), **Progressive** or
**Interlaced**.

- **Progressive**: each field is the whole picture, as from a game console's or home computer's 240p or
  288p (the same lines every field), or a 31 kHz frame. Each record redraws every row.
- **Interlaced**: a broadcast picture's two fields, 312.5 (or 262.5) lines each, the second's lines between
  the first's. The view measures where each field's first line lies after its vertical sync (half a
  line apart for the two fields) and places the field there, half a line from the other field's place:
  the picture stands still from field to field, with no half-line jump. Each record draws its own field
  over the whole picture; no rows of an earlier record are kept, so a moving picture never shows two
  moments woven together.
- **Auto**: interlaced when a field lasts a whole number of lines and a half (two vertical syncs in the
  record) or when fields of both half-lines came in the last 8 records; else progressive. 31 kHz lines
  are progressive.

The strip under the picture shows, in white in its middle, the system and the scan of the picture drawn:
`PAL - Interlaced`, `NTSC - Progressive`, `SECAM - Interlaced`, or `PAL/SECAM - Progressive` for
625 lines whose colour was not decoded (Colour off, or no burst).

Choosing the Video view also sets up the acquisition for it: run mode 360/90 (Settings → Performance),
Record memory 256K (512K with Colour on), Interleave CH1 off, Deep memory **Higher sample rate**
(Analyze → Acquisition) and the decoded channel at 500 mV/div (the probe's ratio counted) and 2 ms/div:
a field and its vertical sync in each record, at 11.25 MS/s for the grey picture and 22.5 MS/s for
colour (which needs the carrier). Switching Colour on or off in the Video view changes the record
memory to match, while it is still the one the view set. Choosing the other channel in the Video view
puts the first one's scale back and sets the new one's. A pop-up lists them when Settings → Keys &
tips → Adjustment pop-ups is on for the scope. Leaving the Video view puts back the values from before,
each one that is still as the Video view set it (a value changed since stays), and a pop-up says so.
After a power cycle in the Video view the values from before are not known, so they stay.

**Colour** (Off by default) decodes the colour carrier (4.43 MHz for PAL, 3.58 MHz for NTSC) as a
colour television does. Each line's colour burst gives the carrier's phase and size: a burst that
switches by about 90 degrees from line to line is PAL, whose V axis is switched back on every other
line and averaged with the previous line (a PAL receiver's delay line); a fixed burst is decoded
without the switch. The burst's size sets the colour strength (automatic colour control). A line
without a burst stays grey. Each pixel keeps its own brightness (32 levels) and each pair of pixels
its colour (a 4:2:2 picture, as video carries it: 7 steps of each colour difference, finer near grey,
dithered so that slow changes of colour show no bands); greys stay grey.

With **PAL/SECAM lines**, Colour also decodes **SECAM**, which it recognises by itself: SECAM's
carriers in the back porches take turns between 4.250 MHz and 4.406 MHz from line to line, where PAL's
burst stays at 4.434 MHz. SECAM sends each colour difference as a frequency, one per line: B−Y on the
4.250 MHz lines and R−Y on the 4.406 MHz lines. The view measures the carrier's frequency along each
line, undoes the transmitter's colour pre-emphasis, and takes the other colour difference from the
previous line, as a SECAM receiver's delay line does. The strip shows `SECAM` before the line count.

Colour needs at least four samples per carrier cycle: 17.8 MS/s for PAL and SECAM, 14.4 MS/s for NTSC.
At 25 MS/s, 512K points hold about one PAL field. Below that rate the picture stays grey and the strip
shows `B/W`. Probe the composite video before any RF modulator: the view cannot read an RF output.
Each line's samples are read once: in colour, the carrier's components and the brightness come from
each column's sums over the column and its two neighbours (about two carrier cycles), the carrier taken
out of the brightness. The grey picture of a colour signal takes the carrier out with a mean one
carrier cycle long, whose null falls on it: no dot pattern on coloured areas.

The view reads the record as little as it can, for a fast refresh with a 512K record: the sync pulses
are found by probes 1.2 µs apart (a sync lasts longer), the samples around each pulse's edges read one
by one; each field line is then decoded once, in order. The Video view draws no trace, so the record is
not also reduced for one.

From a PC: `DISP:CONT VIDEOCHANNEL,0|1` (CH1, CH2), `DISP:CONT VIDEOLINES,0|1|2` (Auto, PAL/SECAM,
NTSC), `DISP:CONT VIDEOSCAN,0|1|2` (Auto, progressive, interlaced) and `DISP:CONT VIDEOCOLOUR,0|1`. The
theme stores them as `"video": {"channel": 2, "lines": "ntsc", "scan": "interlaced", "colour": true}`
(`"pal_secam"`, `"progressive"`; `"auto"` is also read), written only when they differ from the
defaults (CH1, Auto, Auto, off).

## When the rows are cleared

The rows are cleared when the time axis or the meaning of a color would change:

- another Map rows, Align on trigger, Channel, System, Scan or Colour setting
- another zoom, pan, held time/div, trigger lock or square grid setting
- another position, gain, inversion or visibility of a channel
- another acquisition timebase, record length or sample rate
- another input range, coupling, probe setting or calibration of the channel shown
- another view, or **Analyze → Display → History → Clear history and reference**.

Persistence, trace width and FFT settings leave the rows in place.

## RUN, HOLD and Single

In RUN, each displayed record adds a row in the Map, or redraws the picture for slices and in the
Video view. HOLD freezes the rows. Repainting the held record adds no row. A Single capture adds the
row (or the picture) of its record.

## Limits

These views are display-only. They have no cursors and no history export. The rows share memory with
the persistence trails and the FFT waterfall, which these views do not use.
