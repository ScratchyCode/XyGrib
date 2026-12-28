# Building XyGrib with direct GRIB download

XyGrib used to fetch GRIB data through the OpenGribs broker
(`grbsrv.opengribs.org`). That broker lost its dataset backend in September 2026 and
has been removed from the code entirely: XyGrib now fetches straight from upstream
providers, with no broker and no server of its own in the loop.

## Quick start

```
# Debian / Ubuntu
sudo apt-get install -y cmake g++ qt6-base-dev qt6-tools-dev qt6-tools-dev-tools \
                        libproj-dev libnova-dev libopenjp2-7-dev libbz2-dev \
                        libaec-dev zlib1g-dev libpng-dev

# Arch Linux / Manjaro
sudo pacman -S --needed base-devel cmake qt6-base qt6-tools libaec \
                        proj libnova openjpeg2 bzip2 zlib libpng

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"

./build/src/XyGrib
```

That is all. The configure step needs no extra flags once the packages above are present.
`libaec` is required because DWD ICON uses CCSDS (GRIB2 data template 5.42) compression.

## How a download runs

Every request goes to the upstream provider(s) that serve the selected model. A provider
turns the request into a list of per-step URLs; XyGrib fetches them one at a time and
concatenates the GRIB2 messages into a single file. There is no broker and no toggle —
the old `XYGRIB_LOCAL_DOWNLOAD` environment variable and `downloadLocal` setting are gone.

The download dialog shows two progress bars: an **Overall** bar that counts files
(a stable denominator that only moves forward) and a **This file** bar that tracks the
bytes of the file currently in flight.

## Models

| Model | Direct download | Notes |
|---|---|---|
| GFS 0.25 / 0.50 / 1.0 | yes | NOAA NOMADS GRIB filter |
| NAM CONUS / CACBN / Pacific | no | retired by NOAA on 3 November 2026 |
| WW3 | yes | wave fields, same host |
| ICON (global) | yes | DWD open data, hourly; +180 h on 00/12Z runs, +120 h on 06/18Z runs |
| ICON-EU | yes | DWD open data, hourly to +78 h, then every 3 h to +120 h; the runs of 03/09/15/21Z end at +51 h and are used only when chosen; levels 1000 to 200 hPa and the fields of the "More data" tab |
| ICON-D2 | yes | DWD open data, 2.2 km central Europe, runs every 3 h, hourly to +48 h; no 925 hPa level |
| ICON-2I | yes | ItaliaMeteo/ARPAE open data, Italy and central Mediterranean on a regular 0.025 x 0.02 deg grid, runs 00/12Z, hourly to +72 h. One whole-domain file per parameter/level holds every forecast step (~85 MB per file), so there is no server-side crop; the steps out of the selected days and interval are dropped after the download. Pressure levels 1000/925/850/700/500/250 hPa and the fields of the "More data" tab |
| EWAM | yes | DWD open-data waves, Europe 0.05x0.1 deg, runs 00/12Z, hourly to +78 h |
| CWAM | yes | DWD open-data waves, German Bight ~900 m, runs 00/12Z, hourly to +78 h |
| ECMWF | yes | ECMWF open data 0.25 deg, runs 00/06/12/18Z; per-step files hold every public parameter (~100 MB), so fields are pulled individually via the `.index` byte-range descriptors |
| Arpege 0.25, Arpege-EU 0.1, Arome 0.025 | yes, needs a free API key | Météo-France "API Ciblée" WCS: server-side bbox crop, one GRIB2 per field/step. Register at portail-api.meteofrance.fr, subscribe to the model APIs, paste the key via the download dialog's **API keys...** button |

DWD wave files are bzip2-compressed (`.grib2.bz2`); the downloader decompresses
them in memory (libbz2) before concatenation, so saved files stay plain GRIB.

**Sea currents** can be added to any model, in the tab "Waves and Currents". They are the
surface currents of ECMWF (`sve`, `svn` of the open data, 0.25 deg, every 3 hours), for the
same hours as the other data. They are about 1.1 MB for each step, global; only the selected
area is kept in the file.

The atmospheric and the wave component of a request are resolved independently,
so e.g. GFS + EWAM (NOMADS + DWD) or ICON-D2 + WW3 (DWD + NOMADS) both work.
A combination with no provider for one part reports a clear error instead of
half-downloading.

The steps beyond the end of a run are not requested. When a run ends before the days
selected, the dialog says so.

## Which runs are available

The button **Availability** of the download dialog lists, for every model, the runs that
its server has at that moment, since when they are complete, how far they go, and when the
next one should arrive. **Use this run** takes the model and the run back to the dialog.

Nothing is downloaded for it: XyGrib asks for the headers of the last file of each run of
the last 30 hours (`HEAD`). The file is there only when the run is complete, and
`Last-Modified` tells since when. Météo-France has no such files, its list of coverages is
read instead, and it needs the API key.

The same check is made before a download with the cycle "Last", so it gets the newest
complete run and never one still arriving. Without an answer from the server the run is
chosen from the usual delay of the model:

