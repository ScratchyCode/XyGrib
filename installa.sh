#!/bin/bash
# Installa su Ubuntu e derivate l'ultima versione pubblicata di XyGrib, con un
# solo comando:
#
#   curl -fsSL https://raw.githubusercontent.com/ScratchyCode/XyGrib/master/installa.sh | bash
#
# Usa il pacchetto .deb della versione pubblicata. Se su questo computer non va
# bene (un altro processore, un sistema con librerie diverse) ne compila i
# sorgenti con installa-ubuntu.sh. Per aggiornarlo si ripete lo stesso comando.
# Per compilarlo comunque: ... | bash -s -- --compila
set -euo pipefail

# In una funzione: se il download di questo file si interrompe non parte niente.
principale () {
    local repo="${XYGRIB_REPO:-https://github.com/ScratchyCode/XyGrib}"
    local file=XyGrib-Ubuntu.deb
    local compila=no versione pacchetto
    case "${1:-}" in
        "") ;;
        --compila) compila=si ;;
        *) echo "Uso: installa.sh [--compila]" >&2; exit 2 ;;
    esac

    if ! command -v apt-get > /dev/null; then
        echo "Questo comando è per Ubuntu e derivate. Per gli altri sistemi:" >&2
        echo "$repo/blob/master/INSTALL.md" >&2
        exit 1
    fi
    if [ "$(id -u)" -eq 0 ]; then
        echo "Avvia il comando come utente normale, senza sudo." >&2
        exit 1
    fi

    # L'indirizzo dell'ultima versione porta a .../releases/download/v1.2.3/...
    versione="$(curl -fsS --retry 3 -o /dev/null -w '%{redirect_url}' "$repo/releases/latest/download/$file")"
    versione="${versione%/"$file"}"
    versione="${versione##*/}"
    case "$versione" in
        v[0-9]*) ;;
        *) echo "Non trovo la versione pubblicata. Riprova tra poco, oppure vedi $repo/releases" >&2
           exit 1 ;;
    esac

    cartella="$(mktemp -d)"
    trap 'rm -rf "$cartella"' EXIT
    chmod 755 "$cartella"           # apt legge il pacchetto con un altro utente
    pacchetto="$cartella/xygrib.deb"

    if [ "$compila" = no ] && [ "$(dpkg --print-architecture)" = amd64 ]; then
        echo "== Scarico XyGrib ${versione#v}"
        if curl -fL --retry 3 --progress-bar "$repo/releases/download/$versione/$file" \
                    -o "$pacchetto" && [ "$(dpkg-deb -f "$pacchetto" Package)" = xygrib ]; then
            chmod 644 "$pacchetto"
            echo "== Installo (scrivi la password del computer: mentre la scrivi non si vede)"
            sudo apt-get update
            # Prima una prova: dice se il sistema ha le librerie che servono.
            if apt-get install -s --allow-downgrades "$pacchetto" > /dev/null 2>&1; then
                sudo apt-get install -y --reinstall --allow-downgrades "$pacchetto"
                echo "== Fatto: XyGrib ${versione#v} è nel menu Applicazioni, oppure avvialo con: XyGrib"
                return
            fi
        fi
        echo "Il pacchetto pronto non va bene per questo sistema: compilo i sorgenti."
    fi

    echo "== Scarico i sorgenti di XyGrib ${versione#v}"
    curl -fL --retry 3 --progress-bar "$repo/archive/refs/tags/$versione.tar.gz" \
         -o "$cartella/xygrib.tar.gz"
    mkdir "$cartella/sorgenti"
    tar -xzf "$cartella/xygrib.tar.gz" -C "$cartella/sorgenti" --strip-components=1
    bash "$cartella/sorgenti/installa-ubuntu.sh"
}
# (l'ingresso è il comando curl: apt e gli altri programmi non devono leggerlo)
principale "$@" < /dev/null
