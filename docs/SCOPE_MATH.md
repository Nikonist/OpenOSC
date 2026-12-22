# Scope MATH

Open **Analyze → Display → MATH** to add a calculated trace. Select one operation at a time.
The advanced operations were contributed by Nikonist.

## Operations

| MATH | Result | Unit |
|---|---|---|
| CH1 + CH2, CH1 − CH2 | Sum or difference of the two inputs | V |
| CH1 × CH2 | Point-by-point product of the two voltages | V² |
| CH1 ÷ CH2 | Point-by-point ratio. A nonzero numerator divided by less than half a CH2 code in magnitude goes off scale. | Dimensionless |
| Integral | Signed area under the input from the left edge of the screen | V·s |
| Derivative | Slope estimated over roughly one screen column | V/s |
| Low-pass | Second-order Butterworth filter that attenuates frequencies above **Cutoff** | V |
| High-pass | Second-order Butterworth filter that attenuates DC and frequencies below **Cutoff** | V |
| Notch 50 Hz, Notch 60 Hz | Estimated mains hum and its second and third harmonics subtracted from the input | V |
| Average | Moving average over **Points** samples | V |

For the first four operations, enable both channels and disable interleaving. For the others,
choose **Input** and enable that channel. Interleaved acquisition supports CH1 alone.

Only the relevant controls appear. **Cutoff** runs from 10 Hz to 1 MHz and must be below half the
sample rate. **Points** runs from 2 to 1024 in powers of two. Use **MATH coupling** to keep the
DC component or subtract the mean of the visible result.

## Reading the trace

Select MATH and use the scale keys to change its vertical scale. The card shows volts per division
for voltage traces. Product, ratio, integral and derivative use 1–2–5 steps in their own units.

* Panning changes the integral's starting point. Zooming in can make noise more apparent in the derivative.
* Low-pass and high-pass filters introduce phase delay. They use up to eight time constants of preceding
  data, limited to 262,144 samples. Near the start of a record the filter may still be settling.
* The moving average uses an even window centred half a sample before the displayed point.
  At a record boundary it repeats the nearest available sample.
* The notch filter estimates hum over the visible interval. Harmonics at or above 45% of the sample
  rate are excluded. A mains frequency that drifts from 50 or 60 Hz may leave residual hum.

## If the trace is missing

| Plot message | What to do |
|---|---|
| MATH N/A | Enable the required input or inputs and check that their calibration is compatible. |
| MATH: cutoff too high | Lower the cutoff or increase the sample rate by shortening the time per division. |
| MATH: lengthen the time/div | Show at least one mains period, 20 ms at 50 Hz or 16.7 ms at 60 Hz. |

## Remote control and settings

Use zero-based menu indices with `DISP:CONT`. To apply the 1 kHz low-pass filter to CH1, enable CH1
and send the following commands.

```text
DISP:CONT MATH,7
DISP:CONT MATHINPUT,0
DISP:CONT MATHCUTOFF,6
DISP:CONT? MATH
```

`MATHPOINTS,3` selects 16 samples for Average. The settings file stores the operation name in
`math` and any non-default filter settings in `math_filter` with `input`, `cutoff_hz` and `points`.
Older settings use CH1, 1 kHz and 16 samples by default.

The [options](../include/openosc/ui/scope/options.hpp) keep the original storage size.
[Source](../src/ui/scope/source.cpp) prepares each projection and caches eight outputs for interpolation.
The notch fit uses every visible sample and computes the basis inner products once per projection.
See [signal tests](../test/test_math_advanced/test_math_advanced.cpp) and
[screen tests](../test/ui_screens/main.cpp).
