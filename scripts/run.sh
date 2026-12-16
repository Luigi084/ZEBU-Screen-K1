#!/bin/sh
# ZEBU Screen K1 : garde l'écran en marche (lancé par /etc/init.d/S99zebu-screen).
# Si une version tout juste mise à jour s'arrête dans ses 30 premières secondes, la précédente est remise.
DIR=/usr/data/zebu-screen
STATE=/usr/data/zebu-screen-state
LOG=/usr/data/printer_data/logs/zebu-screen.log
mkdir -p "$STATE" "$(dirname "$LOG")"
echo $$ > /var/run/zebu-screen-run.pid
fails=0
while :; do
    # journal limité à 1 Mo
    if [ -f "$LOG" ] && [ "$(wc -c < "$LOG")" -gt 1000000 ]; then mv -f "$LOG" "$LOG.1"; fi
    start=$(date +%s)
    "$DIR/zebu-screen" >> "$LOG" 2>&1
    took=$(( $(date +%s) - start ))
    if [ -f "$STATE/maj-en-cours" ] && [ "$took" -lt 30 ] && [ -d "$DIR.precedente" ]; then
        cat "$DIR/VERSION" > "$STATE/maj-refusee" 2>/dev/null
        rm -rf "$DIR.refusee"
        mv "$DIR" "$DIR.refusee" && mv "$DIR.precedente" "$DIR"
        rm -f "$STATE/maj-en-cours"
        sync
        echo "$(date) : la nouvelle version ne démarre pas, la précédente est remise" >> "$LOG"
    fi
    if [ "$took" -lt 10 ]; then fails=$((fails + 1)); else fails=0; fi
    # plantages répétés : on attend un peu pour ne pas occuper le processeur
    if [ "$fails" -ge 5 ]; then sleep 30; else sleep 1; fi
done
