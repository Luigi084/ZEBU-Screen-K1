# Settings: `printer_data/config/zebu-screen/config.json`

[Français](CONFIGURATION.fr.md)

Edit the file from Fluidd or Mainsail (configuration tab, `zebu-screen` folder), or over SSH in `/usr/data/printer_data/config/zebu-screen/config.json`. Only write what you want to change, then `zebu-screen restart`. Theme, language, rotation, standby and Wi-Fi can also be set on the screen.

```json
{
  "printers": [{"name": "Workshop K1", "host": "127.0.0.1", "port": 7125}],
  "language": "en",
  "theme": "gris-sombre",
  "rotation": 270,
  "presets": [
    {"name": "PETG", "extruder": 230, "heater_bed": 70},
    {"name": "ABS", "extruder": 245, "heater_bed": 100}
  ],
  "quick": [
    {"label": "Home all", "icon": "home", "gcode": "G28"},
    {"label": "PEI plate", "icon": "swap-horizontal", "gcode": "CHANGE_PEI", "confirm": true}
  ],
  "pages": ["home", "heat", "move", "files", "macros", "settings"]
}
```

| Key | Role |
|---|---|
| `printers` | The printer: displayed name, Moonraker address and port (on the K1: `127.0.0.1`, `7125`) |
| `language` | `fr`, `en`, `de`, `es`, `it` or `pt`; asked on first start if empty |
| `theme` | `gris-sombre` (dark grey, default), `gris-clair` (light grey), or one of ZEBU Screen's themes: [themes](THEMES.md) |
| `rotation` | 0, 90, 180 or 270: picture **and** touch turn together. 270 gives the K1's landscape; 90 if it is upside down |
| `presets` | Preheat buttons. Not needed if you have `PREHEAT_PLA` Klipper macros (one per material), or Fluidd or Mainsail presets: they are picked up by themselves, in that order. The ones written here come first. Every key other than `name` is the Klipper name of a heater |
| `quick` | Up to 6 home buttons: text, icon (names in `src/fonts.c`), G-code, `confirm` to ask first |
| `pages` | Order and choice of pages: `home`, `heat`, `move`, `files`, `macros`, `settings` |
| `filament` | Filament page. `load_macro` and `unload_macro`: your macros (`LOAD_FILAMENT`, `UNLOAD_FILAMENT` and common names are found by themselves). Without a macro: `load_mm`, `purge_mm`, `unload_mm`, `speed`, `purge_speed`. `temps`: loading temperature per material, if the preheat is too cold to extrude |
| `move_macros` | Macros added to Move if the printer has them (2 at most). Default: `CHANGEMENT_PEI` and its variants |
| `hidden_macros` | Macros to hide, on top of those starting with `_` |
| `move_speed`, `move_speed_z`, `extrude_speed` | Manual move speeds, in mm/s |
| `standby_min` | Minutes before the standby screen, 0 for never. `standby_printing`: `false` to keep the screen on during a print. `standby_stars`: `false` for the clock alone |
| `night` | `{"enabled": true, "start": "23:00", "end": "08:00", "level": 0.4}` |
| `auto_update` | `true`: updates by itself when the printer is free and the screen untouched for 5 min. `false`: button in Settings |
| `timezone` | Clock time zone if the K1's is wrong (it is often set to Eastern European time): a POSIX rule, for example `CET-1CEST,M3.5.0,M10.5.0/3` for France. Empty: the system's |
| `touch` | Touch in the wrong direction: `{"swap_xy": false, "invert_x": false, "invert_y": false}` |
| `touch_device` | Touch device, `/dev/input/event0` by default |
| `wpa_supplicant` | wpa_supplicant socket folder, `/var/run/wpa_supplicant` by default |
| `themes_url` | Theme catalogue address (Settings → Theme → More themes) |
| `light` | `false` hides the light key |
| `light_macros` | Light macros recognised, the first one present is used: `TOGGLE_LED`, `LED_TOGGLE`, `TOGGLE_LIGHT`, `LIGHT_TOGGLE`, `TOGGLE_CASELIGHT`, `TOGGLE_LED2` |
| `light_pin` | Without a macro: the `output_pin` the screen drives, `LED` by default (the K1's) |
| `light_levels` | Without a macro: brightness steps, from 0 to 1, before going back to off. `[0.3, 0.6, 1.0]` by default |
| `cfs_actions` | `true`: load a CFS slot and unload from the screen. `false` by default (display only) |
| `cfs_material_db` | CFS material database, `/usr/data/creality/userdata/box/material_database.json` by default |

Your own themes and languages: in `printer_data/config/zebu-screen/themes/` and `printer_data/config/zebu-screen/lang/`, added to the bundled ones (a file with the same name replaces the original).
