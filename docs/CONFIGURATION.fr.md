# Réglages : `printer_data/config/zebu-screen/config.json`

[English](CONFIGURATION.md)

Le fichier se modifie depuis Fluidd ou Mainsail (onglet de configuration, dossier `zebu-screen`), ou en SSH dans `/usr/data/printer_data/config/zebu-screen/config.json`. Ne mettre que ce que l'on veut changer, puis `zebu-screen relancer`. Le thème, la langue, la rotation, la veille et le Wi-Fi se règlent aussi à l'écran.

```json
{
  "printers": [{"name": "K1 atelier", "host": "127.0.0.1", "port": 7125}],
  "language": "fr",
  "theme": "gris-sombre",
  "rotation": 270,
  "presets": [
    {"name": "PETG", "extruder": 230, "heater_bed": 70},
    {"name": "ABS", "extruder": 245, "heater_bed": 100}
  ],
  "quick": [
    {"label": "Origines", "icon": "home", "gcode": "G28"},
    {"label": "Plaque PEI", "icon": "swap-horizontal", "gcode": "CHANGER_PEI", "confirm": true}
  ],
  "pages": ["home", "heat", "move", "files", "macros", "settings"]
}
```

| Clé | Rôle |
|---|---|
| `printers` | La machine : nom affiché, adresse et port de Moonraker (sur la K1 : `127.0.0.1`, `7125`) |
| `language` | `fr`, `en`, `de`, `es`, `it` ou `pt` ; demandée au premier lancement si vide |
| `theme` | `gris-sombre` (par défaut), `gris-clair`, ou un des thèmes de ZEBU Screen : [thèmes](THEMES.fr.md) |
| `rotation` | 0, 90, 180 ou 270 : image **et** tactile tournent ensemble. 270 donne le paysage de la K1 ; 90 s'il est à l'envers |
| `presets` | Préchauffages. Inutile si vous avez des macros Klipper `PREHEAT_PLA` ou `PRECHAUFFE_PLA` (une par matière), ou des préréglages Fluidd ou Mainsail : ils sont repris tout seuls, dans cet ordre. Ceux écrits ici passent avant. Chaque clé autre que `name` est le nom Klipper d'une chauffe |
| `quick` | Jusqu'à 6 boutons d'accueil : texte, icône (noms dans `src/fonts.c`), G-code, `confirm` pour demander avant |
| `pages` | Ordre et choix des pages : `home`, `heat`, `move`, `files`, `macros`, `settings` |
| `filament` | Page Filament. `load_macro` et `unload_macro` : vos macros (`LOAD_FILAMENT`, `UNLOAD_FILAMENT` et noms courants détectés seuls). Sans macro : `load_mm`, `purge_mm`, `unload_mm`, `speed`, `purge_speed`. `temps` : température de chargement par matière, si le préchauffage est trop froid pour extruder |
| `move_macros` | Macros ajoutées dans Déplacer si la machine les possède (2 au plus). Par défaut : `CHANGEMENT_PEI` et ses variantes |
| `hidden_macros` | Macros à masquer, en plus de celles qui commencent par `_` |
| `move_speed`, `move_speed_z`, `extrude_speed` | Vitesses des déplacements manuels, en mm/s |
| `standby_min` | Minutes avant l'écran de veille, 0 pour jamais. `standby_printing` : `false` pour garder l'écran allumé pendant une impression. `standby_stars` : `false` pour l'heure seule |
| `night` | `{"enabled": true, "start": "23:00", "end": "08:00", "level": 0.4}` |
| `auto_update` | `true` : mise à jour seule, machine libre et écran non touché depuis 5 min. `false` : bouton dans Réglages |
| `timezone` | Fuseau de l'horloge si celui de la K1 est faux (elle est souvent réglée sur l'heure d'Europe de l'Est) : règle POSIX, par exemple `CET-1CEST,M3.5.0,M10.5.0/3` pour la France. Vide : celui du système |
| `touch` | Tactile mal orienté : `{"swap_xy": false, "invert_x": false, "invert_y": false}` |
| `touch_device` | Périphérique tactile, `/dev/input/event0` par défaut |
| `wpa_supplicant` | Dossier des sockets de wpa_supplicant, `/var/run/wpa_supplicant` par défaut |
| `themes_url` | Adresse du catalogue de thèmes (Réglages → Thème → Plus de thèmes) |
| `light` | `false` pour masquer le bouton de la lumière |
| `light_macros` | Macros de lumière reconnues, la première présente sert : `TOGGLE_LED`, `LED_TOGGLE`, `TOGGLE_LIGHT`, `LIGHT_TOGGLE`, `TOGGLE_CASELIGHT`, `TOGGLE_LED2` |
| `light_pin` | Sans macro : l'`output_pin` piloté par l'écran, `LED` par défaut (celui des K1) |
| `light_levels` | Sans macro : intensités successives, de 0 à 1, avant de revenir à éteint. `[0.3, 0.6, 1.0]` par défaut |
| `cfs_actions` | `true` : charger un emplacement du CFS et retirer le filament depuis l'écran. `false` par défaut (affichage seul) |
| `cfs_material_db` | Base de matières du CFS, `/usr/data/creality/userdata/box/material_database.json` par défaut |

Thèmes et langues personnels : dans `printer_data/config/zebu-screen/themes/` et `printer_data/config/zebu-screen/lang/`, ils s'ajoutent à ceux fournis (un fichier du même nom remplace l'original).
