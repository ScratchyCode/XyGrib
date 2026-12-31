# Developer notes

Guidance for working on this XyGrib fork. Read this before
making changes; it captures the non-obvious structure of the codebase.

## What this is

XyGrib is a Qt6/C++17 GRIB file viewer and forecaster (a fork of zyGrib 8.0.1 /
XyGrib 1.2.7), derived from `tizbac/XyGrib`. It has two defining changes versus upstream:

1. **Qt6 + C++17.** The tree was migrated off Qt5. Do not reintroduce Qt5-only APIs.
2. **Direct download only.** The legacy OpenGribs broker (`grbsrv.opengribs.org`) is
   gone and has been **removed from the code entirely**. All GRIB data is fetched
   straight from upstream providers. There is no broker fallback and no
   `XYGRIB_LOCAL_DOWNLOAD` toggle any more.

## Remotes & branches

- `https://github.com/ScratchyCode/XyGrib`, branch `master`.

## Building

Dependencies (Debian/Ubuntu):

```
sudo apt-get install -y cmake g++ qt6-base-dev qt6-tools-dev qt6-tools-dev-tools \
    libproj-dev libnova-dev libopenjp2-7-dev libbz2-dev libaec-dev zlib1g-dev libpng-dev
```

Arch: `base-devel cmake qt6-base qt6-tools libaec proj libnova openjpeg2 bzip2 zlib libpng`.

Windows (MSYS2, UCRT64 flavor): `mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,winpthreads,qt6-base,qt6-tools,qt6-svg,qt6-translations,libnova,proj,openjpeg2,libpng,zlib,bzip2,libaec}`,
then `cmake -G Ninja -DCMAKE_PREFIX_PATH="$MSYSTEM_PREFIX"` from an MSYS2 shell.

Configure and build:

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
```

Key CMake options: `GNU_PACKAGE` (OFF; ON installs into GNU dirs + desktop/png),
`GEN_TRANSLATIONS` (ON; set OFF to skip Qt Linguist if `qt6-tools-dev` is missing),
`ENABLE_SANITIZER` (clang only).

Notes:
- Qt **>= 6.2** is required (`find_package(Qt6 6.2 COMPONENTS Widgets Core Gui Network
  PrintSupport Xml REQUIRED)`).
- **libaec is optional but load-bearing**: without it, `aecunpack.c` is dropped and DWD
  ICON files (CCSDS / GRIB2 data template 5.42) cannot be decoded. The build only
  *warns*. Always install libaec; CI should assert on it.
- AUTOMOC/AUTOUIC are **deliberately disabled**; moc/uic run via explicit
  `qt_wrap_cpp()` / `qt_wrap_ui()` driven by header/`.ui` lists. **When you add a
  QObject-derived class or a `.ui`, register it in the right `CMakeLists.txt` list**
  (`src/CMakeLists.txt` `XYGRIB_HDRS`/`XYGRIB_SRCS`, `src/GUI/CMakeLists.txt` `GUI_UI`).
- `Version.h` is generated from `cmake/Version.h.in`.

### Verify a change actually compiles

The in-repo `build/` directory may hold a stale cache from another machine. For a clean
check, configure a throwaway build dir:

```
cmake -S . -B /tmp/xygrib-build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/xygrib-build -j"$(nproc)"
```

A headless smoke test catches Qt string-based `connect()` mismatches (which do **not**
fail the compile):

```
cd /tmp/xygrib-build/src && QT_QPA_PLATFORM=offscreen timeout 8 ./XyGrib 2>&1 \
  | grep -iE "connect|signal|slot"
