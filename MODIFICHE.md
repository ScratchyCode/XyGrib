# Modifiche rispetto a tizbac/XyGrib b572320

## Versione 1.9.0
Dati ogni 3 ore usati al meglio, e una grafica più ordinata:

- **Dati ogni 3 ore**: tra un orario e l'altro la rotta calcola il vento, come già faceva. Corretto però un
  errore: in un file con passi diversi, per esempio vento ogni 3 ore e corrente ogni ora, nelle ore in mezzo
  il programma copiava il vento dell'orario dopo. Ora lo calcola, anche per la mappa e la tabella meteo.
  Nella guida c'è [quanto si perde](https://scratchycode.github.io/XyGrib/guida.html#ore).
- **«File leggero, per il mare aperto...»**, nel pannello della rotta: solo vento e pressione ogni 3 ore, già
  ritagliati sulla rotta. Una settimana dalle Azzorre a Brest è meno di 1 MB.
- **Tema chiaro** all'avvio. Chi aveva già scelto un tema tiene il suo; quello scuro è in «Opzioni».
- **Dimensione del testo**, in «Opzioni»: normale, grande, molto grande.
- **Riquadro sotto il mouse** sulla rotta: titolo con l'ora, poi barca, vento, mare e percorso, sempre nello
  stesso ordine, con il nome a sinistra e il valore a destra. Tolte le ripetizioni.
- **Risultato della rotta e logbook** con lo stesso schema: prima gli avvisi, poi la rotta, il meteo
  incontrato, i colori, le note.
- Le impostazioni della rotta sono divise in gruppi più piccoli: waypoint, vela e motore, limiti, punti.
- Più aria nelle etichette sulla mappa, elenchi larghi quanto i nomi, titoli dello stesso colore ovunque.
- Tradotte in italiano le voci rimaste vuote, come le raffiche.

## Versione 1.8.1
Pannello della rotta più chiaro, e una revisione di tutto il codice:

- **Prima il tipo di rotta**: in «Proiezione rotta» la scelta tra «Da A a B» e «Prua e durata» è subito
  dopo i dati della barca. Sotto ci sono solo i campi che servono a quella scelta.
- **Destinazione dalla mappa con un clic solo**: dopo la partenza il programma accendeva già da solo il
  tasto della destinazione, ma con il tema scuro non si vedeva, e il primo clic lo spegneva. Ora il tasto
  acceso è blu e dice «Clicca sulla mappa», e il clic su un tasto già acceso dal programma non lo spegne.
  Vale anche per il logbook.
- **Si riapre com'era**: i pannelli aperti, e la finestra, tornano al loro posto. Prima non venivano mai
  ricordati.
- **Più veloce**: spostare la mappa con la rotta e il vento prende circa metà del tempo, cambiare l'ora
  della previsione meno della metà. E non scrive più sul disco a ogni movimento.
- **File meteo rovinati**: un download guasto poteva far chiudere il programma. Ora il campo rovinato si
  salta, e gli altri si leggono.
- File GRIB2 poco comuni letti male: immagini PNG con un numero di bit insolito, griglie scritte da est
  a ovest.
- Nel menu «Qualità mappa» i livelli che non hai scaricato non si possono più scegliere.
- Tolte alcune perdite di memoria.

## Versione 1.8.0
I **waypoint si spostano sulla mappa**, per girare attorno a una burrasca:

- **Trascina la linea** della rotta da A a B: lì nasce un waypoint. Si sposta ancora, si toglie con il
  tasto destro, e «Annulla» torna indietro. Orari, vento e velocità si ricalcolano mentre lo muovi.
- **Il meteo di quando ci arrivi**: la mappa va all'ora in cui la barca è al waypoint, quindi la bassa
  pressione si vede dove sarà allora, non dov'è adesso. Si può spegnere.
- **Vicino al mouse**: ora, vento e onda lì, miglia e ore in più della rotta diretta, il peggio che
  incontri lungo tutta la rotta.
- **Limiti meteo**: 30 nodi e 4 metri d'onda, da cambiare come vuoi. Dove li superi la rotta ha una
  fascia rossa.
