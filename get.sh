#!/bin/sh
# ZEBU Screen K1 : téléchargement de la dernière version, puis installation.
#   wget --no-check-certificate -qO- https://raw.githubusercontent.com/Luigi084/ZEBU-Screen-K1/main/get.sh | sh
BASE=https://github.com/Luigi084/ZEBU-Screen-K1/releases/latest/download
T=/usr/data/zebu-screen-install

fetch() {
    for c in /opt/bin/curl curl; do
        if command -v "$c" > /dev/null 2>&1 && "$c" -fsSL --connect-timeout 15 --max-time 300 -o "$2" "$1" 2> /dev/null; then
            return 0
        fi
    done
    wget -q -T 30 -O "$2" "$1" 2> /dev/null && return 0
    wget -q -T 30 --no-check-certificate -O "$2" "$1" 2> /dev/null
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
