#!/bin/sh
# ZEBU Screen K1 : installation sur une Creality K1, K1 Max ou K1C rootée (en root, en SSH).
#   sh install.sh               installe et met ZEBU Screen à l'écran (essai)
#   sh install.sh --uninstall   remet l'écran précédent et retire ZEBU Screen (vos réglages restent)
HERE=$(cd "$(dirname "$0")" && pwd)
DIR=/usr/data/zebu-screen
STATE=/usr/data/zebu-screen-state
CONFD=/usr/data/printer_data/config/zebu-screen

fr=
case "${LANG:-}$(readlink /etc/localtime 2> /dev/null)$(cat /etc/timezone 2> /dev/null)" in fr*|*Paris*) fr=1 ;; esac
m() { if [ -n "$fr" ]; then echo "$1"; else echo "$2"; fi; }
die() { m "ERREUR : $1" "ERROR: $2"; exit 1; }

[ "$(id -u)" = 0 ] || die "lancez ce script en root (ssh root@adresse-de-la-k1)." "run this script as root (ssh root@k1-address)."
[ -d /usr/data ] || die "/usr/data introuvable : ce n'est pas une K1." "/usr/data not found: this is not a K1."
case "$(uname -m)" in mips*) ;; *) die "cette machine n'est pas une K1 (processeur $(uname -m))." "this machine is not a K1 ($(uname -m) CPU)." ;; esac

if [ "$1" = "--uninstall" ]; then
    [ -x /usr/bin/zebu-screen ] && /usr/bin/zebu-screen retour
    rm -f /etc/init.d/S99zebu-screen /usr/bin/zebu-screen
    rm -rf "$DIR" "$DIR.precedente" "$DIR.refusee" "$STATE"
    sync
    m "ZEBU Screen retiré. Vos réglages restent dans $CONFD." "ZEBU Screen removed. Your settings stay in $CONFD."
    exit 0
fi

[ -x "$HERE/zebu-screen" ] || die "programme introuvable à côté de install.sh." "program not found next to install.sh."

m "== Copie du programme dans $DIR" "== Copying the program to $DIR"
if [ "$HERE" != "$DIR" ]; then
    rm -rf "$DIR.nouvelle"
    mkdir -p "$DIR.nouvelle"
    cp -a "$HERE/zebu-screen" "$HERE/VERSION" "$HERE/LICENSE" "$HERE/assets" "$HERE/themes" "$HERE/lang" "$HERE/scripts" "$DIR.nouvelle/" \
        || die "copie impossible (place libre dans /usr/data ?)." "copy failed (free space in /usr/data?)."
    cp -a "$HERE/install.sh" "$DIR.nouvelle/" 2> /dev/null
    [ -x /etc/init.d/S99zebu-screen ] && /etc/init.d/S99zebu-screen stop
    rm -rf "$DIR"
    mv "$DIR.nouvelle" "$DIR"
fi
chmod 755 "$DIR/zebu-screen" "$DIR/scripts/"*

m "== Réglages" "== Settings"
mkdir -p "$CONFD" "$STATE"
if [ ! -s "$CONFD/config.json" ]; then
    # même sens d'écran que Guppy Screen s'il était installé (3 = 270°), sinon le paysage de la K1
    rot=270
    g=/usr/data/guppyscreen/guppyconfig.json
    if [ -f "$g" ]; then
        v=$(sed -n 's/.*"display_rotate" *: *\([0-9]\).*/\1/p' "$g" | head -n 1)
        case "$v" in 0) rot=0 ;; 1) rot=90 ;; 2) rot=180 ;; 3) rot=270 ;; esac
    fi
    lang=
    [ -n "$fr" ] && lang=fr
    name=$(hostname)
    cat > "$CONFD/config.json" <<J
{
  "printers": [{"name": "$name", "host": "127.0.0.1", "port": 7125}],
  "language": "$lang",
  "theme": "gris-sombre",
  "rotation": $rot
}
J
    m "   $CONFD/config.json créé (rotation $rot°)" "   $CONFD/config.json created (rotation $rot°)"
else
    m "   réglages existants conservés" "   existing settings kept"
fi

m "== Démarrage" "== Startup"
cp -f "$DIR/scripts/S99zebu-screen" /etc/init.d/S99zebu-screen
cp -f "$DIR/scripts/zebu-screen" /usr/bin/zebu-screen
chmod 755 /etc/init.d/S99zebu-screen /usr/bin/zebu-screen
sync

if ! (curl -s -m 3 http://127.0.0.1:7125/server/info > /dev/null 2>&1 || wget -q -T 3 -O /dev/null http://127.0.0.1:7125/server/info 2> /dev/null); then
    m "ATTENTION : Moonraker ne répond pas sur le port 7125. Installez-le (Helper Script de Guilouz) : l'écran en a besoin." \
      "WARNING: Moonraker does not answer on port 7125. Install it (Guilouz's Helper Script): the screen needs it."
fi

# outil de téléchargement HTTPS pour les mises à jour (curl d'Entware ou de k1-discovery)
if c=$(sh "$DIR/scripts/zebu-fetch" --prepare 2> /dev/null); then
    m "   mises à jour : téléchargement par $c" "   updates: downloads with $c"
else
    m "ATTENTION : pas d'outil HTTPS, les mises à jour automatiques ne marcheront pas (voir zebu-screen journal)." \
      "WARNING: no HTTPS tool, automatic updates will not work (see zebu-screen log)."
fi

/usr/bin/zebu-screen essai > /dev/null
m "" ""
m "ZEBU Screen $(cat "$DIR/VERSION") est à l'écran. Tant que vous ne l'adoptez pas, un redémarrage ramène l'écran précédent." \
  "ZEBU Screen $(cat "$DIR/VERSION") is on screen. Until you adopt it, a reboot brings back the previous screen."
m "  zebu-screen garder    l'adopter au démarrage" "  zebu-screen keep      start it with the printer"
m "  zebu-screen retour    revenir à l'écran précédent" "  zebu-screen revert    go back to the previous screen"
m "  zebu-screen tourner   image à l'envers : 90° <-> 270°" "  zebu-screen rotate    upside-down picture: 90° <-> 270°"
m "  zebu-screen journal   voir les messages" "  zebu-screen log       show the messages"
