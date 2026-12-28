This quick reference includes the changes in **v0.24.7**. See [SCPI extensions for desktop clients](https://github.com/bve/OpenOSC/blob/main/docs/SCPI_DESKTOP.md) for command arguments, reply formats, examples and error handling. Begin with `*IDN?` and `SYST:CAP?` to identify the device and capabilities.

The instrument serves SCPI over USBTMC, USB CDC and the optional Wireless Module. See [[USB and Remote Mode]] for transport settings.

## Syntax

- Short and long forms (`TRIG:EDGE:LEV` = `TRIGger:EDGE:LEVel`), case-insensitive, `;` between commands, LF or CRLF.
- Units: Hz/kHz/MHz, V/mV/uV, s/ms/us/ns, %.
- Errors go to `SYST:ERR?`: `-113` unknown command, `-222`/`-224` bad value, `-221` not possible in the current state, `-230` no data yet. A failed query returns `NAN`.
- An unsupported feature returns an error.

## Common

| Command | |
| --- | --- |
| `*IDN?` | `OpenOSC,<profile>,<serial>,<version>`; the profile name is a compatibility alias |
| `*CLS`, `SYST:ERR?`, `*ESR?`, `*STB?` | Status and error queue |
| `*OPC?`, `*WAI` | Wait for multimeter commands and single captures |
| `SYST:MODE SCOPe\|DMM\|GENerator` | Select the Oscilloscope, Multimeter or Generator screen directly |
| `SYST:PAR ON\|OFF`, `SYST:PAR?` | Serve the scope, multimeter and generator in one session. [Parallel mode](https://github.com/bve/OpenOSC/wiki/SCPI-Reference#scope-multimeter-and-generator-together) |
| `SYST:REM ON\|OFF` | Remote mode |
| `SYST:KEY <key>[,<ms>]` | Press a panel key. For example, `SYST:KEY F1,1200` holds F1 for 1.2 s. `*OPC?` waits for release and handling |
| `SYST:CLOC:MODE 200\|250\|280\|360` | [[Performance Profiles]] |
| `SYST:REC` | Restart into [[Recovery]] |
| `SYST:CAL:FACT?`, `SYST:CAL:FACT:FORM?` | The calibration record as read at boot, and its format |
| `DISP:DATA?` (`HCOP:DATA?`) | The screen as a BMP block (320×240) |
| `SYST:STALl?` | Main-loop passes of 50 ms or more and Auto frame gaps of 1 s or more, with what ran then |
| `SYST:BOOT?` | Milliseconds of each boot stage |

## Oscilloscope

SCPI channel numbers refer to physical inputs. **Swap CH1/CH2** changes the labels on the instrument. Query `SYST:SET? "display.swap_channels"` to check the display order.

| Command | |
| --- | --- |
| `RUN`, `STOP`, `SING`, `TFORce` | Capture control |
| `TRIG:STAT?` | `RUN`, `WAIT`, `STOP`; `TD` for a triggered frame, `AUTO` for a free-running one |
| `CHAN<n>:DISP`, `:COUP`, `:PROB`, `:SCAL`, `:OFFS` | Channel settings. Probe ratios: 1, 10, 50, 100, 500, 1000, 10000. For example, `CHAN1:PROB 10000`; `CHAN1:PROB?` reads the ratio |
| `TIM:SCAL`, `TIM:OFFS` | Timebase (rounded to the nearest step) and horizontal position |
| `ACQ:MDEP <points>`, `ACQ:MDEP?` | Request a depth per enabled channel. OpenOSC picks the smallest matching total budget. Query the planned sample count per channel. For the actual captured count, read `WAV:PRE?` with a full record window and point reduction off |
| `ACQ:SRAT?`, `ACQ:ROLL` | Planned sample rate and Roll |
| `ACQ:INTerleave ON\|OFF\|AUTO`, `ACQ:INTerleave?` | The Interleave CH1 option, saved like the menu choice. Queries return `1`, `0` or `AUTO`. The automatic rule depends on the model ([[Performance Profiles]]) |
| `ACQ:INTerleave:MATCh?` | ZT703S: `1` when a gain and timing profile is in use for the configured capture ([[Calibration]]) |
| `ACQ:INTerleave:STATe?` | `<active>,<blockers>`: 1 when interleave is in force; blocker bits 1 board, 2 run mode, 4 timebase, 8 channels, 16 Roll, 32 Auto Setup or trial, 64 generator DAC, 128 option off. The rate is in `ACQ:SRAT?` |
| `TRIG:SWE AUTO\|NORM\|SING`, `TRIG:EDGE:SOUR`, `:SLOP`, `:LEV`, `:NREJ`, `TRIG:POS` | Trigger |
| `TRIG:HOLD 2ms`, `TRIG:HOLD?` | Trigger holdoff. Use 0 for Off or 100 µs to 10 s. |
| `CHAN<n>:UNIT VOLT\|AMP`, `CHAN<n>:UNIT?` | Select voltage or current. For current, `CHAN<n>:PROB` accepts 10, 100 or 1000 A/V. |
| `AUToscale` | Start Auto Setup; works with either physical AUTO key mapping |
| `CHAN<n>:FCNT?`, `MEAS:FCNT?`, `MEAS:FCNT:QUAL?` | Hardware frequency counter and its quality |
| `WAV:SOUR`, `WAV:MODE RAW`, `WAV:FORM BYTE`, `WAV:STAR`, `WAV:STOP`, `WAV:PRE?`, `WAV:DATA?` | Read waveforms (up to 524,288 points per channel) |
| `WAV:POINts <n>` | Return at most n points: every Nth point of START..STOP; the preamble matches |
| `WAV:SNAP`, `WAV:SEQ?`, `ACQ:FRAMe?` | Frame handling: release the held frame, frame numbers |

Qualified trigger commands set the trigger type, levels, polarity or slope and time condition. Use `TRIG:MODE VID` for composite video. [Trigger SCPI commands](https://github.com/bve/OpenOSC/blob/main/docs/SCOPE_TRIGGERS.md#scpi)

| Video command | Values |
| --- | --- |
| `TRIG:VID:STAN` | `PAL` (also `SECAM`) or `NTSC` |
| `TRIG:VID:SYNC` | `FIEL` for any field, `ODD` for field 1, `EVEN` for field 2, `ALIN` for any line, or `LINE` |
| `TRIG:VID:LINE` | 1–625 for PAL/SECAM, 1–525 for NTSC |

Query the three video settings separately with `?`. [Desktop commands](https://github.com/bve/OpenOSC/blob/main/docs/SCPI_DESKTOP.md)

### Calibration and display

- `SYST:CAL:GAIN? 2,500mV` reads the stored gain and enable flag for the 500 mV/div range on CH2. `SYST:CAL:ZERO?` reports the active zero correction. [Calibration readback](https://github.com/bve/OpenOSC/blob/main/docs/SCPI_DESKTOP.md#read-the-current-calibration)
- `CHAN1:CONT:OPT? DENSITY` lists the density modes. `CHAN1:CONT DENSITY,3` selects Phosphor for CH1. [Density commands](https://github.com/bve/OpenOSC/blob/main/docs/SCPI_DESKTOP.md#channel-trace-density)

## Desktop waveforms and measurements

These extensions are available from 0.21.9. Both USBTMC and CDC support them. The command reference defines the binary blocks, preambles, measurement fields and timeout behavior. [Desktop commands](https://github.com/bve/OpenOSC/blob/main/docs/SCPI_DESKTOP.md)

| Command | Result |
| --- | --- |
| `WAV:FRAM?` | Enabled calibrated channels from one acquisition, in one block |
| `WAV:POIN:MODE STR` or `PEAK` | Choose stride sampling (default) or min/max pairs when `WAV:POIN` requests point reduction |
| `WAV:POIN:MODE MEAN` | Send minimum, maximum and HD mean for each reduced bucket with `WAV:DATA?` or `WAV:FRAM?`. [Binary format](https://github.com/bve/OpenOSC/blob/main/docs/SCPI_DESKTOP.md#waveform-transfer) |
| `WAV:TONE? 1000` | Fit a 1 kHz tone on both channels. Returns sequence, gain in dB, phase in degrees, CH1 Vpp, flags and both peak code values. [Single-frequency measurements](https://github.com/bve/OpenOSC/blob/main/docs/SCPI_DESKTOP.md#single-frequency-measurements) |
| `WAV:ENV? [buckets]` | Min/max pairs over the full acquisition, with 1500 buckets by default |
| `WAV:MEAS? SCR` or `REC` | Measurements for the selected sample window or the full record on the selected channel |

In RUN, `WAV:FRAM?` and `WAV:ENV?` wait for a fresh capture. Set the host read timeout above the configured record duration plus one second. In HOLD and after a completed Single, they return the held record.

With **Short window f/T → From the counter** selected, the final `frequency_source` field of `WAV:MEAS?` may be `CNT` or `CNT?`. Both indicate frequency and period from the hardware counter. `CNT?` is the approximate case. The other sources are `NONE`, `EDGE` and `SPEC`. The **Trace f (~)** display option leaves `CHAN<n>:FCNT?` and `MEAS:FCNT?` reporting the hardware counter. [Measurement fields](https://github.com/bve/OpenOSC/blob/main/docs/SCPI_DESKTOP.md#measurements)

For `WAV:TONE?`, enable both channels and use the test frequency in Hz. Gain and phase are CH2 relative to CH1. In RUN the command waits for a fresh paired record. In HOLD it reads the held record.

## Scope, multimeter and generator together

`SYST:PAR ON` lets one session control the scope, the multimeter and the generator. The mode is off by default and after a restart. `SYST:PAR OFF` turns it off and `SYST:PAR?` reads `1` or `0`. If the device cannot change the mode at that moment, for example during Auto Setup, it returns `-221` and keeps its state.

- The profile in force when the mode turns on stays in use. `*IDN?` keeps reporting `DS1052` or `XDM1041`, and unprefixed commands follow that profile.
- Scope commands, `SYST:DMM:...` and DMM commands prefixed with `DMM:`, such as `DMM:CONF:VOLT:DC`, `DMM:READ?` or `DMM:AUTO`, work from either profile. Unprefixed DMM commands such as `MEAS?` still need the DMM profile.
- `DMM:AUTO` selects the multimeter's automatic range. In the scope profile, `AUTO` is the short form of `AUToscale`.
- While the mode is on, `SYST:MODE` changes only the screen and keeps the session. After `SYST:PAR OFF`, the profile follows the selected screen again. If it changes, the session restarts as after `SYST:MODE`.
- On the ZT703S, turning the mode on from the DMM profile can re-enumerate USB while the scope powers up. Reconnect and check `SYST:PAR?` before you send the command again.
- A DMM command that starts an operation, such as a function, `AUTO` or a range, holds the next command of its session for up to 8 s. `*OPC?` and `*WAI` hold only the session that sent them. To read scope frames while the DMM changes function, use USBTMC for the scope and the serial port for the DMM and generator, or poll `TRIG:STAT?`, `ACQ:FRAM?` and the sequence field of `SYST:DMM:RES?`.

[Command table and waiting rules](https://github.com/bve/OpenOSC/blob/main/docs/SCPI_DESKTOP.md#scope-dmm-and-generator-together)

## Files and idle settings

| Command | Result |
| --- | --- |
| `MMEM:CAT? "FOLDER"[,start]` | List finished files and their sizes, with pagination |
| `MMEM:DATA? "FOLDER/FILENAME"` | Download a finished file as a binary block |
| `MMEM:DEL "FOLDER/FILENAME"` | Delete a finished file. A file in use returns `-221` |
| `SYST:POW:TIM[?]` | Read or set auto power-off in minutes |
| `SYST:DISP:TIM[?]` | Read or set backlight timeout in seconds |
| `SYST:DISP:DIM[?]` | Read or set dimmed backlight brightness in percent |

Files are available in `SCREENSHOTS`, `LOGS`, `CAPTURES`, `DECODE` and `FRA` under `/openosc`. List `CAPTURES` to find waveform files, including `.CSV.GZ` and `.RAW.GZ` archives. `MMEM:DATA?` returns the file bytes as stored. [File commands and binary format](https://github.com/bve/OpenOSC/blob/main/docs/SCPI_DESKTOP.md#files)

`MMEM:DEL` returns `-221` for files in `CAPTURES` while its on-device browser or confirmation is open. During **Clear waveforms**, `MMEM:DATA?` also returns `-221` for waveform files.

## Protocol decoder

| Command | |
| --- | --- |
| `DEC:STAT?`, `DEC:PROT?` | Enabled state and current protocol name |
| `DEC:PROT SMBUS`, `DEC:SMB:PEC ON` | Select SMBus and require PEC for eligible messages. `AUTO` recognizes matching CRCs and `OFF` treats all bytes as data. |
| `DEC:PROT SWD`, `DEC:SWD:TURN?`, `DEC:SWD:DATA?` | Select the passive SWD decoder and query turnaround and data-phase settings |
| `DEC:PROT OFF` | Disable decoding and keep the settings |
| `DECode:RESult?` | Summary of the latest result: status, events, lost events, sample rate … |
| `DECode:DATA?` | The decoded events as CSV |
| `DECode:SAVE` | Starts saving the decoded CSV on the device |
| `DECode:SAVE?` | Returns `"BUSY"` during the write, the quoted file path on success, quoted error text on failure, or `""` before any save. Poll while the reply is `"BUSY"`. |

Choose a protocol in [[Protocol Decoders]] or use the [decoder setup commands](https://github.com/bve/OpenOSC/blob/main/docs/SCPI_DESKTOP.md#protocol-decoder-setup). The `ac_coupled` result status asks you to set the RS-485 or DMX512 input to DC. DMX512 CSV v3 includes data slot numbers and BREAK and MAB duration. [Serial decoder results](https://github.com/bve/OpenOSC/blob/main/docs/SCPI_DESKTOP.md#serial-decoder-results)

## Multimeter

| Command | |
| --- | --- |
| `CONF:VOLT:DC\|AC`, `CONF:CURR:DC\|AC`, `CONF:MVOL:…`, `CONF:MCUR:…`, `CONF:RES`, `CONF:CAP`, `CONF:CONT`, `CONF:DIOD`, `CONF:TEMP` | Select the function |
| `FUNC?` | Current function (`TEMP` for temperature, `LOOP` for current loop) |
| `CONF:LOOP` | Select [current loop](https://github.com/bve/OpenOSC/blob/main/docs/SCPI_DESKTOP.md#multimeter-4-20-ma-current-loop). `SYST:DMM:RES?` reports function 14 and current in amperes. |
| `SYST:DMM:TEMP:SENS[?]` | Select `TC`, `PT100`, `PT200`, `PT500`, `PT1000` or `PT2000`. |
| `SYST:DMM:TEMP:LEAD[?]` | Lead resistance from 0 to 2.55 Ω. |
| `SYST:DMM:TEMP:OFFS[?]` | Absolute temperature offset from −10 to +10 °C. |
| `SYST:DMM:CONT[?] DBMREF`, `SYST:DMM:CONT[?] DBMCUSTOM` | [dBm presets and custom resistance](https://github.com/bve/OpenOSC/blob/v0.24.7/docs/SCPI_DESKTOP.md#multimeter-dbm-reference) |
| `SYST:DMM:TEMP:TYPE?` | Read the selected B, E, J, K, N, R, S or T curve. [Temperature setup](https://github.com/bve/OpenOSC/blob/main/docs/SCPI_DESKTOP.md#multimeter-temperature) |
| `SYST:DMM:TEMP:CJUN <°C>\|NONE`, `SYST:DMM:TEMP:CJUN?` | Reads the stored manual cold-junction value. A write selects Manual with the supplied value (−50.0 … 100.0 °C in 0.1 °C steps); `NONE` clears it and returns to DC mV. Select MCU at startup or MCU live from the device menu |
| `SYST:DMM:TEMP:UNIT C\|F`, `SYST:DMM:TEMP:UNIT?` | Display unit; readings over SCPI are always in °C |
| `MEAS?`, `FETCH?` | Latest reading (respects HOLD and REL) |
| `READ?` | Next new reading (waits up to 2 s) |
| `AUTO`, `RANGE <n>` | Auto range, manual range index |
| `SYST:DMM:RANG:LIST?` | Full-scale values of the ranges of the current function |
| `SYST:DMM:RES?` | Reading and its metadata in one line |
| `SYST:DMM:HOLD ON\|OFF`, `SYST:DMM:HOLD:MODE MAN\|DEL\|STAB\|AUTO`, `…:DEL`, `…:STAB`, `…:BAND`, `…:REAR`, `…:COUN`, `…:ARM`, `…:STAT?` | HOLD and HOLD modes |
| `SYST:DMM:REL ON\|OFF` | Relative measurement |
| `SYST:DMM:STAT?`, `SYST:DMM:STAT:RES` | Statistics, reset |
| `SYST:DMM:PACK?` | The newest raw packet from the meter chip, in hex |

`SYST:DMM:RES?` fields: function, value, status, secondary value, secondary quantity, range index, range mode (1 auto, 0 manual, −1 unknown), HOLD, REL, sequence, timestamp in µs. Status 14 means the meter showed no number. The DC charge counter is a local display feature.

## Plugins

Use these commands with a locally enabled plugin in v0.24.7. Indices start at 1.

| Command | Purpose |
| --- | --- |
| `PLUG:ID?`, `PLUG:COUN?` | Read the enabled plugin ID and the number of parameters. |
| `PLUG:PAR? 1`, `PLUG:PAR 1,2.5` | Read or change the first setting. |
| `PLUG:CHAN?`, `PLUG:CHAN 2` | Read or select the Scope input. A video plugin keeps its channel while its picture is open. |
| `PLUG:RES? 1`, `PLUG:RES? 2` | Read the scalar result or one of the two numeric readouts. |

Writes are refused while actions are armed. SCPI cannot activate a plugin or grant permissions. [Plugin API](https://github.com/bve/OpenOSC/blob/v0.24.7/docs/PLUGINS.md#scpi)

## Signal generator

| Command | |
| --- | --- |
| `SOUR:FUNC SIN\|SQU\|TRI\|HALF\|POS\|RAMP\|ARB` | Waveform. `ARB` is available on both models from 0.22.1 |
| `SOUR:FREQ <f>` | Frequency |
| `SOUR:PULS:DCYC <%>` | Duty (square) |
| `OUTP ON\|OFF` | Output |
| `OUTP:STAR OFF\|REST` | Output at power-on |
| `SOUR:LEV:PROF`, `SOUR:LEV:LOW`, `SOUR:LEV:HIGH`, `SOUR:LEV:PATH?`, `SOUR:SQU:DRIV` | ZT703S: level profile, DAC codes, output path, square drive |
| `SOUR:VOLT <V>` | ZT706S: amplitude; units such as `mV` are accepted |

On the other model, model-specific commands return `-241 Hardware missing`.

From 0.22.1, `SOUR:ARB:DATA` loads an IEEE 488.2 definite-length block of little-endian 16-bit codes from 0 to 4095. Use `SOUR:ARB:DATA?` to read back the original codes, `SOUR:ARB:POIN?` for the point count, `SOUR:ARB:SOUR?` for the source and `SOUR:ARB:SRAT[?]` for the sample rate. With Arbitrary selected, `SOUR:FREQ` sets the repetition frequency. [AWG commands and PyVISA example](https://github.com/bve/OpenOSC/blob/main/docs/AWG.md#load-a-waveform-over-scpivisa)

## Example

Read one DC voltage (multimeter screen active):

```
*IDN?
CONF:VOLT:DC
READ?
```

Take a single capture and read CH1 (oscilloscope screen active):

```
TIM:SCAL 1e-3
SING
*OPC?
WAV:SOUR CHAN1
WAV:MODE RAW
WAV:FORM BYTE
WAV:PRE?
WAV:DATA?
```

`SYST:MODE` between oscilloscope and multimeter re-connects USB, so reopen the connection after it before sending the next command.
