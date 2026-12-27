# Modifiche rispetto a tizbac/XyGrib b572320

## Ritaglio sull'area selezionata
I server di ICON, ICON-EU, ICON-D2, ICON-2I, ECMWF, EWAM e CWAM forniscono
sempre tutto il dominio del modello: l'area scelta nella finestra di download
non aveva effetto.

- Sotto le coordinate c'è una casella nuova, "Dopo il download, ritaglia su
  quest'area in un nuovo file". È spenta all'inizio e la scelta viene ricordata.
- Il file intero si salva come prima e non viene toccato. Accanto nasce un
  secondo file con lo stesso nome e `_ritaglio` alla fine, ed è quello che si
  apre. Se il nome esiste già viene aggiunto un numero.
- I valori sono identici a quelli del file intero. I campi di ICON, ICON-EU e
  ICON-D2 sono scritti sulla griglia regolare con cui XyGrib li disegna, quindi
  il file ritagliato si legge anche con altri programmi.
- In fondo alla finestra compaiono la dimensione del download e quella del file
  ritagliato. L'avviso sulla memoria tiene conto del ritaglio.
- Con gli altri modelli (GFS, NAM, WW3, Arpege, Arome) la casella è spenta,
  perché il server manda già solo l'area scelta.

## Dati nuovi di ICON-EU e ICON-2I
Finestra di download, scheda "Altri dati". Sono spenti all'inizio, perché ogni
voce aggiunge molti megabyte; la dimensione stimata è in fondo alla finestra.

| Dato | ICON-EU | ICON-2I |
|---|---|---|
| Tipo di tempo (nebbia, pioggia, neve, temporale...) | sì | sì |
| Nubi basse, medie e alte | sì | sì |
| Base delle nubi | sì | |
| Punto di rugiada, temperatura del suolo | sì | sì |
| Temperatura minima e massima | sì | |
| Radiazione solare (diretta e diffusa insieme) | sì | sì |
| Limite delle nevicate, neve caduta | sì | sì |
| Neve tonda | | sì |
| Potenziale di fulmini | sì | sì |
| Supercelle (indice SDI, elicità), wind shear 0-6 km | | sì |
| Vapore acqueo nella colonna d'aria | sì | sì |

- Livelli in quota di 1000 e 250 hPa, per entrambi i modelli.
- ICON-EU: attivati i livelli in quota, il sondaggio (Skew-T), l'isoterma 0 °C e
  il CIN. Il DWD li pubblica, ma nella finestra erano spenti.
- ICON-2I: ogni file contiene tutte le ore fino a +72. Ora si conservano solo i
  giorni e l'intervallo scelti, così il file salvato è più piccolo e leggero.
- Dove si vedono: menu "Mappa meteo", "Altri dati"; pannello di sinistra; tabella
  meteo (le righe nuove si aggiungono con il pulsante "Opzioni").
- Non inclusi: flussi di calore e di quantità di moto, suolo in profondità,
  deflusso, campi costanti e livelli interni del modello, immagini satellitari
  simulate. XyGrib non ha un modo utile di mostrarli.

## Difetti corretti
- **Chiusura improvvisa durante il download di un modello.** I dati scaricati
  restavano tutti in memoria fino alla fine: con molti dati (fino a 4,7 GB per
  ICON-2I) la memoria finiva e il sistema chiudeva XyGrib. Ora sono scritti su
  disco man mano che arrivano.
- La stessa cosa poteva succedere aprendo il file. Per tutti i modelli su
  griglia regolare, e non solo per ICON, la griglia diventa meno fitta quando i
  dati non stanno nella memoria libera.
- **Chiusura improvvisa con la tabella meteo aperta.** Caricando un nuovo
  modello, o chiudendo il file, la finestra della tabella restava aperta e
  disegnava con dati già cancellati. Ora si chiude insieme al file. Lo stesso
  poteva succedere aprendo un file mentre si preparava un'animazione o si
  salvavano tutte le immagini.
- Apertura dei file grandi: il conteggio dei dati e il calcolo di umidità, punto
  di rugiada e theta-e sono più veloci, mostrano l'avanzamento e si possono
  annullare. Prima la finestra restava bloccata.
- La dimensione stimata di ECMWF, EWAM e CWAM era calcolata sull'area scelta,
  e risultava molto più piccola del vero: questi dati si scaricano interi.
- I campi compressi con CCSDS da 17 a 24 bit per valore erano letti male.
- Cambiando una scelta durante un download si riaccendeva il pulsante
  "Download".
- Con umidità relativa zero il punto di rugiada non era un numero valido.
- "Nuova finestra" del menu File non apriva niente.
- Un file interrotto a metà dalla caduta della connessione era preso per
  buono. Ora viene riscaricato.
- Chiudendo la finestra durante un download, alla riapertura il pulsante
  "Download" restava spento. Annullando, si riapriva il file precedente.
- Se il file non si può salvare nel posto scelto, se ne può indicare un altro
  senza perdere i dati scaricati.
- **ICON, ICON-EU e ICON-D2** erano disegnati su una griglia di 1 grado (circa
  100 km), qualunque fosse il modello. Ora hanno la loro risoluzione: 0,125,
  0,0625 e 0,02 gradi. Con poca memoria la griglia diventa meno fitta.
- ICON globale: l'isoterma 0 °C si poteva scegliere ma non veniva scaricata.
- Blocco del programma aprendo alcuni file con dati satellitari.
- Le impostazioni delle isoterme a 600 e 400 hPa cambiavano quelle a 500 hPa.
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
