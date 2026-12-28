#!/bin/bash
# Scarica, compila e installa XyGrib su Ubuntu e derivate con un solo comando:
#
#   curl -fsSL https://raw.githubusercontent.com/ScratchyCode/XyGrib/master/installa.sh | bash
#
# Per aggiornarlo si ripete lo stesso comando. Il resto lo fa installa-ubuntu.sh.
set -euo pipefail

# In una funzione: se il download di questo file si interrompe non parte niente.
principale () {
    local indirizzo="${XYGRIB_TAR:-https://codeload.github.com/ScratchyCode/XyGrib/tar.gz/refs/heads/master}"

    if ! command -v apt-get > /dev/null; then
        echo "Questo comando è per Ubuntu e derivate. Per gli altri sistemi:" >&2
        echo "https://github.com/ScratchyCode/XyGrib/blob/master/INSTALL.md" >&2
        exit 1
    fi
    if [ "$(id -u)" -eq 0 ]; then
        echo "Avvia il comando come utente normale, senza sudo." >&2
        exit 1
    fi

    cartella="$(mktemp -d)"
    trap 'rm -rf "$cartella"' EXIT
    echo "== Scarico XyGrib"
    curl -fL --retry 3 --progress-bar "$indirizzo" -o "$cartella/xygrib.tar.gz"
    mkdir "$cartella/sorgenti"
    tar -xzf "$cartella/xygrib.tar.gz" -C "$cartella/sorgenti" --strip-components=1
    # (l'ingresso è il comando curl: le domande vanno al terminale)
    bash "$cartella/sorgenti/installa-ubuntu.sh" < /dev/null
}
principale
