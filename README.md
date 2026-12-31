# XyGrib

**Vento, correnti e rotta sulla stessa mappa.** Programma gratuito e open source basato sul vecchio XyGrib: nasce per la
meteorologia e aiuta a preparare la navigazione a vela, con un approccio "venimo facenno".

**Versione 1.9.4 del 31 dicembre 2026** ([novità](MODIFICHE.md)). Rispetto agli altri XyGrib aggiunge il routing
meteo, il confronto tra modelli, le correnti marine, i fondali, l'avviso se la rotta tocca terra, il logbook e la
guida in italiano. Livelli in quota, sondaggi e confronto dei modelli sono nella parte
[per chi fa meteorologia](#per-chi-fa-meteorologia).

**[Presentazione](https://scratchycode.github.io/XyGrib/)** ·
**[Guida](https://scratchycode.github.io/XyGrib/guida.html)** ·
**[Segnala un problema](https://github.com/ScratchyCode/XyGrib/issues/new/choose)**

![Rotta da Ostia alle Bocche di Bonifacio con pioggia, isobare e vento previsti](docs/immagini/rotta-tirreno.jpg)

*Da Ostia alle Bocche di Bonifacio: verde a vela, arancione dove si va a bordi, rosso con il vento in prua o in
poppa piena, viola a motore. Un fronte arriva da nord-ovest.*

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

Per controllare i file scaricati ci sono le
[impronte SHA-256](https://scratchycode.github.io/XyGrib/#impronte).

## Cosa fa

- Scarica le previsioni direttamente dai servizi meteo: ICON-EU, ICON-2I per l'Italia, ECMWF, GFS e
  i modelli delle onde. Arome e Arpege chiedono una chiave gratuita di Météo-France, e non sono ancora stati provati
  con una chiave vera.
- **Routing meteo**: la tua rotta sul vento previsto, con orari, andature, velocità, ore di motore o di bonaccia. Il
  percorso lo scegli tu: il programma non cerca il migliore.
- Lascia spostare la rotta sulla mappa per girare attorno al maltempo.
- **Confronta ECMWF, GFS e ICON-EU**: un grafico in un punto, o una mappa di dove dicono cose diverse.
- Avvisa se la rotta tocca terra o passa sulle secche.
- Tiene conto delle correnti marine e mostra fondali, isobate e segnalamenti.
- Tiene un logbook: dai punti nave ricava lo spostamento reale e la prora da tenere.
- Funziona senza rete con quello che hai già scaricato.

La [guida](https://scratchycode.github.io/XyGrib/guida.html) spiega come si usa, passo per passo.

## Per chi fa meteorologia

I dati pubblici arrivano dai server dei centri meteo, **senza abbonamento e senza intermediari**. La guida dice
[come si usano](https://scratchycode.github.io/XyGrib/guida.html#meteorologia).

- **Modelli:** ICON globale, ICON-EU, ICON-D2, ICON-2I, ECMWF e GFS. «Disponibilità» dice quali corse sono complete.
- **In quota:** vento, temperatura, umidità e geopotenziale sui livelli di pressione, theta-e e diagramma SkewT-LogP in
  ogni punto.
- **Temporali:** CAPE e CIN; con ICON-2I anche shear, elicità, supercelle e fulmini.
- **Confronto tra modelli:** pressione, temperatura a 850 hPa, geopotenziale a 500 hPa e precipitazioni di ECMWF, GFS e
  ICON-EU nello stesso grafico, dalla stessa corsa.
- **Matrice di dispersione:** la mappa di quanto i modelli sono diversi, divisa per la variabilità naturale della stagione
  (ERA5 1991-2020), le distanze tra i modelli e il chi² nel tempo.
- **File tuoi:** apre anche i GRIB 1 e 2 scaricati altrove. Anche quelli di molti GB, senza perdere dettaglio: le mappe
  si leggono dal file quando servono.

I limiti sono quelli dei dati pubblici e del programma: scarica le grandezze più usate e non tutte, ECMWF è a 0,25°, e la griglia
di un file compresso (.gz, .bz2) molto grande si allarga per stare in memoria.

## Prima di fidarti

XyGrib è uno strumento teorico: conta l'esperienza in mare. Non sostituisce le carte nautiche ufficiali, i bollettini,
gli avvisi ai naviganti e gli strumenti di bordo. Leggi [cosa non fa](https://scratchycode.github.io/XyGrib/#limiti).

Il confronto con una navigazione vera è l'aiuto più utile: c'è un
[modulo già pronto](https://github.com/ScratchyCode/XyGrib/issues/new/choose), anche per i problemi. Cosa cambierà è nei
[prossimi aggiornamenti](https://scratchycode.github.io/XyGrib/#prossimi).

## Per chi vuole metterci le mani

- [INSTALL.md](INSTALL.md) e [COMPILA-UBUNTU.md](COMPILA-UBUNTU.md): compilare il programma.
- [SVILUPPO.md](SVILUPPO.md): com'è fatto il codice (in inglese).
- [DIRECT_DOWNLOAD.md](DIRECT_DOWNLOAD.md): modelli, server e scaricamento (in inglese).
- [MODIFICHE.md](MODIFICHE.md): le novità di ogni versione. [CHANGELOG.md](CHANGELOG.md): con più dettagli, in inglese.

## Origine e licenza

Licenza GNU GPL v3, senza alcuna garanzia. Questa versione è sviluppata da Pietro Squilla e deriva da
[XyGrib di tizbac](https://github.com/tizbac/XyGrib), da [XyGrib di OpenGribs](https://github.com/opengribs/XyGrib) e
da zyGrib 8.0.1 di Jacques Zaninetti.

*In English: a free weather GRIB viewer, made for meteorology and useful for sailing, with direct downloads from the
weather services, model comparison, sea currents, depths and weather routing along the route you choose. The new parts are in Italian and English; the
rest is translated, more or less completely, into 12 more languages.*