```

No output = connections resolved. (rc=124 is just the timeout killing the GUI.)

### Before a release

- Warnings: the build has `-Wall -Wsuggest-override` and gives none; also none with `-DCMAKE_CXX_FLAGS=-Wextra`.
- Memory: a build with `-fsanitize=address,undefined` (`-DCMAKE_CXX_FLAGS=... -DCMAKE_C_FLAGS=...`), all the tests, and
  the windows opened and closed, also with no GRIB file open.
- Static analysis: `clang-tidy -p build` with `clang-analyzer-*,bugprone-*`, and `cppcheck --library=qt`. In
  `GribPlot.cpp` cppcheck says that coordinates given by reference are not initialized: it is wrong.

## Architecture

- `src/main.cpp` — app bootstrap; resolves the data dir, loads translations, starts the
  update check.
- `src/MainWindow.*` — main window, map, projection, menus/toolbar.
- `src/DialogLoadGRIB.*` — the **download dialog**: model/parameter selectors, the two
  progress bars, and the drive of `FileLoaderGRIB`.
- `src/FileLoaderGRIB.*` — the download engine (direct-provider path only).
- `src/GribProvider.h` — the provider interface + `GribRequestParams` struct.
- `src/NoaaNomadsProvider.*`, `src/IconProvider.*` — concrete providers.
- `src/IconGrid.*` — resamples DWD ICON's unstructured icosahedral grid to regular
  lat/lon (nearest-neighbour), fed by CLAT/CLON fields.
- `src/GribCropper.*` — writes a new GRIB file with the part of another one that covers
  an area. `src/GridWindow.h` has the arithmetic on rows and columns.
- `src/GribReader.*`, `src/Grib2Record.*`, `src/GribRecord.*` — read GRIB into the
  viewer's data model. The values are in `src/GribValues.*`: see "Values on demand". `GribRecord` maps (center, model, grid) IDs to display names
  (see `DataDefines.h` `DATA_CENTER_MODEL`, `DataQString.cpp`).
- `src/SailRoute.*`, `src/RouteWeather.*`, `src/RouteLayer.*`, `src/RoutePanel.*` — the
  weather routing; `src/DepthLayer.*`, `src/TileCache.*` — the seabed. See "Weather
  routing" and "Seabed" below.
- `src/Ensemble.*`, `src/EnsembleDownload.*`, `src/EnsembleStore.*`, `src/Dispersion.*` and the
  panels — the menu "Ensemble": see "Comparison of models".
- `src/g2clib-1.6.0/` — bundled GRIB2 decoding. `aecunpack.c` and `aecpack.c` add CCSDS
  (template 5.42) via system libaec.
- `src/util/`, `src/map/`, `src/GUI/` — helpers, map/projection, generated UI dialogs.
  These are separate static libs.

### App data / resource paths

There is **no `.qrc`**; everything is loaded from disk at runtime via `Util::pathImg()`
etc., rooted at `GLOB_AppDataDir` (resolved in `src/util/Settings.cpp`
`findAppDataDir()`). This matters for packaging: an AppImage/DMG that bundles `data/`
must land it where `findAppDataDir()` looks, or set the `appDataDir` setting.

### Values on demand

A GRIB file is an archive that stays on the disk. `GribReader` reads the headers of all the messages when it opens it;
the values of a map are read when somebody asks for them, and forgotten when the maps in memory are too many.

- `GribValues` are the values of one map: fixed, or made by a function (read from the file, or calculated from other
  maps: that is how the computed data, the sums and the interpolated times work). `GribStore` keeps the ones in memory
  within a limit and forgets the least used first. The limit is 1 GB, less on a small computer: at most a quarter
  of the memory available and a sixth of all of it (`GribValues.cpp usualLimit`, `Util::memoryForData`).
- The pieces of maps kept by `keepAround` count in it too: at most a quarter of the limit, then the oldest go.
- **Threads.** There is a store for each thread, and only that thread forgets maps. `at ()` is for that thread, and for
  others only while it waits for them with `GribStore::KeepAll`. Any other thread takes the whole block with `get ()`.
  Work for several maps goes through `GribStore::inParallel`.
- Never read all the maps to know something about them: the header is enough for the grid, the times and the kind of data.
  Who asks for a few points of many maps (table of a place, route) calls `keepAround` first.
- g2clib is called by several threads: no `static` variable in it that changes.
- The file is opened again by `GribFile` for each reading, and it checks that size and date are the same. If not, the
  maps in memory stay and `MainWindow` tells it once.
- GRIB 1 and GRIB 2 work in the same way. The declared number of points is limited (`GribRecord::MAX_POINTS`,
  `G2_MAX_POINTS`) and compared with the size of the message before any memory is asked.
- Compressed files (.gz, .bz2) can not be read from the middle: they are read at once, from the beginning to the end and
  never going back, with a coarser grid when they are too big for the memory (`GribReader::readCompressedFile`).
- `tests/tst_gribondemand.cpp` compares the values with the ones read at once. A change here must not change any value.

### Map rendering (GL canvas)

- `Terrain` keeps all input/projection logic; when a GL context exists it
  delegates painting to `MapGLCanvas` (QOpenGLWidget). The scene is drawn
  from GPU-resident state: coast/border/river fill + strokes, the lon/lat
  grid, the isolines, the meteo vectors (wind/wave/current arrows and the
  covered zone) and the place names (textured quads from a label atlas) are
  **geometry in projection units** placed by four view uniforms
  (`MapGLCanvas::setGeomView`), so panning only moves uniforms: nothing is
  re-projected, re-rasterized or re-uploaded while dragging. The only raster
  layer left is the meteo colormap/label layer, and only when it is active
  (vector fields have none).
- The GL path always uses the **vector GSHHS rings**; the RANGS raster map
  (`selectQualityFor(proj, allowRangs=false)`) is only for the software
  renderer, because a raster base map has to be re-rendered per view change.
- A ring of land is **never cut**: those that touch the view (`Terrain::uploadGLGeometry`) are uploaded
  whole and the GPU clips them, because clipping a ring to the visible rect (Sutherland-Hodgman) cuts
  straight across it when it leaves and re-enters the view, which left holes
  in the land fill at high zoom. Borders and rivers are culled per segment
  (an exact test, they are not filled). The two levels of the optional maps are hundreds
  of MB: their points are freed when the detail changes, their fills when they are out of
  the view. Ring fills are tessellated once per
  cache; `EarCut` uses a uniform vertex grid for the "is any vertex inside
  this ear" test, because the plain O(n^2) scan froze the UI for seconds on
  continent-sized rings (16k points).
- GSHHS coast rings are closed, but borders and rivers are **open polylines**
  (often two points per river): closing those in the GL stroke builder drew
  every river segment twice.
- The isoline lists are handed to the GL caller by `draw_MeteoData_Gridded`
  (`skipIsolines`/`isolinesOut`); it must not delete them afterwards - it did,
  which was a use-after-free that crashed on large GRIB files once the
  allocator reused the memory.
- Mouse and window change the view only through `Projection::pan`, `zoomAround` and
  `resizeFromTopLeft`: arithmetic on centre and scale, never through longitudes and latitudes.
  Every `PJ_COORD` given to PROJ needs all its four values (`proj_coord`).
- The first projection is Mercator (`MainWindow::initProjection`). `projectionCX` and `projectionCY` are in the units of the
  projection written in `projectionId`; as long as that is missing they are degrees.
- Panning on cylindrical projections is a pure GPU operation: the textures
  sample at `uv + shift` (the shift accumulates the **negated** screen delta
  of a map point - sign error = dragging moves the map opposite to the
  cursor) and the geometry only changes its view uniforms. Beyond the margin
  the raster layers re-render, and the geometry buffer is re-uploaded only
  when the new view left the uploaded projection-space rect
  (`glGeomU0..glGeomV1`, padded by four margins per side).
- All line work is **instanced**: `src/LineGeometry.h` `LineInstance`
  (x0,y0,x1,y1,rgba,w = 24 B) per segment in projection units, drawn as one
  `glDrawArraysInstanced` with a per-instance stroke width; the old expanded
  six-vertex layout was 240 B/segment. The canvas therefore inherits
  `QOpenGLExtraFunctions`, not `QOpenGLFunctions`.
- The GSHHS rings are kept per polygon in projection units (`Terrain::glGeom`,
  built by `buildGLGeometry`) and tessellated lazily per visible polygon
  (`uploadGLGeometry`), so a pan or a same-detail zoom only moves uniforms.
  **Any new map setting that the meteo painters read has to be added to the
  geometry cache key** (`glGeomKeyMatches`), and anything that discards the
  GL context must call `invalidateGLCaches()` (already done in
  `createGLCanvas`'s `onReady` and `setUseOpenGL`).
- The meteo raster layer is optional: `draw_MeteoData_Gridded(...,
  skipVectors=true, &rasterOut)` leaves the arrows/covered zone to
  `MapDrawer::collectMeteoVectors` (GL segments) and reports whether the
  painter drew anything; when it drew nothing the canvas skips the meteo
  texture entirely (`m_hasMeteo`). The arrow shapes live in
  `GriddedPlotter::windArrowShapes` & co, shared by the painter path and the
  GL collectors, so both draw the same strokes.
- Place names and city dots are collected by `MapDrawer::collectMapLabels`
  (same placement and city-collision test as the painter) and rasterized once
  per string into `Terrain::labelAtlas`, a white-on-transparent texture the
  label quads sample (`LabelInstance`). New strings only extend the atlas.
- The coastline detail level steps up earlier than upstream
  (`GshhsReader::selectBestQuality`: 25 km until `coefremp > 50`, 5 km until
  `> 15`, then 1 km), because with only three GSHHS levels shipped the old
  thresholds made zooming look like nothing changed.
- Profiling: `XYGRIB_GL_PROFILE=1` logs per-phase timings (layer painters,
  uploads, `paintGL`, pan deltas); `XYGRIB_GL_BENCH=1` drives a fixed redraw +
  zoom in/out sequence headlessly (combine with `XYGRIB_GL_HOLD=1` to keep
  the last frame on screen for a screenshot). Numbers under llvmpipe reflect
  the CPU-side phases, not the GPU.
- Fallbacks: startup context probe + a 2.5 s watchdog that flips to the
  classic raster `paintEvent`; `QT_XYGRIB_NO_GL=1` forces raster. The Options
  menu has an **OpenGL map rendering (beta)** toggle (setting
  `mapUseOpenGL`, **default off** while the GPU path is beta) that switches
  renderers at runtime; the watchdog fallback also clears it so the next
  start is software-rendered.
- The canvas requests an explicit **desktop OpenGL 3.3 core** format
  (`mapGLCanvasFormat()`), and that same format is installed as the
  **application default** in `main()` (only when `mapGLContextAvailable()`
  confirms the driver can create it). This is load-bearing, not cosmetic:
  the shaders are `#version 330 core`, a core profile needs a bound VAO,
  and a `QOpenGLWidget` texture can only be composited into the window by
  Qt's own context if both contexts use the same API. Qt's default request
  is an unspecified 2.0 format; Wayland answers it with **OpenGL ES**, so a
  desktop-GL widget inside a GLES-composited window is never shown (map
  black, UI fine, GL init logs look healthy). Mesa on X11 promotes the same
  request to a 4.x core/compat context, which is why the bug looked
  NVIDIA-only. Symptom history: 2.1 context on NVIDIA → shaders failed →
  black; forcing 3.3 core per widget → shaders fine but still black until
  the app default was switched too. If the probe fails, Qt's defaults are
  left alone and the map stays on the raster renderer.
