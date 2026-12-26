# Themes

Open **Settings → Display → Appearance → Theme** to choose the display colors.

The themes are read when the list opens, under a gauge ("Loading themes 12/34"). The list shows
**Built-in** first, then every theme found in the `openosc/UI` folder of the device's USB drive, then
**Reload theme JSON**. The theme in force says **Active**.

| Key | Action |
|---|---|
| Up, Down | Move to a theme. The screen shows its colors at once. |
| F4 **Keep** (or MENU on a theme) | Keep the theme shown and go back. |
| F3 **Cancel** (or Left) | Go back with the theme that was in force. |
| F1 **Delete** | Delete the framed theme from `openosc/UI`, after a confirmation (a folder with all its files). The next theme in the list is then shown, as if the frame had moved to it. |

A theme is only shown until you keep it. MODE, a MENU hold, Remote and switching the instrument off
all return to the theme that was in force.

A kept theme is saved with the other settings when the instrument switches off or restarts from its
menu.

A theme changes only the twelve colors. The layout, element positions and icons, and the Scope's own
settings saved with the theme (view, cursors, MATH and so on) stay as they are. An element that has a
color of its own in `theme.json` keeps it. Scope colors under **Settings → Display → Appearance** can
still override the channel and trace colors on top of the theme.

## Adding themes

Copy themes into `openosc/UI` over USB (Settings → Files & USB → Recovery / USB files):

* A folder holding a `theme.json`, for example `openosc/UI/07_Solarized_dark/theme.json`. The list
  shows the folder's name without a leading number and underscore ("Solarized dark"), sorted by the
  full name, so the numbers set the order.
* Or a `.json` file of its own, for example `openosc/UI/Nord.json`, shown as "Nord".

Folder and file names can have up to 39 characters; longer ones are left out of the list. Only the
`theme.json` files are needed, the device does not use preview images. Up to 100 themes are listed,
the first ones by name; with more, a notice says how many are shown ("Showing 100 of 120 themes"). A
file that is not a valid theme is marked **Not a theme** and is never applied.

`openosc/UI/theme.json` remains the theme in force. Without any theme folder nothing changes, and
**Reload theme JSON** still reads a `theme.json` edited on a computer.

## Previewing on a computer

`scripts/emulator.py` builds the firmware's multimeter and Scope screens for Linux or macOS and shows them in an X11
window. On Linux it needs gcc, g++ and the libX11 development headers. On macOS it needs the Xcode command line tools
and [XQuartz](https://www.xquartz.org).

```sh
python3 scripts/emulator.py --dump-theme my.json   # write the stock theme.json to start from
python3 scripts/emulator.py --theme my.json        # show my.json, reloaded whenever it is saved
python3 scripts/emulator.py --board 706 --theme my.json
```

The screens are those of the ZT703S. Add `--board 706` for the ZT706S with its multimeter ranges and bar graph
scale. The preview leaves out external BMP icons. `python3 scripts/emulator.py --help` lists the keys.

## Saving your own

**Save colors as new theme**, under **Reset all** in **Settings → Display → Appearance → Scope colors**,
writes the Scope's colors as you see them there, your changes included, to a new folder,
`openosc/UI/My_theme_1/theme.json` (then 2, 3 and so on). Rename the folder over USB to give it a
better name. The file holds the schema, the layout and the colors, for example:

```json
{
  "schema": 1,
  "palette_revision": 1,
  "layout": "cards",
  "colors": {
    "background": "#2E3440",
    "foreground": "#ECEFF4",
    "...": "..."
  }
}
```

See [ThemeCatalog](../include/openosc/settings/theme_catalog.hpp), the
[theme list](../src/application/instruments/theme_keys.cpp) and its
[tests](../test/test_ui_theme_catalog/test_ui_theme_catalog.cpp).
