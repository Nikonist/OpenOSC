These applications connect to a scopemeter running OpenOSC or work with saved logs, waveforms, themes and images.

## Live control and logging

| Application | What it does | Connection and requirements | Project links |
| --- | --- | --- | --- |
| **OpenOSC** for iPhone and iPad | Live waveforms, oscilloscope, multimeter and generator controls, and measurement export | iOS or iPadOS 17 or later. Live use requires an instrument running OpenOSC with the Wireless Module on the same local Wi-Fi network. Demo mode works without an instrument. | [App Store](https://apps.apple.com/app/openosc/id6844329996) |
| **OpenOSC Android** by smokkelaar | Live oscilloscope, multimeter and generator controls, Bode sweeps, protocol decoding and guided checks | Android 8.0 or later. USB-C (OTG), or Wi-Fi or Bluetooth LE through the Wireless Module. Demo mode works without an instrument. Experimental. The author reports that most features are awaiting hardware tests. | [Project](https://github.com/smokkelaar/openosc-android) · [APK downloads](https://github.com/smokkelaar/openosc-android/releases) · [Discussion #736](https://github.com/bve/OpenOSC/discussions/736) |
| **OpenOSC Panel** by Fyfar | Browser controls for the oscilloscope, multimeter and generator, plus Bode sweeps and multimeter logging | USB via Web Serial in a supported desktop browser. The project specifies OpenOSC 0.21.4 or later. | [Open the app](https://fyfar.github.io/openosc-panel/) · [Project and firmware compatibility](https://github.com/Fyfar/openosc-panel#what-you-need) |
| **OpenOSC Mirror** by icelord75 | Mirrors the instrument screen for live demos and tutorials. Scale the view from 1× to 9× or save a PNG. Use the instrument buttons to change settings. | USB CDC with `DISP:DATA?` support. Stop USB-UART Bridge before connecting. The author reports 2–4 FPS on a ZT703S. Linux x86-64 AppImage and Windows x64 ZIP. The Windows build was tested only under Wine. | [Project and setup](https://github.com/icelord75/OpenOSC-Extras/tree/main/mirror) · [v0.1 pre-release](https://github.com/icelord75/OpenOSC-Extras/releases/tag/mirror-v0.1) · [Discussion #771](https://github.com/bve/OpenOSC/discussions/771) |
| **zoyi_gui** by fletto2 | Live oscilloscope view, measurements, cursors, CSV export and panels for the multimeter and generator | USB serial on Windows, macOS and Linux. The project specifies OpenOSC 0.21.9 or later. | [Project](https://github.com/fletto2/zoyi_gui) · [Downloads](https://github.com/fletto2/zoyi_gui/releases) |
| **OpenOSC Panel Desktop** by HakDavid | Desktop wrapper for Fyfar's panel. It downloads the panel on first launch and uses the saved copy offline. | USB serial. Test builds are available for Windows, Linux and macOS. The project describes device communication as awaiting hardware tests. | [Project and test builds](https://github.com/HakDavid/openosc-panel-desktop#install-and-use) |
| **QtDMM** | Plots and logs ZT703S multimeter readings | USB CDC in Multimeter mode. OpenOSC support is documented in the 27.1 development changelog. | [Development changelog](https://github.com/qtdmm/QtDMM/blob/master/CHANGELOG.md#meters) · [OpenOSC support](https://github.com/qtdmm/QtDMM/issues/603) |
| **ngscopeclient** | Oscilloscope acquisition, waveform analysis and protocol decoding | USBTMC on Linux using OpenOSC's Rigol-compatible oscilloscope profile. | [Project](https://github.com/ngscopeclient/scopehal-apps) · [OpenOSC USB setup](https://github.com/bve/OpenOSC/wiki/USB-and-Remote-Mode#connecting) |
| **OpenOSC skill for Claude Code** by randomodbuild | Lets Claude log multimeter readings, capture waveforms, read FFT spectra, decode protocols and control the generator | SCPI over Wi-Fi through the ESP32 Wireless Module or via USB. Experimental. The author has tested only a ZT706S over Wi-Fi. | [Project and setup](https://github.com/randomodbuild/openosc-claude-skill) · [Discussion #605](https://github.com/bve/OpenOSC/discussions/605) |

See [[USB and Remote Mode]] for the instrument's USB settings. The **ESP32-C3 or ESP32-S3 Wireless Module** also provides a built-in version of OpenOSC Panel for Wi-Fi and a downloadable version for Bluetooth LE. [Wireless Panel setup](https://github.com/bve/OpenOSC/wiki/Mod-ESP32-C3-Wireless-Module#built-in-openosc-panel)

## Saved logs

**OpenOSC Log Viewer v1.1** by Nikonist lets you plot, analyze and export logs on Windows. Copy the files from `/openosc/LOGS/` to your PC or try the sample logs included on the release page. [Project](https://github.com/Nikonist/OpenOSC_Log_Viewer) · [Windows installer and sample logs](https://github.com/Nikonist/OpenOSC_Log_Viewer/releases)

| Log source | Files | What you can review |
| --- | --- | --- |
| [DMM CSV logging](https://github.com/bve/OpenOSC/wiki/Multimeter#logging) | `DMMnnnnn.CSV` | Individual multimeter readings over time |
| [DMM session log](https://github.com/bve/OpenOSC/wiki/Multimeter#logging) | `SESnnnnn.CSV` | Interval statistics or events outside the selected range |
| [Recorder](https://github.com/bve/OpenOSC/blob/main/docs/RECORDER.md#files) | `RECnnnnn.CSV` or `RECnnnnn.TMP` after an interruption | A step plot shows how long each reading lasted and marks HOLD, overloads and gaps |
| [QC check](https://github.com/bve/OpenOSC/blob/main/docs/DMM_QC_CHECK.md#review-and-export-results) | `QCnnnnn.CSV` | PASS and FAIL results by check number, limits, changes to settings and the percentage that passed |

> [!TIP]
> The **Log Viewer** and **RAW Viewer** releases still use the `v1.0` tag. Under **Assets**, choose the installer ending in `v1.1_Setup.exe` for Log Viewer or `v1.0.2_Setup.exe` for RAW Viewer.

## Waveform files

| Application | What it does | File format | Project links |
| --- | --- | --- | --- |
| **OpenOSC RAW Viewer v1.0.2** by Nikonist | Inspect captures with cursors and measurements, export data to CSV or Excel, or save a PNG of the plot. This version starts faster and speeds up Excel export. | Opens `.RAW`. Extract `.RAW.GZ` captures before opening them. | [Project](https://github.com/Nikonist/OpenOSC_RAW_Viewer) · [Windows installer](https://github.com/Nikonist/OpenOSC_RAW_Viewer/releases) |
| **OpenOSC Wave Sketch v1.1** by Nikonist | Draw an arbitrary waveform, enter a formula or choose from 50 presets. Calculate the sample rate for the ZT703S or ZT706S. | Opens and saves AWG `.CSV` files. Copy them to `/openosc/AWG/`. | [Project](https://github.com/Nikonist/OpenOSC_Wave_Sketch) · [Windows installer](https://github.com/Nikonist/OpenOSC_Wave_Sketch/releases) |

See the OpenOSC guides for [exporting captures](https://github.com/bve/OpenOSC/wiki/Screenshots-and-Captures#waveforms) and [loading arbitrary waveforms](https://github.com/bve/OpenOSC/wiki/Signal-Generator#arbitrary-waveforms).

## Themes and images

| Application | What it does | File format and requirements | Project links |
| --- | --- | --- | --- |
| **OpenOSC Theme Studio v1.2** by Nikonist | Browse the theme catalog, edit colors and preview the oscilloscope, multimeter, generator and menus as they appear on the instrument. | Opens and exports `theme.json` for the ZT703S and ZT706S. | [Project](https://github.com/Nikonist/OpenOSC-Theme-Studio) · [Windows installer and 34 themes](https://github.com/Nikonist/OpenOSC-Theme-Studio/releases) |
| **OpenOSC Image Converter v1.1** by Nikonist | Convert photos, circuit diagrams and reference charts for the instrument's screenshot viewer. | Exports 320 × 240 PNGs for `/openosc/SCREENSHOTS/`. | [Project](https://github.com/Nikonist/OpenOSC-Image-Converter) · [Windows installer and reference images](https://github.com/Nikonist/OpenOSC-Image-Converter/releases) |

To apply a theme, save it as `/openosc/UI/theme.json` and select **Settings → Display → Appearance → Theme → Reload theme JSON**. Open converted images under **Settings → Files & USB → Screenshots**.

## Community documentation

**OpenOSC User Manual** by exabit-io is an independent guide for the ZT703S and ZT706S. It covers firmware installation and recovery, instrument controls, SCPI commands, and hands-on electronics exercises. [Read online](https://exabit-io.github.io/openosc-manual/) · [Download PDFs](https://github.com/exabit-io/openosc-manual/releases)
