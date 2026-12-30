# Novità di ogni versione

Rispetto a tizbac/XyGrib b572320. In inglese, e con più dettagli: [CHANGELOG.md](CHANGELOG.md).

## Versione 1.9.3
- **Menu «Ensemble», «Confronto tra modelli»**: ECMWF, GFS e ICON-EU in un punto, una linea per modello più la media, per
  pressione, temperatura a 850 hPa, geopotenziale a 500 hPa e precipitazioni.
- **«Matrice di dispersione»**: la mappa di dove i modelli sono diversi, quale si stacca, quanto e da quando.
- **File GRIB grandi**: un file di 7 GB si apre in pochi secondi, con tutto il dettaglio e al massimo 1 GB di mappe in memoria.
- Se il file aperto viene spostato, cambiato o è rovinato, un avviso lo dice.

## Versione 1.9.2
- **«Proiezione rotta» ora si chiama «Routing meteo»**. Il percorso lo scegli sempre tu.
- Con poco vento e corrente forte la barca risultava ferma anche quando poteva avanzare.
- La mappa non resta nera se si accende OpenGL dal menu (correzione di tizbac).
- README: una parte per chi fa meteorologia, e quali modelli e traduzioni sono ancora da provare o completare.

## Versione 1.9.1
- **Unità da vela già pronte** al primo avvio: vento e corrente in nodi, distanze in miglia nautiche, coordinate in gradi
  e minuti con i decimali, altezze geopotenziali in decametri. Chi ha già scelto le sue le ritrova.
- Al primo avvio sulla scala dei colori mancava l'unità del vento, e la finestra «Unità» ne indicava un'altra.
- L'altezza geopotenziale in decametri era scritta con «m»: ora con «dam».
- In alcune lingue le coordinate in gradi e minuti comparivano in gradi decimali.
- Guida molto più corta, README e novità senza ripetizioni.

## Versione 1.9.0
- **Dati ogni 3 ore**: in un file con passi diversi, per esempio vento ogni 3 ore e corrente ogni ora, il programma copiava
  il vento dell'orario dopo. Ora lo calcola, anche per la mappa e la tabella meteo.
- **«File leggero, per il mare aperto...»**: vento e pressione ogni 3 ore, meno di 1 MB per una settimana di traversata.
- **Tema chiaro** all'avvio, e «Dimensione del testo» in «Opzioni».
- Riquadro sotto il mouse, risultato della rotta e logbook con lo stesso schema, senza ripetizioni.

## Versione 1.8.1
- In «Proiezione rotta» il tipo di rotta viene subito dopo i dati della barca. La destinazione si sceglie con un clic solo.
- I pannelli aperti e la finestra tornano com'erano.
- Mappa più veloce, e i file meteo rovinati non chiudono più il programma.

## Versione 1.8.0
- **Waypoint da spostare sulla mappa** per girare attorno a una burrasca, con il meteo di quando ci arrivi.
- **Limiti** di vento e di onda, e una tabella che confronta la rotta con quella diretta.
- «Scarica il vento per questa rotta» prende anche le onde.

## Versione 1.7
- **Logbook** (menu «Mare», Ctrl+L): dai punti nave ricava lo spostamento reale, lo confronta con la corrente prevista e dice
  che prora tenere.
- 1.7.1: la mappa non si allontana più da sola.

## Versione 1.6
- **Pericolo secche**: un avviso dove la rotta passa su meno di 5 metri d'acqua. Isobate di 5, 10, 20 e 30 metri, e fondali di
  GEBCO 2026 dove EMODnet non arriva.
- **Bolina con vento forte**: la stima era troppo ottimista, a vela e a motore.
- Dove mancano più di 6 ore di previsione il vento non viene inventato: la linea è grigia.

## Versione 1.5
- **La rotta tocca terra**: un avviso, con il punto dove comincia.
- Colori della linea secondo l'andatura. Angolo e velocità dal vento rispetto all'acqua.
- VMG, rotta vera e prora vera passando il mouse sulla rotta.
- Pacchetto `XyGrib-Ubuntu.deb`.

## Versione 1.4
- **Windows** in un solo file, **Ubuntu** con un solo comando.
- **Proiezione rotta**: a vela, a vela e motore o a velocità costante, con quattro tipi di carena e la resa da regolare.
- **Correnti marine** da aggiungere a qualsiasi modello.
- **Fondali e segnalamenti** sotto il meteo.
- **«Disponibilità»**: quali corse sono pronte, e quando arriva la prossima.
- **Ritaglio** sull'area scelta, per i server che mandano sempre tutto.
- Dati nuovi di ICON-EU e ICON-2I: nubi, tipo di tempo, neve, fulmini, radiazione.
- ICON alla sua vera risoluzione. Download e apertura dei file grandi senza finire la memoria.
- Icone e colori nuovi, guida e traduzione in italiano.
