> [!CAUTION]
> The USB port is not isolated from the measurement inputs. Be careful when you measure while the device is connected to a computer: see [[USB and Remote Mode]].

Press **MENU** in the DMM to open **Measurement**. Press **F1** there for logging, **F2** for reading size or **F3** for Settings. These paths follow v0.23.31. [Quick reference](https://github.com/bve/OpenOSC/blob/main/docs/MENU_SHORTCUTS.md#multimeter-and-generator)

[Current loops](#current-loops) · [Diode tones](#diode-tones) · [Platinum RTDs](#platinum-rtds-and-temperature-offset) · [Thermocouples](#thermocouple-temperature) · [dBm](#dbm-reference) · [QC log files](#qc-log-files) · [Recordings](#logging)

The [[Plugins]] SDK includes source examples for a voltage sensor (**PRESSURE**), a thermistor (**NTC**), glowing digits (**TUBES**) and a visual contact signal (**CONTINUITY**). The continuity cue follows live resistance during HOLD and can lag the beeper. QC takes priority over a second scalar reading. [Examples and controls](https://github.com/bve/OpenOSC/wiki/Plugins#ten-examples)

## Keys

| Key | Action |
| --- | --- |
| **F1** | Voltage group (each press: next function of the group) |
| **F2** | Resistance / continuity / diode / capacitance group |
| **F3** | Current group |
| **F4** | V/Ω jack cycles DC mV → AC mV → thermocouple temperature. mA jack cycles DC mA → AC mA → 4-20mA |
| **AUTO / RANGE** | Short press: manual range, then the next range. Hold 2 s: auto range |
| **↑ / ↓** | Change the manual range. On the Trend screen, ↑ lengthens the window and ↓ shortens it |
| **← / →** | Primary / statistics / trend / analog dial view |
| **HOLD** | Hold, according to the HOLD mode below |
| **REL/POWER** | During `REC`, tap to stop and save both active logs. Otherwise tap to toggle REL |
| **MODE** | Tap to go to the oscilloscope. Hold for 1 s to open the generator |
| **MENU** | Open Measurement for range, HOLD, display, logging, statistics, alerts, temperature, current loop, appearance and function keys |

The function shown is the one the meter reports. Diode and continuity have no manual ranges.

### Remembering functions

Enable **MENU → Function keys → Remember function** to return to the last function used in each key's group. For example, cycle F2 to **Diode** and switch to voltage with F1. The next F2 returns to **Diode**. Once the display confirms the function, pressing F2 again advances within the group.

The setting defaults to **Off**, which selects the first function when entering another group. When it is on, the instrument remembers functions used since power-on, including selections made over SCPI. On the ZT706S, recalling AC V.F.C. selects ordinary V AC. [Release notes](https://github.com/bve/OpenOSC/releases/tag/v0.22.11)

For direct access to continuity when entering the F2 group, choose **MENU → Function keys → F2 priority → Continuity**. Choose **Default** to follow **Remember function**. Subsequent F2 presses cycle through the group.

## Current loops

With the meter on the mA input, press **F4** until **4-20mA** appears. The default scale maps 4 mA to 0%, 12 mA to 50% and 20 mA to 100%. The display shows current and the position within the span together.

Open **MENU → 4-20 mA loop** to select a preset or set the endpoints and engineering units. Choose linear or square-root scaling and pick which value gets the large digits. For a 0–20 mA input the menu name changes to **0-20 mA loop**. **REL** shows the current difference and hides the absolute mapping.

The optional NAMUR NE43 fault indicators apply to the 4–20 mA span. See [current-loop settings, states and CSV columns](https://github.com/bve/OpenOSC/blob/main/docs/DMM_CURRENT_LOOP.md).

| Current and percent (simulator) | Scaled temperature (simulator) |
| --- | --- |
| <a href="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/instrument-guide/loop-preview.png"><img src="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/instrument-guide/loop-preview.png" width="320" alt="Current and percent (simulator)"></a> | <a href="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/instrument-guide/loop-scaled-preview.png"><img src="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/instrument-guide/loop-scaled-preview.png" width="320" alt="Scaled temperature (simulator)"></a> |

## Diode tones

On **ZT703S** only, enable **MENU → Alerts → Diode tones**. This feature requires a compatible Wireless Module that is awake, communicating and [wired to the buzzer](https://github.com/bve/OpenOSC/wiki/Mod-ESP32-C3-Wireless-Module#connect-the-built-in-buzzer-on-the-zt703s). Either ESP32 variant uses GPIO1.

| Diode reading | Sound |
| --- | --- |
| Up to 0.100 V | Continuous while shorted |
| 0.101–0.449 V | Two beeps |
| 0.450–0.900 V | One beep |

The bands are approximate. For the AC and DC voltage warning, open **MENU → Alerts → Voltage warning**.

## ZT703S resistance range

In the manual 25 MΩ range the meter sends two decimal places in MΩ. As of v0.24.7 the label, bar graph and RANGE key use that same range for a numeric reading and for OL.

## HOLD modes

Set in **MENU → Measurement → Hold**:

| Mode | HOLD press | Shows |
| --- | --- | --- |
| **Manual** (default) | Freezes the reading; again: live | `HOLD` |
| **Delayed** | Counts down, then holds the next reading | `DELAY n`, then `HOLD` |
| **Stable** | Waits for a stable reading and holds it once | `WAIT`, then `HOLD` |
| **Auto** | Holds every new stable reading, again and again | `A-WAIT`, `A-HOLD` |

Options include delay (1–60 s), stable time (0.2–10 s), stable band and rearm threshold in **digits** of the last displayed position, and minimum number of readings. Pressing HOLD again cancels a countdown or releases the held value. Manual HOLD pauses the live trend and statistics. Delayed, Stable and Auto can hold the displayed value while readings continue to accumulate.

## Display

- Digital or analog dial view, rearrangeable (**MENU → Appearance → Layout**), with custom colors.
- **MENU → Appearance → Customize → Preset** offers **Custom** (your own look) or **Hybrid** (dark background, white scale, orange needle, amber digits). Choosing Hybrid keeps your Custom look, and choosing Custom brings it back; changing the look in Hybrid makes that your new Custom look. **Reset element** and **Reset all** confirm with a message.
- With **Appearance → Bar graph** and **Statistics → Show statistics** off, the reading grows to 72 or 80 px and takes every free line.
- The function row identifies the active function. **REC** appears during CSV or session logging.
- Resistance and capacitance use prefixes that preserve the measurement resolution in the reading, REL and statistics. A reading of 90 pF is valid on the 9.999 nF range. **Range** shows the upper limit of the active range, while the unit beside the digits belongs to the measured value.
- **MENU → F2** offers **Normal**, with the unit to the right of the digits on the same line, and **Large** (default), with the unit above the digits at the right edge. The digital layouts also align the function and input-jack indicators and give the REL reference its own line. The analog view centers the number and unit together. Both views center `OL`.
- The digital bar graph labels follow the active measurement range and show its unit. For example, the 2.5 V range is labeled from 0 to 2.5 V in 0.5 V steps. The bar fill and the labels use the same scale.
- Analog dial labels use the reading's unit and sit clear of the arc and tick marks, including on wide Type K ranges.
- In diode test, the dial and bar use a 0–3.3 V scale on both models. The scale appears on the first reading or `OL`.
- In AUTO, brief range changes can still appear in the live reading. The display updates immediately. The range filter protects MIN, MAX, AVG, the trend and the charge counter.
- MIN, MAX and AVG can be reset from the panel. They share the unit beside the main reading when all three use it. With mixed prefixes, a hidden main unit or `OL`, each shows its own unit. The **Statistics** view is available when the **Statistics** setting is off. Turn the setting on to show these values on **Primary**.

![Digital multimeter bar graph with 0.5 V divisions on the 2.5 V range](https://raw.githubusercontent.com/bve/OpenOSC/main/.github/images/multimeter-range.png)

### Live trend

Select **MENU → Display → Trend**. Use ↑ to lengthen the time window and ↓ to shorten it. Windows range from 10 s to 24 h, including 3 h, 6 h and 12 h. The default is 1 min. The plot fills from the right, shows the window's minimum and maximum, and labels its time and value divisions. The chosen window is saved in the settings.

Manual HOLD pauses the plot and marks the break with two dashed lines when readings resume. `OL` interrupts the curve, and the break is kept when you change the window. The next valid reading in the same measurement context continues MIN, MAX and AVG. Resistance labels use Ω.

## DC charge counter

Select **DC A** or **DC mA** to see the signed charge beside the range in the digital and analog layouts. Small totals are shown in **mAh**, and larger totals in **Ah**. A negative current subtracts charge.

- Switching DMM functions or entering the multimeter starts a new total. Range changes and repeated selections of the same function keep the total.
- Local HOLD and REL affect the displayed current. The counter still uses live readings before those display changes.
- Overload, invalid or missing readings, readings frozen or zeroed within the meter chip, and gaps longer than two seconds pause the calculation. The accumulated total is kept.

![DC milliamp screen with the mAh counter beside the range](https://raw.githubusercontent.com/bve/OpenOSC/main/.github/images/multimeter-charge.png)

## dBm reference

In **Measurement → dBm reference**, choose the resistance used to convert an AC voltage to dBm. The default is 50 Ω. The other presets are 4, 8, 16, 32, 75, 110, 150, 300 and 600 Ω. Enter 1–9999 Ω in **Custom dBm ref.** to use another value. This setting changes only the conversion. The input impedance and reading in volts stay the same.

## Platinum RTDs and temperature offset

1. Open **Measurement → Temperature → Sensor** and select **Pt100**, **Pt200**, **Pt500**, **Pt1000** or **Pt2000**.
2. For a two-wire probe, measure the resistance of the shorted leads on the lowest resistance range. Enter it under **Lead resistance** in steps of 0.01 Ω, up to 2.55 Ω.
3. Select temperature with **F4**. The meter measures resistance and applies the IEC 60751 curve. [Sensor limits and accuracy](https://github.com/bve/OpenOSC/blob/v0.24.7/docs/SCPI_DESKTOP.md#platinum-rtds)

**Temp offset** adds a constant correction between −10.0 and +10.0 °C to absolute temperatures, including thermocouple readings. Enter it in °C even when displaying °F. REL differences stay unchanged.

## Thermocouple temperature

1. Connect the thermocouple to **COM** and **V/Ω**.
2. Under **MENU → Temperature**, set **Sensor** to **Thermocouple** and **Thermocouple type** to B, E, J, K, N, R, S or T. The default is K.
3. Choose **Junction source** in the same menu and check the manual value if used.
4. Press **F4** until the thermometer appears. **Temp units** picks °C or °F.

| Junction source | Temperature used |
| --- | --- |
| **Manual** (default) | **Manual junction**, initially 25.0 °C. Enter the temperature where the thermocouple wires meet the copper leads. ←/→ step by 0.1 °C and ↑/↓ by 1 °C, from −50.0 to 100.0 °C |
| **MCU at startup** | The STM32 die temperature captured when the firmware starts |
| **MCU live** | The current STM32 die temperature, updated about once a second |

The die temperature can differ from the temperature at the terminals as the instrument warms up. The manual value and the chosen source are saved independently.

OpenOSC measures the thermocouple voltage in DC mV, adds the EMF of the cold junction and converts the sum with the NIST ITS-90 tables.

- HOLD, REL, the trend, MIN/MAX/AVG and CSV logging work in temperature. The CSV value column is in °C; the unit and text columns follow the chosen unit.
- The dial picks a scale segment that fits the reading: 0–100, 100–300, 300–600, 600–1000 and further, and −100–0, −300–−100 below zero.
- Changing the unit or the cold junction starts a new period: HOLD, REL and the statistics are reset.
- For thermocouples, the range follows the DC mV range. To change it, go back to DC mV, select the range and reopen temperature mode.
- An open thermocouple is not detected in this mode.

## Link to the meter chip

If the meter chip stops answering, OpenOSC restarts its serial link up to 3 times, then power-cycles the chip with growing pauses and selects the function again. Readings taken before the function is active are dropped.

## Reading states

| Badge | Meaning |
| --- | --- |
| `LIVE` | Normal reading |
| `NO VALUE` | The meter shows dashes while it waits or changes range. Left out of statistics |
| `OVERLOAD` | `OL` on the display |
| `INVALID` | A reading that cannot be interpreted |
| `NO DATA` / `STALE` | No data from the meter, or old data |

## QC log files

Under **Measurement → QC check → Log files**, both **Delete** and **Delete all** show **A file is open over USB** if an active USB read blocks deletion. Wait for the transfer to finish and try again. [QC guide](https://github.com/bve/OpenOSC/blob/v0.24.7/docs/DMM_QC_CHECK.md)

## Logging

Open **MENU → Logging** or press **MENU**, then **F1**. The two recordings can run together.

| Record | Start | Review |
| --- | --- | --- |
| Individual readings | **CSV logging** | **DMM CSV logs** lists `DMMnnnnn.CSV` files |
| Interval statistics or events outside a band | **Session log** → choose mode, interval or band, duration → **Start session** | **Saved sessions** opens a trend from `SESnnnnn.CSV` with cursor, zoom and pan |

During **REC**, tap **REL/POWER** on the measurement screen to stop and save both recordings. To stop just one, use its control under **Logging**. Holding **REL/POWER** powers off the instrument.

In **DMM CSV logs**, open a file with **MENU**, **→** or **F1**. Use **↑/↓** to move one reading, **←/→** or **F1/F2** for a page, and **F3** to jump between the ends. **H** means held, **R** means relative. Loop rows show the recorded percentage. **F4** returns to the list.

In either file list, **F3** deletes the selected file and **F2** clears completed files of that type. The prompt defaults to **Cancel**. Stop the corresponding recording first. Unfinished `.TMP` sessions remain viewable and survive bulk deletion. [Recording and file formats](https://github.com/bve/OpenOSC/blob/main/docs/DMM_SESSION_LOGGING.md) · [[Screenshots and Captures]]
