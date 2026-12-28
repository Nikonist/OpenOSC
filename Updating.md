For a first installation, follow [[Installation]]. If OpenOSC already runs, read the notes for your target version on the [Releases page](https://github.com/bve/OpenOSC/releases). Check whether it requires a newer Recovery before copying the application.

The instrument Recovery and the [Wireless Module](https://github.com/bve/OpenOSC/wiki/Mod-ESP32-C3-Wireless-Module#update-the-module-over-wi-fi) have separate update procedures. For the v0.24.7 power-off fix, update both the instrument and the ESP32-C3 or ESP32-S3 application. To install an `.OPL` file, follow [[Plugins]]. Use the [GD32 build instructions](https://github.com/bve/OpenOSC/wiki/Mod-GD32H737-MCU-Replacement#build-the-images) for a converted device.

## Choose a language

| Download | What to install |
| --- | --- |
| `OpenOSC-Firmware-<model>-vX.Y.Z.OSC` | Standalone English application |
| `OpenOSC-Localized-Firmware-vX.Y.Z.zip` | Extract one file with your model and language code, for example `OpenOSC-Firmware-ZT706S-v0.24.7-en-ru.OSC` for English and Russian on ZT706S |

Each bilingual image pairs English with **one** other language. Hold **MENU** and press **F3** at the top of Settings to switch between the two. The selection takes effect immediately. Install a different bilingual image to change the second language.

Stable v0.23.32 and pre-release v0.24.7 offer German (`de`), Spanish (`es`), Persian (`fa`), French (`fr`), Italian (`it`), Korean (`ko`), Dutch (`nl`), Polish (`pl`), Russian (`ru`), Slovak (`sk`), Ukrainian (`uk`) and Simplified Chinese (`zh-CN`).

## Install through Recovery

1. Verify the SHA-256 of the downloaded file against the release notes. For a localized build, check the ZIP before extracting it.
2. Hold **F2** while the device starts to open [[Recovery]].

   <img src="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/recovery/menu.png" width="320" alt="Recovery main menu">

3. Connect USB, copy the `.OSC` file into `/openosc/UPDATE/`, wait for the transfer to finish and **safely eject the drive**. Confirm **DISCONNECT USB DISK?** if Recovery asks.
4. Select **UPDATE FIRMWARE** and choose the file.

   <img src="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/recovery/select-firmware.png" width="320" alt="SELECT FIRMWARE file list">

5. Check the version on the confirmation screen, select **CONFIRM** with → and press **MENU**.

   <img src="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/recovery/install-confirm.png" width="320" alt="INSTALL FIRMWARE? confirmation">

6. Wait for **FIRMWARE INSTALLED**. Press **F2** to keep the update file or **F3** to delete it. **MENU** takes the highlighted choice, initially **KEEP**.
7. At **UPDATE COMPLETE. START APPLICATION?**, press **MENU** or **F3** to start the application. Press **F2** to return to the Recovery menu.

You can also enter Recovery from the running firmware: **Settings → Files & USB → Recovery / USB files**, or the SCPI command `SYST:REC`.

## Language fonts and older Recovery versions

Recovery verifies the application and installs its font pack under `/openosc/FONTS/` before erasing the application. Allow space for the update and the font pack. Recovery reuses an already verified pack when you retry.

| Symptom | Action |
| --- | --- |
| **INVALID OPENOSC IMAGE HEADER** or **FONT PACK IS INVALID** on a verified localized package | Check the model and download checksum. Older Recovery versions may lack support for the package or font format. Install the matching `.ZTK` once through [the factory updater](https://github.com/bve/OpenOSC/wiki/Installation#step-1-install-recovery), then retry the `.OSC`. |
| **DISK TOO FRAGMENTED FOR FONTS** | Free space on the drive and try again. Recovery stops before erasing the application. |
| The interface returns to English after formatting | Formatting removes the font pack. Install your localized `.OSC` again through Recovery. |


## Updating over USB SCPI

Install Python and pyserial. With USB CDC active (firmware v0.24.4 and earlier: in the 200/100 profile), run `python3 scripts/scpi_flash.py <CDC port> <file.OSC>` on the computer. The script transfers and checks the file, then waits for the same device to return with the new firmware. Recovery keeps the update file on the drive. [USB update commands](https://github.com/bve/OpenOSC/blob/main/docs/SCPI_DESKTOP.md#firmware-updates-over-usb)

## Settings are kept

Settings, themes and calibration files live on the device storage, and an update keeps them. New options start with their defaults. See [[Files on the Device]] for the fallback copies used when a settings file is damaged.

**Before downgrading to a version earlier than 0.22.0 with USB Auto enabled**, open **Settings → Files & USB → USB → USB controller**, select **Enabled** or **Disabled** and use **Settings → Device → Performance → Restart device** to save the change. Older firmware may reject a settings file containing Auto.

## Recovery updates

Release notes give the Recovery requirements for each update. Install a new Recovery (`.ZTK`) using step 1 of [[Installation]].
