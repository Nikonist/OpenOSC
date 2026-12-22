# Eye diagram

Made by Nikonist. A Scope view (`Mode::Eye`) that overlays every bit of each record onto a window of one
to three unit intervals (UI). The traces show how much a digital signal varies in level and in timing
around its edges, and the view measures the eye's height, width, jitter and edge times. A clock channel
adds setup and hold times; UART frames add the line's rate error. Optional masks give PASS or FAIL.

It is a qualitative eye. It is not a compliance test: there are no standard masks, no calibrated jitter
floor and no bit-error-rate extrapolation. See [Limits](#limits).

## Opening it

* **Analyze > Eye diagram** switches the Scope to the eye on the selected channel and opens its settings.
  When the protocol decoder is set up, the eye takes its clock from it: UART or RS-232 gives the UART
  clock and frame. It selects the nearest listed rate within 3% of the decoder's rate, or Auto. SPI gives the data input and
  the clock edge its mode samples on (modes 0 and 3 rising, modes 1 and 2 falling).
* **Display > View > Eye** returns to the eye with its current settings.
* In the eye view, press **F4** and select **Eye diagram** to edit the settings without reapplying
  the decoder settings.

## Settings (Analyze > Eye diagram)

| Row | Choices | What it does |
|---|---|---|
| Data input | CH1, CH2 | The channel that is folded. |
| Clock | Recovered, CHn rising, CHn falling, CHn both edges, UART | What places the bits (see below). The clock modes use the other channel. |
| Bit rate | Auto, 1200 b/s … 50 Mb/s | Auto: found from the record's own edges. A rate set must match the edges within 5 %; UART uses it as a receiver would. |
| Threshold | Auto, 10 … 90 % | The decision level. Auto: halfway between the two levels. |
| Window | 1, 2, 3 UI | Unit intervals across the plot. The eye's opening is centred. |
| Mask | Off, Small, Medium, Large | A hexagon in the opening (see [Mask](#mask)). |
| UART frame | 7 … 13 bits | Start, data, parity and stop bits of one frame (UART clock only). |
| History | Infinite, 1 s, 5 s | Infinite accumulates until Clear. 1 s and 5 s are half-lives: every count and statistic halves once each. |
| Clear | | Starts the eye again (also Display > History > Clear). |

The eye also starts again when the data input, clock, bit rate, threshold, window or frame changes, and
on any change of V/div, position, sample rate, record length or channel. Pan, zoom, FFT settings and Y-T persistence leave the eye intact.
Changing the mask updates its outline immediately, including on HOLD. The verdict returns with the
next folded record and counts hits from then on. In Roll, only non-overlapping snapshots contribute.

Remote control: `DISP:CONT EYECHANNEL|EYECLOCK|EYEBITRATE|EYETHRESHOLD|EYEWINDOW|EYEMASK|EYEFRAME|EYEHISTORY`.
Each takes the index of its choice, in the order of the table above. `VIEW` 5 is the eye.

### Clocks

* **Recovered**: a software clock-data recovery. The intervals between the first edges give the unit
  interval (estimated from short runs and refined by least squares). A line through those
  edges gives the starting phase. A second-order PLL then tracks every edge, with a loop bandwidth of the
  bit rate / 1667 and damping 0.707 (the "golden PLL" of serial standards). Jitter is measured against
  this clock, so it excludes wander slower than the loop. For NRZ data: RS-485, CAN, SPI MOSI alone,
  Manchester at twice its rate, and similar.
* **CHn rising / falling / both edges**: the other channel is the clock (SPI SCK, I2S BCLK, a DDR strobe).
  Each data sample is placed between the two clock edges around it, so the clock's own jitter and
  frequency changes are followed exactly. The opening is centred on the clock edge the data is sampled
  on, which is drawn as a dashed line. The clock channel's own trace is drawn under the data in its
  colour. Both channels must be on, which excludes the ZT706S's interleaved CH1.
* **UART**: each frame is placed by its start bit (the edge away from the idle level, which is found from
  the longest run) and lasts *UART frame* bits. With a bit rate set, the bits are placed at that rate,
  as a receiver samples them. A line that runs fast or slow shows its eye closing towards the end of the
  frame, and the line's own rate error is measured. Idle time between frames is not drawn.

## Display

* The data's traces are counted per pixel in a log scale and drawn in the waterfall's colours: dark
  blue for rare traces, then cyan, green, yellow, and red for the most frequent.
* The **threshold** is a dashed line in the data channel's colour.
* The **mask** is drawn in red. Traces that crossed it are white, and a tag at the top left says
  **PASS**, or **FAIL** with the number of hits.
* The top line explains anything the last record could not do (below). Otherwise it notes a bit rate
  above half the input bandwidth, a sampling locked to few phases of the bit, or few samples per bit.
* The strip below the eye shows the measured bit rate, the samples per UI, the bits folded so far and
  the time per division (the window's span / 10). Ticks mark each unit interval's start.
* The footer has two eye pages, in place of the readouts (REL turns them):
  1. **H**: the eye's height. **W**: its width in UI. **J**: RMS jitter and **Q**. In the clock modes,
     **tsu** and **th** (setup and hold) replace J and Q.
  2. **tr** and **tf**: 10–90 % edge times. **X**: crossing level. Then **Baud** (UART with a rate set:
     the line's rate error), **J** (clock modes) or **Jpp** (peak-to-peak jitter).

## Measurements

All statistics come from the samples themselves, never from the pixels, and accumulate with the
history.

| | Definition |
|---|---|
| Levels | Means and standard deviations of the samples in the middle 20 % of each bit (the clock modes: around the sampling edge), split at the threshold. |
| Height (H) | (high − 3σ<sub>high</sub>) − (low + 3σ<sub>low</sub>), in volts; 0 for a closed eye. |
| Q | (high − low) / (σ<sub>high</sub> + σ<sub>low</sub>). |
| Jitter (J, Jpp) | Each edge's time against the clock: its time interval error (TIE). J is its RMS; Jpp is its peak-to-peak over the last two half-lives (all of it with an infinite history). In the clock modes: the data edges' time after the clock edge. |
| Width (W) | 1 − Jpp / UI. |
| Crossing (X) | The mean level of the samples within ±3 % of a UI of the crossing, between 20 and 80 % of the swing, in percent of the swing (50 % for a symmetric eye). |
| tr, tf | From the last 10 % crossing before an edge to the next 90 % one (rising), interpolated between samples. |
| tsu, th | The shortest time between a data edge and the next clock edge (setup) and between a clock edge and the next data edge (hold). |
| Baud | UART with a rate set: the slope of the edges' error against their bit number in the frame, as the line's rate relative to the rate set. |

## Mask

A hexagon centred in the window's middle opening, its width in UI and its height in fractions of the
measured swing around the threshold:

| | Half-width at the threshold | Half-width of the flat top | Half-height |
|---|---|---|---|
| Small | 0.25 UI | 0.10 UI | 15 % |
| Medium | 0.32 UI | 0.16 UI | 25 % |
| Large | 0.38 UI | 0.22 UI | 35 % |

Hits are pixel crossings of traces inside the mask. They decay with the history, like everything else.

## Messages

| Message | Meaning, and what helps |
|---|---|
| Waiting for a record | Nothing folded yet. |
| No signal on CHn | The data swings less than six ADC codes. |
| Too few bits: lengthen the time/div | Fewer than eight edges in the record. |
| No clock on CHn | A clock mode with the other channel off, without edges, or with the interleaved CH1. |
| Too few samples a bit: shorten the time/div | Fewer than two samples per UI. |
| No lock: set the bit rate | The edges fit no rate (or not the rate set). Set the rate, or check the threshold. |
| Above the input bandwidth | A bit rate above 25 Mb/s: the 50 MHz input closes the eye itself. |
| Few phases sampled: change the time/div | The bit clock is locked to the sample clock at fewer than 16 samples per UI, so parts of the bit are never sampled. Another time/div (another sample rate) helps. |
| Few samples a bit | Fewer than four samples per UI: edge times are interpolated coarsely. |
| Edges faster than the sampling: shorten the time/div | The edges rise or fall within two sample periods (a fast square at a long time/div). An edge between two samples is timed only to within one sample period (about 0.29 of it RMS), so the footer marks jitter and edge times as upper limits ("<") and the width as a lower one (">"). |

When the signal goes (no swing, too few edges, no clock), the eye is cleared at once and waits for the next
signal with the message shown. A record that fits no rate, or has too few samples a bit, clears it after three
such records in a row, so one disturbed record does not lose what was folded.

## Limits

* **Bandwidth.** Both models have a 50 MHz input (about 7 ns rise time). Eyes up to about 20–25 Mb/s are
  meaningful. Above that, the scope's own response dominates.
* **Sampling.** Up to 100 or 140 MS/s per channel (run mode 200 or 280 MHz), and 200 or 280 MS/s on an
  interleaved CH1. Because the bits fall at phases the sample clock does not share, the samples of
  thousands of bits fill the eye more finely than the sample period, as an equivalent-time view. The
  exception is a locked ratio, which is flagged. The time/div sets the sample rate: use the shortest
  time/div that still holds at least eight bits. One record of 512k points at 280 MS/s holds about
  18,700 bits at 10 Mb/s.
* **Probes.** Use ×10. A ×1 probe has only a few MHz of bandwidth.
* **Vertical.** 8-bit ADC codes. On the ZT706S's interleaved CH1 (and the ZT703S with Interleave CH1 on),
  the two ADCs' small mismatch adds some spread.
* **Cost per record.** The fold covers up to 65,536 sample steps. For slow signals a step spans
  about 1/20 UI and the intervening samples still contribute to edge timing. At most 1,024 UI of
  traces are drawn per record.

## How it works

`include/openosc/ui/scope/eye.hpp` and `src/ui/scope/eye.cpp` (the fold, the clock and the statistics),
`src/ui/scope/eye_drawing.cpp` (the painter).

Each record is read three times:

1. **Levels.** A histogram of the data's codes (Otsu's split) gives the two levels, the swing, the
   threshold and hysteresis. Near either level, the hysteresis is reduced so a clean edge can still
   cross the band. The histogram uses up to 65,536 points in contiguous runs across the first
   524,288 samples, including both phases of a two-sample clock.
2. **Clock.** The first edges give the unit interval and phase (Recovered, UART), or the clock channel's
   edges give its period (clock modes). On Cortex-M7 the DSP instructions compare four corrected
   samples at once on settled levels. The fold reads both channels from each shared ADC word.
3. **Fold.** Every sample is placed by its phase within its bit, and the statistics are taken alongside.

The traces between samples are counted into a **plane of one unit interval** (4 bits per pixel). The
window repeats this plane `window` times, so each trace is drawn once whatever the window. A pixel's
level *L* stands for about 2<sup>L−1</sup> crossings: a crossing raises it with a chance of
2<sup>−(L−1)</sup> (a probabilistic counter). A plane whose peak would pass the top is halved, so the log
scale keeps accumulating indefinitely. The clock channel has its own 2-bit plane.

Like the FFT waterfall, the eye **borrows the persistence bitmap** (76.8 kB), whose trails are unused in
this view: a header with the statistics and the mask's rows, then the two planes (at most 69 kB for a
320 × 224 eye). All-zero bytes are an empty eye, so clearing the bitmap clears the eye. The settings are
packed into three padding bytes of the display options (`EyeOptions::packed()`), so the options and the
themes keep their size. In the display JSON they are an `eye` object holding only the settings that
differ from their defaults.

## Tests

* `test/test_eye`: synthetic records through a 50 MHz input. It checks NRZ with known jitter, noise and
  edge times (the rate within 0.02 %, levels, RMS jitter, width, crossing, rise and fall), a rate set
  and a wrong one, the statuses, bandwidth and phase-gap flags, a clocked bus's setup and hold, UART
  frames 2 % fast against the rate set, masks on a clean and a closing eye, the history's fade and the
  counter's halving, the window placement and the option packing.
* `test/ui_screens`: the view itself, through the real Scope screen. It checks one fold per record,
  HOLD and Single, the palette, the footer pages, the mask, clearing, Y-T clean afterwards and the
  settings page. It also takes screenshots of NRZ with a mask, SPI, UART (both footer pages), a missing
  clock and the Display page, in every language.
