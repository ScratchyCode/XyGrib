#!/bin/bash
# Compila XyGrib e lo installa come programma di sistema su Ubuntu (anche
# MATE), creando un pacchetto .deb. Va avviato come utente normale: la
# password viene chiesta da sudo solo per installare i pacchetti.
#
#   ./installa-ubuntu.sh            compila e installa
#   ./installa-ubuntu.sh --solo-deb compila e crea il .deb senza installarlo
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"

soloDeb=no
case "${1:-}" in
    "") ;;
    --solo-deb) soloDeb=si ;;
    *) echo "Uso: $0 [--solo-deb]" >&2; exit 2 ;;
esac

if [ "$(id -u)" -eq 0 ]; then
    echo "Avvia lo script come utente normale, senza sudo." >&2
    exit 1
fi

pacchetti=(build-essential cmake ninja-build dpkg-dev file
    qt6-base-dev qt6-tools-dev qt6-tools-dev-tools qt6-l10n-tools
    libgl-dev libproj-dev libnova-dev libopenjp2-7-dev libbz2-dev
    libaec-dev zlib1g-dev libpng-dev
    libqt6svg6 qt6-translations-l10n)
mancanti=()
for p in "${pacchetti[@]}"; do
    dpkg-query -W -f '${Status}' "$p" 2>/dev/null | grep -q "ok installed" \
        || mancanti+=("$p")
done
if [ ${#mancanti[@]} -gt 0 ]; then
    echo "== Pacchetti da installare: ${mancanti[*]}"
    sudo apt-get update
    sudo apt-get install -y "${mancanti[@]}"
fi

echo "== Compilazione (qualche minuto)"
cmake -S . -B build-deb -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DGNU_PACKAGE=ON -DCMAKE_INSTALL_PREFIX=/usr > /dev/null
cmake --build build-deb

echo "== Creazione del pacchetto"
(cd build-deb && cpack -G DEB)
deb=$(ls -t build-deb/xygrib-*.deb | head -n 1)
echo "Pacchetto: $PWD/$deb"

if [ "$soloDeb" = no ]; then
    # apt deve poter leggere il file: la cartella personale può essere chiusa.
    tmp=$(mktemp -d)
    trap 'rm -rf "$tmp"' EXIT
    cp "$deb" "$tmp/xygrib.deb"
    chmod 755 "$tmp"
    chmod 644 "$tmp/xygrib.deb"
    sudo apt-get install -y --reinstall "$tmp/xygrib.deb"
    echo "== Fatto: XyGrib è nel menu Applicazioni, oppure avvialo con: XyGrib"
fi
