# XyGrib

**Vento, correnti e rotta sulla stessa mappa.** Programma gratuito e open source basato sul vecchio XyGrib per
preparare la navigazione a vela con un approccio "venimo facenno".

**Versione 1.9.1 del 30 dicembre 2026** ([novità](MODIFICHE.md)). Rispetto agli altri XyGrib aggiunge la rotta
proiettata sul vento previsto, le correnti marine, i fondali, l'avviso se la rotta tocca terra, il logbook e la
guida in italiano.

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
  i modelli delle onde. Arome e Arpege con una chiave gratuita di Météo-France.
- Proietta la rotta sul vento previsto: orari, andature, velocità, ore di motore o di bonaccia.
- Lascia spostare la rotta sulla mappa per girare attorno al maltempo.
- Avvisa se la rotta tocca terra o passa sulle secche.
- Tiene conto delle correnti marine e mostra fondali, isobate e segnalamenti.
- Tiene un logbook: dai punti nave ricava lo spostamento reale e la prora da tenere.
- Funziona senza rete con quello che hai già scaricato.

La [guida](https://scratchycode.github.io/XyGrib/guida.html) spiega come si usa, passo per passo.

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

Licenza GNU GPL v3, senza alcuna garanzia. Deriva da [XyGrib di tizbac](https://github.com/tizbac/XyGrib),
da [XyGrib di OpenGribs](https://github.com/opengribs/XyGrib) e da zyGrib 8.0.1 di Jacques Zaninetti.

*In English: a free weather GRIB viewer for sailors, with direct downloads from the weather services,
sea currents, depths and a route projection over the forecast wind. Available in 14 languages.*
