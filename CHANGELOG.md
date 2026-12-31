# Changes

In Italian, and shorter: [MODIFICHE.md](MODIFICHE.md).

Changes in version 1.9.4
- The map starts in the Mercator projection. Who has already chosen another projection keeps it, and the place of the last
  time is the same. A map in Mercator centred beyond 67 degrees went back to the equator at the next start, and a file of
  the whole Earth was shown small, with half of the window for the poles.
- OpenGL with the "full" maps: only the coasts in the view are prepared, and the points of the optional maps are freed when
  the detail changes. From 31 s and 7.2 GB to 1.3 s and 0.6 GB; back to 0.26 GB when zooming out.
- OpenGL: borders and rivers are drawn again after moving the map far away.
- GRIB 1 files are read on demand too: a file of 930 MB opens at once with 27 MB of memory (3.8 s and 1.8 GB before).
- Compressed files are read once from the beginning to the end: 906 MB of .gz in 10 s (more than 100 s before). The .bz2 files
  made of several streams are read whole.
- Weather tables in places far from one another: the pieces of maps kept for them count in the limit of memory.
- The windows of the SkewT and of the angle converter, and the calendar behind the images with the bar of the dates, are
  deleted when they are closed. The images of an animation are kept compressed (a quarter of the memory).
- Damaged GRIB files: a message without some of its sections closed the program; a message that declares too many points is
  refused before asking for the memory. About 40,000 files with one wrong byte were opened with memory checks.
- GRIB 1 grids written from east to west were in the wrong place; accumulations with missing values were scaled wrongly in
  files without increments; missing values are missing in the calculated data too.
- Windows: files with any letter in their name or folder; a downloaded file is moved instead of copied; dates after 2038.
  The tests run on Windows for every release.
- Six options of the map (interpolation, arrows on the grid, missing records) closed the program when no file was open.
- The cursor of the mouse did not change over a point of interest, and stayed an arrow after leaving the map.
- Deleting a point of interest while an animation was being prepared closed the program; after an animation, or after
  saving all the images, the map jumped to the last hour at the next movement.
- Projection "Central cylindric": the poles were too far for an integer, and the rectangle of the file was not drawn.
- Grids in Lambert and polar stereographic projection: the step was cut to the metre, up to some hundreds of metres of error
  at the far side of a map.
- Sun and moon: the day is that of the time zone chosen in "Units", not that of the computer.
- Table exported to a spreadsheet: the directions of wind and current were up to one degree too high. Negative geopotential
  heights were rounded to the wrong side. In the projection "ZyGrib" the map was up to one pixel away from its data.
- Windows: no more menu entry for a maintenance program that this version does not have.
- The whole code was checked with the warnings of two compilers, two static analysers and random use with memory checks:
  every field has an initial value, replaced functions are marked `override`, and leftover code is gone.
- README, guide and page: a part for meteorology, which the program is made for first of all.

Changes in version 1.9.3
- New menu "Ensemble". "Comparison of models": the forecasts of ECMWF, GFS and ICON-EU at a point, one line for each
  model and a thicker one for the mean: pressure, temperature at 850 hPa, geopotential at 500 hPa, precipitation
  (total since the start, or in each interval). The same run for all of them, only the fields needed are
  downloaded, and if a server does not answer the others are shown.
- "Dispersion matrix": a map of the standard deviation of the models divided by the natural variability of the season
  (0: equal, 1: as different as two days taken at random), with the mean as isolines; the difference of each model from
  the mean; the distances of the models from the mean and from each other; chi2 of the area and its curve in time.
  A click on the map opens the comparison at that point.
- The natural variability comes from ERA5, 1991-2020 (data/ensemble, made by tools/variability-era5.py). Points
  with the ground above 1000 m (pressure) or 1500 m (temperature at 850 hPa) are left out.
- Large GRIB files: the program reads the headers when it opens a file, and each map only when it is needed, always with
  all its points. The maps in memory stay within 1 GB (less on a small computer). A file of 7.2 GB opens in a few
  seconds instead of minutes. Only compressed files (.gz, .bz2) are still read at once, with a coarser grid when they are
  too big for the memory.
- The next hours are prepared while the animation or the time goes on. The table of a point and the wind of a route
  show their progress, and the window does not stop.
- A warning when the file open has been moved, deleted, changed, or has damaged data.
- A panel opened after a change of the size of the text is no longer cut on the right.

Changes in version 1.9.2
- "Route projection" is now "Weather routing" (in Italian "Routing meteo"). The panel says that the route is chosen
  by the user: the program does not look for the best one.
- Route: with little wind and a strong current the boat was still even when a heading far from the course made it
  go on. When the usual correction fails, all the headings are tried.
