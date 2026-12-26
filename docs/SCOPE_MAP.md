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
- **PAL lines** and **NTSC lines**: the slices are one video line long (64 µs or 63.6 µs). To fit a
  whole field on the plot, the Map takes every second line when the plot has fewer rows than a field
  has lines. Feed the composite video signal to the channel shown and use a sample rate of at least
  a few MS/s.

**Align on trigger** (On by default, shown only for slices) starts each slice at the next crossing of
the trigger level on the trigger's edge, read on the trigger channel. For video, trigger on the
falling edge with the level between the sync tip and the black level: each row then starts at its
line's sync, so the picture stays straight. When no crossing is found near the expected place, the
slice starts one line or division after the previous one. With alignment off, the slices follow each
other at fixed steps, which shows how a signal drifts against the slice length.

In the slice modes, each column's color is the mean of its samples, the strip shows the number of
rows and the time each covers (for example `160×64us`), and no sweep line is drawn.

From a PC: `DISP:CONT MAPROWS,n` (0 records, 1 slices, 2 PAL lines, 3 NTSC lines) and
`DISP:CONT MAPALIGN,0|1`. The theme stores them as `"map": {"rows": "pal", "align": false}`, written only
when they differ from the defaults.

## When the rows are cleared

The rows are cleared when the time axis or the meaning of a color would change:

- another Map rows or Align on trigger setting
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