- Crash root cause (found via core dump 2026-12-10): `loadMeteoDataFile`
  spins a nested event loop (LongTaskProgress), so **paint events re-enter
  `Terrain::paintEvent` while the plotter is being rebuilt** — the inner
  paint drew with a half-initialized plotter and crashed in
  `MapDrawer::draw_Cartouche_Gridded`. Reproduces on any QPA (the
  "offscreen-only" theory was wrong; Xvfb/xcb runs hit it too). Guards:
  `m_painting` re-entrancy check in `paintEvent`, `m_loading` flag set for
  the whole load (raster `drawMapScene` and the GL layer rebuild skip the
  meteo layer while it is set), and a null-plotter check in
  `draw_Cartouche_Gridded`. Don't remove them; they are the only thing
  between a progress dialog and a re-entrant paint.

## Direct download / provider system

This is the actively-developed area. How it works:

1. `DialogLoadGRIB::requestParams()` translates the widgets into a
   `GribRequestParams`: `model`, `waveModel`, `cycle`, bbox, `resolution`, `interval`,
   `days`, and the `atmParams` / `waveParams` codes (single letters of the old broker,
   words for the "More data" tab; see the comment in `GribProvider.h`).
2. `DialogLoadGRIB::slotBtOK()` gives it to `FileLoaderGRIB::getGribFile(p)`, which first
   lets a `RunChecker` look for the newest complete run (see "Runs and availability"),
   then calls `startLocalDownload`.
3. `startLocalDownload` asks a provider for the list of URLs, then `fetchNextLocalUrl`
   fetches them **one at a time, sequentially**, concatenating GRIB2 bodies (a GRIB2
   file is a sequence of self-contained messages, so byte-concatenation is valid).
   They are gathered in a `QTemporaryFile` in the cache directory, **never in
   memory**: a full ICON-2I request is 4.7 GB, and Linux used to kill XyGrib during
   the download. `signalGribDataReceived` gives the name of that file and the dialog
   moves it to the place chosen.
4. `slotLocalStepFinished` is **404-tolerant**: a missing optional field is skipped,
   not fatal (but the leading CLAT/CLON geometry for ICON is never skipped).
5. Progress is emitted via `signalGribDownloadProgress(fileDone, fileTotal,
   fileBytesDone, fileBytesTotal, allBytesDone)` → two bars in the dialog:
   - **Overall** = files done / files total (stable denominator, never goes backwards).
   - **This file** = bytes of the file in flight.
   The old single byte-based bar jumped backwards at every file boundary; do not
   reintroduce a bytes-received/bytes-expected bar with an unstable denominator.

**Retry policy** (`kFetchAttempts` et al. in `FileLoaderGRIB.cpp`): transport-level
failures (connection closed/reset, timeout, DNS, TLS, ...; also in the middle of a
file, when the HTTP status is already 200) and server-side
5xx/429 are **not** fatal — the same step (URL + byte range) is retried 10 times
with exponential backoff (1 s doubling, capped at 30 s), each retry announced via
`signalGribSendMessage`. When the budget is exhausted a modal (parented on the
download dialog) offers manual retry or abort. HTTP 404 keeps its skip semantics;
other 4xx stay fatal. The per-step attempt counter resets only in
`fetchNextLocalUrl()`/`startLocalDownload()`, so retries ride the same ramp.