- **Confronto**: la rotta diretta resta tratteggiata e una tabella mette le due una accanto all'altra:
  miglia, durata, vento e onda massimi, ore oltre i limiti, ore con meno di 6 nodi.
- «Scarica il vento per questa rotta» prende anche l'altezza delle onde.
- Il logbook dà la prora per il prossimo waypoint ancora davanti.

Il giro lo scegli tu: il programma non cerca da solo la rotta migliore. L'onda serve per i limiti, non
rallenta ancora la barca. I limiti guardano il vento medio previsto, non le raffiche.

## Versione 1.7.1
Corretta la mappa che ogni tanto si allontanava da sola fino a diventare minuscola:

- Succedeva con le proiezioni diverse da quella di XyGrib (Mercatore, Miller, cilindriche), di
  solito trascinando la mappa con la mano. Nel passare dallo schermo alle coordinate il programma
  lasciava due valori a caso: quasi sempre innocui, a volte no, e la scala crollava.
- Trascinare la mappa e aprire o chiudere un pannello ora non toccano più la scala, nemmeno con
  viste molto larghe o vicino ai poli e ai 180 gradi.
- La rotella non può più fare un salto se il computer unisce molti scatti in uno.
- "Tutta la mappa" e l'apertura di un file che copre il mondo inquadrano bene in ogni proiezione.

## Versione 1.7.0
Il **logbook** (menu "Mare", Ctrl+L): i punti nave annotati a bordo e quello che se ne ricava.

- **Punto nave**: posizione, ora, prora e velocità o miglia del log tenute dal punto precedente, vento
  osservato, nota. C'è la correzione per chi legge la bussola (declinazione e deviazione).
- **Spostamento reale**: dal punto stimato a quello vero, in nodi e gradi. Se il file aperto ha le
  correnti, accanto c'è quella prevista e il resto è diviso in due: di traverso (scarroccio probabile)
  e lungo la prora (log, o corrente diversa).
- **Prora da tenere** per la destinazione, con velocità sul fondo e arrivo: una con lo spostamento
  misurato e una con la corrente prevista. Se il vento non la permette a vela, lo dice.
- **Due mure**: da due tratti vicini su mure opposte separa corrente e scarroccio senza bisogno della
  previsione.
- **Diario**: ogni punto resta su disco con vento e corrente previsti in quel momento. Dà la resa
  misurata della barca tra traverso e lasco, e si salva come tabella CSV.
- Da lì si può proiettare di nuovo la rotta, dall'ultimo punto e dalla sua ora.

Con un tratto solo corrente e scarroccio non si separano con certezza, e contano gli errori di bussola,
timone e log: il pannello scrive quanto valgono 3 gradi e il 5 %. I limiti dello scarroccio "normale"
(12° di bolina stretta, 6° intorno al traverso, 3° più larghi) sono una regola pratica, non misure. I
calcoli sono stati provati con navigazioni simulate, non ancora in mare.

## Versione 1.6.1
Pericolo secche e fondali più dettagliati:

- **Pericolo secche**: se la rotta passa dove risultano meno di 5 metri d'acqua, o a meno
  di 200 metri da lì, il pannello avvisa, con le miglia e il punto dove comincia. Sulla
  mappa il tratto è magenta e nero, con un triangolo. L'avviso è separato da quello della
  terra, e vede anche isolotti che le coste della mappa non hanno.
  Dove i fondali non si conoscono il pannello lo scrive, con le miglia non controllate.
- I fondali per questo controllo si scaricano da soli lungo la rotta, anche se sulla mappa
  sono spenti: pochi secondi per qualche centinaio di miglia. Poi restano sul disco e
  l'avviso funziona anche senza rete.
- **Isobate di 5, 10, 20 e 30 metri**, ingrandendo la mappa. Prima la linea meno profonda
  era quella dei 50, perché EMODnet le pubblica solo da lì in giù. Queste le disegna il
  programma, dalle profondità della griglia di EMODnet. Ci sono in tutto il Mediterraneo e
  dove EMODnet arriva. Quella dei 5 metri è magenta, come le secche sulla rotta.
