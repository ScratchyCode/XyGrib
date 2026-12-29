# Installare XyGrib su Ubuntu (anche MATE)

Serve Ubuntu 24.04 o più recente. Provato su 24.04 e 26.04 (64 bit).

## Con un solo comando

Apri il terminale e scrivi:

```
curl -fsSL https://raw.githubusercontent.com/ScratchyCode/XyGrib/master/installa.sh | bash
```

Scarica il pacchetto `XyGrib-Ubuntu.deb` dell'ultima versione pubblicata e lo installa. Se
su questo computer il pacchetto non va bene, scarica i sorgenti della stessa versione e li
compila. Lo stesso comando la aggiorna.

Per compilarla comunque sul proprio computer:

```
curl -fsSL https://raw.githubusercontent.com/ScratchyCode/XyGrib/master/installa.sh | bash -s -- --compila
```

## Dallo ZIP

Estrai lo ZIP, apri un terminale nella cartella `XyGrib-master` e scrivi:

```
bash installa-ubuntu.sh
```

Lo script installa i pacchetti necessari, compila, crea un pacchetto `.deb` e
lo installa. Chiede la password solo per installare. Alla fine XyGrib è nel
menu Applicazioni e si avvia anche dal terminale con `XyGrib`.

Con `bash installa-ubuntu.sh --solo-deb` il pacchetto viene creato ma non
installato: lo trovi in `build-deb/`.

## Passo per passo

```
sudo apt install build-essential cmake ninja-build dpkg-dev file \
    qt6-base-dev qt6-tools-dev qt6-tools-dev-tools qt6-l10n-tools \
    libgl-dev libproj-dev libnova-dev libopenjp2-7-dev libbz2-dev \
    libaec-dev zlib1g-dev libpng-dev libqt6svg6 qt6-translations-l10n

cmake -S . -B build-deb -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DGNU_PACKAGE=ON -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build-deb
(cd build-deb && cpack -G DEB)
sudo apt install ./build-deb/xygrib-1.9.0-Linux.deb
```

## Rimuovere XyGrib

```
sudo apt remove xygrib
```

Restano le tue impostazioni (`~/.config/xygrib.ini`) e le mappe ad alta
risoluzione, se le hai scaricate (`~/.local/share/xygrib`).

## Test automatici (facoltativi)

```
sudo apt install xvfb
cmake -S . -B build-test -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build-test
cd build-test && xvfb-run -s "-screen 0 1600x1000x24" ctest --output-on-failure
```