### Provider contract (`src/GribProvider.h`)

A provider implements five pure virtuals: `name()`, `models()`, `buildUrls(p)` (one URL
per step; **empty list ⇒ "cannot serve"**), `runSchedule(model)` and
`lastForecastHour(model, run)`. For the availability it also gives `fileOfRun(model, run,
hour)`, or `runCatalogueUrl()` + `runsInCatalogue()` when the server has a catalogue.

`GribRequestParams::parts()` splits a request in the **atmospheric** part, the **wave**
one and the **sea currents**, each for one model; `FileLoaderGRIB::startLocalDownload`
serves them one after the other with the provider that `GribProvider::forModel()` finds,
and the dialog adds up their sizes.
The currents always come from `GribProvider::currentsModel()`: with ECMWF as atmospheric
model they are two more fields, with any other one a part with `from` / `to` (the hours of
the main model, whose run can have started at another time) and `cropToArea` (each message
is cropped as it arrives, or a file of the Mediterranean would become a file of the world).
A new provider is added to the list in `GribProvider.cpp`, its models to `atmosphericModels()`
or `waveModels()`, and what the dialog offers for them to the table `modelChoices` in
`DialogLoadGRIB.cpp` — no other wiring needed.

### Runs and availability

`ModelRuns` keeps, for the whole program, the runs seen on the servers;
`RunChecker` fills it, `DialogAvailability` shows it, `GribProvider::run()` uses it.
Rules to keep:

- **The run of a request comes from `GribProvider::run()` only.** It gives the newest
  complete run seen on the server or, when the server was not asked, the newest one
  older than `RunSchedule::lagHours`. Every provider had its own copy of this
  calculation, and two of them asked for runs not published yet.
- A run is complete when the file of its last forecast hour is there: `HEAD` on
  `fileOfRun(model, run, lastForecastHour)`. Its `Last-Modified` is the time shown.
  Check that the file is really the last to arrive before choosing one for a new model.
