# Themes

Open **Settings → Display → Appearance → Theme** to choose the display colors.

The themes are read when the list opens, under a gauge ("Loading themes 12/34"). The list shows
**Built-in** first, then every theme found in the `openosc/UI` folder of the device's USB drive, then
**Reload theme JSON**. The theme in force says **Active**.

| Key | Action |
|---|---|
| Up, Down | Move to a theme. The screen shows its colors at once. |
| F4 **Keep** (or MENU on a theme) | Keep the theme shown and go back. It stays after a restart. |
| F3 **Cancel** | Put back the theme that was in force and go back. |
| F1 **Delete** | Delete the framed theme from `openosc/UI`, after a confirmation (a folder with all its files). The next theme in the list is then shown, as if the frame had moved to it. |

A theme changes only the twelve colors. The layout, element positions and icons, and the Scope's own
settings saved with the theme (view, cursors, MATH and so on) stay as they are. Scope colors under
**Settings → Display → Appearance** can still override the channel and trace colors on top of the
theme.

## Adding themes

Copy themes into `openosc/UI` over USB (Settings → Files & USB → Recovery / USB files):

* A folder holding a `theme.json`, for example `openosc/UI/07_Solarized_dark/theme.json`. The list
  shows the folder's name without a leading number and underscore ("Solarized dark"), sorted by the
  full name, so the numbers set the order.
* Or a `.json` file of its own, for example `openosc/UI/Nord.json`, shown as "Nord".

Only `theme.json` files are needed: preview images are not used by the device. Up to 100 themes are
listed, the first ones by name; with more, a notice says how many are shown ("Showing 100 of 120 themes"). A file that is not a valid theme is marked **Not a theme** and is not applied.

`openosc/UI/theme.json` remains the theme in force. Without any theme folder nothing changes, and
**Reload theme JSON** still reads a `theme.json` edited on a computer.

## Saving your own

**Save colors as new theme**, under **Reset all** in **Settings → Display → Appearance → Scope colors**
and in **DMM appearance → Customize**, writes the display theme's colors in force to a new folder,
`openosc/UI/My_theme_1/theme.json` (then 2, 3 and so on). Rename the folder over USB to give it a
better name. The Scope colors and DMM appearance overrides are not part of a theme. The file holds the schema, the layout and the colors, for example:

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
