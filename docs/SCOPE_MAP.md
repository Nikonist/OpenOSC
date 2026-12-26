# Map view

The **Map** view shows a channel's records as rows of colors, one row per record, the way the
DSO203's MAP mode does. Time runs from left to right, as in **Y-T**. Each column's color is the
level of the trace in that column: black at the bottom of the plot, then blue, cyan, green,
yellow and red, up to white at the top. New rows are written from the top down, and a white sweep
line marks where the next row goes. When the plot is full, the sweep returns to the top and
replaces the oldest rows in place.

A stable, triggered signal draws vertical bands. Jitter bends or blurs them, a drifting frequency
slants them, and a glitch, a missing pulse or a change of amplitude shows as a row of another
color. Many records fit on one screen, so slow changes and rare events are easy to see.

Select **Analyze → Display → View → Map**, or send `DISP:CONT VIEW,6`. The theme stores the view as
`"mode": "map"` in `plot`.

## Reading the plot

The Map shows CH1. When CH1 is off, it shows CH2. The colors follow the plot's vertical scale: the
channel's V/div and position decide which voltage is which color, as they decide where the trace
would be drawn in **Y-T**. Set them so the signal fills most of the plot height to use the whole
color range. A part of the signal above or below the plot takes the top or bottom color.

The strip below the rows shows the channel at the left and the time of one division at the right.
A tick marks each horizontal division when the grid is on, and a taller tick marks the trigger.
The trigger, the pretrigger, **Zoom** and **Pan** place the records on the time axis as in **Y-T**.

Each row comes from one record, so the time between rows follows the acquisition, as in the
[waterfall](SCOPE_WATERFALL.md). The vertical axis therefore has no time labels.

## Rows: records, slices and video lines

**Analyze → Display → History → Map rows** chooses what one row is:

- **Records** (the default): each displayed record adds one row, as described above.
- **Slices**: one record is cut into slices one division long, one row each, from the left edge of the
  screen onwards. The whole Map is redrawn as one picture for each record. The time/div and the zoom
  set the length of a slice, and a longer record (more points in the Acquisition settings) gives more rows.
- **PAL lines** and **NTSC lines**: the Map draws a composite video signal as a monochrome television
  does: one row per video line, its black level black and its peak white. It finds the syncs by
  itself (the trigger does not matter): it measures the line period from them and starts each row at
  its own line's sync. A source whose lines are not exactly 64 µs (PAL) or 63.6 µs (NTSC), like many
  game consoles, still gives straight vertical edges. Each row shows the active part of its line,
  without the sync and the porches. The field fills all the rows: lines are skipped when the field has
  more lines than the plot has rows, and repeated when the record holds fewer. When the record holds
  a whole field after a vertical sync, the picture starts at the field's first line and stays still
  from record to record. A PAL field takes 20 ms, so at 12.5 MS/s use 256K points or more. A record
  shorter than a field fills only the rows of the lines it holds, at the field's scale (the strip
  then shows, for example, `79/312×63.71us`), and the picture starts wherever the record did.

**Colour** (Off by default, shown for PAL and NTSC lines) decodes the colour carrier (4.43 MHz for PAL,
3.58 MHz for NTSC) as a colour television does. Each line's colour burst gives the carrier's phase and
size: a burst that switches by about 90 degrees from line to line is PAL, whose V axis is switched
back on every other line and averaged with the previous line (a PAL receiver's delay line); a fixed
burst is decoded without the switch. The burst's size sets the colour strength (automatic colour
control). A line without a burst stays grey. The pixels have 256 colours (3 bits of red and green, 2
of blue).

With **PAL lines**, Colour also decodes **SECAM**, which it recognises by itself: SECAM's carriers in
the back porches take turns between 4.250 MHz and 4.406 MHz from line to line, where PAL's burst stays
at 4.434 MHz. SECAM sends each colour difference as a frequency, one per line: B−Y on the 4.250 MHz
lines and R−Y on the 4.406 MHz lines. The Map measures the carrier's frequency along each line, undoes
the transmitter's colour pre-emphasis, and takes the other colour difference from the previous line, as
a SECAM receiver's delay line does. The brightness is measured over three carrier cycles, which keeps
the carriers out of it. The strip shows `SECAM` before the line count.

Colour needs at least four samples per carrier cycle: 17.8 MS/s for PAL and SECAM, 14.4 MS/s for NTSC. At
25 MS/s, 512K points hold about one PAL field. Below that rate the picture stays grey and the strip
shows `B/W`. Probe the composite video before any RF modulator: the Map cannot read an RF output.
Decoding colour takes more time than the grey picture, so the Map updates more slowly.

**Align on trigger** (On by default, shown only for **Slices**) starts each slice at the next crossing
of the trigger level on the trigger's edge, read on the trigger channel. When no crossing is found
near the expected place, the slice starts one division after the previous one. With alignment off,
the slices follow each other at fixed steps, which shows how a signal drifts against the slice length.

In the slice modes, each column's color is the mean of its samples and no sweep line is drawn. The
strip shows the number of rows (for video, the field's lines) and the time each covers, for example
`312×64.02us`.

From a PC: `DISP:CONT MAPROWS,n` (0 records, 1 slices, 2 PAL lines, 3 NTSC lines) and
`DISP:CONT MAPALIGN,0|1` (slices only) and `DISP:CONT MAPCOLOUR,0|1` (video lines only). The theme stores them as `"map": {"rows": "pal", "align": false, "colour": true}`, written only
when they differ from the defaults.

## When the rows are cleared

The rows are cleared when the time axis or the meaning of a color would change:

- another Map rows, Align on trigger or Colour setting
- another zoom, pan, held time/div, trigger lock or square grid setting
- another position, gain, inversion or visibility of a channel
- another acquisition timebase, record length or sample rate
- another input range, coupling, probe setting or calibration of the channel shown
- another view, or **Analyze → Display → History → Clear history and reference**.

Persistence, trace width and FFT settings leave the rows in place.

## RUN, HOLD and Single

In RUN, each displayed record adds a row, or redraws the picture in the slice modes. HOLD freezes the
rows. Repainting the held record adds no row. A Single capture adds the row (or the picture) of its record.

## Limits

This first version is display-only. It has no cursors and no history export. The rows share memory
with the persistence trails and the FFT waterfall, which the Map view does not use.
