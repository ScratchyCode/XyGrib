# XyGrib

**Vento, correnti e rotta sulla stessa mappa.** Programma gratuito e open source basato sul vecchio XyGrib per
preparare la navigazione a vela con un approccio "venimo facenno".

**Versione 1.8.0 del 29 dicembre 2026** ([novità](MODIFICHE.md)). Rispetto agli altri XyGrib aggiunge la rotta
proiettata sul vento previsto, le correnti marine, i fondali, l'avviso se la rotta tocca terra, il logbook e la
guida in italiano.

**[Presentazione](https://scratchycode.github.io/XyGrib/)** ·
**[Guida](https://scratchycode.github.io/XyGrib/guida.html)** ·
**[Segnala un problema](https://github.com/ScratchyCode/XyGrib/issues/new/choose)**

![Rotta da Ostia alle Bocche di Bonifacio con pioggia, isobare e vento previsti](docs/immagini/rotta-tirreno.jpg)

*Da Ostia alle Bocche di Bonifacio: verde a vela, arancione dove si va a bordi, rosso con il vento in prua o in
poppa piena, viola a motore. La mappa mostra pioggia, isobare e vento all'ora della partenza, con un fronte in
arrivo da nord-ovest. Il pannello dice il vento che la barca incontra ora per ora.*

## Scaricarlo

**Windows 10 e 11:** scarica
[XyGrib-Windows.exe](https://github.com/ScratchyCode/XyGrib/releases/latest/download/XyGrib-Windows.exe)
e aprilo con un doppio clic. Non si installa nulla. Il file non ha una firma digitale: se compare
"PC protetto da Windows", premi "Ulteriori informazioni" e poi "Esegui comunque".

**Ubuntu 24.04 o più recente:** apri il terminale e incolla questo comando, che scarica e installa
l'ultima versione pubblicata. Lo stesso comando serve per aggiornare.

```
curl -fsSL https://raw.githubusercontent.com/ScratchyCode/XyGrib/master/installa.sh | bash
```

Chi preferisce può scaricare il pacchetto
[XyGrib-Ubuntu.deb](https://github.com/ScratchyCode/XyGrib/releases/latest/download/XyGrib-Ubuntu.deb).

**Altri sistemi:** si compila seguendo [INSTALL.md](INSTALL.md).

**Impronte SHA-256:** i file non sono firmati. Per controllare che il tuo sia identico a quello pubblicato,
confronta la sua impronta con quella nella
[pagina della versione](https://github.com/ScratchyCode/XyGrib/releases/latest). La
[presentazione](https://scratchycode.github.io/XyGrib/#impronte) spiega come si fa.

## I primi cinque minuti

1. Apri "Mare", "Proiezione rotta", scegli "Da A a B" e indica partenza e destinazione con un clic
   sulla mappa.
2. Premi "Scarica il vento per questa rotta...": area, modello e giorni sono già scelti.
3. Inserisci lunghezza e carena, poi scegli "Solo vela" oppure "Vela e motore".
4. Passa il mouse sulla rotta per leggere vento e andatura ora per ora.

La [guida](https://scratchycode.github.io/XyGrib/guida.html) spiega quale modello scegliere, come
leggere i colori della rotta e come tarare la stima sulla propria barca.

## Cosa fa

- Scarica le previsioni direttamente dai servizi meteo: ICON-EU, ICON-2I per l'Italia, ECMWF, GFS e
  i modelli delle onde. Arome e Arpege con una chiave gratuita di Météo-France.
- Proietta la rotta sul vento previsto: orari, andature, velocità stimata, ore di motore o di bonaccia.
- Lascia spostare la rotta sulla mappa per girare attorno al maltempo, con il confronto con quella diretta e i
  tuoi limiti di vento e onda.
- Avvisa se la rotta tocca terra e, a parte, se passa sulle secche: meno di 5 metri d'acqua.
- Tiene conto delle correnti marine e mostra fondali, isobate e segnalamenti.
- Tiene un logbook: dai punti nave ricava lo spostamento reale, lo confronta con la corrente prevista e dice che
  prora tenere per arrivare.
- Funziona senza rete con quello che hai già scaricato.

## Cosa non fa

- Non sostituisce le carte nautiche ufficiali, i bollettini, gli avvisi ai naviganti e gli strumenti
  di bordo.
- I fondali sono indicativi: hanno un valore ogni 115 metri, e uno scoglio isolato può mancare. La rotta è
  una linea tra due punti: gli avvisi della terra e delle secche non valgono dove si va a bordi.
- La velocità viene da curve generiche per tipo di carena, non dalla polare della tua barca. Di bolina con
  vento fresco è ridotta per scarroccio, onde e virate, ma con una media: le onde previste servono per i limiti, non per la
  velocità.

## Usarlo bene

È uno strumento teorico: conta l'esperienza in mare. La stima va rifatta spesso, con ogni previsione nuova e
partendo da dove sei, e va confrontata con quello che la barca fa davvero.

Il confronto più utile è con una navigazione vera: che velocità stimava il programma e che velocità
hai fatto, con quale vento e quale barca. C'è un
[modulo già pronto](https://github.com/ScratchyCode/XyGrib/issues/new/choose), anche per i problemi.

## Prossimi aggiornamenti

In ordine di importanza, senza una data:

1. **Bolina con vento forte.** Dalla 1.6.0 la stima cala sopra i 10 nodi di vento, a vela e a motore. Prima
   una barca da crociera guadagnava controvento la stessa velocità con 16 e con 25 nodi, e l'arrivo era troppo
   ottimista. I valori sono una media ragionata: servono navigazioni vere per correggerli.
2. **Onde previste.** Usare quelle del modello anche per la velocità, quando il file le ha, al posto della media.
3. **Polare della tua barca.** Leggerla da un file, al posto delle curve generiche.

## Per chi vuole metterci le mani

- [INSTALL.md](INSTALL.md) e [COMPILA-UBUNTU.md](COMPILA-UBUNTU.md): compilare il programma.
- [SVILUPPO.md](SVILUPPO.md): com'è fatto il codice (in inglese).
- [DIRECT_DOWNLOAD.md](DIRECT_DOWNLOAD.md): modelli, server e scaricamento (in inglese).
- [MODIFICHE.md](MODIFICHE.md): le novità di questa versione. [CHANGELOG.md](CHANGELOG.md): la storia.

## Origine e licenza

Licenza GNU GPL v3, senza alcuna garanzia. Deriva da [XyGrib di tizbac](https://github.com/tizbac/XyGrib),
da [XyGrib di OpenGribs](https://github.com/opengribs/XyGrib) e da zyGrib 8.0.1 di Jacques Zaninetti.

*In English: a free weather GRIB viewer for sailors, with direct downloads from the weather services,
sea currents, depths and a route projection over the forecast wind. Available in 14 languages.*
