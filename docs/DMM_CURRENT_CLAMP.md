# DMM current clamp

A current clamp with a voltage output plugs into the **COM** and **V** jacks. Tell the DMM
the clamp's scale and it shows the reading in amperes, so 0.250 V from a 100 mV/A clamp
reads 2.50 A. This works on the ZT703S and ZT706S.

## Setting it up

1. Open **MENU → Measurement → Current clamp** on the DMM screen.
2. Choose the scale printed on the clamp.
3. Select DC or AC with **F1** (V), or with **F4** (mV) for a small signal.

| Setting | 1 mV on the input | 1 V on the input |
| --- | --- | --- |
| **Off** (default) | 1 mV | 1 V |
| **100 mV/A** | 10 mA | 10 A |
| **10 mV/A** | 100 mA | 100 A |
| **1 mV/A** | 1 A | 1000 A |

The choice is saved and applies to V DC, V AC, mV DC and mV AC. All other functions work as before.
Set it back to **Off** before you measure voltage again.

A DC clamp usually has a small offset. Zero it with the clamp's own control, or press **REL**
with no current through the jaws.

## The screen

The unit changes to A, mA or kA, and the clamp's scale appears beside the jacks, for example
`100 mV/A  COM+V`. The meter's digits stay the same and only the decimal point moves, so the
scale adds no rounding.

The range, bar graph, dial, MIN, MAX, AVG, REL, HOLD and trend are all in amperes. With
100 mV/A the ZT703S shows its 2.5 V range as 25 A. Changing the scale in a voltage function
converts the current reading and restarts HOLD, REL, statistics and the trend.

The range is the meter's own and says nothing about the clamp. Keep to the current limit of your clamp.

The high-voltage warning still checks the voltage at the jacks against its limits in volts.
The dBm readout is hidden while a scale is selected.

## QC, logs and SCPI

[QC check](DMM_QC_CHECK.md) treats the reading as DC or AC current, with its own limits in amperes.
Hold **F1** or **F4**, the key of the function you measure with.

[Session logs](DMM_SESSION_LOGGING.md), CSV logs and the [Recorder](RECORDER.md) store amperes. A session
records one quantity, so readings are marked `other_function` if you change between volts and amperes while it runs.
The meter's serial output keeps sending the original volts.

SCPI readings are in amperes too. See [SCPI_DESKTOP.md](SCPI_DESKTOP.md#multimeter-current-clamp).
