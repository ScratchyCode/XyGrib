# Modifiche rispetto a tizbac/XyGrib b572320

## Difetti corretti
- **OpenGL** (menu Opzioni, resta "beta" e spento all'inizio): vento senza
  colori, temperatura nera, Antartide tagliata. Il risultato ora è uguale alla
  mappa classica.
- **Proiezioni** Mercatore, Miller, cilindrica centrale ed equidistante: con le
  versioni attuali della libreria PROJ mostravano una mappa vuota.
- **File globali**: striscia vuota e isobare interrotte sul meridiano di
  Greenwich.
- **Mappe ad alta risoluzione**: ogni file scaricato è confrontato con la sua
  impronta SHA-256 prima di essere installato. Un download interrotto non viene
  più scambiato per buono e riprende dai file mancanti.
- I dati (icone, traduzioni) sono presi prima di tutto dalla copia installata, e
  non da quella di una versione precedente.
- Tolti i messaggi di prova sul terminale: uno mostrava l'indirizzo completo
  della richiesta, compresa la chiave API di Météo-France.

## Aspetto
- Nuovi colori predefiniti di mare e terra, coste e isobare più sottili
  (`src/MapStyle.h`).
- Mappa nitida sugli schermi ad alta densità.
- Le isobare e le altre isolinee si diradano quando si allarga la vista. Per
  averle sempre tutte: `adaptiveIsolines=false` in `~/.config/xygrib.ini`.
- Icone vettoriali nella barra degli strumenti e nuova icona del programma.
- Pannello di sinistra: sono nascoste le righe dei dati che mancano nel file
  (clic destro sul pannello per mostrarle).
- Al primo avvio si vede il mondo intero.
- Traduzione italiana completa.

## Compilazione
- `installa-ubuntu.sh`: compila, crea il pacchetto `.deb` e lo installa.
- `tests/`: test automatici, eseguiti anche da GitHub (`.github/workflows/ci.yml`).
