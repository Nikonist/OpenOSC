# DMM dBm reference

In V AC and mV AC the DMM shows the power the measured voltage would deliver into a load, in dBm,
beside the frequency: `13.01 dBm @50Ω`. The load is 50 Ω by default. Choose another one for audio,
video or speaker work. This works on the ZT703S and ZT706S.

## Setting it up

1. Open **MENU → Measurement → dBm reference** on the DMM screen.
2. Choose the load: **4**, **8**, **16**, **32**, **50**, **75** or **600 Ω**.

The label after the value follows the choice (`@600Ω`), and the choice is saved with the other DMM
settings (`meter.dbm_reference_ohms` in settings.json, written only away from 50 Ω).

| Load | Typical use | 0 dBm is |
| --- | --- | --- |
| 4, 8, 16 Ω | Loudspeakers | 63.2 mV, 89.4 mV, 126.5 mV |
| 32 Ω | Headphones | 178.9 mV |
| 50 Ω (default) | RF, test equipment | 223.6 mV |
| 75 Ω | Video, antennas | 273.9 mV |
| 600 Ω | Audio lines, telephony | 774.6 mV |

The value is 10 log10(V² / (R × 1 mW)) of the absolute AC reading. As before, it is hidden with REL
(the DMM's own or OpenOSC's), with a current clamp scale selected, and in every other function.

Over USB, `SYST:DMM:CONT DBMREF,<n>` selects the load by its position in the list (`0` 4 Ω to `6` 600 Ω,
`4` is 50 Ω), and `SYST:DMM:CONT? DBMREF` reads it.
