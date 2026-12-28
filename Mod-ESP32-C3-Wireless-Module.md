> [!TIP]
> **Full remote control over Wi-Fi with no galvanic connection to the computer.**
>
> Wireless SCPI accepts the same command set as USB SCPI. You can control the oscilloscope, multimeter, signal generator and Bode analyzer and read their data, as described in [[USB and Remote Mode]]. The web admin adds a browser file manager for the instrument's SPI flash.
>
> Run the instrument on battery with every USB cable unplugged, including the charger. The radio link then has no conductive path to the computer. The probe ground can sit at the potential of the circuit under test without forming a ground loop through the PC. The input voltage ratings still apply.

> [!WARNING]
> **This hardware modification is optional.**
>
> Do not use the Wireless Module if you think its 2.4 GHz Wi-Fi or Bluetooth LE transmissions could interfere with your measurements.

The ESP32-C3 SuperMini and ESP32-S3 SuperMini both work with the ZT703S and ZT706S. Either module adds Wi-Fi, Bluetooth LE SCPI, a browser file manager and clock synchronization. Both instrument models use the same module image for a given ESP32 chip.

For the ESP32-S3 SuperMini, see [wiring and installation for both instruments](#esp32-s3-supermini-on-the-zt703s-and-zt706s).

When the instrument runs on battery power with its USB cable unplugged, Wi-Fi or Bluetooth LE eliminates the ground connection to the PC through the instrument's non-isolated USB port. This removes the USB ground-loop path and lets you move the instrument around your work area while staying connected to the PC.

I chose the ESP32-C3 for its lower cost and standby current compared with the ESP32-S3. Espressif specifies a typical deep-sleep current of 5 µA for the ESP32-C3 and 7–8 µA for the ESP32-S3 with RTC memory retained, depending on whether its RTC peripherals stay powered. These figures describe the chips. Components such as the SuperMini's power LED can add to the current drawn from the instrument. [ESP32-C3 datasheet](https://documentation.espressif.com/esp32-c3_datasheet_en.html) · [ESP32-S3 datasheet](https://documentation.espressif.com/esp32-s3_datasheet_en.pdf)

Turning **Power** off in **Wireless Module** or reaching the idle timeout puts the module into deep sleep. Switching the instrument off normally cuts power to its VDD pad. See [Power-off and lost contact](#power-off-and-lost-contact) if the module has an independent supply.

## What you need

- A ZT703S or ZT706S and an ESP32-C3 or ESP32-S3 SuperMini with at least 4 MB of flash.
- A USB data cable for the SuperMini.
- An OpenOSC release with the Wireless Module ZIP for your ESP32 chip. Install your instrument model's `.OSC` from the same release using OpenOSC Recovery. [Releases](https://github.com/bve/OpenOSC/releases) · [Updating the instrument](https://github.com/bve/OpenOSC/wiki/Updating)

Choose by the **chip on the module**. The instrument application and Recovery files are chosen separately by **instrument model**.

| Board | Release archive |
| --- | --- |
| ESP32-C3 SuperMini | `OpenOSC-ESP32-C3-vX.Y.Z.zip` |
| ESP32-S3 SuperMini | `OpenOSC-ESP32-S3-vX.Y.Z.zip` |

[Stable v0.23.18](https://github.com/bve/OpenOSC/releases/tag/v0.23.18) includes only the C3 package. The [v0.23.31 pre-release](https://github.com/bve/OpenOSC/releases/tag/v0.23.31) includes both packages. For an installed module, follow [Update the module over Wi-Fi](#update-the-module-over-wi-fi).

## First-time USB installation

These commands are for the ESP32-C3 SuperMini. For the ESP32-S3, follow its [wiring and installation section](#esp32-s3-supermini-on-the-zt703s-and-zt706s).

1. Extract `esp32c3-addon-vX.Y.Z.bin` from the C3 ZIP. It contains the ESP bootloader, partition table, application and Recovery. Use this file for the first USB installation.
2. Before wiring the SuperMini to the instrument, connect the module to the computer by USB. Hold **BOOT** (GPIO9), press and release **RESET**, then release **BOOT**. Find the board's serial port, such as `/dev/ttyACM0` on Linux or `COM3` on Windows.
3. With Python 3.10 or newer, run the commands for your OS from the folder containing the downloaded image. Replace the example serial port and `esp32c3-addon-vX.Y.Z.bin` with your SuperMini's port and the release file name. `write-flash` writes the complete USB image at address `0x0`.

   **Linux**

   ```bash
   python3 -m venv .venv
   .venv/bin/python -m pip install "esptool>=5,<6"
   .venv/bin/python -m esptool --chip esp32c3 --port /dev/ttyACM0 --before no-reset write-flash 0x0 "esp32c3-addon-vX.Y.Z.bin"
   ```

   **Windows (PowerShell)**

   ```powershell
   py -3 -m venv .venv
   .\.venv\Scripts\python.exe -m pip install "esptool>=5,<6"
   .\.venv\Scripts\python.exe -m esptool --chip esp32c3 --port COM3 --before no-reset write-flash 0x0 "esp32c3-addon-vX.Y.Z.bin"
   ```

4. After esptool finishes verification, release **BOOT** if held and briefly press **RESET**. The module can go to sleep and disappear from USB until the instrument wakes it.

[Espressif ESP32-C3 boot-mode guide](https://docs.espressif.com/projects/esptool/en/latest/esp32c3/advanced-topics/boot-mode-selection.html) · [esptool command reference](https://docs.espressif.com/projects/esptool/en/latest/esp32c3/esptool/basic-commands.html)

## Wiring

**Always measure the input voltage (VIN) before connecting the SuperMini.** With the module disconnected and the instrument powered on, measure between the instrument's **VDD** supply pad and **GND**. Disconnect power before wiring. The ESP32-C3's **3V3** rail must stay within 3.0–3.6 V. [Espressif hardware design guidelines](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32c3/schematic-checklist.html)

> [!WARNING]
> **Never plug a USB cable into the SuperMini while it is connected to the instrument.** Disconnect the module from the instrument before using the module's USB port.
>
> **If VIN is above 3.6 V, choose one of these power connections.**
>
> - Use a series diode with a forward drop of about **0.6 V**. Before connecting it to **3V3**, verify that the voltage after the diode stays within **3.0–3.6 V** across the module's expected load range.
> - Use the SuperMini's **5V** input if VIN is within the input range of your board's regulator. Check that the regulator supplies a stable 3.3 V under load.

A ZT703S owner measured **3.874 V** at VDD and **3.298 V** at the output of their SuperMini's onboard regulator after routing power through it. The measurements and photos show the wiring on that particular board. [Hardware report #326](https://github.com/bve/OpenOSC/issues/326)

If VIN is already within 3.0–3.6 V, connect **VDD** directly to **3V3**. Use a common ground and connect only one power input.

| ESP32-C3 SuperMini | ZT703S / ZT706S pad | Purpose |
| --- | --- | --- |
| 3V3 (marked 3.3) or 5V, as described above | VDD | Add-on power |
| GPIO4 | SWCLK / TCK (PA14) | Instrument TX and module wake |
| GPIO3 | SWDIO / TMS (PA13) | Module TX |
| GND | GND | Signal ground |

For optional supply decoupling, add a 10–100 µF ceramic capacitor between **3V3** and **GND**, close to the SuperMini.

Keep any external SWD programmer disconnected while using the module. The photo shows a ZT703S installation. Use the signal names in the table to find the pads on your board. [STM32H7B0 datasheet](https://www.st.com/resource/en/datasheet/stm32h7b0vb.pdf)

<img src="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/wireless-module/supermini.jpg" width="440" alt="ESP32-C3 SuperMini fitted to the ZT703S board, showing the power and SWD connections">

## ESP32-S3 SuperMini on the ZT703S and ZT706S

The ESP32-S3 SuperMini uses the same signal connections on both instruments. The board shown below has a **B+** pad for a single-cell battery, which makes the power connection easier. On the pictured ZT706S, the red wire connects the instrument's **VIN** directly to **B+**. Before wiring, measure **VIN** relative to **GND** and confirm it is within the battery input range specified for your SuperMini board. Switch off the instrument before making the connections. Use **B+** as the module's only power input for this wiring.

| ESP32-S3 SuperMini | ZT703S / ZT706S pad | Purpose |
| --- | --- | --- |
| B+ | VIN | Add-on power |
| GND | GND | Common ground |
| GPIO12 | TMS / SWDIO (PA13) | Module TX |
| GPIO13 | TCK / SWCLK (PA14) | Instrument TX and module wake |

<a href="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/wireless-module/esp32s3-zt706s.png"><img src="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/wireless-module/esp32s3-zt706s.png" width="640" alt="ESP32-S3 SuperMini fitted to a ZT706S, with a red wire connecting VIN to the B+ battery input"></a>

For first-time USB installation, use `esp32s3-addon-vX.Y.Z.bin` from a release that includes the `OpenOSC-ESP32-S3` ZIP. Disconnect the module from the instrument before connecting the module's USB cable. Hold **BOOT** (GPIO0) while pressing and releasing **RESET**, then release **BOOT**. Use `--chip esp32s3` and flash the USB image at `0x0`. [Espressif ESP32-S3 boot-mode guide](https://docs.espressif.com/projects/esptool/en/latest/esp32s3/advanced-topics/boot-mode-selection.html)

## Connect the built-in buzzer on the ZT703S

Use **GPIO1** on either SuperMini to drive the ZT703S's existing buzzer through a PC817 optocoupler and the board's NPN transistor. Disconnect the battery and USB before soldering. Identify the buzzer's positive supply and the base of its driver transistor on your board.

| PC817 pin | Connection |
| --- | --- |
| 1, LED anode | ESP32 **GPIO1** through **330 Ω** |
| 2, LED cathode | ESP32 **GND** |
| 3, emitter | Base of the ZT703S buzzer driver transistor through **220 Ω** |
| 4, collector | Positive supply of the built-in buzzer, marked **+V** in the diagram |

The PC817 keeps the DMM buzzer circuit separate from the ESP32 and STM32 control circuitry by passing the buzzer control signal optically. [Sharp PC817 pinout](https://global.sharp/products/device/lineup/data/pdf/datasheet/PC817XxNSZ1B_e.pdf#page=2)

<a href="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/wireless-module/esp32-optocoupler-buzzer-wiring.png"><img src="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/wireless-module/esp32-optocoupler-buzzer-wiring.png" width="760" alt="Diagram showing GPIO1, the PC817 optocoupler, both resistors and the existing ZT703S buzzer driver"></a>

The photos show my bench wiring as examples. I recommend a tidier installation with short insulated wires, clean solder joints and covered component leads. Click any image to open the original.

**ESP32-C3 SuperMini wiring example**

<a href="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/wireless-module/esp32c3-buzzer.png"><img src="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/wireless-module/esp32c3-buzzer.png" width="480" alt="Example buzzer wiring with an ESP32-C3 SuperMini, resistors and optocoupler on the bench"></a>

**ESP32-S3 SuperMini wiring example**

<a href="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/wireless-module/esp32s3-buzzer.png"><img src="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/wireless-module/esp32s3-buzzer.png" width="400" alt="Example buzzer wiring with an ESP32-S3 SuperMini, resistors and optocoupler on the bench"></a>

With buzzer support in both firmwares, connect the Wireless Module and enable **Measurement → Alerts → Diode tones** in the ZT703S multimeter menu. In diode mode, hold the probes together until the tone starts, then separate them to check that it stops. See [Diode tones](https://github.com/bve/OpenOSC/wiki/Multimeter#diode-tones) for the voltage bands and the [SCPI buzzer commands](https://github.com/bve/OpenOSC/blob/main/docs/SCPI_DESKTOP.md#wireless-module-commands) for software control.

## Connect from the instrument

1. Hold **MENU** to open Settings. Select **Wireless Module → Power**. Check **IPv4 address** after the module connects.
2. For a direct link, choose **Wi-Fi mode → Access point**. Join the displayed `OpenOSC-xxxxxx` network. Check **Wi-Fi options → AP password** for the current password. The initial password is `12345678`. Open [192.168.4.1](http://192.168.4.1/) if the portal does not open.
3. To use an existing 2.4 GHz network, choose **Find Wi-Fi networks** and select the network. Move with the arrows and press **MENU** to type. **F1** shifts, **F2** switches symbols, **F3** deletes and **F4** goes back. Choose **Connect**. Select **Station** to rejoin the saved network later.
4. From the same network, open [openosc.local](http://openosc.local/) or the instrument's **IPv4 address**. Use the address if the hostname does not resolve or if several modules are on the network.

### Settings and startup

| Under Wireless Module | What to set |
| --- | --- |
| **Wi-Fi options** | Check signal strength, adjust **Wi-Fi TX power**, enable **Wi-Fi SCPI** or read the AP password |
| **Bluetooth** | Enable **Bluetooth LE** and check the signal |
| **Time** | Choose the time zone for display and new file timestamps. **Sync time** requests a fresh clock reading from the module. |
| **Sleep when idle** | Never, 1, 5, 15 or 30 minutes. The default is 15 minutes. |

The instrument remembers a successful module start, a manual power-off and the confirmed Wi-Fi mode. An idle timeout leaves the saved choice intact. The module also remembers its Bluetooth LE setting. In Station mode the module can get network time. The instrument fetches it automatically when its own clock is unset.

If the web interface works but instrument commands time out, close other SCPI connections, including USB serial. Check **Wireless Module → Power** and re-enable it if the instrument shows **No reply**. Check the Wi-Fi mode, IP address and **Wi-Fi SCPI** again.

## Power-off and lost contact

Update both the instrument and the ESP32-C3 or ESP32-S3 application to v0.24.7. On power-off the instrument sends a sleep request and allows up to 1.5 seconds for an acknowledgement. A module that was already off adds no wait.

A separately powered module can miss this request if the instrument loses power or stops responding. After two minutes without a valid message from the instrument, the module disconnects clients and enters deep sleep. A connected Panel, Bluetooth LE, Wi-Fi and **Sleep when idle → Never** cannot extend that interval. A working instrument continues to contact the module while Scope waits for a trigger.

An update in progress can finish first. **Development Mode** keeps the module awake. To wake it manually, choose **Settings → Wireless Module → Power**.

## Web administration

The web admin opens without a separate login. Use a trusted network and change the default AP password. The language selector in the page header saves the web language on the module. Module Recovery stays in English. [Web interface languages](https://github.com/bve/OpenOSC/blob/main/src/esp32/README.md#web-interface-language)

**Wi-Fi** configures AP and Station modes, the AP password and transmit power. **Services** controls SCPI, idle sleep and browser time synchronization.

<img src="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/wireless-module/web-network-v0.22.5.png" width="800" alt="Wireless Module Wi-Fi tab with the connection mode, station network, access point password and transmit power settings">

<img src="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/wireless-module/web-services-v0.22.5.png" width="800" alt="Wireless Module web admin Services tab with Wi-Fi SCPI, Bluetooth LE, idle sleep and time synchronization">

**Files** browses the instrument's SPI flash under `/openosc`. Select a folder in the **Folders** tree to see its contents. You can download, upload, rename and delete files, and create or remove folders. If the scope is continuously rolling or waiting for a trigger, put it in **HOLD** before transferring files or sending wireless commands.

<img src="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/wireless-module/web-files-v0.22.5.png" width="800" alt="Wireless Module file manager with a folder tree, the selected SCREENSHOTS folder and actions for two example files">

## Wireless SCPI

| Transport | How to connect |
| --- | --- |
| Raw TCP | Enable **Wi-Fi SCPI** and connect to TCP port `5025` on the displayed IP. A VISA socket resource is `TCPIP0::<address>::5025::SOCKET`. |
| WebSocket | Enable **Wi-Fi SCPI** and connect to `ws://192.168.4.1:5026/scpi` in AP mode. In Station mode, use `ws://openosc.local:5026/scpi` or the station IP. Commands end in a newline and replies arrive as a binary SCPI byte stream. |
| Bluetooth LE | Enable **Bluetooth LE**, pair using the **BLE PIN** shown on the instrument and connect to the Nordic UART Service. |

The three transports share one wireless SCPI session and use the same command parser as USB. An open USB serial session takes priority, so close it before connecting wirelessly. Wireless transfers are slower than USB, which matters most for large waveform reads. Ordinary wireless functions work with STM32 readout protection enabled (RDP1). **Development Mode** and **Wireless SWD** are only for RDP0 development units.

The link between the instrument and the module starts at 500 kbaud after each wake. From 0.22.7, both sides negotiate up to 4 Mbaud and step down when replies are missed. Update the instrument firmware and the module app together to use the faster link. From 0.22.10, a single-channel live preview of up to 320 min/max pairs can fit in one link transfer at 4 Mbaud.

## Built-in OpenOSC Panel

The release packages include [OpenOSC Panel](https://github.com/Fyfar/openosc-panel) by [Fyfar](https://github.com/Fyfar). Enable **Wi-Fi SCPI** and open **OpenOSC Panel** in the web admin. It runs from the module in Access point and Station modes, so it needs no internet access.

For Bluetooth LE, enable **Bluetooth LE**, open the panel and select **Download for Bluetooth**. Open the saved HTML file in a browser with Web Bluetooth support and pair with the **BLE PIN** shown on the instrument. The downloaded panel can connect over Bluetooth with Wi-Fi off. Wi-Fi and Bluetooth share one wireless SCPI session, so use one transport at a time. If the instrument loses the link after a module update, select **Power** in **Wireless Module** to reconnect.

The v0.24.7 Wireless Module packages include [OpenOSC Panel v0.58.1](https://github.com/Fyfar/openosc-panel/releases/tag/v0.58.1). The module shares its language setting with the built-in Panel. Update the **module application** for your chip to get the new Panel.

## Development Mode

Development Mode and Wireless SWD require an instrument with STM32 readout protection set to RDP0. Standard wireless features are available with RDP1.

Turn on **Development Mode** in **Wireless Module → Development** on the instrument or under **Services** in the web admin. The web control needs a current RDP0 confirmation from the instrument. The setting is off by default and is stored on the module.

With Development Mode on, the module starts Wi-Fi when it powers up. It joins the saved station network, or starts its access point if no station network is saved. It skips idle sleep, ignores **Power** off in the Wireless Module menu and keeps the web admin available while the instrument restarts. After an instrument restart, select **Power** in **Wireless Module** to reconnect the instrument link. Turn Development Mode off to restore manual and idle sleep.

While the instrument link is active, start the probe with **Wireless Module → Development → Wireless SWD** on the instrument. When the instrument is in Recovery or the link is disconnected, use **Services → Start Wireless SWD** in the web admin. The module checks the STM32 readout protection before it opens TCP port `4441`. SCPI and file access pause while SWD owns the pins. [Wireless SWD programmer](https://github.com/bve/OpenOSC/blob/main/src/esp32/README.md#wireless-swd-programmer)

## Update the module over Wi-Fi

Open **ESP32-C3 Update** or **ESP32-S3 Update** in the web admin and use the ZIP for your module's chip. Use OpenOSC Recovery on the instrument to update the instrument firmware.

| ESP32-C3 image | ESP32-S3 image | Action |
| --- | --- | --- |
| `esp32c3-addon-app-vX.Y.Z.bin` | `esp32s3-addon-app-vX.Y.Z.bin` | **Update module app** |
| `esp32c3-addon-recovery-vX.Y.Z.bin` | `esp32s3-addon-recovery-vX.Y.Z.bin` | **Update Recovery** |
| `esp32c3-addon-vX.Y.Z.bin` | `esp32s3-addon-vX.Y.Z.bin` | Full USB installation with esptool at `0x0` |

On a working module, use **Update Recovery** before **Update module app** to install the matching images. Keep the tab open during an application update. The module restarts in ESP Recovery and the browser continues the upload on the same Wi-Fi network. In Access point mode, the network name, password and address stay the same. In Station mode, ESP Recovery rejoins the saved network and uses its current address. A brief Wi-Fi interruption during the restart is normal. ESP Recovery from 0.22.20 onward tolerates short Wi-Fi stalls during the upload.

If an application upload is interrupted, reconnect to the module's Wi-Fi network and reopen the update page. Upload the application file again from the ESP Recovery page. ESP Recovery can return to a valid installed application after two minutes without an active upload. If the page reports a verified firmware without a confirmed start, reconnect and reopen the web admin to check that the module application is running. [ESP Recovery in Access point mode](http://192.168.4.1/)

If the instrument shows **Companion link timed out** after the web admin returns, select **Power** in **Wireless Module** to reconnect. If the ESP application cannot start, hold **GPIO7** to **GND** while resetting the SuperMini to enter its Recovery. Release GPIO7 after Recovery starts. Select **Start module application** if the installed application is still valid.

If an older web admin lacks **Update Recovery**, install the current module app from the existing ESP Recovery upload page first. Then update ESP Recovery from the new web admin. Use the IPv4 address for an ESP Recovery build that predates `openosc.local`.

<img src="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/wireless-module/web-firmware-v0.22.5.png" width="390" alt="ESP32-C3 Update tab with separate Module application and Module Recovery controls">
<img src="https://raw.githubusercontent.com/wiki/bve/OpenOSC/images/wireless-module/web-recovery-v0.22.5.png" width="390" alt="ESP32-C3 Recovery web page with controls to start the module application or upload an application image">

## Signal quality in my tests

On my ZT703S, I found no noticeable difference in signal quality with the Wireless Module off, connected to Wi-Fi at idle, or exchanging traffic. Both probes were connected to the built-in generator's 1 kHz square-wave output. I compared captures at 6.25 and 100 MS/s with Wi-Fi transmit power set to 11 dBm. The USB cable stayed connected to read the raw samples.
