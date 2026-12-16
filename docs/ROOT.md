# Root your K1, K1 Max or K1C, step by step

[Français](ROOT.fr.md)

Root gives SSH access to the printer's system. That is what lets you install Moonraker, Fluidd or Mainsail, then ZEBU Screen K1. Allow 30 to 45 minutes, firmware update included.

> **Read first.** Root is offered by Creality itself, but at your own risk: Creality keeps the hardware warranty, not support for modified software. A factory reset (step 3) erases your Creality screen settings and calibrations: write down what you want to keep.

## 0. Can your printer be rooted?

| Printer | Official root |
|---|---|
| K1, K1 Max, K1C (first series) | yes |
| K1C 2025, K1 Max 2025 | **no**: Creality removed the "Root account information" menu |

To check: on the screen, open **Settings**. If the **Root account information** entry is there, you are good. Otherwise the printer is a 2025 version: ZEBU Screen K1 cannot be installed on it.

## 1. Get ready

- A USB drive formatted as **FAT32** (4096 allocation unit size).
- A computer on the same network as the printer. Windows 10 and 11 already have SSH (in PowerShell); so do Linux and macOS (in the Terminal).
- The printer's IP address: in the network settings on its screen, or in your router's device list.

## 2. Update the firmware

The Helper Script needs firmware **1.3.3.5 or newer**. Your version is shown in **Settings**, in the system information.

If your version is old, go up step by step, without skipping:

| Current version | Steps |
|---|---|
| 1.2.9.14 or older | 1.2.9.15 (USB drive), then 1.2.9.22, then 1.3.0.30, then 1.3.1.4 |
| 1.2.9.17 to 1.2.9.21 | 1.2.9.22, then 1.3.0.30, then 1.3.1.4 |
| 1.3.0.30 | 1.3.1.4 |
| 1.3.1.4 or newer | straight to the latest |

Firmware files are on Creality's website (K1, K1 Max or K1C download page) and on Creality Cloud. To install from a USB drive:

1. Copy the `.img` file to the root of the drive.
2. Turn the printer on and wait for the home screen.
3. Plug the drive in at the front, press **Upgrade** and wait: the printer restarts by itself.
4. Remove the drive.

## 3. Factory reset (recommended)

The Helper Script recommends starting from a factory-reset printer: **Settings**, then reset to factory settings. Then run a new **Self-check** from the settings.

Note: a factory reset also removes root and everything the Helper Script installed. You then redo step 4 onwards.

## 4. Enable root

1. On the screen: **Settings**, then **Root account information**.
2. Read the warning, tick the box, **wait 30 seconds**, press **OK**.
3. When the screen confirms, press **OK** again.

The screen shows the user and password: `root` and `creality_2023`.

## 5. Connect over SSH

On the computer, open PowerShell (Windows) or the Terminal (Linux, macOS), then type, with your printer's address:

```
ssh root@192.168.1.50
```

- On the first connection, answer `yes` to accept the printer's key.
- Password: `creality_2023`. Nothing shows while you type, that is normal.
- The prompt becomes `root@K1-xxxx`: you are on the printer.

## 6. Install Moonraker with Guilouz's Helper Script

ZEBU Screen K1 needs Moonraker. The Helper Script installs it cleanly:

```
git clone --depth 1 https://github.com/Guilouz/Creality-Helper-Script.git /usr/data/helper-script
sh /usr/data/helper-script/helper.sh
```

If `git clone` fails with a certificate error, first type `git config --global http.sslVerify false` and try again. Also check that the printer's date and time are right.

In the Helper Script menu:

1. **Install**: **Moonraker and Nginx** (first).
2. **Install**: **Fluidd** or **Mainsail**, to drive the K1 from a browser.
3. Leave the menu.

If Creality's Moonraker, Fluidd or Mainsail were already installed, remove them first from the Helper Script's **Remove** menu.

Check: `http://k1-address:4408` opens Fluidd (or `:4409` for Mainsail).

## 7. Install ZEBU Screen K1

Still over SSH:

```
wget --no-check-certificate -qO- https://raw.githubusercontent.com/Luigi084/ZEBU-Screen-K1/main/get.sh | sh
```

ZEBU Screen shows up at once, as a trial: a reboot brings back the previous screen.

- You like it: `zebu-screen keep`.
- The picture is upside down: `zebu-screen rotate`.
- Go back: `zebu-screen revert`.

## Troubleshooting

| Problem | Fix |
|---|---|
| "Printer is off" on screen | Moonraker does not answer: redo step 6, then `zebu-screen restart` |
| Touches land in the wrong place | Add `"touch": {"invert_x": true}` (or `invert_y`, `swap_xy`) to `config.json`, then `zebu-screen restart`: see [settings](CONFIGURATION.md) |
| Black screen | `zebu-screen log` to read the messages, `zebu-screen revert` to go back to the previous screen |
| `ssh` rejects the password | Root was lost (factory reset or update): redo step 4 |

Sources: [Helper Script wiki](https://guilouz.github.io/Creality-Helper-Script-Wiki/) (firmware install, root access, script install) and Creality's [K1 Series Annex](https://github.com/CrealityOfficial/K1_Series_Annex).
