#include <QApplication>
#include <QtTest>
#include <cmath>
#include <functional>

#include "DepthLayer.h"
#include "FakeNetwork.h"
#include "Font.h"
#include "GribAnimator.h"
#include "GribPlot.h"
#include "GshhsReader.h"
#include "IsoLine.h"
#include "MainWindow.h"
#include "MapHandles.h"
#include "MapDrawer.h"
#include "MapGLCanvas.h"
#include "MapStyle.h"
#include "MenuBar.h"
#include "MeteoTable.h"
#include "POI.h"
#include "Projection.h"
#include "Settings.h"
#include "Terrain.h"
#include "Util.h"
#include "tst_rendering.h"

namespace {

const QSize mapSize (700, 460);
const DataCode temperature (GRB_TEMP, LV_ABOV_GND, 2);
const DataCode pressure (GRB_PRESSURE_MSL, LV_MSL, 0);

QString forecastFile ()
{
    return QStringLiteral (XYGRIB_SOURCE_DIR "/tests/data/global.grb");
}

// The analytic field of make_global_grib.py.
double wave (double lon, double lat)
{
    return std::cos (qDegreesToRadians (lat)) * std::cos (qDegreesToRadians (lon));
}

bool isClose (QColor a, QColor b, int tolerance)
{
    return std::abs (a.red () - b.red ()) <= tolerance
        && std::abs (a.green () - b.green ()) <= tolerance
        && std::abs (a.blue () - b.blue ()) <= tolerance;
}

// Part of the pixels whose colours differ by more than the tolerance.
double differentPart (const QImage& a, const QImage& b, int tolerance)
{
    qint64 n = 0;
    for (int y = 0; y < a.height (); y++)
        for (int x = 0; x < a.width (); x++)
            if (! isClose (a.pixelColor (x, y), b.pixelColor (x, y), tolerance))
                n++;
    return double (n) / (qint64 (a.width ())*a.height ());
}

// Lines move by a fraction of a pixel between the two renderers: compare
// the averages of small blocks.
QImage blocks (const QImage& image)
{
    return image.scaled (image.size ()/8, Qt::IgnoreAspectRatio,
                         Qt::SmoothTransformation);
}

// Leaves values that are not numbers where the next function has its variables.
Q_NEVER_INLINE void dirtyStack ()
{
    volatile double rubbish [512];
    for (volatile double& d : rubbish)
        d = qQNaN ();
}

} // namespace

//-------------------------------------------------------------------------------
TestRendering::TestRendering () = default;
TestRendering::~TestRendering () = default;

void TestRendering::initTestCase ()
{
    Settings::initializeSettingsDir ();
    QVERIFY2 (Settings::getSettingsDir ().startsWith (qEnvironmentVariable ("XDG_CONFIG_HOME"))
                || qEnvironmentVariableIsSet ("CI"),        // a computer without a user
              "the tests must not touch the settings of the user");
    Settings::setUserSetting ("appDataDir", QStringLiteral (XYGRIB_SOURCE_DIR));
    QVERIFY (Settings::findAppDataDir ());
    Font::loadAllFonts ();
    gshhs = std::make_shared<GshhsReader> (Util::pathGshhs (), 0);
}

void TestRendering::init ()
{
    Util::setSetting ("mapUseOpenGL", false);
    proj.reset (new Projection_ZYGRIB (mapSize.width (), mapSize.height (), 0, 0, 2));
    map.reset (new Terrain (nullptr, proj.get (), gshhs));
    map->resize (mapSize);
    map->show ();
    QVERIFY (QTest::qWaitForWindowExposed (map.get ()));
}

void TestRendering::cleanup ()
{
    map.reset ();
    proj.reset ();
}

void TestRendering::view (double lon, double lat, double scale)
{
    proj->setScale (scale);
    proj->setMapPointInScreen (lon, lat, mapSize.width ()/2, mapSize.height ()/2);
    map->setProjection (proj.get ());
}