- **GEBCO 2026** al posto di un'edizione di qualche anno fa, in tutto il mondo dove EMODnet
  non arriva: Atlantico aperto, Bahamas, Pacifico, Oceano Indiano. Ha un valore ogni 15
  secondi d'arco (463 metri al massimo). La 2027 non è ancora uscita: quando GEBCO la
  pubblicherà il programma la userà da solo, senza aggiornamenti.
- **EMODnet resta dove c'è**, cioè nei mari europei, alle Canarie, nelle Piccole Antille
  e in parte di Capo Verde: ha un valore ogni 115 metri circa, quattro volte più fine di
  GEBCO 2026.
- I colori sono gli stessi: tra una fonte e l'altra lo stacco si nota appena.
- Con la mappa molto larga si vede ancora la carta di prima: a quella scala il dettaglio in
  più non si distingue.
- Se il server rifiuta un riquadro per un momento, il programma lo richiede dopo pochi
  secondi e intanto mostra la carta di prima.

I fondali restano indicativi: anche EMODnet e GEBCO avvertono di non usare i loro dati per
navigare. Ogni valore di EMODnet è la media di un quadrato di 115 metri: una secca larga si
vede, uno scoglio isolato può mancare. L'avviso non guarda il primo miglio e l'ultimo, per i
porti, e non vale dove si va a bordi. Se non c'è, la rotta va controllata lo stesso sulla
carta nautica.

## Versione 1.6.0
Nella "Proiezione rotta":

- **Bolina con vento forte**: la stima era troppo ottimista. Una barca da crociera di 11 m
  guadagnava controvento 3,6 kt sia con 16 sia con 25 nodi di vento. Ora sopra i 10 nodi
  la velocità di bolina cala per scarroccio, onde e virate: del 10 % con 16 nodi, del 25 %
  con 25. Tra 60° e 90° dal vento la riduzione si annulla, e dal traverso alla poppa non
  cambia nulla: non serve più abbassare la resa di tutta la rotta.
- **Motore controvento**: "A motore" è la velocità con mare calmo. Con il vento in prua il
  calcolo la riduce del 30 % con 25 nodi, al massimo della metà. Prima restava la stessa.
- **Arancione dove si va a bordi**: se la barca stringe più del suo angolo migliore il
  programma calcola già i bordi, ma tra 35° e quell'angolo (45° per "Crociera") la linea
  era verde come se si andasse dritti. Vale anche per le strambate in poppa. Il rosso resta
  per il vento in prua e in poppa piena.

- **Buchi nella previsione**: se sul server manca un'ora, dopo il download un avviso dice
  quanti dati mancano e tra quali orari non c'è il vento. Prima il messaggio spariva subito.
  Dove tra un orario e il successivo passano più di 6 ore la rotta non inventa più il vento:
  la linea è grigia e il pannello spiega perché.
- **Vento che gira in fretta**: tra due orari l'intensità è calcolata a parte dalla
  direzione. Prima, passando da 25 nodi da sud a 25 da ovest, a metà strada ne risultavano
  18: il vento era sottostimato proprio al passaggio di un fronte.
- **Terra e bordi**: "La rotta tocca terra" controlla la linea disegnata. Dove si va a bordi
  la barca se ne allontana, e ora il pannello dice che lì il controllo non vale.

Sull'esempio da Ostia alle Bocche di Bonifacio, con metà rotta controvento, l'arrivo a vela
passa da 28 ore e mezza a 37 e mezza. I valori sono una media ragionata del mare aperto,
non una misura: vanno corretti con le navigazioni vere. Le onde previste non sono usate.

Il resto:

- Pagina e README con versione, data e differenze dagli altri XyGrib. La pagina mostra anche
  le impronte SHA-256 dei file pubblicati, che sono scritte pure nella pagina della versione.
- Guida: "Di bolina con vento forte" e "Prossimi aggiornamenti". Immagini rifatte.

## Versione 1.5.1
Nella "Proiezione rotta":

- **VMG al posto dei consigli**: passando il mouse sulla rotta non si legge più "Orza" o
  "Poggia", che mescolavano due manovre e a volte promettevano una VMG migliore che non
  c'era. Ora c'è la VMG con il vento di quel punto e, solo se si stringe o si poggia troppo
  e si perdono almeno 0,1 kt, la migliore, con il TWA e le due prore vere che la danno.
  In quel caso una seconda riga dice se entro 6 ore il vento incontrato gira di almeno 20°;
  di bolina, da A a B, anche quali mure sono favorite. A motore, in bonaccia, senza vento
  noto o a velocità costante le due righe non ci sono. Il calcolo della rotta e dei tempi
  è lo stesso.