- OpenGL switched on from the menu Options no longer leaves the map black (29b6320 of tizbac/XyGrib).
- The window About tells who is behind this version and where it comes from; copyright of the new files.
- README: a part for meteorologists; Arome and Arpege were never tried with a real key; which languages have the new parts.

Changes in version 1.9.1
- The units of a new installation are those of who sails: knots, nautical miles, degrees and decimal minutes,
  geopotential heights in decameters. Who has already chosen keeps the choice.
- At the first start the scale of the wind had no unit, and the window "Units" showed m/s with values in knots.
- Geopotential heights in decameters had the label "m".
- In the languages that translate the name of degrees and minutes, that choice gave decimal degrees.
- Degrees and minutes never show 60 minutes.
- The guide is much shorter; README, page and changes do not repeat each other.

Changes in version 1.9.0
- Files with a wind every 3 hours: the route calculates the wind in the hours between, as before. In a file with
  different steps (wind every 3 hours, current every hour) the program copied the next wind instead: now it is
  interpolated, never over more than 6 hours. The guide tells how much is lost.
- "Light file, for the open sea...", in the panel of the route: wind and pressure of GFS every 3 hours, cropped
  by the server. A week from the Azores to Brest is less than 1 MB.
- The light skin is the default. Text size (normal, large, very large) in the menu Options.
- The box under the mouse, the results of the route and the logbook have titles, labels on the left and values
  on the right, always in the same order. The settings of the route are in smaller groups.
- More space in the texts over the map, lists as wide as their names, the empty Italian translations.

Changes in version 1.8.1
- Route projection: the kind of route (from A to B, or heading and duration) comes first, right after
  the boat, and only its fields are shown.
- One click is enough to choose the destination on the map. The program had already turned its button on
  after the departure, but in the dark skin that was not visible, and the click turned it off. The button
  is now blue and says what it is waiting for; the same in the logbook.
- The panels that were open, and the window, are there again at the next start.
- Moving the map with a route and the wind takes about half the time, another hour of the forecast less
  than half. The disk is not written at every movement any more.
- Damaged GRIB files do not close the program: the damaged field is left out, the others are read.
- GRIB2: PNG images with more bits than the values, and grids written from east to west, were read wrong.
- Map quality: the levels that were not downloaded can not be chosen.
- Some memory leaks.

Changes in version 1.8.0
- The route from A to B can be moved on the map, to go around bad weather: dragging the line makes
  a waypoint, that can be moved again, removed with the right button, and undone. Times, wind and
  speed are calculated at every movement.
- While a waypoint is moved the map goes to the time the boat is there, and near the mouse there are
  its wind and waves, the miles and hours more than the direct route, and the worst weather met.
- Weather limits, 30 kt of wind and 4 m of waves at the beginning: a red band shows where the route
  goes beyond them. The direct route stays dashed, and a table compares the two.
- The waves of the file along the route, and in the download made for it (EWAM or WW3).
- The logbook steers for the next waypoint.

Changes in version 1.7.1
- The map does not shrink by itself any more, now and then, to a tiny world. It happened with
  the Mercator, Miller and cylindrical projections: two values given to PROJ were not set.
- Dragging the map and changing the size of the window never change the scale, and several
  notches of the wheel in one event do not jump to the smallest one.
- The whole map, and a file of the whole world, are framed well in every projection.

Changes in version 1.7.0
- Logbook, in the menu Sea (Ctrl+L): the fixes noted on board, with heading and log kept since
  the one before. It tells the drift from the estimated place, the current of the forecast on
  the same leg, what is left across the bow (probable leeway) and along it, and the true heading
  for the destination with the drift measured and with the current of the forecast.
- Two legs on opposite tacks tell current and leeway apart without any forecast.
- The fixes are kept in a CSV file, each with the forecast of its leg. They give the efficiency
  of the boat, and the route projection can start again from the last one.

Changes in version 1.6.1
- Route projection: a warning when the route passes over a shoal (less than 5 m of water, or
  a rock), apart from that of the land. The depths of EMODnet are downloaded along the
  route, and the panel tells for how many miles they are not known. A cell of 115 m has the
  mean of its depths: a rock can be missing.
- Seabed: isobaths of 5, 10, 20 and 30 m when the map is enlarged, drawn by the program from
  the grid of EMODnet. Those ready made begin at 50 m.
