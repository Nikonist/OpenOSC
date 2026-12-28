**Can I damage my device?**
OpenOSC never writes to the protected boot block that holds the boot code and the calibration, and Recovery checks every image before erasing anything. Still, this is experimental firmware and you install it at your own risk. An optional backup of the boot block is described in [[Installation]].

**Do I lose my calibration?**
No. The device's calibration data is only read. Your own oscilloscope corrections are separate files ([[Calibration]]).

**Which model do I have, and does it matter?**
It matters: each model has its own files. See [[Supported Devices]].

**Will OpenOSC be available for other devices?**
OpenOSC currently targets the ZT703S and ZT706S, and I can port it to other devices. A port needs the device on my bench: its board has to be traced, its peripherals identified and every function tested on real hardware. If you'd like OpenOSC on another oscilloscope or multimeter, I'd be grateful if you sent me a unit to study. Please get in touch in [Discussions](https://github.com/bve/OpenOSC/discussions) first, so we can check the device and agree on shipping.

I also own a FNIRSI 2C53T and an ALIENTEK DM40, and I'm considering hardware and software modifications for both devices for my own use. If there is interest from the community, I may start separate projects for these devices. If you'd like to help test, please get in touch in [Discussions](https://github.com/bve/OpenOSC/discussions).

**Can I change the startup image?**
Yes. [Create a BOOT.RGB file](https://github.com/bve/OpenOSC/wiki/Files-on-the-Device#custom-startup-image) and place it in `/openosc/` on the Recovery drive. The built-in splash can appear briefly while the drive starts.

**Why are there so many releases?**
Software development has changed a lot with AI tools: a fix or a new feature that used to take weeks can now be written and checked in hours. Automated tests catch a lot, but real devices, real signals and real users still find problems that no test finds. So OpenOSC is released as soon as a change has passed its checks. Each fix reaches your device quickly, and when something breaks, the cause is easy to find among the few changes since the previous version.

You do not need to install every release. Update when a release fixes something you use or adds something you want. The release notes say what changed and whether Recovery needs an update too.

**Do updates keep my settings?**
Yes. Settings and calibration files are on the device storage, and updates keep them ([[Updating]]).

**Why is USB not working at 280/140 or 360/90?**
Firmware v0.24.4 and earlier has USB data only in the 200/100 profile. Later versions have it in every profile ([[Performance Profiles]]).

**Why does USB disconnect when I switch between oscilloscope and multimeter?**
The device changes its instrument profile and reconnects ([[USB and Remote Mode]]).

<a name="battery-charging"></a>

**Why does the battery indicator show CHG?**
`CHG` appears while the firmware detects active charging from the board's status lines. The firmware samples a voltage, but it has no battery current reading to track how much charge has been added. During the constant-voltage phase, the cell can reach 4.20 V while it is still taking charge. A percentage calculated from that voltage alone can reach 100 % early. [Texas Instruments battery gauging overview](https://www.ti.com/lit/an/slua684/slua684.pdf)

The **Battery gain** and **Battery offset** settings correct the displayed voltage and the estimate derived from it. A live voltage display during charging would require confirming that the voltage sampled by the firmware tracks the cell terminals while external power is connected. [Battery display settings](https://github.com/bve/OpenOSC/wiki/Settings-Menu#battery-display), [feature request #110](https://github.com/bve/OpenOSC/issues/110)

**Can I edit settings on a computer?**
Yes, they are JSON files in `/openosc/SETTINGS` and `/openosc/UI` ([[Files on the Device]]).

**Is there live protocol decoding?**
In RUN the decoder processes successive captures. The RS-485 Table also keeps recent complete messages. There can be gaps between captures. See [[Protocol Decoders]].

**Is the generator output calibrated?**
No. On ZT703S the level is set in DAC codes and profiles; on ZT706S the amplitude is nominal ([[Signal Generator]]).

**Is there a language other than English?**
Yes. Each localized release image includes English and one additional language. Hold **MENU**, then press **F3** for the language picker. If you only see English, check which image you installed. [Choose a language](https://github.com/bve/OpenOSC/wiki/Updating#choose-a-language)

**Does this project include games?**
The optional dual-boot builds are a separate project, [OpenOSC-RetroGo](https://github.com/bve/OpenOSC-RetroGo).

**Where do I ask questions?**
In [Discussions](https://github.com/bve/OpenOSC/discussions).