- **Gradi dal nord geografico**: si leggono la rotta vera (Rv), quella della linea
  disegnata, e la prora vera (Pv) per seguirla. Anche il vento che gira è scritto così,
  "da 222° a 254°". Solo il TWA parte dalla prora, e il pannello lo dice.

Pagina, guida e README hanno immagini nuove, con le precipitazioni e le isobare al posto dei
colori del vento: si vedono la terra, i fronti e un ciclone in mezzo all'Atlantico, sulla
rotta da Gran Canaria a Santa Lucia che sostituisce quella da Lisbona a Terceira.

## Versione 1.5.0
Nella "Proiezione rotta":

- **La rotta tocca terra**: se la linea passa sulla terra il pannello avvisa, con le miglia
  e il punto dove comincia, e sulla mappa il tratto è giallo e nero con un triangolo. Usa
  le coste delle mappe, precise a circa 1 km (200 m con quelle ad alta risoluzione), e
  non guarda il primo miglio dalla partenza e l'ultimo prima dell'arrivo, per i porti.
  Scogli, secche e isole piccole non ci sono: se l'avviso manca, la rotta va comunque
  controllata sulla carta nautica.
- **Colori nuovi**: verde a vela, viola a motore, rosso con il vento in prua o in poppa
  piena, grigio tratteggiato senza previsione. Il pannello ha la legenda, con le ore di
  ogni tratto. Un bordo scuro tiene la linea leggibile anche sul vento forte.
- **Vento e corrente**: angolo, velocità e consigli usano il vento rispetto all'acqua,
  quello che la barca sente, e non più quello rispetto al fondo. Conta con poco vento e
  corrente forte. Passando il mouse sulla rotta si leggono tutti e due.
- **Vento incontrato**: il pannello spiega che è quello di ogni punto all'ora in cui la
  barca ci passa, mentre la mappa mostra un momento solo.
- Le etichette dei waypoint non coprono più la linea, se c'è posto accanto.

Il resto:

- **Ubuntu**: ogni versione ha anche il pacchetto `XyGrib-Ubuntu.deb`. Il comando unico
  installa la versione pubblicata, non più l'ultima modifica della repo, e in pochi
  secondi. Compila i sorgenti solo dove il pacchetto non va bene.
- Pagina, guida e README con immagini nuove: da Ostia alle Bocche di Bonifacio e da
  Lisbona a Terceira. Quelle di prima passavano su Maiorca e su São Jorge.

## Versione 1.4.1
- **Windows**: icone nitide e pulsanti standard ("Annulla", "Salva") in italiano. Nella
  1.4.0 c'erano le vecchie icone e i pulsanti in inglese.
- **Primo avvio**: è già proposta la lingua del computer, e la finestra è abbastanza
  grande da mostrare tutta la barra, compreso il pulsante per scaricare.
- Se la finestra era su uno schermo che non c'è più, si riapre al centro.
- "Aiuto" apre la guida in italiano, nuova: `docs/guida.html`.
- README in italiano; la storia delle versioni è in `CHANGELOG.md`.
- Su GitHub, moduli pronti per raccontare una navigazione o segnalare un problema.
- Tolti i file di installazione delle versioni con Qt 5, che non funzionavano più.

## Installazione, versione 1.4.0
- **Windows**: `XyGrib-Windows.exe`, un solo file che si apre con un doppio clic. Non si
  installa e non chiede permessi di amministratore. La prima volta si prepara in
  `%LOCALAPPDATA%\XyGrib-portatile`; impostazioni e previsioni stanno altrove.
- **Ubuntu**: `installa.sh` scarica, compila e installa con un solo comando, che serve
  anche per aggiornare.
- Il controllo degli aggiornamenti guarda le versioni di ScratchyCode/XyGrib.
- "Informazioni su XyGrib" riporta la data della versione e l'indirizzo giusti.
- Pagina di presentazione in `docs/`, pubblicata con GitHub Pages.