- NOMADS answers 403, not 404, for a run that has not started to arrive ("Request for
  future data"). So 403 is an error only when every run gets it.
- `lagHours` must be longer than the real delay: too short means a download that finds
  nothing, too long only means the run before.
- The short runs of ICON-EU (`shortCycles`) are never "last", because they end at +51 h.
- What is known is good for 10 minutes (`isFresh`), then it is asked again.
- Messages never contain the address asked: the one of Météo-France has the user's key.

### The download dialog

- `prepareLight()` is the file for a slow connection at sea: GFS, because NOMADS crops on the server (ECMWF and
  ICON always send the whole domain), wind and pressure only, every 3 hours, 0.5 degrees.
- **Its size must not depend on the choices.** What changes in length goes in the summary
  area (`lbSummary`, a fixed number of lines, it scrolls when there is more) or in the one
  line of `labelMsg`, which is shortened. Never show or hide widgets in the layout.
  `tst_downloaddialog::windowKeepsItsSize` goes through every model.
- `modelChoices` says what each model offers. The boxes a model does not have are
  disabled, and `DataBox::wanted` remembers what the user had chosen.
- The settings keep the names of the models, not their position in the list. The
  positions of the previous versions are still read (`readSettings()`).

Optional overrides: `moreData(model)` (which boxes of the "More data" tab are
enabled), `estimateSize(p)` (real size of whole-domain files and of the cropped one,
instead of a guess from the selected area), `selectMessages(body, p)` (drop what a file
holds besides the request; ICON-2I steps), `supportsCrop()` (false when the server
always gives the whole domain: the dialog then offers the crop below).

### Cropping after the download

`DialogLoadGRIB::cropSavedFile()` runs `GribCropper` on the saved file when the box
under the coordinates is on and the server ignores the area (`serverIgnoresArea()`).
Rules to keep:

- The whole file is only read, and an existing file is never replaced. The new one is a
  `QSaveFile`: it appears complete or not at all.
- Values must stay bit-identical: `pack()` keeps the reference value and the scale
  factors of section 5 and only changes the number of bits. CCSDS stays CCSDS; the
  other packings become the simple one (5.0).
- Native ICON fields (grid template 3.101) go through the same `IconGrid` the reader
  uses, limited with `setArea()`, so both files show the same map. The cropped grid
  keeps the marks `GribRecord` recognises the model from.
- One row and one column beyond the area are kept on each side: the reader does not
  interpolate on the last ones.
- GRIB1 and projected grids are copied as they are. They come from servers that crop.

To add a field: its code in the provider's `paramsFor()` and `moreData()`, a label
in `DialogLoadGRIB.cpp`, its decoding in `Grib2Record::decodeIconField()`, one line
in `ForecastFields.cpp` (menu, data panel and weather table follow from it), its
colours in `DataColors`. `tests/tst_forecastdata.cpp` checks URLs, decoding and the crop;
`tests/tst_downloaddialog.cpp` goes through a download with files served by
`tests/FakeNetwork.h`.

Index-based providers (ECMWF) additionally override `buildIndexUrls` /
`expandIndex`: the loader fetches the small descriptor files first (resolve
phase, "Resolving field offsets…"), expands each into `GribRangeTask`
byte-range tasks, then downloads those with HTTP `Range` headers. Unpublished
steps 404 and are skipped like unpublished fields.

Data notes:
- DWD wave files are bzip2-compressed; `FileLoaderGRIB::slotLocalStepFinished`
  detects the `BZh` magic and unpacks via libbz2 before concatenation.
- `GribRecord` labels DWD wave models by centre 78 + local model id
  (199=GWAM, 202=EWAM, 203=CWAM), checked **before** the generic
  `idCenter==78 && idGrid==255` ICON branch — raw open-data files carry an
  "unspecified" grid marker (`igdtmpl[2] == 0xFFFFFFFF`), not 255, so the
  old `idGrid==255` conditions were dead code.

### Upstream sources — current feasibility

| Model | Source | Status |
|---|---|---|
| GFS | NOAA NOMADS GRIB filter (server-side crop) | done |
| NAM CONUS/CACBN/Pacific | was NOAA NOMADS | removed: NOAA stopped NAM on 3 November 2026 (service change notices 26-47 and 26-48). The reader still knows its files. |
| WW3 | NOAA NOMADS (`filter_gfswave.pl`) | done. The swell is in "1 in sequence" levels, only the first one is asked for. GWAM is **not** offered: NOMADS removed `filter_gwam.pl` in 2026-12 (every GWAM URL 404s at the web server); the reader still labels already-downloaded GWAM files (local model 199). |
| ICON, ICON-EU, ICON-D2 | DWD open data `v1` native-icosahedral (+ libaec) | done — D2 runs 3-hourly, no 925 hPa. ICON-EU also has the "More data" fields (`GribProvider::moreData`) and 1000/250 hPa; steps are 3-hourly after +78 h |
| ICON-2I | ItaliaMeteo/ARPAE `meteohub.agenziaitaliameteo.it` | done — `ItaliaMeteoProvider`: regular 0.025 x 0.02 deg Italy/central Mediterranean, runs 00/12Z, hourly to +72 h; one whole-domain file per parameter/level containing every step (~85 MB), so no crop and URLs deduplicate; `selectMessages()` drops the steps not requested; pressure levels 1000/925/850/700/500/250 hPa; "More data" fields. `GribRecord` centre-80 branch converts FI m²/s²→gpm and normalizes CLCT/CAPE/CIN levels |
| EWAM, CWAM | DWD open data `weather/maritime/wave_models/` (`.grib2.bz2`) | done — `DwdWaveProvider`; bzip2 unpacked in `FileLoaderGRIB` |
| ECMWF | ECMWF open data `data.ecmwf.int/forecasts/...` | done — `EcmwfProvider`: 0.25 deg only; per-step files (~100 MB, all params) are pulled field-by-field via `.index` + HTTP byte ranges (two-phase resolve in `FileLoaderGRIB`); CCSDS via libaec; ECMWF-local parameter codes mapped centre-98-only in `Grib2Record` with unit rescaling (precip m→kg/m², cloud fraction→%, geopotential→height); it has no relative humidity at 2 m, `GribReader::computeMissingData` gets it from the dew point |
| Arpege, Arpege-EU, Arome 0.025° | Météo-France "API Ciblée" WCS (`public-api.meteofrance.fr`) | done — `MeteoFranceProvider`: free-account API key entered via the download dialog's **API keys...** button (setting `mfApiKey`, sent as `apikey` query param). Catalogue-driven: `GetCapabilities` is the index; only coverage ids that exist are requested, so name-vocabulary drift degrades to skipped fields, not 404s. **Untested against a live authenticated response** — first real download with a valid key is the acceptance test; pressure-subset unit (Pa vs hPa) is the most likely fix point. |

**ICON mirrors (researched 2026-12): none usable — do not re-add a mirror
selector without a live raw-GRIB source.** dynamical.org / Source Cooperative
(`data.source.coop/dynamical/dwd-icon-grib`) archived raw GRIB2 (bzip2, copied
unmodified from DWD, ICON-EU regular-lat-lon, 00/06/12/18Z runs, no pressure
levels) and claimed four updates per day — but the archive **froze at
2026-12-03**, when DWD retired that legacy feed (the old
`/weather/nwp/icon-eu/grib/` tree is gone; only the v1 native tree remains).
dynamical's live ICON-EU product is Icechunk/UGrid **Zarr**
(`stac.dynamical.org`), which XyGrib cannot read; Open Climate Fix's
Hugging Face copy is Zarr too; Open-Meteo is a JSON API. No other service
redistributes operational ICON as GRIB2 files (checked against the IEA Wind
Task 51 free-NWP list). DWD's ~320 kbit/s throttle on long runs is therefore
server-side and unavoidable client-side; the download dialog and README say so.

The old all-or-nothing `supports()` hazard is gone: with atm/wave resolved
independently, GFS + EWAM fetches NOMADS atmosphere + DWD waves. A part with
no provider (e.g. ECMWF atmosphere today) aborts the request with a clear
error naming the missing piece.

## Weather routing

Five pieces, so that each can change alone:

- `SailRoute` — the calculations: no widgets, no GRIB, only functions. Wind and current
  are `Sampler`s (place, time → `Flow`), the boat is a `BoatModel`. **A real polar goes
  there**, as another `BoatModel` beside `RoughBoat`; `RoutePanel::updateRoute()` chooses it.
- `RouteWeather` — the samplers made from the file open, for every way a file can have the
  wind (components or speed and direction, 10 m or another level). The interpolation in
  time is never on degrees: between 350° and 10° there is north. For the wind the direction
  comes from the components and the strength is interpolated apart (`windBetween`), or it
  would drop when a front turns it; for the current only the components, because it does
  stop when it turns.
  With a wind every 3 hours this is wrong by 1.1 kt (rms) in the hours between, against 1.8 for
  the same value repeated; every 6 hours by 1.6. The arrival changes by 18 and 35 minutes on
  average after 3 days (GFS, 242 routes in the Atlantic). A cubic curve is not better. The guide
  (`docs/guida.html#ore`) tells only the 18 minutes.
- `LandMap` — where a route crosses the land, from the coastlines `gshhs_*.rim` (the
  detailed ones if installed). A place is on land when the coastlines around it are odd;
  along the route it changes at every coastline crossed. Only the pieces of coast of the
  1° cells near the route are looked at, so it costs nothing at every change.
- `ShoalMap` — where a route passes over less than 5 m of water. It reads every cell of the
  grid of EMODnet under the line and the 8 around it, from the same squares of
  `ShallowIsobaths` (level 9, the first with all the cells), that it asks by itself.
- `RouteLayer` — draws the route and finds its point under the mouse. It is drawn over the
  finished map (`Terrain::drawOverlay`), so that a change does not redraw the weather.
- `RoutePanel` — the dock. The route is on the map only while the panel is open.

Rules to keep:
- Beyond the times of the file the wind is **not known**: never keep the last one. The same
  between two times more than `RouteWeather::maxWindGap` apart (an hour missing on the
  server, HTTP 404): never join them. The download tells it with `missingDataText()`.
- `GribReader::fillMissingRecords` is the same rule for the map and the weather table, when a file has
  fields with different steps: linear between two records, never over more than `maxWindGap` hours. Sums over
  a period and categories (rain, type of cloud) are not interpolated: they take the next record. Never copy a
  record of the wind to another hour.
- The samplers point to the records of the reader. `Terrain::meteoDataClosing` comes before
  a file is deleted; the panel forgets the plotter then.
- `RoughBoat` has two tables, as shares of 2.43 x √LWL: displacement hulls (the first three
  profiles, that differ by their factor) and planing ones. They are rounded means of
  polars published by the ORC; the test `roughBoatIsLikeTheRealOnes` compares them with
  two real boats. Those polars begin at 4 kt of wind: what is below, and the loss above
  25 kt, are assumptions.
- `upwindShare` is what a polar does not tell: against more than 10 kt of wind it takes off
  a part of the speed for leeway, waves and tacks, and with the engine for waves and windage.
  Nothing from the beam to the stern. The amounts are assumptions, to be corrected with
  logs of real boats (`docs/guida.html#bolina` has a table of them: change them together).
  The efficiency is for the boat and its crew, not for the sea. Leeway is not in the heading.
- `Plan::speed` is the constant speed, that of the engine on a flat sea, and that where the
  wind is not known: the panel changes its label. An engine speed is never lower than that of the
  sails, and its hours are counted only where the wind is known.
- `Point::wind` is the wind of the forecast, over the ground. The boat is given
  `Point::windOnWater`, that is wind minus current: angle, speed and VMG come from
  that one. Show the first one, that is the one on the map, and say when they differ.
- Colours (`RouteLayer::colorOf`, used by the panel too): green under sail, orange
  where the speed is that of tacking or gybing, red head to wind or dead run (whatever the
  speed), violet engine, dashed grey without a forecast, yellow and black on land, magenta
  and black on the shoals.
  They are also colours of the wind: the white and dark borders of the line are needed.
  Change them together with `docs/`.
- The warning of the land ignores the first mile, and the last one before a destination
  (`LandMap::harbourMiles`), and that of the shoals too. The land has no rocks or small
  islands, the shoals can miss a rock, and both look only at the line drawn, not at the
  tacks: never call a route safe.
- The panel always tells for how many miles the shoals were not checked (depths that are
  arriving, that do not arrive, or that EMODnet does not have). No warning must not seem a
  good one.
- Directions (course, heading, wind, tacks) are in degrees from true north, never "right" or
  "left". Only the TWA is from the bow, and the panel says so.
- The best VMG (`betterVmg`) comes from the boat model, and is shown only when the boat
  points too high or sails too low. No manoeuvre is suggested.
- `Plan::via` has the places the user moved (`RoutePanel::via`); the check waypoints are calculated and
  never fixed. The track has a point exactly at each of them (`Point::via`), already with the course of
  the next leg.
- `MapHandles` is what the mouse can move over the map: `Terrain` asks it before it drags the map. While a
  waypoint moves the route is calculated at every step (30 ms for an ocean), but no depths are asked, and
  the map changes time only when the mouse stops, because drawing the weather is slow.
- With places in `via` the comparison is always the direct route. Never compare without telling the hours
  without a forecast: a route that ends after the file would look calm.
- `Limits` look at the mean wind and the significant height. The waves do not change the speed.
- No automatic search of the best route: the choice is of who sails.
- `mainWindowState` has a version (`WINDOW_STATE_VERSION`): increase it when a dock is added. It is saved
  in `MainWindow::closeEvent`, because nothing deletes the window at the end.
- `PanelTools::PickButton` is any "Choose on the map" button. When the program turns one on by itself use
  `turnOnFirst`: the click of who did not notice it must not turn it off. A checked button has to look
  so in both skins (`Stylesheet.h`).
- The line has a point every few minutes: `RouteLayer` draws a simplified copy (0.15 pixels), or drawing its
  joints takes a third of the time of a movement of the map.

`tests/tst_sailroute.cpp` checks the calculations against published examples,
`tests/tst_routepanel.cpp` the panel, the map and the seabed.

## Logbook

- `Logbook` — calculations (`legBetween`, `separate`, `steer`...) and the file, no widgets.
  `LogbookLayer` draws the fixes, `LogbookPanel` is the dock, over that of the route.
  `PanelTools` has what the two panels share.
- The file is `xygrib_logbook.csv`, beside the settings. `Book` reads it again before every
  change (two programs can be open), writes it at once with `QSaveFile`, and copies it to
  `.1`, `.2`... before the first change when it has lines that can not be read. **Never lose what
  the user wrote.** Columns are found by their name: add new ones at the end.
- The heading and the log of a fix are those kept **since the fix before**.
- `forecastWind` and `forecastCurrent` are saved with the fix, because the file they come from
  will be replaced by a newer one. They are never replaced, but are forgotten when the leg changes
  (its places or its times).
- "Drift" is all that moves the boat from the estimated place: current, leeway and errors. Never call
  it the current: one leg can not tell them apart. Two opposite tacks can (`separate`), but a wrong log
  still looks like leeway when they are symmetrical about the wind.
- `Leg::usualLeeway` is a rule of thumb, `COMPASS_ERROR` and `LOG_ERROR` are assumptions.

`tests/tst_logbook.cpp` sails simulated legs, minute by minute, and looks for the current and the leeway
that were put in them.

## Seabed

`DepthLayer` puts web map tiles together and adapts them to the projection (all are
cylindrical: only the height of the rows changes). `TileCache` gets them, keeps them in the
cache directory and stays silent when there is no network: it waits longer and longer, and
no message is shown.

| Layer | Address | Notes |
|---|---|---|
| depths, detail | `tiles.emodnet-bathymetry.eu/latest/mean_atlas_land` | cells of 1/16', about 115 m: Europe, Canary Islands, part of Cape Verde, Lesser Antilles; levels 7-11 |
| depths, world | `wms.gebco.net`, `GEBCO_LATEST_2` | cells of 15", 463 m: where EMODnet has nothing; levels 6-8 of 512 pixels |
| depths, wide map | `tiles.emodnet-bathymetry.eu/2020/baselayer` | GEBCO of some years ago, levels 0-8; also under the others until they arrive |
| isobaths, 5, 10, 20, 30 m | `ows.emodnet-bathymetry.eu/wms`, `emodnet:mean` with our style | drawn by `ShallowIsobaths`, levels 8-12 of 512 pixels |
| isobaths | `ows.emodnet-bathymetry.eu/wms`, `emodnet:contours` | Europe, west to the Azores; 50, 100, 200, 500, 1000, 2000 m |
| seamarks | `tiles.openseamap.org/seamark` | levels 9-18, asked again after 30 days |

- The licences ask for the credits on the map (`Terrain::drawDepthCredits`): keep them.
- Over a colour map only a shadow is drawn (`shadowOfTheDepths`): mixing the colours of the
  depths with those of the wind made the wind unreadable.
- Requests stop with the layer: nothing is asked while it is off.
- `DepthLayer::renderDepths` goes from the best data to the worst, and stops when the map is
  full: near Europe GEBCO is not even asked. Do not put GEBCO over EMODnet, it is four times
  coarser.
- `GEBCO_LATEST_2` is always the latest edition (GEBCO_2026 since August 2026; a new one comes
  each spring). Its tiles are asked again after 180 days.
- GEBCO gives only a picture in its own colours. `GebcoGrid` asks one pixel for each cell,
  reads the elevation from the colour (the table comes from `GetFeatureInfo`), and draws the
  relief with the colours of EMODnet. If they ever change their colours,
  `gebcoColoursTellTheDepth` has the values to compare with new answers of the server.
- `ShallowIsobaths` asks the depths of EMODnet as shades of grey (`SLD_BODY`, 0.4 m each
  shade), one pixel for each cell, and draws the lines. `GridCells` has the cells under a
  tile, for it and for `GebcoGrid`. The lines come from a smoothed grid, except that of 5 m:
  the mean with the deep water around it would hide a shoal of one cell.
- The server of EMODnet answers 502 when it has too many requests at the same time:
  `ShoalMap` makes 3, and a crossing of the Atlantic needs about 40 squares.
- The server of GEBCO often answers 200 with a `ServiceException`: it can't write its
  temporary files. `TileCache` asks again after two seconds, then after the double, and
  `GebcoGrid::address` every other time asks `format=image/png; mode=8bit`, that needs no
  file. It has at most 256 colours: enough for the open sea, but with land and sea the bottom
  would get false steps, and that answer is not used.

## Comparison of models

Menu "Ensemble". The file open is never touched: these fields are in a temporary file of their own, in the cache.

- `src/Ensemble` has the two lists to extend: `models ()` and `quantities ()`. The download, the panels and the charts
  take everything from there. Always the same run of 00 or 12 UTC for all the models, complete on all the servers.
- `src/EnsembleDownload` downloads only the fields that are missing, one server beside the other. For ECMWF and GFS it
  asks the bytes of a field; for a point in Europe it keeps the whole domain of ICON-EU, so another point is free.
- `src/EnsembleStore` can be used by several threads. The calculations run in the background (`src/LastTask.h`, only the
  last one asked): they take `EnsembleDownload::sharedStore ()`, because they can outlive the panel.
- Precipitation: the models publish totals of different periods. `Ensemble::amountBetween` finds what falls between two
  hours from sums and differences, or says that it can not be known. Never divide a total.
- A missing value is `NOTHING`: it breaks the line. The mean is not joined where the number of models changes.
- `src/Dispersion`: definitions at the top of the header. A common grid of 0.25°; ICON-EU is averaged over its cells, or its
  detail would count as a difference. The full matrix (N x N) is never calculated. The tests check the identities: the sum of
  the distances² from the mean is (M-1) chi², that of the distances² between the pairs is M (M-1) chi².
- chi² is a statistic, not a test: no probability from its tables. In the texts it measures how much the models agree
  ("concordanza"), never how reliable the forecast is.
- `data/ensemble/` comes from `tools/variability-era5.py` (ERA5 1991-2020, to run only once). Without that file the
  differences are shown in their unit and there is no chi²: do not invent a natural variability.
- `src/EnsembleLayer` draws the dispersion in place of the data of the file; `Terrain::createPixmap (..., asShown)` decides if a
  saved picture has it. `src/TimeChart` has its own colours, checked for colour-blind people on both skins; each
  model has also its own dashes.
- The state of the window has a version (`WINDOW_STATE_VERSION` in `MainWindow.cpp`): one more for each new panel.

## Units

The choices of the window "Units" and their defaults are in `Util::unit()` only. It gives the name as it is saved
("kts", "dd°mm,mm'"), never translated: compare that one, and show `Util::getDataUnit()`. Do not ask for them with
`Util::getSetting (name, default)`: it remembers the default of whoever asks first, and a new installation had a wind
without a unit. `tst_downloaddialog::unitsOfANewInstall` starts from nothing in five languages.

## Texts, skins and size of the text

Who uses the program at sea may be without glasses, or dyslexic. Rules to keep:

- Many values together are a `PanelTools::Sheet`: sections with a title, a label on the left, the value on the
  right, always in the same order. No sentences where a label is enough; warnings (`badge`) come first, notes last.
- No italics and no capitals for whole words, text on the left, bold only for the values that matter.
- The light skin is the default (`Util::isDarkSkin`). Look at every new window in both. The colour of the titles is
  `Util::titleColor()`.
- The size of the text comes from the font of the application (Options, "Text size"). Do not write a size in pixels
  in a style sheet or in `setFont`. A widget with a font in its style sheet keeps the old one until the sheet is
  set again: see `MainWindow::updateFonts()`.
- `tests/SheetText.h` turns a sheet into "label | value" lines, for the tests.

## Conventions

- File names are `QString` up to `zu_open` and `zu_fopen`, which open them on Windows too: there `fopen` knows only
  the letters of one language. Times are `time_t`: `long` has 32 bits on Windows.
- A window opened with `new` and `show ()` needs `Qt::WA_DeleteOnClose`, or it stays in memory with its data.
- Every field of a class has an initial value where it is declared, and every function that replaces a virtual one is
  marked `override`: when Qt changed the argument of `enterEvent`, ours was never called again and nothing said it.
- C++17, Qt6. Prefer `QString::asprintf` over `QString::sprintf`;
  `QFontMetrics::horizontalAdvance` over `width`; `Qt::MiddleButton` over `MidButton`;
  `QNetworkReply::errorOccurred` over `error`; `QMouseEvent::position()` over `x()/y()`.
- Network requests go through `Util::makeNetworkRequest(url)` (sets the User-Agent).
- Match the surrounding indentation exactly (the tree mixes tabs and spaces; edit tools
  require byte-exact `oldString`).
- Commit messages: imperative subject ≤ ~72 chars, then a blank line and a body that
  explains *why*. Group related work; keep each commit buildable.
- Translations live in `data/tr/*.ts` (+ committed `.qm`). Stale contexts for removed
  code are harmless; regenerate with the `translations_update` target if needed. The
  `GEN_TRANSLATIONS` glob only covers `src/`, not `src/GUI|map|util`.

## Packaging / CI

- `.github/workflows/ci.yml` — compile + offscreen smoke test on push/PR
  (ubuntu-24.04, Qt6 from apt).
- `.github/workflows/release.yml` — on `v*` tags builds the Windows program and the .deb
  for Ubuntu, and puts them in a **draft** release: try it, then publish it by hand. Its
  text is `packaging/note-di-rilascio.md`; the links in `docs/index.html` and `installa.sh`
  need the names of the files to stay `XyGrib-Windows.exe` and `XyGrib-Ubuntu.deb`.
  - The .deb is built on Ubuntu 24.04 by `installa-ubuntu.sh --solo-deb`. In 26.04 the
    libraries of Qt have lost the `t64` of their names: `packaging/linux/deb-per-tutti.sh`
    accepts both. It is then installed and started in clean containers of both.
  - MSYS2 **UCRT64** (MinGW GCC + Qt6 + every dependency from pacman). `windeployqt`
    deploys Qt, then `packaging/windows/collect_dlls.sh` walks the PE import tables and
    copies the transitive non-Qt DLLs (PROJ drags in curl/sqlite/tiff/...). Plain MSVC
    is not an option: there is no x64 libnova for it.
  - `packaging/windows/portatile.nsi` (NSIS) makes one .exe of all that. It unpacks itself
    in `%LOCALAPPDATA%\XyGrib-portatile` the first time and when the build is another one;
    that directory is deleted by every update, so nothing of the user may go there.
  - The smoke test starts the .exe with a GRIB file open and leaves a picture of the screen
    among the artifacts of the run (`schermata-windows`). Then all the tests run on Windows: their
    result is in `prove-windows`, and it does not stop the release.
- `docs/` is the web site (GitHub Pages, branch `master`): `index.html`, and `guida.html`,
  which "Help" opens when the program is in Italian. Its words in quotes are those of
  `data/tr/xyGrib_it.ts`: change them together.
- `installa.sh` — the one-line install for Ubuntu: installs the .deb of the latest
  **published** release. Where `apt` says that it does not fit, it compiles the source of
  that release with `installa-ubuntu.sh`. The script itself is read from `master`.
- `packaging/appimage` and `packaging/arch` still work, but nothing runs them by itself.
  `packaging/linux` has the desktop file and the icon that the .deb installs (CPack).
- The Qt5-era installers and `debian/` were removed in 1.4.1; they are in the git history.
- Nothing is code-signed yet (RC): no Authenticode cert, no GPG key.
- System/AppImage layout relies on `Settings::findAppDataDir()` finding
  `data/` next to the executable (`<exedir>/../share/openGribs/XyGrib`,
  then `<exedir>/data`), before falling back to user-writable locations.

## Gotchas

- **GRIB files come from the network**: no length, count or code in them can be trusted. `g2clib` was
  changed for this: `gbits` gives 0 outside the message (`g2_limits`), the sections are checked before
  they are read, and the unpackers return an error when there are fewer values than points. After a change
  there, open damaged files with a build made with `-fsanitize=address,undefined`
  (`damagedMessagesDoNoHarm` in `tests/tst_forecastdata.cpp` is the short version), and look that the good
  ones still give the same values.
- Settings that change with the mouse (place of the map, size of the window) go through
  `Util::setSettingSoon`: `Util::setSetting` waits for the disk each time.
- `GriddedPlotter` draws the rows of the colour map in several threads (`forAllRows`), but only with the
  cylindrical projections, where each row has one latitude and each column one longitude. `Projection` is
  not to be used from more than one thread: PROJ keeps its state in the context.

- **Never run text tools (`expand`, `sed -i`, formatters) over `data/`.**
  The 2026-12-10 indentation commit ran `expand` over the tree and
  silently corrupted the six binary `data/maps/gshhs/wdb_borders_*.b` /
  `wdb_rivers_*.b` files (0x09 bytes at "line starts" became spaces),
  shipping broken coast data in rc9–rc14: the WDB reader then parsed a
  garbage point count and hung allocating (brk spam) at startup. Restored
  from the pre-indentation baseline in rc15; the polygon constructors
  now bound `n` (≤ 50 M) and bail out on EOF so corrupt/truncated data
  degrades to skipped polygons instead of a hang. If you ever normalize
  whitespace again, exclude `data/` and verify binaries with `cmp`.

- `main.cpp` sets organization `openGribs` / domain `opengribs.org`; changing it moves
  users' settings INI path. Leave it alone unless intentional.
- The update check now hits `api.github.com/repos/ScratchyCode/XyGrib/releases/latest`
  (pre-release suffixes stripped). It runs at startup; failures are swallowed.
- The in-repo `build/` dir is gitignored (`build*`) and may be stale; use a `/tmp` build
  dir for clean verification.