# XyGrib

**Vento, correnti e rotta sulla stessa mappa.** Programma gratuito e open source basato sul vecchio XyGrib per
preparare la navigazione a vela con un approccio "venimo facenno".

**[Presentazione](https://scratchycode.github.io/XyGrib/)** ·
**[Guida](https://scratchycode.github.io/XyGrib/guida.html)** ·
**[Segnala un problema](https://github.com/ScratchyCode/XyGrib/issues/new/choose)**

![Rotta da Ostia alle Bocche di Bonifacio con pioggia, isobare e vento previsti](docs/immagini/rotta-tirreno.jpg)

*Da Ostia alle Bocche di Bonifacio: verde a vela, rosso con il vento in prua o in poppa piena, viola a
motore. La mappa mostra pioggia, isobare e vento all'ora della partenza, con un fronte in arrivo da
nord-ovest. Il pannello dice il vento che la barca incontra ora per ora.*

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
- Avvisa se la rotta tocca terra.
- Tiene conto delle correnti marine e mostra fondali, isobate e segnalamenti.
- Funziona senza rete con quello che hai già scaricato.

## Cosa non fa

- Non sostituisce le carte nautiche ufficiali, i bollettini, gli avvisi ai naviganti e gli strumenti
  di bordo.
- I fondali sono indicativi. La rotta è una linea tra due punti: il programma avvisa se tocca terra, ma
  non vede scogli, secche e isole piccole.
- La velocità viene da curve generiche per tipo di carena, non dalla polare della tua barca.

## Raccontaci com'è andata

Il confronto più utile è con una navigazione vera: che velocità stimava il programma e che velocità
hai fatto, con quale vento e quale barca. C'è un
[modulo già pronto](https://github.com/ScratchyCode/XyGrib/issues/new/choose), anche per i problemi.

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
