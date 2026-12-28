Six built-in waveforms with digit-by-digit frequency entry, and an arbitrary waveform loaded from CSV or SCPI on both models. The generator keeps running in the background while you use the oscilloscope or the multimeter.

The ZT703S plays from its built-in DAC and sets the output with level profiles. The ZT706S sends each waveform to its generator module and sets an amplitude in volts. ZT706S rates and amplitudes are nominal because the module's output has not been measured yet.

Build a custom waveform using the [Harmonics or Bars source example](https://github.com/bve/OpenOSC/wiki/Plugins#ten-examples). Load your build in **Settings → Plugins** with the output off. **Send to generator** leaves it off. Check the level and sample rate before enabling it. The GD32H737 ZT703S can calculate the point count but its PWM output cannot play a table.

From v0.24.7 the ZT706S keeps its generator module powered when switching between DMM and Scope. Enabling the output from DMM no longer restarts the module with its default 1 kHz square wave. The output control still switches the signal on and off.

## Keys

| Key | Action |
| --- | --- |
| **F1 Wave** | **WAVEFORM** menu with the shape, duty, level or amplitude and the AWG file |
| **F2 Frequency / Sample rate** or **MENU** | Frequency editor for built-in waveforms, sample-rate editor for Arbitrary |
| **F3 Params** | **PARAMETERS** menu with the level or amplitude, duty, presets, output settings and layout |
| **F4 Output** or **HOLD** | Output on/off |
| **MODE** | Tap to return to the oscilloscope. Hold for 1 s to open the multimeter. Hold MODE in the oscilloscope or the multimeter to return to the generator |

On the generator screen, **←/→** step the frequency on the grid 1, 2 … 9 × 10ⁿ (… 900 Hz, 1 kHz, 2 kHz … 9 kHz, 10 kHz …). A step right and a step left return to the same value. A frequency off the grid moves to its nearest grid neighbour, and the top limit of the waveform is the last step. **↑/↓** change the duty of a square wave by 5 %. For the other shapes they step the level profile on the ZT703S or the amplitude by 0.1 V on the ZT706S.

In the menus, **F1**, **F2** and **F3** switch between WAVEFORM, the frequency editor and PARAMETERS. The open field is applied first. **F4** goes back, or cancels an edit.

**Frequency editor.** ←/→ select the digit, ↑/↓ change it, **F2** switches Hz / kHz / MHz (S/s, kS/s, MS/s for Arbitrary), **MENU** applies and **F4** cancels. F1 and F3 apply and open the other menus.

The status line shows the output state. On the ZT706S **SENDING** means the module has not yet confirmed a new setting, and **NO ACK** means it did not answer.

## Menus

```
WAVEFORM (F1)
├── Wave .................................. [Sine | Square | Triangle | Half sine | Positive sine | Sawtooth | Arbitrary]
├── Duty .................................. square only
├── Level (703) / Amplitude (706)
├── Frequency ............................. shown with its maximum, edit with F2  (Sample rate with Arbitrary)
└── AWG file → ............................ load a CSV table

PARAMETERS (F3)
├── Level (703) / Amplitude (706)
├── Duty
├── Preset ................................ [10 Hz | 50 Hz | 100 Hz | 500 Hz | 1 kHz | 2 kHz | 5 kHz | Reference 1kHz (703)]
├── Frequency
├── Output settings →  (703)
│   ├── Square out ........................ [Factory: DAC <1kHz | PWM always]
│   ├── DAC min ........................... codes, steps of 25
│   └── DAC max ........................... codes, steps of 25
└── Layout → .............................. order of the Frequency, Preview and Buttons blocks
```

If a new shape or level lowers the limit below the current setting, the menu clamps the frequency or amplitude and says so.

## Waveforms and limits

| Waveform | ZT703S max | ZT706S max |
| --- | --- | --- |
| Sine | 344 kHz | 10 MHz |
| Square | 1 MHz (PWM), 100 kHz (DAC) | 2 MHz |
| Triangle | 100 kHz | 2 MHz |
| Half sine | 129 kHz | 2 MHz |
| Positive sine | 294 kHz | 2 MHz |
| Sawtooth (ramp) | 100 kHz | 200 kHz |

The lowest frequency is 1 mHz on the ZT703S and 1 Hz on the ZT706S.

The ZT703S DAC updates at up to **6.25 MS/s** in the **200/100** and **250/125** profiles. The Sine and Positive sine limits in these profiles are **223.2 kHz**. Near the limit the timer's steps are coarser. For example, a 200 kHz request produces about 198.4 kHz. When the generator streams from the DAC, the oscilloscope's maximum sample rate is halved and the scope shows `ADC max /2`.

On the ZT706S the sine limit also depends on the amplitude, 10 MHz at 3 V or less, about 9.52 MHz at 3.5 V, 6.90 MHz at 4 V and 995 kHz at 5 V.

<a name="level"></a>

## Level and duty

- **ZT703S.** Level profiles **Dedicated**, **Low**, **High** or **Custom** DAC codes 0–4095. The preview line shows what sets the level, for example `DAC 600-3600`. Values are DAC output codes without voltage calibration. Editing **DAC min** or **DAC max** under **Parameters → Output settings** selects Custom. **Square out** uses the DAC below 1 kHz and PWM from 1 kHz by default, or PWM at every frequency. It applies to a square on the Dedicated level. Duty is 0–100 % in 0.5 % steps.
- **ZT706S.** Amplitude 0–5 V in 0.1 V steps, default 3.0 V. Each shape has its own amplitude limit. Duty is 1–100 % in 1 % steps.

**Preset → Reference 1kHz** on the ZT703S sets a 1 kHz, 50 % square on the Dedicated level with PWM.

## Arbitrary waveforms

Create a CSV with one code from 0 to 4095 per line and copy it to `/openosc/AWG/` via Recovery. Select **Arbitrary** under **F1 Wave**, open **AWG file** and load the table with **MENU**. Set the sample rate with **F2**, then start playback with **F4 Output**. The frequency block then shows the repetition rate, the number of points and the applied sample rate.

| Model | Points per table | Sample rate | Playback |
| --- | --- | --- | --- |
| ZT703S | 2–1024 | 1 S/s to 6.25 MS/s at 200 or 250 MHz, 10 MS/s at 280 or 360 MHz | 12-bit DAC |
| ZT706S | 20–255 | 1 S/s to 200 MS/s, nominal | The generator module plays each code rounded to the nearest 8-bit value |

The repetition frequency is the applied sample rate divided by the number of points. The table is held in RAM. After a restart, load it again before starting playback. Tables can also be loaded over SCPI with `SOUR:ARB:DATA`. [CSV limits and SCPI upload](https://github.com/bve/OpenOSC/blob/main/docs/AWG.md)

<a name="probe-calibration-output-zt703s"></a>

## Probe calibration output

While the generator output is **OFF**, the oscilloscope screen drives the output jack with a 1 kHz, 50 % square wave for adjusting ×10 probes. The generator still shows OFF. Turning the output on takes the jack with your waveform, and turning it off brings the square back. On the ZT703S the square comes from PWM, and on the ZT706S from the module at 3.0 V.

The square stops on the multimeter screen, while the multimeter's serial output is on, during zero and gain calibration, during a run mode change and at power-off. After an output error it waits until you switch the output off. The voltage at the jack has not been measured yet.

To switch the square off, set **Settings → Device → Power → Generator → 1 kHz reference** to **Off**. The instrument remembers the choice.

## At power-on

**Settings → Device → Power → Generator → Generator at startup** is **Off** (default, output off after power-on) or **Restore last** (the output turns on again if you last switched it on). With Arbitrary selected, the output stays off after a restart because the table has to be loaded again.

## Layout

The order of the frequency, the preview and the soft keys is set in **F3 → Layout** or **Settings → Display → Appearance → Generator layout**. Changing it does not interrupt the output.

## Bode analyzer

**Analyze → Bode (FRA)** on the oscilloscope uses the generator to sweep a circuit. See [[Bode Analyzer]].
