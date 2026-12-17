# ZEBU Screen K1

[English](README.md)

[ZEBU Screen](https://github.com/Luigi084/ZEBU-Screen) sur l'écran d'origine des Creality **K1, K1 Max et K1C** rootées. Même allure, mêmes thèmes, mêmes langues, réécrit en C avec LVGL pour rester fluide sur le petit processeur de la K1 (MIPS, 256 Mo de mémoire). Il parle à Moonraker et ne modifie ni Klipper, ni sa configuration.

![Captures](docs/screens-fr.png)

*Captures faites avec l'imprimante simulée de `tools/`.*

- La pièce se remplit à l'écran, couche par couche, comme de l'eau.
- Veille : un ciel étoilé qui tourne autour de l'heure.
- De vrais boutons en relief, qui s'enfoncent.
- Thèmes **Gris sombre** (par défaut) et **Gris clair**, accordés à la K1, plus les neuf de ZEBU Screen. Un thème = un fichier de quatre lignes : [créer un thème](docs/THEMES.fr.md).
- Six langues : français, anglais, allemand, espagnol, italien, portugais.
- Reprend vos macros `PREHEAT_…`, ou vos préréglages de température de Fluidd ou Mainsail.
- Chargement et déchargement du filament, buse chauffée d'abord, avec l'extrudeur animé : le bloc rougit pendant la chauffe, puis le filament avance à la vitesse réelle de l'extrudeur, lue dans Klipper.
- Thèmes à télécharger depuis l'écran : Réglages → Thème → Plus de thèmes (catalogue [ZEBU-Screen-themes](https://github.com/Luigi084/ZEBU-Screen-themes)). Sur la K1, les motifs de fond sont dessinés par l'écran ; les images de fond, elles, ne sont pas prises.
- Lumière de la K1 en haut de l'écran : éteinte, 30 %, 60 %, 100 % à chaque appui, sans rien changer à `printer.cfg`. L'ampoule dit si c'est allumé, le trait à combien. Si vous avez une macro `TOGGLE_LED`, c'est elle qui sert.
- **CFS** de Creality, s'il est branché : les quatre bobines (couleur, matière, mètres restants) sur l'accueil, pendant l'impression et dans Filament. Lecture seule par défaut : [le CFS](#le-cfs).
- Wi-Fi réglable depuis l'écran, clavier compris. Un nouveau réseau n'est enregistré qu'une fois la connexion réussie : un mauvais mot de passe ne coupe jamais la K1 du réseau.
- Fenêtres `action:prompt` des macros.
- Mises à jour automatiques, jamais pendant une impression ; si une version ne démarre pas, la précédente revient toute seule.
- Un seul programme de 1,3 Mo, sans rien à installer à côté.

## Avant de commencer

La K1 doit être **rootée**, avec **Moonraker** installé (Helper Script de Guilouz). Tout est expliqué pas à pas : [rooter sa K1, K1 Max ou K1C](docs/ROOT.fr.md).

Les K1C et K1 Max vendues en version « 2025 » n'ont plus d'accès root officiel : ZEBU Screen K1 ne peut pas s'y installer.

## Installer

En SSH sur la K1 (`ssh root@adresse-de-la-k1`) :

```
wget --no-check-certificate -qO- https://raw.githubusercontent.com/Luigi084/ZEBU-Screen-K1/main/get.sh | sh
```

L'écran bascule aussitôt. Tant que vous ne l'avez pas adopté, un redémarrage ramène l'écran précédent (Guppy Screen ou celui de Creality).

| Commande | Effet |
|---|---|
| `zebu-screen garder` | l'adopter au démarrage |
| `zebu-screen retour` | revenir à l'écran précédent |
| `zebu-screen tourner` | image à l'envers : passe de 270° à 90° (ou l'inverse) |
| `zebu-screen relancer` | redémarrer l'écran après un changement de réglages |
| `zebu-screen journal` | voir les messages |
| `zebu-screen retirer-guppy` | retirer Guppy Screen pour de bon, une fois ZEBU Screen adopté (garde ce que le Helper Script partage avec lui) |
| `sh /usr/data/zebu-screen/install.sh --uninstall` | tout retirer (vos réglages restent) |

Les réglages sont dans `printer_data/config/zebu-screen/config.json`, modifiables depuis Fluidd ou Mainsail : [réglages](docs/CONFIGURATION.fr.md). Le journal est dans `printer_data/logs/zebu-screen.log`.

## Mises à jour

Automatiques, jamais pendant une impression ni pendant que l'on se sert de l'écran. Réglages permet de passer à la demande. Chaque archive est contrôlée par son empreinte SHA-256 avant d'être mise en place. Le « curl » de Creality ne fait pas de HTTPS et GitHub refuse le wget de la K1 : les téléchargements passent par le curl d'Entware (installé tout seul s'il manque), sinon par le curl pour K1 de [k1-discovery](https://github.com/ballaswag/k1-discovery), comme Guppy Screen.

## Le CFS

![CFS](docs/cfs-fr.png)

Avec un CFS branché, la touche Filament de l'accueil montre ses quatre bobines, l'impression montre celle en cours, et la page Filament s'ouvre sur un onglet CFS : une carte par emplacement avec sa couleur, sa matière (lue dans la base de matières de Creality), sa marque et ce qu'il reste. **Lire les bobines** relance la lecture RFID (jamais pendant une impression).

Charger un emplacement ou retirer le filament depuis l'écran est **désactivé par défaut**. Pour l'activer, ajoutez `"cfs_actions": true` à `config.json`, puis `zebu-screen relancer`. Chaque action demande confirmation et reste impossible pendant une impression.

Creality ne documente pas le CFS : tout vient du travail de la communauté, en particulier [K1C-CFS-POWER-SCREEN](https://github.com/borferkic/K1C-CFS-POWER-SCREEN). Je n'ai pas de CFS : si quelque chose cloche chez vous, ouvrez une *issue* avec la sortie de `wget -qO- "http://127.0.0.1:7125/printer/objects/query?box"`.

## Pas encore là

Caméra, maillage du plateau, input shaper, calibration Z, macros avec paramètres.

## Essayer sur un PC

```
make deps && make sim
pip install websockets pillow
python3 tools/sim_moonraker.py --state printing --cfs &
./build/zebu-screen-sim --host 127.0.0.1 --size 800x480
```

Avec SDL2 installé (`libsdl2-dev` ou `SDL2-devel`), une fenêtre s'ouvre ; sinon `--shot capture.ppm` enregistre une image.

## Compiler pour la K1

Avec la chaîne de compilation de la K1 ([mips-gcc720-glibc229](https://github.com/ballaswag/k1-discovery/releases/download/1.0.0/mips-gcc720-glibc229.tar.gz)) dans le `PATH` :

```
make deps && make k1 && make dist
```

GitHub Actions fait la même chose à chaque étiquette `v*` et publie l'archive que les K1 téléchargent.

## Merci

[Guppy Screen](https://github.com/ballaswag/guppyscreen) et [k1-discovery](https://github.com/ballaswag/k1-discovery) de ballaswag ont ouvert la voie (écran, tactile, chaîne de compilation de la K1), et le [Helper Script](https://github.com/Guilouz/Creality-Helper-Script) de Guilouz rend la K1 accueillante.

## Licence

Auteur : Luigi Laplace. GPL-3.0. Bibliothèques : [LVGL](https://lvgl.io) (MIT), [cJSON](https://github.com/DaveGamble/cJSON) (MIT). Polices Barlow (OFL 1.1, crénage recopié dans une table `kern` par `tools/kern_tables.py`) et icônes Material Design, voir `assets/`.
