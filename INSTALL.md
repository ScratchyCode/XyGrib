# XyGrib - CMake build system

This includes instructions to download sources and build XyGrib yourself.

- Windows: `XyGrib-Windows.exe`, one file that needs no installation, from
  https://github.com/ScratchyCode/XyGrib/releases
- Ubuntu 24.04 or later, one command that installs the .deb of the latest release (or builds
  its source where the package does not fit):
  `curl -fsSL https://raw.githubusercontent.com/ScratchyCode/XyGrib/master/installa.sh | bash`

## Prerequisites

### macOS

- Install [Homebrew](https://brew.sh)
- Install the required packages: `brew tap indilib/indi; brew install git cmake libnova openjpeg libpng qt proj`

### Linux

XyGrib requires Qt 6.2 or newer (Qt 6.5+ recommended) and a C++17 compiler.

- Install the required libraries
  - Arch Linux / Manjaro: `sudo pacman -S --needed base-devel git cmake qt6-base qt6-tools libpng openjpeg2 libnova proj zlib bzip2 libaec`
  - Ubuntu (recent editions): `sudo apt-get install build-essential git cmake qt6-base-dev qt6-tools-dev qt6-tools-dev-tools libpng-dev libopenjp2-7-dev libnova-dev libproj-dev zlib1g-dev libbz2-dev libaec-dev libqt6svg6`
    - To install XyGrib as a system program (a .deb package) in one step: `./installa-ubuntu.sh` (see COMPILA-UBUNTU.md, in Italian)
  - Fedora:
     - Build: `sudo dnf install gcc-c++ cmake make qt6-qtbase-devel qt6-qttools-devel libpng-devel openjpeg2-devel libnova-devel proj-devel zlib-devel bzip2-devel libaec-devel`
    - Run: `libnova openjpeg2 qt6-qtbase proj libaec`
  - openSUSE Tumbleweed: `sudo zypper install gcc-c++ git cmake qt6-base-devel qt6-tools-devel libpng-devel openjpeg2-devel libnova-devel libproj-devel zlib-devel libbz2-devel libaec-devel`
  - NIXOS: [`nixpkgs` contains a package for XyGrib](https://github.com/NixOS/nixpkgs/tree/master/pkgs/applications/misc/xygrib)
    - To get a a build environment containing all prerequisites run `nix-shell -p xygrib`
    - If you simply want to install it, use `nix-env -i xygrib`

## Build and package
### Options

XyGrib has three CMake options
- GNU_PACKAGE (DEFAULT: OFF)
```
Files will be installed in GNU standard installation directories such as prefix/bin and prefix/share.
Packagers are recommended to test this option.
```
- GEN_TRANSLATIONS (DEFAULT: ON)
```
Create targets to generate translation files.
Turning this off removes the need for qt6-linguist tools (lupdate/lrelease) during build.
```
- BUILD_TESTING (DEFAULT: OFF)
```
Build the automated tests. Run them from the build directory with
xvfb-run -s "-screen 0 1600x1000x24" ctest --output-on-failure
```

### macOS

- Get the source
```
git clone https://github.com/ScratchyCode/XyGrib.git
```
- Build

To build, you'll need to tell CMake where Qt is located. This will be something like ```/usr/local/Cellar/qt/6.8.0``` The exact version number may differ, check the version you have installed.
```
cd XyGrib
mkdir build
cd build
QT6_DIR="/usr/local/Cellar/qt/6.8.0"
cmake .. -DCMAKE_PREFIX_PATH=$QT6_DIR/
make
```

### Linux

- Get the source
```
git clone https://github.com/ScratchyCode/XyGrib.git
```
- Build
```
cd XyGrib
mkdir build
cd build
cmake ..
make
```
- Install
```
cmake -DCMAKE_INSTALL_PREFIX=/wherever ..
sudo make install
```
- Package for Ubuntu (a .deb): `./installa-ubuntu.sh --solo-deb`

### Windows

With [MSYS2](https://www.msys2.org), in its UCRT64 terminal:
```
pacman -S --needed git mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,qt6-base,qt6-tools,qt6-svg,qt6-translations,libnova,proj,openjpeg2,libpng,zlib,bzip2,libaec}
git clone https://github.com/ScratchyCode/XyGrib.git
cd XyGrib
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$MSYSTEM_PREFIX"
cmake --build build
```
The single .exe is made by `.github/workflows/release.yml`.

## If the configuration fails

**Configure fails with `Unknown CMake command "qt_create_translation"`.**
`Qt6LinguistToolsConfig.cmake` is missing. It ships in `qt6-tools-dev`, which is a
*different package* from `qt6-tools-dev-tools`. The `-tools` package provides the
`lrelease` / `lupdate` binaries; the non-`-tools` one provides the CMake config. Both
are needed:

```
sudo apt-get install -y qt6-tools-dev qt6-tools-dev-tools
```

On Arch Linux / Manjaro both are provided by `qt6-tools`. Alternatively, configure
with `-DGEN_TRANSLATIONS=OFF` to skip translations entirely.

**Configure fails with a missing `libaec` / `szlib.h`.**
Install the development package (`libaec-dev` on Debian/Ubuntu, `libaec` on Arch).
DWD ICON files cannot be decoded without it.