## Velocità della barca: vela, motore, tipo di carena
Nel pannello "Proiezione rotta":

- **Propulsione**, tre scelte:
  - *Solo vela*: la velocità viene sempre dal vento previsto. Senza vento la barca si
    ferma e aspetta, e il risultato dice per quante ore resta in bonaccia.
  - *Vela e motore*: il motore si accende dove le vele darebbero meno della velocità
    scritta in "Motore sotto". Il risultato dà le ore di motore.
  - *Velocità costante*: quella scritta, qualunque sia il vento (come prima).
- Dove il file non ha vento, per esempio dopo la fine della previsione, vale la
  velocità scritta: ora il pannello lo dice.
- **Quattro carene con curve proprie**: crociera (stringe 5° meno il vento e non ha lo
  spinnaker), crociera-regata, regata, e regata leggera, che plana e supera di molto
  la velocità critica. Le curve ricalcano le polari pubblicate dall'ORC.
- **Poco vento**: sotto i 4 nodi la velocità cala in fretta e a 1 nodo è zero. Prima
  la barca andava quanto il vento anche con 1 o 2 nodi.
- **Tanto vento**: oltre i 25 nodi la barca rallenta, soprattutto controvento (vele
  ridotte). Di bolina rallenta già dai 10 nodi: vedi la versione 1.6.0. Sono correzioni
  indicative: le onde previste non sono usate.
- **Resa**: 100 % è un equipaggio da regata con la carena pulita. Parte da
  90 %; confrontandola con il proprio giornale di bordo si adatta alla barca vera.
- **Da A a B** si sceglie la linea: ortodromica (più breve) o lossodromica (prua
  costante), con l'altra tratteggiata per confronto.

Restano fuori: lo scarroccio nella prora, la deriva durante la bonaccia da A a B, e la
ricerca della rotta con il vento migliore.

## Proiezione rotta
Menu "Mare", voce "Proiezione rotta" (Ctrl+R): apre un pannello a destra della
mappa. Usa il vento del file aperto, qualunque sia il modello.

- **Dati barca**: lunghezza (LOA o LWL) e carena. La velocità critica è
  2,43 x √LWL, con LWL = 0,85 x LOA, per 0,85 (crociera), 1 (standard) o 1,1
  (regata).
- **Rotta**: "Prua e durata" (navigazione stimata, a prua costante) oppure "Da A a B"
  (partenza e arrivo fissi). I punti si scelgono con un clic sulla
  mappa o si scrivono: sono letti tutti i modi usuali (43°30.5'N, 43 30 30 N,
  43.5084, -9.25).
- **Waypoint di verifica**: un numero di tratte, oppure uno ogni tante ore o miglia. Hanno
  un'etichetta sulla mappa e una riga nella tabella del pannello.
- **Passando il mouse sulla rotta**: ora UTC e locale, miglia fatte e da fare,
  rotta e prora vere, vento, TWA con il lato, andatura, velocità e VMG stimate, corrente, e la
  VMG migliore quando si stringe o si poggia troppo.
- In grigio tratteggiato i tratti oltre la fine della previsione: lì il vento non
  viene inventato e il pannello lo dice. Gli altri colori sono spiegati sopra.
- La barca gialla è dove si troverebbe all'ora mostrata sulla mappa: si muove
  insieme al meteo.
- Ogni modifica ricalcola subito la rotta. Le scelte restano per la volta dopo.
- "Scarica il vento per questa rotta..." apre la finestra di download con area,
  modello e giorni già scelti: ICON-EU in Europa, ECMWF in Atlantico o per rotte
  oltre i cinque giorni. Le scelte del download solito non cambiano.

La velocità a vela viene da una curva semplificata, non dalla polare della barca:
serve per farsi un'idea, non per la navigazione. Il calcolo sta in
`src/SailRoute`, separato dal resto, dove una polare vera potrà prendere il suo
posto.

## Correnti marine e deriva
- Nella finestra di download, scheda "Onde e correnti", c'è "Correnti marine". Si
  possono aggiungere **a qualsiasi modello**: arrivano dal modello oceanico di
  ECMWF, per le stesse ore del vento e per la sola area selezionata.
