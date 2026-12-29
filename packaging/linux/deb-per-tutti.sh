#!/bin/bash
# Un solo pacchetto per Ubuntu 24.04 e per le versioni dopo:
#
#   deb-per-tutti.sh pacchetto-di-24.04.deb nuovo.deb
#
# Le librerie di Qt sono le stesse, ma dalla 26.04 quasi tutte hanno perso il
# "t64" in fondo al nome: qui le dipendenze accettano tutti e due i nomi.
set -euo pipefail

cartella="$(mktemp -d)"
trap 'rm -rf "$cartella"' EXIT
dpkg-deb -R "$1" "$cartella/deb"
sed -i -E '/^Depends:/ s/\b(libqt6[a-z0-9]*6)t64( \([^)]*\))?/\1t64\2 | \1\2/g' "$cartella/deb/DEBIAN/control"
dpkg-deb --root-owner-group -b "$cartella/deb" "$2"
grep '^Depends:' "$cartella/deb/DEBIAN/control"
grep -q 'libqt6gui6t64[^,]* | libqt6gui6 ' "$cartella/deb/DEBIAN/control" \
    || { echo "Le dipendenze di Qt non hanno i nomi attesi" >&2; exit 1; }