void TestRendering::useProjection (int id)
{
    const int w = mapSize.width (), h = mapSize.height ();
    std::unique_ptr<Projection> p;
    switch (id) {
        case Projection::PROJ_MERCATOR :
            p.reset (new Projection_MERCATOR (w, h, 0, 0, 2)); break;
        case Projection::PROJ_MILLER :
            p.reset (new Projection_MILLER (w, h, 0, 0, 2)); break;
        case Projection::PROJ_CENTRAL_CYL :
            p.reset (new Projection_CENTRAL_CYL (w, h, 0, 0, 2)); break;
        case Projection::PROJ_EQU_CYL :
            p.reset (new Projection_EQU_CYL (w, h, 0, 0, 2)); break;
        default :
            p.reset (new Projection_ZYGRIB (w, h, 0, 0, 2));
    }
    map->setProjection (p.get ());      // before the old one goes away
    proj = std::move (p);
}

void TestRendering::openForecast ()
{
    QCOMPARE (map->loadMeteoDataFile (forecastFile (), false), DATATYPE_GRIB);
    QVERIFY (map->getGriddedPlotter ()->isReaderOk ());
}

QImage TestRendering::shot (bool openGL)
{
    map->setUseOpenGL (openGL);
    // The scene is drawn after a "please wait" frame, and OpenGL starts
    // with the first frame that is really shown.
    map->forceRedraw ();
    QTest::qWait (600);
    map->forceRedraw ();
    QTest::qWait (300);
    QImage image = map->grab ().toImage ().convertToFormat (QImage::Format_RGB32);
    image.setDevicePixelRatio (1.0);
    return image;
}

//-------------------------------------------------------------------------------
void TestRendering::projectionsPlacePoints_data ()
{
    QTest::addColumn<int> ("projection");
    QTest::newRow ("XyGrib") << int (Projection::PROJ_ZYGRIB);
    QTest::newRow ("Mercator") << int (Projection::PROJ_MERCATOR);
    QTest::newRow ("Miller") << int (Projection::PROJ_MILLER);
    QTest::newRow ("central cylindrical") << int (Projection::PROJ_CENTRAL_CYL);
    QTest::newRow ("equidistant cylindrical") << int (Projection::PROJ_EQU_CYL);
}

// A point goes to the screen and back to the same place, and the whole
// world is as wide as its scale says.
void TestRendering::projectionsPlacePoints ()
{
    QFETCH (int, projection);
    useProjection (projection);
    view (12, 42, 20);
    for (double lon : {-2.0, 12.0, 25.0})
        for (double lat : {35.0, 42.0, 48.0}) {
            int i, j;
            double x, y;
            proj->map2screen (lon, lat, &i, &j);
            proj->screen2map (i, j, &x, &y);
            QVERIFY2 (std::fabs (x-lon) < 0.1 && std::fabs (y-lat) < 0.1,
                      qPrintable (QString ("%1 %2 becomes %3 %4")
                                  .arg (lon).arg (lat).arg (x).arg (y)));
        }
    int west, east, j;
    proj->map2screen (-180, 0, &west, &j);
    proj->map2screen (180, 0, &east, &j);
    QVERIFY (std::abs (east - west - 360*20) < 40);

    // The poles are above and below, also where they are too far for an int.
    int north, south, i;
    proj->map2screen (12, 90, &i, &north);
    proj->map2screen (12, -90, &i, &south);
    QVERIFY2 (north < 0 && south > mapSize.height () && south - north > 0,
              qPrintable (QString ("%1 %2").arg (north).arg (south)));
}

//-------------------------------------------------------------------------------
// Dragging the map or changing the size of the window must not zoom: with a
// wide view the map used to shrink to a few pixels.
//-------------------------------------------------------------------------------
void TestRendering::scaleStaysWithTheUser_data ()
{
    QTest::addColumn<int> ("id");
    QTest::addColumn<double> ("scale");
    QTest::addColumn<double> ("lon");
    const QList<QPair<QString, int>> ids {
        {"XyGrib", Projection::PROJ_ZYGRIB}, {"Mercator", Projection::PROJ_MERCATOR},
        {"Miller", Projection::PROJ_MILLER}, {"cylindrical", Projection::PROJ_CENTRAL_CYL},
        {"equidistant", Projection::PROJ_EQU_CYL}};
    for (const auto& p : ids)
        for (double scale : {3.0, 5.0, 60.0})
            for (double lon : {10.0, -170.0})
                QTest::addRow ("%s, scale %g, lon %g", qPrintable (p.first), scale, lon)
                    << p.second << scale << lon;
}