- Con le correnti nel file, la rotta "Prua e durata" mostra dove la barca viene
  portata e quante miglia di deriva fa (tratteggiata la rotta senza corrente). Da
  A a B la prua viene corretta per restare sulla rotta.
- La griglia è di circa 25 km: buona al largo, troppo larga per gli stretti e sotto
  costa.

## Fondali, isobate e segnalamenti
- Menu "Mare", "Fondali e isobate (open)", oppure la casella nel pannello della
  rotta. Si accendono e si spengono da soli, senza toccare vento e isobare.
- Dati di EMODnet Bathymetry e, dove non arriva, di GEBCO (vedi la versione 1.6.1). Le
  isobate ci sono dove arriva EMODnet, dai 5 metri in giù.
- Sopra i colori del vento i fondali diventano un'ombra sul mare, più scura dove è
  più profondo: i colori si leggono ancora.
- "Segnalamenti marittimi (OpenSeaMap)": fari, boe e pericoli, ingrandendo la mappa.
- Quello che si è già visto resta sul disco (al massimo 300 MB) e si vede anche
  senza rete. Se la rete manca non compare nessun messaggio.
- **Dati puramente indicativi: non sostituiscono le carte nautiche ufficiali.**

## Disponibilità delle corse dei modelli
Nella finestra di download c'è il pulsante "Disponibilità". Mostra, per ogni
modello, quali corse si possono scaricare in quel momento.

- Per ogni corsa: giorno e ora, fin dove arriva la previsione, da quando è
  completa sul server. Per ogni modello anche quando dovrebbe arrivare la
  prossima, calcolato dal tempo impiegato dalle ultime.
- I dati sono chiesti ai server al momento, leggendo solo le intestazioni di
  pochi file: servono pochi secondi e quasi nessun traffico. Per i modelli di
  Météo-France serve la chiave API.
- "Usa questa corsa" riporta modello e corsa nella finestra di download.
- La stessa verifica parte da sola prima di ogni download con la corsa
  "Ultima": si scarica l'ultima corsa **completa**, e non una che il server sta
  ancora ricevendo. Il nome del file riporta giorno e ora della corsa.
- ICON-EU: si possono scegliere anche le corse intermedie delle 03, 09, 15 e 21
  UTC, che arrivano a +51 ore. "Ultima" usa solo quelle lunghe.

## Finestra di download
- **La dimensione della finestra non cambia più** quando si mettono le spunte o
  si cambia modello. Gli avvisi stanno in un riquadro di altezza fissa in fondo,
  insieme alla corsa e alla dimensione stimata. Allargando la finestra si
  allarga anche il contenuto.
- Passando a un modello che non ha un certo dato e tornando indietro, le scelte
  fatte restano. Anche giorni, intervallo e risoluzione.
- Il codice della finestra è stato riscritto: 1000 righe in meno, con una sola
  tabella che descrive i modelli.
- Tolti i modelli **NAM**: NOAA li ha spenti il 3 novembre 2026.

Difetti trovati e corretti con questa revisione:
- ECMWF, corsa "Ultima": per circa due ore e mezza veniva chiesta una corsa non
  ancora pubblicata, e il download non trovava niente. Con GFS succedeva nelle
  prime ore della notte.
- Isoterma 0 °C di GFS: si poteva scegliere ma non arrivava mai.
- WW3: onda morta (swell) e onde di vento non arrivavano mai.
- EWAM e CWAM: il periodo dell'onda morta e quello delle onde di vento erano
  scaricati ma non comparivano sulla mappa.
- ECMWF: l'altezza dei livelli in quota e l'umidità relativa a 2 m si potevano
  scegliere ma non comparivano. L'umidità è calcolata da temperatura e punto di
  rugiada, perché ECMWF non la fornisce.
- Con diversi modelli il nome del file aveva l'ora del download e non quella
  della corsa.
- I passi oltre la fine della corsa non vengono più chiesti al server.
- "Mostra i limiti dei modelli": aggiunti ICON-D2, ICON-2I e CWAM, corretto il
  rettangolo di ICON-EU.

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
- Con gli altri modelli (GFS, WW3, Arpege, Arome) la casella è spenta,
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
