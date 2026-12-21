# Waveform clone

Made by Nikonist. **Analyze > Waveform clone** cuts a part out of the scope record on show and makes it the
generator's Arbitrary waveform, played back at the speed it was captured. The meter can then reproduce a
real-world signal, such as a sensor output, a glitchy pulse or a noise burst, to feed another circuit.

## Use it

1. Capture the signal in Y-T. **HOLD** keeps the record still while you choose; in RUN the panel works on the
   record shown when it opened (or at the last change) until **Take the newest record**.
2. Open **Analyze > Waveform clone**. The panel shows a preview of the waveform it would send, how many points
   it has and how often it repeats, and the generator's sample rate for it.
3. Choose what to clone (see below). Every change shows the new waveform at once.
4. **Send to generator**: the waveform becomes the generator's Arbitrary waveform at that rate. The output stays
   on or off as it was; when it is off, the tooltip says so. Turn it on in **GEN** (Output, F4).
5. **Save as AWG file** (optional): writes `/openosc/AWG/CLONEnnn_<rate>Sps.csv`. It can be loaded again with
   **GEN > Wave > AWG file**, and its name suggests its rate. When the saved waveform is also the one just sent,
   it becomes the generator's AWG file and is restored at the next start, like a loaded CSV.

## Settings

| Row | Choices | What it does |
|---|---|---|
| Source | CH1, CH2 | The channel cloned (as named on screen). |
| Part | One period, Whole screen, Between cursors | **One period**: the period nearest the middle of the screen, from one rising crossing of the middle level to the next. The crossings are found between samples, so the loop closes without a step. **Whole screen**: everything the plot shows (zoom and pan included). **Between cursors**: between the time cursors A and B (turn them on in Analyze > Cursors). |
| Level | 100 %, 75 %, 50 %, 25 % | How much of the generator's range the waveform fills, centred. |
| Invert | Off, On | Upside down. |

## How the waveform is made

* **Points**: as many as the generator holds (ZT703S 1024, ZT706S 255) and the part has samples. Each point is
  the mean of the samples it covers, so a long part is not aliased. A part with fewer samples than the generator's
  minimum (ZT706S 20) is interpolated.
* **Rate**: points divided by the part's duration, in whole S/s, so the waveform repeats at the rate it was
  captured (one period: the signal's own frequency). When that rate is above what the generator can play (ZT703S
  6.25 MS/s at 200 MHz, 10 MS/s at 280 or 360 MHz), fewer points are used.
* **Levels**: the part's lowest and highest samples map to the generator's codes (Level), so the shape is kept,
  not the volts. On the ZT706S the module receives each code as its nearest byte (see `docs/AWG.md`).

## Messages

| Message | What to do |
|---|---|
| No whole period | Fewer than two rising crossings on screen: lengthen the time/div, or use Whole screen. |
| Flat signal | The part has no swing: check the source and its V/div. |
| Too fast for the generator | The part is shorter than the generator's fastest rate allows: lengthen the time/div. |
| Too slow for the generator | The part needs less than 1 S/s: shorten the time/div. |
| CHn is off / Not in Roll | Turn the channel on, or stop Roll and capture in Y-T. |

## Limits

* The levels are scaled to the generator's range, not reproduced in volts.
* The clone is only as detailed as the generator's points: a long part with fast details loses them in the
  averaging. Clone a shorter part for those.
* A sent waveform is volatile, as an SCPI upload: save it as an AWG file to keep it after a restart.

## For developers

* `include/openosc/acquisition/waveform_clone.hpp`, `src/acquisition/waveform_clone.cpp`: `WaveformClone::make`
  and `period` (no LVGL; tests in `test/test_waveform_clone`).
* `include/openosc/ui/editors/waveform_clone_properties.hpp`: the panel (its preview through `PropertyList::preview`).
* `src/application/instruments/clone_keys.cpp`: the panel's keys, the send (the generator's stage, as the AWG
  loader, with a lent bank on the ZT703S while a built shape plays) and the CSV. The draft (about 2.2 KiB) is on
  the LVGL heap while the panel is open: no static RAM, no growth of the controller beyond a pointer.
