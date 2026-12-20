# Generator sweep and burst

On the **ZT703S**, open **Generator → Params (F3) → Output settings**. Select one of the six built-in waveforms first. Set the parameters below **Mode**, choose a mode, and use **Output (F4)** on the main screen to start or stop the output.

| Mode | What the output does |
| --- | --- |
| Off | Plays the usual continuous waveform at the set frequency. The output switch is separate. |
| Sweep Linear | Changes frequency in equal Hz steps over time. |
| Sweep Log | Changes frequency by equal ratios over time. |
| Burst | Repeats a group of active cycles followed by idle cycles. |

The ZT706S uses a separate generator module. Both models support [arbitrary waveforms](AWG.md) and the updated preview. The sweep and burst controls apply only to the ZT703S DAC. Selecting Arbitrary or a frequency preset returns to continuous operation.

## Sweep

- **Sweep start** and **Sweep stop** set the lower and upper limits in 1–2–5 steps. The maximum depends on the waveform and timer clock. Select **Up**, **Down** or **Up-down** to choose the direction.
- **Sweep time** is the duration of one pass, from 0.1 to 600 seconds. Up-down takes twice that time for a round trip. Stopping and starting begins a new pass.
- The main display shows the timer-derived frequency during playback. The preview illustrates the direction and shape of the sweep, with a compressed frequency range. Use CH1 to measure the actual output.
- This is a stepped sweep. The foreground loop advances the timer about every 10 ms and the frequency readout updates about every 100 ms. Rendering and file operations can delay a step. The next step follows elapsed time, so some frequencies may be skipped. A prescaler change can extend a sample. The timer's resolution also limits the number of distinct frequencies at the upper end.

The DAC reuses the same waveform table throughout a sweep. Its sample count and dedicated sine level follow the upper frequency. Editing the fixed frequency exits sweep mode. Bode measurements use their own excitation settings.

## Burst

**Burst cycles** and **Burst idle** each count whole periods. Each must be at least one, with a combined limit of 36. At 1 kHz, 3 active cycles and 4 idle periods give 3 ms of signal and 4 ms of pause, repeating every 7 ms. Idle is the midpoint for sine and the minimum code for other shapes. The preview shows a full group.

The complete group fits in one 1024-sample DMA buffer. Longer groups leave fewer samples per period. A duty cycle that would lose a narrow pulse is refused. Both programs use the DAC, including dedicated square waves, so the DAC frequency and simultaneous acquisition limits apply.

The instrument saves the program parameters with its settings. The existing startup output preference controls whether playback resumes. To inspect a running program remotely, see [SCPI generator controls](SCPI_DESKTOP.md#scope-dmm-and-generator-together).

Based on the generator improvements proposed by [Nikonist in #666](https://github.com/bve/OpenOSC/pull/666).
