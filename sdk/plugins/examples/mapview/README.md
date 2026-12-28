# MAP plugin (nikonist.map)

The DSO203's MAP mode as an OpenOSC plugin (API 0.1): the level of CH1 as a colour, black at the bottom of
the plot, then blue, cyan, green, yellow and red, up to white at the top. The colours follow the channel's
V/div and position, as the trace would on the screen.

## Settings

| Setting | Values | What it does |
| --- | --- | --- |
| Rows 0rec 1slc | 0, 1 | 0: **Records**, one row a record. 1: **Slices**, one record cut into rows. |
| Row ms, 0 div | 0 to 1000 | Slices: the length of a row. 0: one division. |
| Row plus us | 0 to 999 | Slices: added to the row length, for a fine adjustment. |
| Align trig | 0, 1 | Slices: 1 starts a slice at the trigger, so a signal that repeats once a row stands still. |

**Records**: each record adds one row, the ten divisions around its trigger (the screen's time window), the
newest under the ones before. A white line marks where the next one goes; at the bottom it starts again at
the top and replaces the oldest rows. A steady signal draws vertical bands, jitter blurs them, drift slants
them, a glitch or a missing pulse shows as a row of another colour. The rows start again when the time scale,
the sample rate or the mode changes. Use 8K points or more (Acquisition settings) for a full screen of rows;
shorter records give fewer rows each time. Long records take a while to read, so use a short memory for a
quick map, or HOLD.

**Slices**: the whole picture comes from one record, one row a slice (one division unless set), aligned on
the trigger by default. The readouts give the row time and the number of rows.

## Build and try

```bash
node sdk/plugins/osc-plugin.mjs build sdk/plugins/examples/mapview -o MAP.OPL
node sdk/plugins/osc-plugin.mjs scope MAP.OPL sine --set "Rows 0rec 1slc=1" --png map.png
```

Copy `MAP.OPL` into `/openosc/PLUGINS` with the Recovery USB disk, then Settings -> Plugins -> File, Enable.
The longest step takes 3743 of the 4096 instructions (clang 18).
