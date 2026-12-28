## The device does not start the firmware

Hold **F2** while switching on to open [[Recovery]], then install the firmware again ([[Updating]]). If Recovery opens by itself, no valid firmware is installed.

## The Recovery file disappears from the drive, but nothing is installed

Rename the file to `ZOYI-703S-FW-V143.ZTK` and copy it again. Some ZT703S units (Boot v1.0.15) install only files with this kind of name ([[Installation]]).

## "IMAGE REJECTED" in Recovery

The file is for the other model or damaged. Check the model in the file name and the SHA-256 from the release page.

## The language is missing or Recovery rejects a localized file

The standalone `.OSC` contains only English. Extract the correct model and language from the localized ZIP. If Recovery reports **INVALID OPENOSC IMAGE HEADER** or **FONT PACK IS INVALID**, check the archive checksum and your Recovery version. [Language and Recovery compatibility](https://github.com/bve/OpenOSC/wiki/Updating#language-fonts-and-older-recovery-versions)

## The Wireless Module opens in a browser but SCPI times out

Check **Wireless Module → Power** on the instrument, then **Wi-Fi options → Wi-Fi SCPI**. Close the USB serial connection and any other wireless SCPI client. If **No reply** appears, select **Power** to reconnect and check the displayed IP. [Wireless Module connection steps](https://github.com/bve/OpenOSC/wiki/Mod-ESP32-C3-Wireless-Module#connect-from-the-instrument)

## The computer does not see a USB drive

The storage appears as a USB drive in [[Recovery]]. The running firmware appears as a USB instrument ([[USB and Remote Mode]]).

## USB disconnects or is not detected

- With firmware v0.24.4 or earlier, use the **200/100** [[profile|Performance Profiles]]. Later versions have USB data in every profile.
- Connect directly to a computer port.
- After switching between oscilloscope and multimeter, reopen the connection.

## AUTO, F3 and F4 after an update

- A tap of AUTO starts Auto Setup by default. Choose **Classic** under **Settings → Keys & tips → Scope shortcuts** for tap-to-reset and hold-to-auto.
- From 0.21.7, ←/→ on the Trigger card change how much history is captured before the trigger. For panning an existing record, use **F2 Position**. [Trigger controls](https://github.com/bve/OpenOSC/wiki/Oscilloscope#trigger)
- After using **Back** from the **F4 hold** cursor shortcut, use the arrows to move the selected cursor. Tap F4 to select the next enabled line. [Cursor controls](https://github.com/bve/OpenOSC/wiki/Oscilloscope#cursors)

## The scope shows <512K in the status bar

The displayed capture used fewer points than its 512K memory budget. Fast acquisitions can reserve some memory for DMA. See **Analyze → Acquisition → Captured** for the exact length per channel. [Record depth](https://github.com/bve/OpenOSC/wiki/Oscilloscope#roll-mode-and-record-depth)

## Settings were lost after a reset

Settings are saved at an orderly power-off, restart or Recovery entry (*Saved at power-off* in Settings). Switch the device off with REL/Power before you remove the battery or reset it.

## Settings look wrong after editing a file

A file that cannot be read is renamed to `.bad`; settings then come from the previous version or the copy in `/openosc/SETCOPY/`. Compare it with the new file, fix it and use **Reload settings JSON** ([[Files on the Device]]). **Settings → Device → Restore settings** returns to defaults.

## "Factory calibration unavailable"

The unit's built-in calibration record could not be read. The oscilloscope then uses built-in zero and scale values, and its readings are approximate. Please report the unit in an issue, with the output of `SYST:CAL:FACT:FORM?` if you can.

## CH1 and CH2 read the same signal differently

The zero calibrations do not change the gain. Use [[Calibration]] → *Matching the two channels*.

## The oscilloscope zero is off

Run **Hardware zero** with both inputs grounded ([[Calibration]]). **Use factory zero** switches your corrections off.

## The multimeter shows NO VALUE, OVERLOAD or INVALID

See the reading states on the [[Multimeter]] page. `NO VALUE` during range changes is normal.

## The file system is damaged

[[Recovery]] → **CHECK / REPAIR FAT**. Format only as a last resort.

## The device powers off when the power button is released

Install the matching Recovery (`.ZTK`) and firmware (`.OSC`) from the stable release. Both OpenOSC images assert the power latch early in startup. [Update instructions](https://github.com/bve/OpenOSC/wiki/Updating)

## FAT ERROR in Recovery, for example during BACKUP FACTORY BOOT

The file system on the storage needs a repair. In [[Recovery]], select **CHECK / REPAIR FAT**, choose the repair options it offers and confirm. Then select the action that failed, for example **BACKUP FACTORY BOOT**, again.

## Reporting a bug

Open a [bug report](https://github.com/bve/OpenOSC/issues/new/choose) with:

- the model and the version (**Settings → Device → About**);
- the [[profile|Performance Profiles]];
- what you did, what you expected and what happened;
- a screenshot (hold HOLD/SAVE), if the problem is on screen;
- for USB problems: operating system, PC software, hub or not.

Please do **not** attach your boot block backup; it contains your unit's calibration and is not needed.

## Scope shows WAIT and NO DATA

In Normal or Single the first record appears only when the trigger condition is met. Select **Trigger** with **F3**. Use ↑/↓ to put the trigger level inside the signal or press **MENU** and choose **Mode → Auto**. Check the source and channel if the trace stays flat. To keep the setting through a restart, use **Settings → Device → Performance → Restart device → Save and restart**. [Trigger controls](https://github.com/bve/OpenOSC/wiki/Oscilloscope#trigger)
