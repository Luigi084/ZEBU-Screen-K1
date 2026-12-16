#!/bin/sh
# ZEBU Screen K1 : téléchargement de la dernière version, puis installation.
#   wget --no-check-certificate -qO- https://raw.githubusercontent.com/Luigi084/ZEBU-Screen-K1/main/get.sh | sh
#
# Le « curl » de Creality ne fait pas de HTTPS et le wget de BusyBox est refusé par github.com :
# on prend le curl d'Entware (installé au besoin), sinon le curl statique pour K1 de ballaswag (k1-discovery).
BASE=https://github.com/Luigi084/ZEBU-Screen-K1/releases/latest/download
T=/usr/data/zebu-screen-install
STATE=/usr/data/zebu-screen-state
OWN=$STATE/curl
CA=/opt/etc/ssl/certs/ca-certificates.crt

works() { [ -x "$1" ] && "$1" --version 2> /dev/null | grep -q -i 'https'; }

CURL=
for c in /opt/bin/curl "$OWN"; do works "$c" && { CURL=$c; break; }; done
if [ -z "$CURL" ] && [ -x /opt/bin/opkg ]; then
    echo "== curl (Entware)"
    /opt/bin/opkg update > /dev/null 2>&1
    /opt/bin/opkg install curl ca-bundle > /dev/null 2>&1
    works /opt/bin/curl && CURL=/opt/bin/curl
fi
if [ -z "$CURL" ]; then
    echo "== curl (k1-discovery)"
    mkdir -p "$STATE"
    wget -q --no-check-certificate -O "$OWN" https://raw.githubusercontent.com/ballaswag/k1-discovery/main/bin/curl && chmod 755 "$OWN"
    works "$OWN" && CURL=$OWN
fi
[ -n "$CURL" ] || { echo "Aucun outil de téléchargement HTTPS / no HTTPS download tool"; exit 1; }

fetch() {
    if [ -f "$CA" ]; then "$CURL" -fsSL --cacert "$CA" --connect-timeout 15 --max-time 300 -o "$2" "$1"
    else "$CURL" -fsSL --connect-timeout 15 --max-time 300 -o "$2" "$1" 2> /dev/null || "$CURL" -fsSL -k --connect-timeout 15 --max-time 300 -o "$2" "$1"
    fi
}

rm -rf "$T" && mkdir -p "$T" && cd "$T" || exit 1
echo "== ZEBU Screen K1"
fetch "$BASE/zebu-screen-k1.tar.gz" z.tar.gz || { echo "Téléchargement impossible / download failed"; exit 1; }
fetch "$BASE/zebu-screen-k1.tar.gz.sha256" z.sha256 || { echo "Téléchargement impossible / download failed"; exit 1; }
if [ "$(cut -d ' ' -f 1 < z.sha256)" != "$(sha256sum z.tar.gz | cut -d ' ' -f 1)" ]; then
    echo "Archive abîmée, recommencez / damaged archive, try again"
    exit 1
fi
tar -xzf z.tar.gz && sh zebu-screen/install.sh "$@"
code=$?
cd / && rm -rf "$T"
exit $code