| Model | Runs (UTC) | Last forecast hour | Complete after about |
|---|---|---|---|
| ICON | 00/06/12/18 | 180 (00/12), 120 (06/18) | 3 h 25 min |
| ICON-EU | 00/06/12/18, and 03/09/15/21 | 120, and 51 | 3 h 15 min |
| ICON-D2 | every 3 h | 48 | 1 h 10 min |
| ICON-2I | 00/12 | 72 | 1 h 50 min |
| EWAM, CWAM | 00/12 | 78 | 4 h |
| ECMWF | 00/06/12/18 | 240 (00/12), 144 (06/18) | 7 h 35 min, 6 h 30 min |
| GFS, WW3 | 00/06/12/18 | 240 used here | 4 h 35 min |

(Measured on the servers on 28 December 2026.)

## Cropping to the selected area

NOMADS and Météo-France send only the selected area. The other servers (DWD,
ItaliaMeteo, ECMWF) always send the whole domain. For their models the box "After the
download, crop to this area in a new file", under the coordinates, is available; it is
off by default.

With the box on, the whole file is downloaded and saved as usual, and is never changed.
Then a second file is written next to it, `<name>_crop.grb` (the suffix is translated),
and that one is opened. An existing file is never replaced: a number is added to the
name. Values are packed again with their original scaling, so they are exactly the same.
Native ICON fields are written on the regular grid XyGrib would draw them on (0.125,
0.0625 or 0.02 deg), so the cropped file needs no `CLAT` / `CLON` and other GRIB2
programs can read it.

## Why this works without a broker

ItaliaMeteo/ARPAE publishes ICON-2I (centre 80, generating process 62) on a regular
lat/lon grid over Italy and the central Mediterranean, so no client-side resampling is
needed. The upstream tree stores one whole-domain GRIB2 file per parameter and level
with every hourly forecast step already concatenated inside, so the provider requests
one file per selected field and deduplicates URLs; it cannot crop by area or step.
`ItaliaMeteoProvider::selectMessages()` then keeps the requested steps only.
`GribRecord` normalizes centre-80 fields for the viewer: total cloud is moved from the
surface to the whole-atmosphere level, CAPE/CIN multi-layer surface codes become
surface fields, and isobaric geopotential (FI, m²/s²) is converted to geopotential
height in metres.

NOAA NOMADS crops by bounding box, parameter **and** level server-side:
`filter_gfs_<res>.pl` for GFS and `filter_gfswave.pl` for waves. The provider builds one URL per forecast step; the results are concatenated. A
GRIB2 file is a sequence of self-contained messages, so byte concatenation yields a
valid multi-message file, the same shape the reader already handles on load.

DWD retired the regular lat/lon ICON trees. The free source is now the `v1`
native-icosahedral distribution, with one URL per parameter, level and forecast step.
The client fetches the matching `CLAT` / `CLON` coordinate fields once, decodes the
values, resamples them onto a regular lat/lon grid with a nearest-neighbour lookup, and
then feeds the existing Grib2Record pipeline. DWD's CCSDS compression is decoded by the
bundled g2clib using the system `libaec`. This happens entirely on the client; the only
network requests are the ordinary DWD per-field URLs.

ECMWF open data is the mirror image of that problem: one file per (run, step) holds
*every* public parameter (~100 MB at 0.25 deg) with no server-side cropping. Each file
has a small text `.index` companion listing every field's byte range, so the provider
resolves first (one 40 KB index per step) and then downloads only the requested fields
as HTTP byte-range requests — typically a few MB per step instead of 100. The files are
CCSDS-packed (decoded by g2clib's libaec path) and use ECMWF-local parameter codes;
`Grib2Record` maps those for centre 98 only (1-193 total precipitation in metres,
6-192/6-195 cloud cover as fractions, 1-254 snow depth, 3-0 MSL pressure) and rescales
precipitation to kg/m² and cloud cover to percent, which is what the rest of the app
expects.

## Verifying a download

The reader, not the downloader, decides whether a file is usable, so check with
XyGrib's own code. A file is good when the reader reports records, dates and a sane
zone, and the expected parameters resolve to varying values:

```
# after a direct download, inspect what the reader actually stored
./dump_codes path/to/your.grb
```

Minimum acceptance for a GFS + WW3 request: `ok=yes`, a non-zero record count, more
than one forecast date, the requested bounding box echoed back, and wind, MSL pressure
and wave fields all resolving with `min != max`. For ICON, also check that the model is
shown as `DWD-ICON` / `DWD-ICON-EU Nest` and that the coloured map covers the expected
domain.

## Troubleshooting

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

**Download reports "Upstream returned no GRIB data".**
The requested forecast cycle is not published yet. The server answers a non-200 with an
HTML body in that case, which the client detects by checking for the `GRIB` magic rather
than trusting the status code. The button **Availability** shows which cycles are complete
and when the next one is expected.

**ICON is selected but no coloured field appears.**
Check that the parameter selected in the left panel actually exists in the downloaded
set. ICON provides only the parameters requested in the download dialog; a field such as
CAPE absent from the request leaves the panel entry inactive. If the whole map is black,
the saved projection is corrupt; current builds sanitise an out-of-range centre
latitude on startup.
