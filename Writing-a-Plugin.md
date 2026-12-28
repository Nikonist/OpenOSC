Start with a measurement you can check by hand. This guide builds a DMM plugin that turns 50 mV across a 100 mΩ shunt into **0.500 A**. A second example measures how often a Scope signal exceeds a threshold. You can run both on a computer.

[Install your build](https://github.com/bve/OpenOSC/wiki/Plugins#install-a-plugin) · [SDK source](https://github.com/bve/OpenOSC/tree/v0.24.7/sdk/plugins) · [API reference](https://github.com/bve/OpenOSC/blob/v0.24.7/docs/PLUGINS.md#reference)

## Can I build this as a plugin?

[OpenOSC v0.24.7](https://github.com/bve/OpenOSC/releases/tag/v0.24.7) supports API 0.2 on STM32 and GD32H737 builds of both instruments. An existing 0.1 plugin still runs. Choose the closest example and check the [limits](#design-within-the-limits) before you start.

| Your idea | Starting point | What the firmware provides |
| --- | --- | --- |
| Convert a sensor reading | [Shunt current](#your-first-dmm-plugin) or [Pressure and NTC](#sensor-conversions) | A DMM reading in, a number and unit below the main reading out. |
| Highlight contact or change the digits | [Continuity](https://github.com/bve/OpenOSC/tree/v0.24.7/sdk/plugins/examples/continuity) or [Tubes](https://github.com/bve/OpenOSC/tree/v0.24.7/sdk/plugins/examples/tubes) | A live resistance indicator or a digit atlas for the main reading. |
| Analyse one or two channels | [Threshold measurement](#draw-a-scope-measurement), [MAP and video](#signal-map-and-video-preview) | Up to 512 samples per channel per block, a 160 × 120 picture, two numbers and a status line. |
| Detect and record a fault | [Mask test](https://github.com/bve/OpenOSC/tree/v0.24.7/sdk/plugins/examples/mask) | Reference traces, F3 events, ticks while waiting and permission to request HOLD, logging or a capture file. |
| Synthesize a repeating waveform | [Harmonics](#generator-table) or [Video test line](https://github.com/bve/OpenOSC/tree/v0.24.7/sdk/plugins/examples/bars) | A sample table for the user to transfer to a compatible generator. |

Hardware drivers, new entries in the built-in decoder, changes to the main menus and wireless transports still require firmware work. A plugin has no direct file, network or hardware access. The host handles allowed actions after local confirmation.

When sharing a plugin, include its C source, `plugin.json`, the required API version and a sample input with the expected result. A saved record and a preview image help other contributors reproduce a Scope measurement.

## Get the SDK

The SDK includes C headers, example source code, a command-line tool and offline documentation. Choose the version for your instrument.

| Firmware | SDK source | Checksum |
| --- | --- | --- |
| v0.24.7 on STM32 or GD32H737 | [SDK 0.2](https://raw.githubusercontent.com/wiki/bve/OpenOSC/downloads/plugins/dab723a8/OpenOSC-Plugin-SDK-v0.2.zip) | [SHA-256](https://raw.githubusercontent.com/wiki/bve/OpenOSC/downloads/plugins/dab723a8/SHA256SUMS) |
| v0.24.6 on STM32 | [SDK 0.1](https://raw.githubusercontent.com/wiki/bve/OpenOSC/downloads/plugins/67979656/OpenOSC-Plugin-SDK-v0.1.zip) | [SHA-256](https://raw.githubusercontent.com/wiki/bve/OpenOSC/downloads/plugins/67979656/SHA256SUMS) |

1. Extract the SDK ZIP or use an [OpenOSC checkout at the matching revision](https://github.com/bve/OpenOSC/tree/v0.24.7). This guide uses SDK 0.2.
2. Install **Node.js 22.2 or later** and LLVM's **clang** with the **wasm32** target and **wasm-ld**. I tested LLVM 21 and 22. On Debian or Ubuntu, the compiler and linker packages are `clang` and `lld`. For custom installations, set `CLANG` and `WASM_LD` to the executable paths.
3. Open a terminal in the directory containing both `sdk/` and `include/`. Keep the directory structure intact. The SDK and firmware share [abi.h](https://github.com/bve/OpenOSC/blob/v0.24.7/include/openosc/plugin/abi.h).

Build the pressure sensor example from source and check the output before adapting it to your sensor.

```sh
node sdk/plugins/osc-plugin.mjs build sdk/plugins/examples/pressure
node sdk/plugins/osc-plugin.mjs info PRESSURE.OPL
node sdk/plugins/osc-plugin.mjs eval PRESSURE.OPL 0.5 2.5 4.5 5
```

Expect **0.00**, **5.00** and **10.00 bar**, followed by **--** for the out-of-range input. The tool also reports the number of WebAssembly instructions used. Once you have an `.OPL`, the desktop tool can inspect and run it with Node.js alone.

## Your first DMM plugin

Create a folder called `shunt` beside `sdk`. Save these two files in it.

**`shunt/plugin.json`**

```json
{
    "id": "example.shunt",
    "name": "Shunt current",
    "source": "dc_voltage",
    "unit": "A",
    "decimals": 3,
    "revision": 1,
    "params": [{"label": "Shunt mohm", "default": 100, "min": 1, "max": 1000}],
    "files": ["shunt.c"]
}
```

**`shunt/shunt.c`**

```c
#include "osc_plugin.h"

OSC_EVAL double shunt(double volts, double milliohms, double p1, double p2, double p3) {
    (void)p1, (void)p2, (void)p3;
    return volts / (milliohms / 1000);
}
```

The firmware passes the DC input in volts, followed by the settings in the order listed in `params`. Unused slots are zero. The calculation converts milliohms to ohms before dividing. The minimum of 1 mΩ keeps the divisor positive. If your own conversion cannot produce a meaningful answer, return `OSC_NAN`.

```sh
node sdk/plugins/osc-plugin.mjs build shunt
node sdk/plugins/osc-plugin.mjs eval SHUNT.OPL 0.05 0.2
node sdk/plugins/osc-plugin.mjs eval SHUNT.OPL 0.05 0.2 --set "Shunt mohm=50"
```

| Input | Default 100 mΩ | Edited 50 mΩ |
| --- | --- | --- |
| 0.05 V | 0.500 A | 1.000 A |
| 0.20 V | 2.000 A | 4.000 A |

The optional `--set` applies to that command. To change the default, edit `plugin.json` and rebuild. When you share a plugin, give it a unique ID and raise its revision with each update.

## Draw a Scope measurement

Create a second folder called `share`. The module below estimates the percentage of a CH1 record above a threshold. It checks every fourth sample, counts across blocks and draws a bar when the final block arrives.

**`share/plugin.json`**

```json
{
    "id": "example.share",
    "name": "Time above",
    "source": "scope_ch1",
    "revision": 1,
    "params": [{"label": "Level V", "default": 0, "min": -10, "max": 10}],
    "files": ["share.c"]
}
```

**`share/share.c`**

```c
#include "osc_plugin.h"

static uint32_t above, seen;

OSC_STEP uint32_t share_step(uint32_t input_bytes) {
    (void)input_bytes;
    const OscInput *in = osc_input();
    if (!(in->volts_per_code > 0)) return osc_status("Calibrate this channel first"), OSC_DONE;
    if (in->flags & OSC_INPUT_FIRST) above = seen = 0;

    /* The level as a code. One sample in four keeps the step within its instructions. */
    const double level = (in->params[0] - in->volts_offset) / in->volts_per_code;
    uint32_t higher = 0;
    for (uint32_t i = 0; i < in->count; i += 4) higher += in->samples[i] > level;
    above += higher;
    seen += (in->count + 3) / 4;
    if (!(in->flags & OSC_INPUT_LAST)) return OSC_MORE;

    const double share = (double)above / seen;
    uint8_t *row = osc_rows(58, 4);
    __builtin_memset(row, OSC_RGB332(64, 64, 64), 4 * OSC_CANVAS_WIDTH);
    for (unsigned y = 0; y < 4; ++y, row += OSC_CANVAS_WIDTH)
        __builtin_memset(row, OSC_RGB332(0, 192, 255), (uint32_t)(share * OSC_CANVAS_WIDTH));
    osc_readout("Above", share * 100, 1, "%");
    osc_status("Share of the record above the level");
    return OSC_DONE;
}
```

```sh
node sdk/plugins/osc-plugin.mjs build share
node sdk/plugins/osc-plugin.mjs scope SHARE.OPL sine --set "Level V=0.5" --png share.png
```

The example sine has a 1 V peak. It is above 0.5 V for about a third of each cycle. Look for **Above** near **33%** and a bar spanning about a third of the picture in `share.png`.

Set `source` to `scope_ch2` to use the other channel. Real records must include that channel. To use an instrument capture, replace `sine` with a path to a saved RAW or CSV file, including `.RAW.GZ` or `.CSV.GZ`. CSV input needs the instrument's ADC code columns. See [[Screenshots and Captures]].

### Compare successive records

A Scope plugin keeps its memory while it stays enabled. For a simple mask test, learn a reference from the first complete record and compare later records with it. Keep the sample rate, scale and trigger alignment fixed, or learn a new reference when they change.

1. On `OSC_INPUT_FIRST`, clear the working result for this record. In RUN, a new capture can interrupt the previous job.
2. Compare samples as the blocks arrive. A reference with every eighth sample of a 65,536-sample record takes 8 KiB. A narrow glitch between those samples can go undetected.
3. On `OSC_INPUT_LAST`, mark the reference as ready or update the PASS/FAIL counts. Check `sequence` to avoid counting the same capture again after a setting changes.

The counts cover completed jobs only. With API 0.2, declare the features your plugin needs in `plugin.json`. For example, `"features": ["dual", "key", "reference", "hold", "log"]` provides the other channel when present, an F3 event, reference columns and two actions. Check `OSC_CONTEXT_OTHER` before reading `osc_context()->other`. Use the other channel's own scale and offset.

On the step that returns `OSC_DONE`, call `osc_act(OSC_ACTION_HOLD | OSC_ACTION_LOG)` to request a stop and a log entry. The user must first confirm **Allow actions** on the instrument. Leaving the picture disarms the actions. See the [feature list](https://github.com/bve/OpenOSC/blob/v0.24.7/docs/PLUGINS.md#block-features) and [mask example](https://github.com/bve/OpenOSC/tree/v0.24.7/sdk/plugins/examples/mask).

## Try the examples

The tool accepts either a directory containing source code or a compiled `.OPL`. The following commands compile the examples directly from the SDK. They use synthetic signals and do not need an instrument.

### Sensor conversions

```sh
node sdk/plugins/osc-plugin.mjs eval sdk/plugins/examples/pressure 2.5 --set "Output high bar=16"
node sdk/plugins/osc-plugin.mjs eval sdk/plugins/examples/ntc 10000 33000
```

[Pressure](https://github.com/bve/OpenOSC/tree/v0.24.7/sdk/plugins/examples/pressure) gives **8.00 bar** at the midpoint of a 0–16 bar sensor. [NTC](https://github.com/bve/OpenOSC/tree/v0.24.7/sdk/plugins/examples/ntc) takes readings in ohms. The default 10 kΩ thermistor gives **25.0 °C** and **0.4 °C** for the two readings.

### Signal map and video preview

```sh
node sdk/plugins/osc-plugin.mjs scope sdk/plugins/examples/map sine --rate 1000000 --samples 131072 --frequency 1050 --set "Row ms, 0 auto=1" --png map.png --scale 2
node sdk/plugins/osc-plugin.mjs scope sdk/plugins/examples/cvbs pal --png pal.png --scale 2
node sdk/plugins/osc-plugin.mjs scope sdk/plugins/examples/cvbs ntsc --png ntsc.png --scale 2
```

[Compare the pictures](https://github.com/bve/OpenOSC/wiki/Plugins#read-a-scope-picture). [MAP](https://github.com/bve/OpenOSC/tree/v0.24.7/sdk/plugins/examples/map) produces 120 rows. [CVBS](https://github.com/bve/OpenOSC/tree/v0.24.7/sdk/plugins/examples/cvbs) reports **15.625 kHz / 50.00 Hz** for PAL and **15.734 kHz / 59.94 Hz** for NTSC on these inputs.

**Align trigger** in MAP aligns the slices or centres the trigger in each record row. Select **Records** for a scrolling history. The synthetic sine has no trigger, so these rows start at sample zero. To centre the trigger, substitute a saved capture with a trigger position. Try **HOLD** on a long capture.

```sh
node sdk/plugins/osc-plugin.mjs scope sdk/plugins/examples/map sine sine --set Records=1 --set "Align trigger=1" --png records.png
node sdk/plugins/osc-plugin.mjs scope sdk/plugins/examples/colour pal-bars --png pal-colour.png --scale 2
```

### Try the mask and DMM displays

The mask example learns a reference and checks the next record. Here `--armed` simulates permission on the computer. Try resistance values on either side of 50 Ω and render the tube digits to a PNG.

```sh
node sdk/plugins/osc-plugin.mjs scope sdk/plugins/examples/mask sine sine --armed --set "Log 1bad 2all=2" --png mask.png --scale 2
node sdk/plugins/osc-plugin.mjs eval sdk/plugins/examples/continuity 49 50
node sdk/plugins/osc-plugin.mjs face sdk/plugins/examples/tubes --png tubes.png
```

Use [SCPI](https://github.com/bve/OpenOSC/blob/v0.24.7/docs/PLUGINS.md#scpi) to inspect an enabled plugin on the instrument. `PLUG:ID?` identifies it, `PLUG:PAR? 1` reads its first setting and `PLUG:RES? 1` reads its first result. File selection, activation and permissions stay on the instrument.

### Generator table

The GD32H737 ZT703S can calculate the table but its PWM output cannot play it.

```sh
node sdk/plugins/osc-plugin.mjs awg sdk/plugins/examples/harmonics --model zt703s --csv wave703.csv
node sdk/plugins/osc-plugin.mjs awg sdk/plugins/examples/harmonics --model zt706s --set "Harmonic=3" --set "Level %=20" --csv wave706.csv
```

[Harmonics](https://github.com/bve/OpenOSC/tree/v0.24.7/sdk/plugins/examples/harmonics) writes a few codes per step. The first file has 1,024 points, the second 255. The same plugin runs on both instruments by reading `awg_min_points` and `awg_max_points`. A generator plugin prepares a table. The user decides when to transfer it and switch the output on.

## Design within the limits

| API 0.2 | Contract |
| --- | --- |
| Package | Up to 16 KiB of WebAssembly plus a header and up to 12 numeric settings for 0.2 block plugins or four for scalar DMM and 0.1 plugins. Use printable ASCII for plugin labels and units. |
| Scalar DMM | One input per call. Choose DC or AC voltage or current, resistance, capacitance, frequency or temperature. Up to 2,048 instructions. |
| Scope | Up to 512 samples per channel per call. Declare `dual` to request the other channel. Each block carries the rate, trigger position and calibration. Use `OSC_INPUT_FIRST` to reset job state. |
| Picture or digit atlas | 160 × 120 RGB332 pixels. Return up to 16 consecutive rows per step, two numeric readouts and a status line. |
| Generator | Codes from 0 to 4095. ZT703S accepts 2–1,024 points, ZT706S accepts 20–255. Complete the table within 256 calls. |
| Block execution | One 64 KiB WebAssembly memory page. Each Scope or generator step can use up to 4,096 instructions. Use `OSC_MORE` to advance and `OSC_DONE` to finish. On a 0.2 Scope job, `OSC_AGAIN` repeats a block and `osc_seek(index)` requests a sample. |

Check the **longest step** with a short record, a full capture and an input with no useful signal. Leave room for compiler differences. The firmware also limits how much code it searches for block boundaries. The desktop counter does not measure that limit.

The [full contract and packaging guide](https://github.com/bve/OpenOSC/blob/v0.24.7/docs/PLUGINS.md) covers module validation, settings and record formats. When the results are right, [install the .OPL](https://github.com/bve/OpenOSC/wiki/Plugins#install-a-plugin) and verify it with a known signal.