void TestRendering::scaleStaysWithTheUser ()
{
    QFETCH (int, id);
    QFETCH (double, scale);
    QFETCH (double, lon);
    useProjection (id);
    view (lon, 43, scale);
    const double before = proj->getScale ();
    map->setMouseLeftSelect (false);            // the hand

    const QPoint start (350, 230);
    const auto send = [this] (QEvent::Type type, QPoint p, Qt::MouseButton b, Qt::MouseButtons bs) {
        QMouseEvent e (type, p, map->mapToGlobal (p), b, bs, Qt::NoModifier);
        QApplication::sendEvent (map.get (), &e);
    };
    int x0, y0, x1, y1;
    send (QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
    proj->map2screen (lon, 43, &x0, &y0);
    for (int i = 1; i <= 12; i++)
        send (QEvent::MouseMove, start + QPoint (4*i, 3*i), Qt::NoButton, Qt::LeftButton);
    send (QEvent::MouseButtonRelease, start + QPoint (48, 36), Qt::LeftButton, Qt::NoButton);
    QCOMPARE (proj->getScale (), before);
    proj->map2screen (lon, 43, &x1, &y1);
    const int turn = qRound (360*before);       // the same place, a turn away
    QVERIFY (std::abs (std::remainder (double (x1 - x0 - 48), turn)) <= 2);
    QVERIFY (std::abs (y1 - y0 - 36) <= 2);

    // The route panel closes and opens again: the map gets wider, then narrower
    map->resize (mapSize + QSize (365, 0));
    QCoreApplication::processEvents ();
    map->resize (mapSize);
    QCoreApplication::processEvents ();
    QCOMPARE (proj->getScale (), before);
    proj->map2screen (lon, 43, &x0, &y0);
    QVERIFY (std::abs (std::remainder (double (x1 - x0), turn)) <= 2);
    QVERIFY (std::abs (y1 - y0) <= 2);
}

//-------------------------------------------------------------------------------
void TestRendering::placesDoNotDependOnOldMemory ()
{
    useProjection (Projection::PROJ_MERCATOR);
    view (10, 43, 28);
    double x = 0, y = 0;
    dirtyStack ();
    proj->screen2map (mapSize.width ()/2, mapSize.height ()/2, &x, &y);
    QVERIFY2 (std::fabs (x - 10) < 0.1 && std::fabs (y - 43) < 0.1,
              qPrintable (QString ("%1 %2").arg (x).arg (y)));
}

//-------------------------------------------------------------------------------
void TestRendering::wheelNeverJumps ()
{
    useProjection (Projection::PROJ_MERCATOR);
    const auto wheel = [this] (int delta) {
        const QPointF p (200, 150);
        QWheelEvent e (p, map->mapToGlobal (p), QPoint (), QPoint (0, delta),
                       Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent (map.get (), &e);
        QTest::qWait (40);
    };
    view (10, 43, 60);
    for (int i = 0; i < 5; i++)
        wheel (-120);
    const double oneByOne = proj->getScale ();
    view (10, 43, 60);
    wheel (-600);                               // five notches in one event
    QVERIFY (std::abs (proj->getScale ()/oneByOne - 1) < 1e-6);
}

//-------------------------------------------------------------------------------
// Where the map is gets saved, but not at each step: the disk was written several
// times for every movement.
//-------------------------------------------------------------------------------
void TestRendering::placeIsWrittenWhenTheMapStops ()
{
    const auto written = [] {
        return Settings::getApplicationNativeSetting ("main", "projectionCX", 0).toDouble ();
    };
    useProjection (Projection::PROJ_ZYGRIB);
    view (30, 43, 60);
    QTRY_COMPARE (written (), proj->getCX ());
    const double before = written ();
    for (int lon = 1; lon <= 5; lon++)
        view (lon, 43, 60);
    QCOMPARE (Util::getSetting ("projectionCX", 0).toDouble (), proj->getCX ());
    QCOMPARE (written (), before);
    QTRY_COMPARE (written (), proj->getCX ());

    // A value written at once is not replaced by an older one that was waiting.
    Util::setSettingSoon ("projectionCX", 1.5);
    Util::setSetting ("projectionCX", 2.5);
    QTest::qWait (700);
    QCOMPARE (written (), 2.5);
}

//-------------------------------------------------------------------------------
// The first projection is that of Mercator. Until 1.9.3 it was "ZyGrib": who had not chosen
// another one finds the same place.
//-------------------------------------------------------------------------------
void TestRendering::startsWithTheMapOfTheLastTime_data ()
{
    QTest::addColumn<int> ("written");
    QTest::addColumn<double> ("cy");
    QTest::addColumn<int> ("projection");
    QTest::addColumn<double> ("lat");

    const int none = -1, mercator = Projection::PROJ_MERCATOR, zygrib = Projection::PROJ_ZYGRIB;
    QTest::newRow ("nothing chosen, before 1.9.4") << none << 42.0 << mercator << 42.0;
    QTest::newRow ("ZyGrib chosen") << zygrib << 42.0 << zygrib << 42.0;
    QTest::newRow ("Mercator, Rome") << mercator << 45.9 << mercator << 41.9;
    QTest::newRow ("Mercator, northern Norway") << mercator << 99.2 << mercator << 70.0;
    QTest::newRow ("far from the Earth") << zygrib << -4000.0 << zygrib << 0.0;
    QTest::newRow ("unknown") << 77 << 45.9 << mercator << 41.9;
}

void TestRendering::startsWithTheMapOfTheLastTime ()
{
    QFETCH (int, written);
    QFETCH (double, cy);
    QFETCH (int, projection);
    QFETCH (double, lat);

    Util::setSetting ("gshhsExtraMapsPrompted", true);
    Util::setSettings ({{"projectionId", written}, {"projectionCX", 12.5},
                        {"projectionCY", cy}, {"projectionScale", 60}});
    MainWindow window (mapSize.width (), mapSize.height ());
    const Projection *shown = window.findChild<Terrain *> ()->getProjection ();
    double x, y;
    shown->screen2map (shown->getW ()/2, shown->getH ()/2, &x, &y);
    QVERIFY2 (std::fabs (x - 12.5) < 0.1 && std::fabs (y - lat) < 0.1,
              qPrintable (QString ("%1 %2").arg (x).arg (y)));
    QCOMPARE (dynamic_cast<const Projection_ZYGRIB *> (shown) != nullptr,
              projection == Projection::PROJ_ZYGRIB);
    if (written == -1)
        QCOMPARE (Util::getSetting ("projectionId", -1).toInt (), projection);
    Util::setSetting ("projectionId", -1);
}

//-------------------------------------------------------------------------------
void TestRendering::areaIsShownWhole_data ()
{
    QTest::addColumn<int> ("id");
    QTest::addColumn<QRectF> ("area");          // lon, lat, width, height
    const QRectF med (-6, 30, 42, 16), dateLine (170, -30, 30, 20), world (-180, -90, 360, 180);
    for (int id : {int (Projection::PROJ_MERCATOR), int (Projection::PROJ_MILLER),
                   int (Projection::PROJ_CENTRAL_CYL), int (Projection::PROJ_EQU_CYL)}) {
        QTest::addRow ("%d, Mediterranean", id) << id << med;
        QTest::addRow ("%d, date line", id) << id << dateLine;
        QTest::addRow ("%d, world", id) << id << world;
    }
}

void TestRendering::areaIsShownWhole ()
{
    QFETCH (int, id);
    QFETCH (QRectF, area);
    useProjection (id);
    proj->setVisibleArea (area.left (), area.top (), area.right (), area.bottom ());
    map->setProjection (proj.get ());
    double x0, y0, x1, y1;
    proj->getVisibleArea (&x0, &y0, &x1, &y1);
    // All of it, and touching at least two sides of the window
    QVERIFY (x1 - x0 >= area.width () - 0.1);
    QVERIFY (y1 >= std::min (area.bottom (), 71.0) - 0.1);
    QVERIFY (y0 <= std::max (area.top (), -71.0) + 0.1);
    QVERIFY (std::abs (std::remainder ((x0 + x1)/2 - area.center ().x (), 360)) < 1);
    QVERIFY (proj->getScale () > 1);
    // The world is not repeated beside itself when Mercator makes the poles very high.
    if (id == Projection::PROJ_MERCATOR)
        QVERIFY (x1 - x0 < 1.2*area.width ());
}

//-------------------------------------------------------------------------------
// The grid ends at 355 E: the next column is the first one.
void TestRendering::valuesAcrossGreenwich ()
{
    openForecast ();
    GriddedReader *reader = map->getGriddedPlotter ()->getReader ();
    GriddedRecord *rec = reader->getRecord (temperature, reader->getFirstDate ());
    QVERIFY (rec != nullptr);
    for (double lon : {-179.0, -90.0, -5.0, -4.0, -2.5, -0.1, 0.0, 0.1, 2.5,
                       90.0, 179.9, 355.0, 357.5, 359.9})
        for (double lat : {-60.0, 0.0, 45.0}) {
            const double value = rec->getInterpolatedValue (lon, lat, true);
            const double expected = 283.15 + 20*wave (lon, lat);
            QVERIFY2 (std::fabs (value - expected) < 0.3,
                      qPrintable (QString ("lon %1 lat %2: %3 instead of %4")
                            .arg (lon).arg (lat).arg (value).arg (expected)));
        }
}

// The highest pressure is on the Greenwich meridian: its isobars are closed
// curves that cross it twice, with no gap.
void TestRendering::isobarsAcrossGreenwich ()
{
    openForecast ();
    GriddedReader *reader = map->getGriddedPlotter ()->getReader ();
    GriddedRecord *rec = reader->getRecord (pressure, reader->getFirstDate ());
    QVERIFY (rec != nullptr);
    IsoLine line (103000, rec, 1, 1);
    const double r = qRadiansToDegrees (std::acos (1700.0/2500.0));
    int west = 0, east = 0;
    for (const Segment *s : line.segments ()) {
        QVERIFY (std::fabs (s->px1 - s->px2) <= 5.01);   // one cell
        for (double lon : {(s->px1 + s->px2)/2}) {
            lon = std::remainder (lon, 360.0);
            QVERIFY (std::fabs (lon) < r + 1);
            if (lon < 0 && lon > -5)
                west ++;
            if (lon > 0 && lon < 5)
                east ++;
        }
    }
    QVERIFY (east >= 2);
    QCOMPARE (west, east);
}

void TestRendering::isobarStepFollowsTheScale ()
{
    MapDrawer drawer (gshhs);
    Projection_ZYGRIB world (1200, 700, 0, 0, 3.3);
    Projection_ZYGRIB country (1200, 700, 10, 45, 60);
    QCOMPARE (drawer.visibleIsolineStep (4, 8, &world), 8.0);
    QCOMPARE (drawer.visibleIsolineStep (4, 8, &country), 4.0);
    // Never denser than what the user asked for.
    QCOMPARE (drawer.visibleIsolineStep (10, 8, &world), 10.0);
}

//-------------------------------------------------------------------------------
void TestRendering::coloursCoverTheWholeWorld_data ()
{
    QTest::addColumn<bool> ("openGL");
    QTest::newRow ("raster") << false;
    QTest::newRow ("OpenGL") << true;
}

// Greenwich in the middle of the view: no strip of bare map, and warm
// colours in the centre, cold ones at the sides.
void TestRendering::coloursCoverTheWholeWorld ()
{
    QFETCH (bool, openGL);
    if (openGL && ! mapGLContextAvailable ())
        QSKIP ("no OpenGL 3.3 here");
    openForecast ();
    map->setColorMapData (temperature);
    map->setDrawIsobars (false);
    map->setDrawWindArrows (false);
    map->setDrawLonLatGrid (false);
    view (0, 0, 4);
    const QImage image = shot (openGL);

    GriddedPlotter *plotter = map->getGriddedPlotter ();
    const double ratio = double (image.width ())/mapSize.width ();
    int checked = 0, wrong = 0;
    for (int x = 5; x < mapSize.width (); x += 5)
        for (int y = 130; y < mapSize.height ()-20; y += 15) {
            double lon, lat;
            proj->screen2map (x, y, &lon, &lat);
            const QRgb expected = plotter->getDataCodeColor
                    (temperature, 283.15 + 20*wave (lon, lat), true);
            checked ++;
            if (! isClose (image.pixelColor (int ((x+0.5)*ratio), int ((y+0.5)*ratio)),
                           QColor (expected), 12))
                wrong ++;       // coasts and borders are drawn over the colours
        }
    QVERIFY2 (wrong < checked/8,
              qPrintable (QString ("%1 of %2 points").arg (wrong).arg (checked)));
}

// On a high density screen the map must not be a small one made larger.
void TestRendering::mapUsesEveryPixelOfTheScreen ()
{
    view (12, 42, 30);
    const QImage image = shot (false);
    const int ratio = qRound (map->devicePixelRatioF ());
    QCOMPARE (image.size (), mapSize*ratio);
    if (ratio == 1)
        QSKIP ("this screen has one pixel per point");
    qint64 edges = 0, inside = 0;
    for (int y = 0; y < image.height (); y++)
        for (int x = 0; x+1 < image.width (); x++)
            if (image.pixel (x, y) != image.pixel (x+1, y)) {
                if (x % ratio == ratio-1)
                    edges ++;
                else
                    inside ++;
            }
    QVERIFY2 (inside > edges*(ratio-1)*0.8,
              qPrintable (QString ("%1 changes inside the blocks, %2 between")
                          .arg (inside).arg (edges)));
}

//-------------------------------------------------------------------------------
void TestRendering::openGLMatchesRaster_data ()
{
    QTest::addColumn<bool> ("forecast");
    QTest::addColumn<int> ("colours");
    QTest::addColumn<double> ("lon");
    QTest::addColumn<double> ("lat");
    QTest::addColumn<double> ("scale");
    QTest::addColumn<int> ("projection");
    const int wind = DataCode (GRB_PRV_WIND_XY2D, LV_ABOV_GND, 10).toInt32 ();
    const int temp = temperature.toInt32 ();
    const int zygrib = Projection::PROJ_ZYGRIB;
    QTest::newRow ("empty map") << false << 0 << 12.0 << 42.0 << 20.0 << zygrib;
    QTest::newRow ("Antarctica") << false << 0 << 0.0 << -60.0 << 4.0 << zygrib;
    QTest::newRow ("wind") << true << wind << 12.0 << 42.0 << 20.0 << zygrib;
    QTest::newRow ("temperature") << true << temp << 12.0 << 42.0 << 20.0 << zygrib;
    QTest::newRow ("temperature, world") << true << temp << 0.0 << 10.0 << 3.0 << zygrib;
    QTest::newRow ("Mercator") << true << temp << 0.0 << 10.0 << 2.0
                               << int (Projection::PROJ_MERCATOR);
    QTest::newRow ("Miller") << true << temp << 0.0 << 10.0 << 2.0
                             << int (Projection::PROJ_MILLER);
}

void TestRendering::openGLMatchesRaster ()
{
    QFETCH (bool, forecast);
    QFETCH (int, colours);
    QFETCH (double, lon);
    QFETCH (double, lat);
    QFETCH (double, scale);
    QFETCH (int, projection);
    if (! mapGLContextAvailable ())
        QSKIP ("no OpenGL 3.3 here");
    if (forecast) {
        openForecast ();
        map->setColorMapData (DataCode (uint32_t (colours)));
        map->setDrawIsobars (true);
        // The arrows start from another corner: same ones, a few pixels away.
        map->setDrawWindArrows (false);
    }
    useProjection (projection);
    view (lon, lat, scale);
    const QImage raster = shot (false);
    const QImage openGL = shot (true);
    QVERIFY (map->isUsingOpenGL ());
    QCOMPARE (openGL.size (), raster.size ());
    const double part = differentPart (blocks (raster), blocks (openGL), 24);
    if (part >= 0.03) {
        const QString name = QDir::temp ().filePath (QString ("xygrib-%1-")
                        .arg (QTest::currentDataTag ()).replace (' ', '_'));
        raster.save (name + "raster.png");
        openGL.save (name + "opengl.png");
    }
    QVERIFY2 (part < 0.03, qPrintable (QString ("%1 % of the map is different")
                                       .arg (100*part, 0, 'f', 1)));
}

//-------------------------------------------------------------------------------
// The seabed is switched on and off whatever is on the map, that stays as it was.
//-------------------------------------------------------------------------------
void TestRendering::depthsGoWithTheWeather_data ()
{
    QTest::addColumn<bool> ("forecast");
    QTest::addColumn<bool> ("colours");
    QTest::addColumn<bool> ("openGL");
    for (bool openGL : { false, true }) {
        const char *renderer = openGL ? "OpenGL" : "raster";
        QTest::addRow ("%s, no file", renderer) << false << false << openGL;
        QTest::addRow ("%s, isobars", renderer) << true << false << openGL;
        QTest::addRow ("%s, colours and isobars", renderer) << true << true << openGL;
    }
}

void TestRendering::depthsGoWithTheWeather ()
{
    QFETCH (bool, forecast);
    QFETCH (bool, colours);
    QFETCH (bool, openGL);
    if (openGL && ! mapGLContextAvailable ())
        QSKIP ("no OpenGL 3.3 here");
    QImage sea (256, 256, QImage::Format_RGB32);
    sea.fill (QColor (40, 80, 160));
    QByteArray tile;
    QBuffer buffer (&tile);
    QVERIFY (buffer.open (QIODevice::WriteOnly) && sea.save (&buffer, "PNG"));
    FakeNetwork network;
    network.files = { { "tiles.emodnet-bathymetry.eu", tile } };
    QTemporaryDir disk;
    DepthLayer depths (&network, disk.path ());
    map->setDepthLayer (&depths);

    if (forecast) {
        openForecast ();
        map->setColorMapData (colours ? temperature : DataCode ());
        map->setDrawIsobars (true);
        map->setDrawWindArrows (false);
    }
    view (-30, 30, 8);                              // the Atlantic
    const QImage before = shot (openGL);
    QCOMPARE (map->isUsingOpenGL (), openGL);
    QVERIFY (network.asked.isEmpty ());

    depths.setDepths (true);
    shot (openGL);                                  // the tiles are asked
    QTest::qWait (500);
    const QImage with = shot (openGL);
    QVERIFY (! network.asked.isEmpty ());
    QVERIFY (differentPart (before, with, 8) > 0.6);
    const QColor a = before.pixelColor (before.width ()/3, before.height ()/3);
    const QColor b = with.pixelColor (with.width ()/3, with.height ()/3);
    if (colours)        // the same colour, darker
        QVERIFY (b.lightness () < a.lightness () && qAbs (a.hslHue () - b.hslHue ()) < 8);

    depths.setDepths (false);
    const QImage after = shot (openGL);
    QVERIFY (differentPart (before, after, 2) < 0.001);
    map->setDepthLayer (nullptr);
}

//-------------------------------------------------------------------------------
int main (int argc, char **argv)
{
    // An empty home for the settings, before anything reads them.
    QTemporaryDir home;
    for (const char *dir : {"XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME"})
        qputenv (dir, home.path ().toUtf8 ());
    QCoreApplication::setAttribute (Qt::AA_ShareOpenGLContexts);
    QApplication app (argc, argv);
    if (mapGLContextAvailable ())
        QSurfaceFormat::setDefaultFormat (mapGLCanvasFormat ());
    TestRendering test;
    return QTest::qExec (&test, argc, argv);
}
//-------------------------------------------------------------------------------
// What the mouse can move over the map: the map stays where it is.
//-------------------------------------------------------------------------------
void TestRendering::handlesComeBeforeTheMap ()
{
    struct Handle : MapHandles
    {
        QStringList calls;
        bool isHandle (const Projection *, const QPointF &p) const override {return p.x () < 100;}
        bool grab (const Projection *p, const QPointF &m) override
        {
            return isHandle (p, m);
        }
        void dragTo (const Projection *, const QPointF &m) override
        {
            calls << QString::number (m.x ());
        }
        void drop (bool moved) override {calls << (moved ? "moved" : "click");}
    } handle;
    openForecast ();
    map->setHandles (&handle);
    map->setMouseLeftSelect (false);
    const auto drag = [&] (const QPoint &from, const QPoint &to) {
        const double x = proj->getCX ();
        QTest::mousePress (map.get (), Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove (map.get (), to);
        QTest::mouseRelease (map.get (), Qt::LeftButton, Qt::NoModifier, to);
        return proj->getCX () != x;
    };
    QVERIFY (! drag ({50, 50}, {150, 60}));
    QCOMPARE (handle.calls.join (' '), "150 moved");
    handle.calls.clear ();
    QVERIFY (! drag ({50, 50}, {-40, 60}));             // never outside the map
    QCOMPARE (handle.calls.join (' '), "0 moved");
    handle.calls.clear ();
    QVERIFY (! drag ({50, 50}, {51, 51}));
    QCOMPARE (handle.calls.join (' '), "click");
    handle.calls.clear ();
    QVERIFY (drag ({150, 50}, {50, 60}));               // the map, also over a handle
    QVERIFY (handle.calls.isEmpty ());
    map->setPickingPoint (true);                        // the click is for a point
    drag ({50, 50}, {51, 51});
    QVERIFY (handle.calls.isEmpty ());
    map->setPickingPoint (false);
    map->setHandles (nullptr);
}

//-------------------------------------------------------------------------------
// The weather table draws with the data of the file it was opened on.
//-------------------------------------------------------------------------------
void TestRendering::tableClosesWithItsFile_data ()
{
    QTest::addColumn<bool> ("another");
    QTest::newRow ("another file is opened") << true;
    QTest::newRow ("the file is closed") << false;
}

void TestRendering::tableClosesWithItsFile ()
{
    QFETCH (bool, another);
    const auto tables = [] {
        int nb = 0;
        for (const QWidget *widget : QApplication::topLevelWidgets ())
            if (qobject_cast<const MeteoTableDialog *> (widget) != nullptr)
                nb++;
        return nb;
    };
    Util::setSetting ("gshhsExtraMapsPrompted", true);
    MainWindow window (mapSize.width (), mapSize.height ());
    window.show ();
    window.openMeteoDataFile (forecastFile ());
    Terrain *terrain = window.findChild<Terrain *> ();
    QVERIFY (terrain != nullptr);
    QTest::mouseClick (terrain, Qt::LeftButton, Qt::KeyboardModifiers (),
                       terrain->rect ().center ());
    QVERIFY (QMetaObject::invokeMethod (&window, "slotOpenMeteotable"));
    QCOMPARE (tables (), 1);
    if (another)
        window.openMeteoDataFile (forecastFile ());
    else
        QVERIFY (QMetaObject::invokeMethod (&window, "slotFile_Close"));
    QCOMPARE (tables (), 0);
}

//-------------------------------------------------------------------------------
// While the pictures are drawn a point of interest is deleted, and the dates of the file change.
// At the end the map still shows its own time.
void TestRendering::animationIsNotDisturbed ()
{
    QCOMPARE (map->loadMeteoDataFile (QStringLiteral (XYGRIB_SOURCE_DIR "/tests/data/storm.grb"), false),
              DATATYPE_GRIB);
    GriddedPlotter *plotter = map->getGriddedPlotter ();
    const std::set<time_t> dates = *plotter->getListDates ();
    QVERIFY (dates.size () > 2);
    const time_t shown = *std::next (dates.begin ());
    map->setCurrentDate (shown);

    QPointer<POI> poi = new POI (1, "here", 12, 42, proj.get (), map.get (), map.get ());
    QTimer::singleShot (0, map.get (), [&] {
        delete poi;
        plotter->duplicateMissingWaveRecords (true);
    });
    QPointer<GribAnimator> animator = new GribAnimator (map.get ());
    QVERIFY (poi == nullptr);
    QCOMPARE (map->getCurrentDate (), shown);
    animator->close ();
    QCoreApplication::sendPostedEvents (nullptr, QEvent::DeferredDelete);
    QVERIFY (animator == nullptr);
}

//-------------------------------------------------------------------------------
// The first thing done with the program can be a click in a menu.
//-------------------------------------------------------------------------------
void TestRendering::optionsOfTheMapWithoutAFile ()
{
    Util::setSetting ("gshhsExtraMapsPrompted", true);
    MainWindow window (mapSize.width (), mapSize.height ());
    window.show ();
    MenuBar *bar = window.findChild<MenuBar *> ();
    QVERIFY (bar != nullptr);
    QList<QAction *> found;
    const std::function<void (const QMenu *)> look = [&] (const QMenu *menu) {
        for (QAction *action : menu->actions ()) {
            if (action->menu () != nullptr)
                look (action->menu ());
            else if (action->isCheckable () && action->isEnabled ())
                found << action;
        }
    };
    for (const QMenu *menu : { bar->menuColorMap, bar->menuAltitude, bar->menuIsolines })
        look (menu);
    QVERIFY (found.contains (bar->acView_WindArrowsOnGribGrid));
    for (QAction *action : std::as_const (found)) {
        action->trigger ();
        QCoreApplication::processEvents ();
        action->trigger ();
    }
}

