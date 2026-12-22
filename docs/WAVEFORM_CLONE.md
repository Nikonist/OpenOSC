# Waveform clone

**Analyze → Waveform clone** turns a captured signal into a repeating [arbitrary waveform](AWG.md).
Use it to replay a sensor signal, a pulse or a burst of noise. The feature is available on the
STM32 ZT703S and on the ZT706S. The modified GD32 ZT703S has a PWM-only output.

## Capture and replay

1. In Scope, display the signal in **Y-T** or **Y-T + FFT**. Press **HOLD** to keep a specific record.
   For a precise cut, enable the time cursors in **Analyze → Cursors** and position A and B.
2. Press **F4** to open **Analyze**. With cursors enabled, **F4** selects the cursor card.
   Press **MENU** on that card to open **Analyze**.
3. Select **Waveform clone**. Choose the source channel and the part to repeat.
   Check the preview, point count, repetition frequency and sample rate.
4. Adjust **Level** and **Invert**. Level scales the waveform around the middle of the generator's
   range. The captured voltage and DC offset are not reproduced.
5. Select **Send to generator**. If the output is live, confirm the change or choose **Cancel**.
   If the output is off, it stays off. Use **GEN → Output (F4)** to turn it on.
6. To reuse the waveform, select **Save as AWG file**. The file appears in **GEN → Wave → AWG file**.

In RUN, **Level** and **Invert** act on the preview you see. A new capture does not replace it
automatically. Changing **Source** or **Part** reads a record again. Select **Take the newest record**
to update the preview explicitly. Refresh after changing the ZT703S clock profile.

## Choosing a section

| Part | What repeats |
| --- | --- |
| One period | The cycle closest to the middle of the screen, between two rising crossings of the signal's midlevel. Show at least two rising edges. |
| Whole screen | The visible time interval, including zoom and pan, limited to the available samples. |
| Between cursors | The time interval between A and B, in either order. |

The source uses the channel numbers shown on screen, including swapped channel labels.
For a flat signal, check the source and vertical scale. In Roll, switch to a timebase that
captures a complete record. If no period is found, show more cycles or choose a different part.

## Timing and resolution

For long, densely sampled cycles, **One period** uses a moving average to locate the two
crossings more reliably in noise. This step affects only the boundaries. The generator table
is built from the original capture.

The ZT703S accepts 2 to 1024 points. The ZT706S accepts 20 to 255 points and converts each
12-bit code to the nearest 8-bit value for its external generator. Long intervals are averaged
into fewer points. Short intervals may require interpolation. A shorter selection can preserve
more of a narrow pulse.

The generator repeats a table at its sample rate divided by its point count. The firmware searches
for a point count that fits the available memory, sample rate and generator clock. It prefers more
points when the estimated frequency error is within 0.05%. The displayed frequency is an estimate.
Integer sample rates, clock dividers and the actual oscillator frequency limit accuracy. If a section
is too fast or too slow, select a longer or shorter interval respectively.

## Files and restart

Each save creates a new CSV under `/openosc/AWG`, for example `CLONE001_200000Sps.csv`.
The filename suggests a sample rate when you load the file. Saving the waveform just sent
associates the file with the loaded table so it can be restored at startup. Saving an edited
preview leaves the generator's selection unchanged. Send the edited preview and save it again
to use it at startup. An unsaved table lives in RAM only.

Based on [Nikonist's contribution](https://github.com/bve/OpenOSC/pull/700).
