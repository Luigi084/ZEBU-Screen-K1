# ZEBU Screen K1

[Français](README.fr.md)

[ZEBU Screen](https://github.com/Luigi084/ZEBU-Screen) on the stock screen of rooted Creality **K1, K1 Max and K1C** printers. Same look, same themes, same languages, rewritten in C with LVGL to stay smooth on the K1's small processor (MIPS, 256 MB of memory). It talks to Moonraker and changes neither Klipper nor its configuration.

![Screenshots](docs/screens-en.png)

*Screenshots taken with the simulated printer in `tools/`.*

- The part fills up on screen, layer by layer, like water.
- Standby: a starry sky turning around the clock.
- Real raised buttons that press down.
- **Dark grey** (default) and **Light grey** themes matching the K1, plus ZEBU Screen's nine. One theme = one four-line file: [make a theme](docs/THEMES.md).
- Six languages: French, English, German, Spanish, Italian, Portuguese.
- Uses your `PREHEAT_…` macros, or your Fluidd or Mainsail temperature presets.
- Filament load and unload, nozzle heated first, with an animated extruder: the block glows while heating, then the filament moves at the extruder's real speed, read from Klipper.
- Themes to download from the screen: Settings → Theme → More themes ([ZEBU-Screen-themes](https://github.com/Luigi084/ZEBU-Screen-themes) catalogue). On the K1, background patterns are drawn by the screen; background pictures are not used.
- K1 light at the top of the screen: off, 30 %, 60 %, 100 % on each press, with no change to `printer.cfg`. The bulb tells whether it is on, the line how bright. If you have a `TOGGLE_LED` macro, that is what it uses.
- Creality **CFS**, when connected: its four spools (colour, material, metres left) on the home page, during the print and in Filament. Read only by default: [the CFS](#the-cfs).
- Wi-Fi set from the screen, keyboard included. A new network is only saved once the connection works: a wrong password never takes the K1 off the network.
- Macro `action:prompt` windows.
- Automatic updates, never during a print; if a version does not start, the previous one comes back by itself.
- A single 1.3 MB program, nothing else to install.

## Before you start

The K1 must be **rooted**, with **Moonraker** installed (Guilouz's Helper Script). Everything is explained step by step: [root your K1, K1 Max or K1C](docs/ROOT.md).

K1C and K1 Max sold as "2025" versions no longer have official root access: ZEBU Screen K1 cannot be installed on them.

## Install

Over SSH on the K1 (`ssh root@k1-address`):

```
wget --no-check-certificate -qO- https://raw.githubusercontent.com/Luigi084/ZEBU-Screen-K1/main/get.sh | sh
```

The screen switches at once. Until you adopt it, a reboot brings back the previous screen (Guppy Screen or Creality's).

| Command | Effect |
|---|---|
| `zebu-screen keep` | start it with the printer |
| `zebu-screen revert` | go back to the previous screen |
| `zebu-screen rotate` | upside-down picture: switches between 270° and 90° |
| `zebu-screen restart` | restart the screen after changing settings |
| `zebu-screen log` | show the messages |
| `zebu-screen remove-guppy` | remove Guppy Screen for good, once ZEBU Screen is adopted (keeps what the Helper Script shares with it) |
| `sh /usr/data/zebu-screen/install.sh --uninstall` | remove everything (your settings stay) |

Settings live in `printer_data/config/zebu-screen/config.json`, editable from Fluidd or Mainsail: [settings](docs/CONFIGURATION.md). The log is `printer_data/logs/zebu-screen.log`.

## Updates

Automatic, never during a print or while someone is using the screen. Settings lets you switch to on-demand. Every archive is checked against its SHA-256 fingerprint before it is put in place. Creality's "curl" has no HTTPS and GitHub rejects the K1's wget: downloads use Entware's curl (installed by itself if missing), otherwise the K1 curl from [k1-discovery](https://github.com/ballaswag/k1-discovery), as Guppy Screen does.

## The CFS

![CFS](docs/cfs-en.png)

With a CFS connected, the home Filament key shows its four spools, the print view shows the one in use, and the Filament page opens on a CFS tab: one card per slot with its colour, material (read from Creality's material database), brand and what is left. **Read spools** starts the RFID reading again (never during a print).

Loading a slot or unloading from the screen is **off by default**. To turn it on, add `"cfs_actions": true` to `config.json`, then `zebu-screen restart`. Every action asks first and is never possible during a print.

Creality does not document the CFS: everything comes from community work, especially [K1C-CFS-POWER-SCREEN](https://github.com/borferkic/K1C-CFS-POWER-SCREEN). I have no CFS: if something looks wrong on yours, open an issue with the output of `wget -qO- "http://127.0.0.1:7125/printer/objects/query?box"`.

## Not there yet

Camera, bed mesh, input shaper, Z calibration, macros with parameters.

## Try it on a PC

```
make deps && make sim
pip install websockets pillow
python3 tools/sim_moonraker.py --state printing --cfs &
./build/zebu-screen-sim --host 127.0.0.1 --size 800x480
```

With SDL2 installed (`libsdl2-dev` or `SDL2-devel`) a window opens; otherwise `--shot capture.ppm` saves a picture.

## Build for the K1

With the K1 toolchain ([mips-gcc720-glibc229](https://github.com/ballaswag/k1-discovery/releases/download/1.0.0/mips-gcc720-glibc229.tar.gz)) in your `PATH`:

```
make deps && make k1 && make dist
```

GitHub Actions does the same for every `v*` tag and publishes the archive the K1s download.

## Thanks

ballaswag's [Guppy Screen](https://github.com/ballaswag/guppyscreen) and [k1-discovery](https://github.com/ballaswag/k1-discovery) paved the way (K1 screen, touch, toolchain), and Guilouz's [Helper Script](https://github.com/Guilouz/Creality-Helper-Script) makes the K1 a friendly place.

## Licence

Author: Luigi Laplace. GPL-3.0. Libraries: [LVGL](https://lvgl.io) (MIT), [cJSON](https://github.com/DaveGamble/cJSON) (MIT). Barlow fonts (OFL 1.1, kerning copied into a `kern` table by `tools/kern_tables.py`) and Material Design icons, see `assets/`.
