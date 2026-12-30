**Windows (10 e 11, 64 bit):** scarica `XyGrib-Windows.exe` e aprilo con un doppio clic. Non si installa nulla e non servono permessi di amministratore. Il file non è firmato: se Windows mostra «PC protetto da Windows», premi «Ulteriori informazioni» e poi «Esegui comunque», ma solo se lo hai scaricato da questa pagina.

**Ubuntu 24.04 o più recente:** apri il terminale e scrivi il comando qui sotto, che installa questo pacchetto `XyGrib-Ubuntu.deb`. Lo stesso comando serve per aggiornare.

```
curl -fsSL https://raw.githubusercontent.com/ScratchyCode/XyGrib/master/installa.sh | bash
```

Versione curata da Pietro Squilla. Le novità sono in [MODIFICHE.md](https://github.com/ScratchyCode/XyGrib/blob/master/MODIFICHE.md).

XyGrib è un aiuto per preparare la navigazione. Non sostituisce le carte nautiche ufficiali, i bollettini e gli strumenti di bordo.

**Impronte SHA-256**, per controllare che il file scaricato sia identico a quello pubblicato. Si calcolano con `certutil -hashfile XyGrib-Windows.exe SHA256` su Windows e `sha256sum XyGrib-Ubuntu.deb` su Ubuntu:
