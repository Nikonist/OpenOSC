# DMM QC check

Made by Nikonist. A pass/fail check of parts (resistors, capacitors) and sources (voltage, current,
temperature) on the multimeter screen, with a log of every check.

## Turning it on and off

* Select the DMM mode you want to check with its key (V, mV, Ω, F, A, mA, temperature).
* Hold that same key (F1-F4) for 1 second: QC turns on for that mode and its parameters open.
* Hold the same key for 1 second again to turn QC off. The checks of the session are saved as a log file.
* A short press of any mode key (F1-F4) also turns QC off and saves the log, without changing the DMM mode
  (V DC stays V DC); the next press changes the mode as usual. Leaving the DMM (MODE to the Scope or the
  generator, or SYST:MODE over SCPI) turns QC off and saves the log too.
* Not available: diode, continuity and the 4-20 mA loop. Holding another mode's key says so.

## Parameters

* **Method**: Nominal ± tolerance, or Min and Max.
* **Nominal** (tolerance method): press MENU, the field shows the live reading; probe the reference part or source
  and, keeping it connected, press MENU again to save the value. The hint over the list says so while the cursor is
  on Nominal, Min or Max. Then **Tolerance** (0.1 % to 50 %).
* **Min** and **Max** (limits method): the same, one after the other (either order).
* **Beep**: a short tone for a pass, a double tone for a fail (ZT703S with the Wireless Module).
* F4 (Back) returns to the DMM screen, which shows the QC band: PASS or FAIL in large letters, the limits and
  the counts; the reading takes the colour of the verdict. On every DMM view (digital, analog and trend) a pill at
  the top left, right after LIVE (or HOLD), says that QC is on and which method it uses ("QC ±5%" or
  "QC Min-Max"), coloured by the verdict. The analog and trend views have no band.

Values are shown in the unit of the mode in use: V and A in the V and A modes (0.4987 V, not 498.7 mV), mV and
mA in the mV and mA modes; resistance and capacitance take the prefix that fits (1.003 kΩ, 4.700 nF).

A part counts once its reading is steady: PASS after three steady readings (about a second), FAIL after five,
each reading close to the one before (within a quarter of the tolerance window). A reading that is still moving,
as the probes touch or slide, is not counted. After a part has been counted, nothing more is counted until the
probes are lifted: an open input (OL, no reading) or a value near zero (below a fifth of the smaller limit). So
the reading falling away as you lift the probes from a part that passed shows red for a moment but is never
counted as a FAIL. Lift the probes to start the next part. (A part reading near zero, such as a dead source,
is taken as "probes lifted" and not counted; with limits around zero only an open input counts as lifted.)

## Menu

DMM menu (centre key) > QC check opens the same parameters whether QC is on or off (the title names the
function they are for). With QC off, taking Nominal, Min or Max sets them for the mode in use. The page also has:

* **Reset settings**: method, tolerance, values and beep back to the defaults.
* **Log files**: the saved logs; MENU opens one to read its checks (number, PASS or FAIL, value), F3 deletes
  the selected file, F2 deletes all of them.

Every check is appended to /openosc/LOGS/QCWORK.TMP as it happens, so nothing is lost on a power cut; the file
becomes a numbered log /openosc/LOGS/QCnnnnn.CSV when QC is turned off (by the key hold or another mode key), when
it gets too long to browse, or at the next power-up. There is no separate save.

CSV columns: `number,function,result,value,low,high,unit,method` (SI values). The first row, number 0 with the
result `SETUP`, holds the parameters the checks were made with: the DMM mode (function), the nominal (tolerance
method; empty for Min and Max), the limits, the unit and the method (`tolerance 5.0%` or `min-max`). If the
parameters change while QC is on, a new row 0 is written before the next check. Example:

```
# OpenOSC QC check results
number,function,result,value,low,high,unit,method
0,voltage_dc,SETUP,5,4.75,5.25,V,tolerance 5.0%
1,voltage_dc,PASS,5.012,4.75,5.25,V
2,voltage_dc,FAIL,5.31,4.75,5.25,V
```

In the log viewer the row 0 shows as `#0 ±5.0%` (or `#0 Min-Max`) with the limits. The settings are in
/openosc/SETTINGS/qc.json; QC itself is always off after power-up.