- Seabed: where EMODnet has no detailed data the depths come from the latest GEBCO grid
  (GEBCO_2026, a value each 15"), in the same colours, instead of a map with an older
  edition. The next editions will come without changing the program. In the European seas,
  the Canary Islands and the Lesser Antilles EMODnet stays: it is four times finer.
- A tile that a map server refuses for a moment is asked again after a few seconds.

Changes in version 1.6.0
- Route projection:
  - The arrival was too optimistic against a fresh wind. Above 10 kt the speed close
    hauled is lower, for leeway, waves and tacks: by 25 % at 25 kt, nothing from the beam
    to the stern. With the engine too, that is slower against the wind.
  - Orange where the boat could go straight but the speed is that of tacking or gybing:
    until now it was green. Red is still for the wind ahead or right behind.
  - Two times of the forecast more than 6 hours apart are not joined any more: there the
    wind is not known, and the line is grey.
  - Between two times the strength of the wind is interpolated apart from its direction:
    when a front made it turn, it was too low.
  - The panel tells that the check of the land is not valid where the boat tacks or gybes.
- After a download a message tells what the server did not have, and between which times
  the wind is missing.
- The page and the notes of each release have the SHA-256 of the files. The guide has a
  chapter on sailing against a strong wind, and one on the next updates.

Changes in version 1.5.1
- Route projection: the suggestions to head up, bear away, tack or gybe are gone.
  The panel tells the VMG and, when the boat points too high or sails too low, the
  best one with its angle and its two true headings, and if the wind is about to
  turn by 20° or more. True course and true heading are both written, and every
  direction is from true north: only the TWA is from the bow.
- New pictures in the page, the guide and the README, with rain and isobars: a front
  over the Tyrrhenian Sea, and a cyclone on the way from Gran Canaria to Saint Lucia.

Changes in version 1.5.0
- Route projection:
  - A warning when the route touches land, with how many miles and where. The
    stretch is yellow and black on the map.
  - New colours: green under sail, violet with the engine, red with the wind ahead
    or right behind, dashed grey without a forecast. The panel has the legend, with
    the hours of each one. A dark border keeps the line visible on any wind.
  - The angle and the strength of the wind are those over the water when the sea
    current is known: that is what the boat feels.
  - The panel tells that its wind is the one met along the way, not that of the map.
- Ubuntu: the release has a .deb too, and the one-line command installs the
  published version instead of the last commit.

Changes in version 1.4.1
- Windows: sharp vector icons, standard buttons in the language of the program.
- First start: the language of the system is proposed, and the window is large
  enough for the whole tool bar. A window saved on a screen that is not there
  any more comes back in the middle.
- Help opens the Italian guide when the program is in Italian.
- Removed the installers and the build files of the Qt 5 versions.

Changes in version 1.4.0
- Migrated to Qt 6 and C++17; Qt 5 is no longer supported.
- The OpenGribs broker (grbsrv.opengribs.org) is dead and has been removed
  entirely. All GRIB downloads now go directly to upstream providers:
  - GFS, WW3: NOAA NOMADS (NOAA retired the NAM models on 3 November 2026)
  - ICON, ICON-EU, ICON-D2: DWD open data (native icosahedral grids are
    resampled client-side onto regular lat/lon). Note: DWD throttles
    long-running ICON downloads to around 320 kbit/s after a while — that
    is server-side, so large areas or long horizons simply take longer.
    DWD also serves ICON as whole-grid files (no server-side cropping),
    so a download always fetches the full grid for the selected
    parameters.
  - ICON-2I: ItaliaMeteo/ARPAE open data over Italy and the central
    Mediterranean (regular 0.025 x 0.02 deg grid, runs 00/12 UTC, hourly
    to +72 h). Upstream serves one whole-domain file per parameter and
    level containing every forecast step (~85 MB per file), so downloads
    are not cropped and large selections can be hundreds of megabytes.
  - For the models served as whole-domain files (ICON, ICON-EU, ICON-D2,
    ICON-2I, ECMWF, EWAM, CWAM) the download dialog can crop the file to the
    selected area afterwards. The cropped data go in a second file.
  - The button "Availability" of the download dialog shows which runs of each
    model are complete on the servers, and when the next ones arrive.
  - Sea currents (ECMWF open data, 0.25 deg) can be added to any model.
  - ICON-EU and ICON-2I also have a "More data" tab: weather type, cloud
    layers, snow limit, lightning, supercells, radiation and others.
  - EWAM, CWAM: DWD open-data wave models (bzip2-compressed, unpacked on
    the fly)
  - ECMWF: the ECMWF open-data archive; only the requested fields are
    fetched, via byte-range requests against per-step index files
  - Arpege, Arpege-EU, Arome 0.025: Météo-France "API Ciblée" WCS services,
    which need a free API key entered via the download dialog's
    "API keys..." button
- Route projection (menu Sea): rhumb line or great circle projected in time over
  the forecast wind of any file, with waypoints, wind angles, rough speed and
  VMG for four kinds of hull, under sail, with the engine or at a constant
  speed, and the drift of the sea currents.
- Seabed (menu Sea): depths and isobaths of EMODnet Bathymetry and GEBCO,
  seamarks of OpenSeaMap. For guidance only, not for navigation.
- Download progress is now two bars: overall (file count, never jumps
  backwards) and the current file (bytes). The old single bar oscillated.
- Transient download failures (connection closed, timeout, DNS blip) are
  retried up to 10 times with exponential backoff; if a request still fails,
  a dialog offers to retry it manually or abort.
- The update check queries GitHub releases instead of the dead server.
- Data files are located relative to the executable, so system packages,
  AppImages and portable installs all find them.
- Windows: one .exe that needs no installation, built by GitHub Actions. Ubuntu:
  one command. Nothing is signed yet.

Changes in version 1.2.8
- Chinese translation added. Thanks to 张 树奎

Changes in version 1.2.6
- Macbook touchpad zooming of map issue fixed
- Belgium NMC opendata gribs can now be read by XyGrib
- GFS reflectivity added
- ECMWF ERA5 reanalysis data can now be read
- NOADD GFS Ensemble model can now be read
- Improvements in wave display
- utf-8 characters in file paths should be readable
- Many behind the scenes improvements and bug fixes

Changes in version 1.2.4
- New feature - Arome 0.025 deg regional model has been added covering all of France and neigbouring areas
- Grib grid only shown if there is weather display selected and if zoom factor allows it (no more black out)
- Many code improvements thanks to Didier
- Bug fixes including crashes on closing POI Editor or opening MeteoTable


Changes in version 1.2.2 :
- New feature - Gust color map that can show absolute gust velocity values or relative (delta) values above the wind speed. Absolute gust velocity is the default. This can be changed in the weather options sub-menu.
- Transparency added to lowest color values for Precipitation, CAPE, Reflectivity, Gust (delta) and Snow. This improves the color overlay displays.
- Functionality for viewing non-global model coverage is improved and now zooms on the shaded area.
- Cloud display problems with ICON gribs is fixed.
- Enforcement of minimum area for grib requests is fixed. "Bad Request" errors are no longer returned on very small area requests.
- Several other bugs were fixed and several code stability improvements were included.


Changes in version 1.2.0 :
- Major enhancement to Grib Server and to XyGrib with the addition of large area regional models. These include NAM (CONUS, Central America & Carribean, Pacific & Hawai), ICON-EU and Arpege-EU.
- ECMWF added to global models albeit a limited free public release of the model including some surface and altitude data at 0.5 deg resolution and 24hr temporal resolution.
- Bug fixes
- Many maintenance improvements on stability and speed (Thanks to Didier)


Changes in version 1.1.2 :
- Mainly bug fixes regarding the saving of settings and a few others
- New installer system applied now to Mac OS
- Native menu system now used on Mac OS (Thanks to Theeko)


Changes in version 1.1.1 :
- Build system changed from qmake to cmake (Thanks to Pavel Kalian)
- Major clean up and improvements to code and stability (Thanks to Didier)
- Jpeg2000 compression in Grib files is now working properly. Wave data on the grib server will included this compression soon. (Thanks to Didier)
- Application and data have been separated. The app goes to where application should be installed and static data goes to where applicaiton data needs should be located.
- New installer system for binaries. The installer downloads app and static data from an online repository. Installation includes optional install of high resolution maps. It also installs a maintenance tool that can be used to install updates, add/remove components or uninstall all.


Changes in version 1.1.0 :
- Interactive GRIB downloads is now from the OpenGribs' on-the-fly grib server with
  multiple models to choose from. These include: GFS, ICON and Arpege Global model
  and WW3, GWAM and EWAM wave models.
- Opened the filter logic of accepting only gribs from recognized sources. 
  Now any valid grib file can be read.
- Improvements in the use of alternate parameters for the same result such as
  Total Precipitation and Precipitation Rate.
- A startup check for new versions is now build-in. This can also be performed
  from the help menu group.
- Significant cleaning up of the code
- Hebrew language was added
- Select/Pan toggle (Thanks to Andrew Tseng)


Changes in version 1.0.1 :
- Addition of new meteorological parameter 'Composite Simulated Reflectivity'. This supports visualisation of severe convection
- Inclusion of DWD ICON gribs
- Addition of Grib2 handling for wave data
- Enabling of Gusts at both surface or 10 meters
- Name change of the application to XyGrib
- Inclusion of Norwegian Meteorological Institute and NRK Gribs
- Inclusion of German Hydrographic Office current gribs
- Switchable dark/light skin (in Options menu)
- Help points to Wiki (WIP)
