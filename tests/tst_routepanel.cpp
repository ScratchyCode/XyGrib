#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QMainWindow>
#include <QPushButton>
#include <QSpinBox>
#include <QtTest>
#include <cmath>

#include "AngleSpinBox.h"
#include "DepthLayer.h"
#include "FakeNetwork.h"
#include "Font.h"
#include "GribPlot.h"
#include "GribReader.h"
#include "Projection.h"
#include "RoutePanel.h"
#include "Settings.h"
#include "TileCache.h"
#include "Util.h"
#include "tst_routepanel.h"

using namespace SailRoute;

namespace {

const double HOUR = 3600;

bool close (double a, double b, double tolerance)
{
    if (std::fabs (a - b) <= tolerance)
        return true;
    qWarning ("%f instead of %f", a, b);
    return false;
}

template <class Button>
Button * buttonWith (const QWidget *widget, const QString &text, int number = 0)
{
    for (Button *button : widget->findChildren<Button *> ())
        if (button->text () == text && number-- == 0)
            return button;
    return nullptr;
}
QComboBox * comboWith (const QWidget *widget, const QString &item)
{
    for (QComboBox *combo : widget->findChildren<QComboBox *> ())
        if (combo->findText (item) >= 0)
            return combo;
    return nullptr;
}
QString texts (const QWidget *widget)
{
    QStringList list;
    for (const QLabel *label : widget->findChildren<QLabel *> ())
        list << label->text ();
    return list.join ('\n');
}

// A click on "Choose on the map" and then on the map.
void choose (RoutePanel &panel, double lon, double lat, bool destination = false)
{
    QPushButton *button = buttonWith<QPushButton> (&panel, "Choose on the map",
                                                   destination ? 1 : 0);
    QVERIFY (button);
    button->setChecked (true);
    panel.pointPicked (lon, lat);
}

//---------------------------------------------------------------------------
// Web maps whose colours tell the place: red grows towards east, green towards
// south, the whole world from 0 to 255.
//---------------------------------------------------------------------------
class TileNetwork : public QNetworkAccessManager
{
    public:
        QStringList asked;
        int  status = 200;          // 0: no network

    protected:
        QNetworkReply * createRequest (Operation, const QNetworkRequest &request,
                                       QIODevice *) override
        {
            const QString url = request.url ().toString ();
            asked << url;
            if (status != 200)
                return new FakeReply (request, status, "", this, status == 0);
            static const QRegularExpression place ("/(\\d+)/(\\d+)/(\\d+)\\.png$");
            const QRegularExpressionMatch m = place.match (url);
            QImage image (256, 256, QImage::Format_ARGB32);
            image.fill (Qt::transparent);           // isobaths: none here
            if (m.hasMatch ()) {
                const double count = 1 << m.captured (1).toInt ();
                for (int j = 0; j < 256; j++)
                    for (int i = 0; i < 256; i++) {
                        const double x = (m.captured (2).toInt () + (i + 0.5)/256) / count;
                        const double y = (m.captured (3).toInt () + (j + 0.5)/256) / count;
                        image.setPixel (i, j, qRgb (int (255*x + 0.5), int (255*y + 0.5), 200));
                    }
            }
            QByteArray data;
            QBuffer buffer (&data);
            buffer.open (QIODevice::WriteOnly);
            image.save (&buffer, "PNG");
            return new FakeReply (request, 200, data, this);
        }
};

const QSize mapSize (500, 360);

QImage drawn (DepthLayer &depths, const Projection *proj, bool overWeather = false)
{
    QImage image (mapSize, QImage::Format_ARGB32_Premultiplied);
    image.fill (Qt::transparent);
    QPainter pnt (&image);
    depths.draw (pnt, proj, overWeather);
    return image;
}
bool isEmpty (const QImage &image)
{
    for (int j = 0; j < image.height (); j++)
        for (int i = 0; i < image.width (); i++)
            if (qAlpha (image.pixel (i, j)) != 0)
                return false;
    return true;
}

// Draws until all that is needed arrived.
QImage drawnAtLast (DepthLayer &depths, const Projection *proj, TileNetwork &network)
{
    qsizetype before = -1;
    QImage image;
    while (before != network.asked.size ()) {
        before = network.asked.size ();
        image = drawn (depths, proj);
        QTest::qWait (400);
    }
    return drawn (depths, proj);
}

} // namespace

//---------------------------------------------------------------------------
void TestRoutePanel::initTestCase ()
{
    Settings::initializeSettingsDir ();
    QVERIFY2 (Settings::getSettingsDir ().startsWith (qEnvironmentVariable ("XDG_CONFIG_HOME")),
              "the tests must not touch the settings of the user");
    Settings::setUserSetting ("appDataDir", QStringLiteral (XYGRIB_SOURCE_DIR));
    QVERIFY (Settings::findAppDataDir ());
    Font::loadAllFonts ();
}

std::unique_ptr<GribPlot> TestRoutePanel::openWind () const
{
    auto plot = std::make_unique<GribPlot> ();
    plot->loadFile (QStringLiteral (XYGRIB_SOURCE_DIR "/tests/data/sailing.grb"), nullptr, 100);
    return plot;
}

// Each test starts with a panel never used.
void TestRoutePanel::init ()
{
    Util::setSettings ({ { "route_toDestination", false }, { "route_heading", 90 },
                         { "route_hours", 12 }, { "route_speed", 5 },
                         { "route_useCurrent", true }, { "route_path", int (Plan::GREAT_CIRCLE) },
                         { "route_propulsion", int (Plan::SAIL) }, { "route_engineBelow", 3 },
                         { "route_compareRhumbLine", false },
                         { "route_hasDeparture", false }, { "route_hasDestination", false } });
}

//---------------------------------------------------------------------------
void TestRoutePanel::readsAngles_data ()
{
    QTest::addColumn<QString> ("text");
    QTest::addColumn<bool> ("latitude");
    QTest::addColumn<double> ("angle");             // 999: refused
    QTest::newRow ("minutes")       << "43°30.5'N" << true << 43 + 30.5/60;
    QTest::newRow ("seconds")       << "43 30 36 n" << true << 43.51;
    QTest::newRow ("letter before") << "S43.5" << true << -43.5;
    QTest::newRow ("comma")         << "43,5" << true << 43.5;
    QTest::newRow ("sign")          << "-9.25" << false << -9.25;
    QTest::newRow ("west")          << "009°15.00'W" << false << -9.25;
    QTest::newRow ("ovest")         << "9 15 O" << false << -9.25;
    QTest::newRow ("zero")          << "0" << true << 0.0;
    QTest::newRow ("too far")       << "91" << true << 999.0;
    QTest::newRow ("wrong letter")  << "43 E" << true << 999.0;
    QTest::newRow ("60 minutes")    << "43 60" << true << 999.0;
    QTest::newRow ("decimals first") << "43.5 30" << true << 999.0;
    QTest::newRow ("words")         << "Genova" << true << 999.0;
    QTest::newRow ("nothing")       << "" << true << 999.0;
}

void TestRoutePanel::readsAngles ()
{
    QFETCH (QString, text);
    QFETCH (bool, latitude);
    QFETCH (double, angle);
    bool ok = false;
    const double a = AngleSpinBox::parse (text, latitude ? AngleSpinBox::LATITUDE
                                                         : AngleSpinBox::LONGITUDE, &ok);
    QCOMPARE (ok, angle != 999);
    if (ok)
        QVERIFY (close (a, angle, 1e-9));
}

void TestRoutePanel::writesAngles_data ()
{
    QTest::addColumn<double> ("angle");
    QTest::addColumn<bool> ("latitude");
    QTest::addColumn<QString> ("text");
    QTest::newRow ("north")     << 43.5 << true << "43°30.00'N";
    QTest::newRow ("south")     << -3.0125 << true << "03°00.75'S";
    QTest::newRow ("west")      << -9.25 << false << "009°15.00'W";
    QTest::newRow ("rounded")   << 9.99999 << false << "010°00.00'E";
    QTest::newRow ("zero")      << -0.00001 << false << "000°00.00'E";
}

void TestRoutePanel::writesAngles ()
{
    QFETCH (double, angle);
    QFETCH (bool, latitude);
    QFETCH (QString, text);
    const auto kind = latitude ? AngleSpinBox::LATITUDE : AngleSpinBox::LONGITUDE;
    QCOMPARE (AngleSpinBox::format (angle, kind), text);
    AngleSpinBox box (kind);                        // back to the same value
    box.setValue (angle);
    QCOMPARE (box.text (), text);
}

//---------------------------------------------------------------------------
void TestRoutePanel::recommendsAModel_data ()
{
    QTest::addColumn<Position> ("from");
    QTest::addColumn<Position> ("to");
    QTest::addColumn<double> ("inHours");           // the departure
    QTest::addColumn<QString> ("model");
    const Position genova {8.9, 44.3}, palma {2.6, 39.5}, azores {-28.6, 38.5};
    QTest::newRow ("Mediterranean") << genova << palma << 5.0 << "ICON-EU";
    QTest::newRow ("in a week")     << genova << palma << 7*24.0 << "ECMWF";
    QTest::newRow ("Atlantic")      << palma << azores << 5.0 << "ECMWF";
}

void TestRoutePanel::recommendsAModel ()
{
    QFETCH (Position, from);
    QFETCH (Position, to);
    QFETCH (double, inHours);
    QFETCH (QString, model);
    const double now = 1.8e9;
    Plan plan;
    plan.mode = Plan::TO_DESTINATION;
    plan.from = from;
    plan.to = to;
    plan.speed = 6;
    plan.departure = now + inHours*HOUR;
    const Route route = compute (plan, RoughBoat (9, HULL_CRUISING), Sampler (), Sampler ());
    QCOMPARE (RoutePanel::recommendedModel (route, now), model);
    QCOMPARE (RoutePanel::recommendedModel (Route (), now), QString ());
}

//===========================================================================
// Panel
//===========================================================================
void TestRoutePanel::routeIsThereOnlyWithThePanel ()
{
    QMainWindow window;
    RoutePanel panel (&window);
    panel.hide ();                                  // until it is asked for
    choose (panel, 9, 43);
    QTest::qWait (100);
    QVERIFY (panel.routeLayer ()->isEmpty ());

    window.addDockWidget (Qt::RightDockWidgetArea, &panel);
    window.show ();
    panel.show ();
    QTRY_VERIFY (! panel.routeLayer ()->isEmpty ());
    panel.hide ();
    QTRY_VERIFY (panel.routeLayer ()->isEmpty ());
    panel.show ();
    QTRY_VERIFY (! panel.routeLayer ()->isEmpty ());

    buttonWith<QPushButton> (&panel, "Clear the route")->click ();
    QTRY_VERIFY (panel.routeLayer ()->isEmpty ());
    QVERIFY (texts (&panel).contains ("Choose"));   // what to do now
}

//---------------------------------------------------------------------------
void TestRoutePanel::everyChangeIsCalculated ()
{
    QMainWindow window;
    RoutePanel panel (&window);
    window.addDockWidget (Qt::RightDockWidgetArea, &panel);
    window.show ();
    panel.show ();
    choose (panel, 9, 43);
    QTRY_VERIFY (! panel.currentRoute ().empty ());

    QSpinBox *heading = nullptr, *hours = nullptr;
    for (QSpinBox *box : panel.findChildren<QSpinBox *> ()) {
        if (box->suffix () == "°")
            heading = box;
        else if (box->suffix () == " h")
            hours = box;
    }
    auto *speed = panel.findChild<QDoubleSpinBox *> ("speed");
    QVERIFY (heading && hours && speed);
    QSignalSpy changes (&panel, &RoutePanel::routeChanged);
    heading->setValue (0);
    hours->setValue (10);
    speed->setValue (6);
    QTRY_COMPARE (changes.size (), 1);              // the three at once
    const Position end = panel.currentRoute ().track.back ().position;
    QVERIFY (close (end.lat, 44, 1e-6));
    QVERIFY (close (end.lon, 9, 1e-6));
    heading->setValue (180);
    QTRY_COMPARE (changes.size (), 2);
    QVERIFY (close (panel.currentRoute ().track.back ().position.lat, 42, 1e-6));
}

//---------------------------------------------------------------------------
void TestRoutePanel::departureThenDestination ()
{
    QMainWindow window;
    RoutePanel panel (&window);
    window.addDockWidget (Qt::RightDockWidgetArea, &panel);
    window.show ();
    panel.show ();
    QSignalSpy picking (&panel, &RoutePanel::pickingPoint);
    comboWith (&panel, "From A to B")->setCurrentIndex (1);
    choose (panel, 9, 43);
    // the next click is for the destination, without another button
    QVERIFY (buttonWith<QPushButton> (&panel, "Choose on the map", 1)->isChecked ());
    QVERIFY (picking.last ()[0].toBool ());
    QTest::qWait (100);
    QVERIFY (panel.currentRoute ().empty ());
    panel.pointPicked (6 + 360, 41);                // a map one turn away
    QTRY_VERIFY (! panel.currentRoute ().empty ());
    QVERIFY (! picking.last ()[0].toBool ());
    const Position end = panel.currentRoute ().track.back ().position;
    QVERIFY (close (end.lon, 6, 1e-6));
    QVERIFY (close (end.lat, 41, 1e-6));
    panel.pointPicked (0, 0);                       // a click for something else
    QTest::qWait (100);
    QVERIFY (close (panel.currentRoute ().track.back ().position.lon, 6, 1e-6));
}

//---------------------------------------------------------------------------
// Two lines between the same places: one is drawn, the other compared.
//---------------------------------------------------------------------------
void TestRoutePanel::linesToTheDestination ()
{
    QMainWindow window;
    RoutePanel panel (&window);
    window.addDockWidget (Qt::RightDockWidgetArea, &panel);
    window.show ();
    panel.show ();
    comboWith (&panel, "From A to B")->setCurrentIndex (1);
    choose (panel, -9.5, 38.6);
    panel.pointPicked (-73.8, 40.4);
    QTRY_VERIFY (! panel.currentRoute ().empty ());
    QVERIFY (close (panel.currentRoute ().miles, 2911, 2));
    QVERIFY (! texts (&panel).contains ("(dashed)"));
    buttonWith<QCheckBox> (&panel, "Show the other line too")->setChecked (true);
    QTRY_VERIFY (texts (&panel).contains ("Rhumb line (dashed): 2,978"));

    QComboBox *line = comboWith (&panel, "Rhumb line (constant heading)");
    line->setCurrentIndex (1);
    QTRY_VERIFY (texts (&panel).contains ("Great circle (dashed): 2,910"));
    QVERIFY (close (panel.currentRoute ().miles, 2979, 2));
    const auto &track = panel.currentRoute ().track;
    QVERIFY (close (track.front ().heading, track.back ().heading, 1e-6));
    line->setCurrentIndex (0);
}

//---------------------------------------------------------------------------
void TestRoutePanel::sailsAndEngine ()
{
    const std::unique_ptr<GribPlot> plot = openWind ();
    QMainWindow window;
    RoutePanel panel (&window);
    window.addDockWidget (Qt::RightDockWidgetArea, &panel);
    window.show ();
    panel.show ();
    QComboBox *propulsion = comboWith (&panel, "Sails and engine");
    auto *speed = panel.findChild<QDoubleSpinBox *> ("speed");
    auto *engineBelow = panel.findChild<QDoubleSpinBox *> ("engineBelow");
    QVERIFY (propulsion && speed && engineBelow);
    // Sails only, but without a file there is only the speed written.
    QVERIFY (texts (&panel).contains ("Without forecast:"));
    choose (panel, 8, 42);
    QTRY_VERIFY (! panel.currentRoute ().empty ());
    QVERIFY (close (panel.currentRoute ().miles, 60, 1e-6));
    QVERIFY (texts (&panel).contains ("without it the speed is the one written, 5"));

    plot->setCurrentDate (*plot->getListDates ()->begin ());
    panel.setPlotter (plot.get ());
    QTRY_VERIFY (panel.currentRoute ().track.front ().wind.known);
    QVERIFY (panel.currentRoute ().track.front ().speed != 5);
    QVERIFY (! engineBelow->isEnabled ());

    propulsion->setCurrentIndex (propulsion->findText ("Sails and engine"));
    engineBelow->setValue (0);
    QTRY_VERIFY (texts (&panel).contains ("Engine: not needed"));
    QVERIFY (engineBelow->isEnabled ());
    QVERIFY (texts (&panel).contains ("With the engine:"));
    engineBelow->setValue (60);
    speed->setValue (20);
    QTRY_VERIFY (texts (&panel).contains ("Engine: <b>"));
    QVERIFY (close (panel.currentRoute ().hoursOfEngine, 12, 0.01));
    QVERIFY (texts (&panel).contains ("With the sails only: "));

    propulsion->setCurrentIndex (propulsion->findText ("Constant speed"));
    QTRY_VERIFY (! texts (&panel).contains ("Engine: <b>"));
    QVERIFY (texts (&panel).contains ("With the sails only: "));
    QCOMPARE (panel.currentRoute ().hoursOfEngine, 0.0);
    QCOMPARE (panel.currentRoute ().track.front ().speed, 20.0);
}

//---------------------------------------------------------------------------
void TestRoutePanel::eachPropulsionHasItsColour ()
{
    const std::unique_ptr<GribPlot> plot = openWind ();
    QMainWindow window;
    RoutePanel panel (&window);
    window.addDockWidget (Qt::RightDockWidgetArea, &panel);
    window.show ();
    panel.show ();
    Projection_ZYGRIB proj (mapSize.width (), mapSize.height (), 8.4, 42, 300);
    // The line, away from its marks (the edges are smooth: a pixel near there)
    const auto hasColour = [&] (RouteLayer::Section section) {
        QImage image (mapSize, QImage::Format_ARGB32_Premultiplied);
        image.fill (Qt::white);
        QPainter pnt (&image);
        panel.routeLayer ()->draw (pnt, &proj, 0);
        pnt.end ();
        const Position &p = panel.currentRoute ().track [15].position;
        int x, y;
        proj.map2screen (p.lon, p.lat, &x, &y);
        for (int j = y-2; j <= y+2; j++)
            for (int i = x-2; i <= x+2; i++)
                if (image.pixelColor (i, j) == RouteLayer::colorOf (section))
                    return true;
        return false;
    };
    comboWith (&panel, "number of legs")->setCurrentIndex (0);      // no waypoints
    choose (panel, 8, 42);
    QTRY_VERIFY (! panel.currentRoute ().empty ());
    QVERIFY (texts (&panel).contains ("Without a forecast: <b>12 h"));

    // Wind from 350° at the departure
    QSpinBox *heading = nullptr;
    for (QSpinBox *box : panel.findChildren<QSpinBox *> ())
        if (box->suffix () == "°")
            heading = box;
    QVERIFY (heading);
    plot->setCurrentDate (*plot->getListDates ()->begin ());
    panel.setPlotter (plot.get ());
    QTRY_VERIFY (panel.currentRoute ().track.front ().wind.known);
    QVERIFY (hasColour (RouteLayer::SAILING));
    QVERIFY (texts (&panel).contains ("Under sail: <b>"));
    QVERIFY (texts (&panel).contains ("Wind that the boat meets: "));
    for (int ahead : { 5, 190 }) {
        heading->setValue (ahead);
        QTRY_COMPARE (panel.currentRoute ().track.front ().heading, double (ahead));
        QVERIFY (hasColour (RouteLayer::WIND_AHEAD_OR_BEHIND));
        QVERIFY (texts (&panel).contains ("Wind ahead or right behind: <b>"));
    }
    // Close hauled, but higher than the boat points well: it tacks
    heading->setValue (48);
    QTRY_COMPARE (panel.currentRoute ().track.front ().heading, 48.0);
    QVERIFY (panel.currentRoute ().track [15].twa > 35);
    QVERIFY (hasColour (RouteLayer::TACKING));
    QVERIFY (texts (&panel).contains ("With tacks or gybes: <b>"));
    for (const Point &p : panel.currentRoute ().track) {
        const RouteLayer::Section section = RouteLayer::sectionOf (p);
        QCOMPARE (section == RouteLayer::SAILING, ! p.zigzag && p.twa >= 35 && p.twa <= 165);
        QCOMPARE (section == RouteLayer::TACKING, p.zigzag && p.twa >= 35 && p.twa <= 165);
    }
    QComboBox *propulsion = comboWith (&panel, "Sails and engine");
    propulsion->setCurrentIndex (propulsion->findText ("Sails and engine"));
    panel.findChild<QDoubleSpinBox *> ("engineBelow")->setValue (60);
    panel.findChild<QDoubleSpinBox *> ("speed")->setValue (10);
    QTRY_VERIFY (panel.currentRoute ().track.front ().engine);
    QVERIFY (hasColour (RouteLayer::ENGINE));
}

//---------------------------------------------------------------------------
// A hole in the forecast, and the land where the boat does not go straight
//---------------------------------------------------------------------------
void TestRoutePanel::tellsWhereItCanNotKnow ()
{
    QMainWindow window;
    window.show ();
    const auto told = [&] (const char *file, double heading, Plan::Propulsion propulsion) {
        GribPlot plot;
        plot.loadFile (QStringLiteral (XYGRIB_SOURCE_DIR "/tests/data/") + file, nullptr, 100);
        plot.setCurrentDate (*plot.getListDates ()->begin ());
        Util::setSettings ({ { "route_heading", heading }, { "route_propulsion", int (propulsion) } });
        RoutePanel panel (&window);
        window.addDockWidget (Qt::RightDockWidgetArea, &panel);
        panel.show ();
        panel.setPlotter (&plot);
        choose (panel, 8, 42);
        const bool done = QTest::qWaitFor ([&] {return ! panel.currentRoute ().empty ();});
        const QString text = done ? texts (&panel) : QString ();
        panel.setPlotter (nullptr);
        return text;
    };
    const char *hole = "It has nothing between ";
    const char *land = "The land is checked only on the line drawn";
    const QString across = told ("sailing_hole.grb", 90, Plan::SAIL);
    QVERIFY2 (across.contains (hole) && across.contains ("with more than 6 hours"), qPrintable (across));
    QVERIFY (across.contains ("The file has no wind for 8 h 50 min"));
    QVERIFY (across.contains ("Without a forecast: <b>8 h 50 min"));

    const QString whole = told ("sailing.grb", 145, Plan::SAIL);
    QVERIFY2 (! whole.isEmpty () && ! whole.contains (hole), qPrintable (whole));
    QVERIFY2 (! whole.contains (land), qPrintable (whole));     // always on the beam
    QVERIFY (told ("sailing.grb", 10, Plan::SAIL).contains (land));
    // straight with the engine
    Util::setSettings ({ { "route_engineBelow", 60 }, { "route_speed", 20 } });
    const QString engine = told ("sailing.grb", 10, Plan::SAIL_AND_ENGINE);
    QVERIFY2 (! engine.isEmpty () && ! engine.contains (land), qPrintable (engine));
}

//---------------------------------------------------------------------------
void TestRoutePanel::warnsAboutTheLand ()
{
    QMainWindow window;
    RoutePanel panel (&window);
    window.addDockWidget (Qt::RightDockWidgetArea, &panel);
    window.show ();
    panel.show ();
    comboWith (&panel, "From A to B")->setCurrentIndex (1);
    choose (panel, 8.92, 44.38);                    // Genoa
    panel.pointPicked (2.62, 39.53);                // Palma, across Mallorca
    QTRY_VERIFY (! panel.currentRoute ().empty ());
    QVERIFY (! panel.landOnTheRoute ().empty ());
    QVERIFY (texts (&panel).contains ("The route touches land"));

    // On the line, over the island
    Projection_ZYGRIB proj (mapSize.width (), mapSize.height (), 2.9, 39.7, 1500);
    const LandMap::Stretch &stretch = panel.landOnTheRoute ().front ();
    const double middle = (stretch.from + stretch.to) / 2;
    for (const Point &p : panel.currentRoute ().track)
        if (p.miles >= middle) {
            int i, j;
            proj.map2screen (p.position.lon, p.position.lat, &i, &j);
            QVERIFY (panel.textUnderMouse (&proj, QPointF (i, j)).contains ("is on land"));
            break;
        }

    choose (panel, 12.22, 41.73);                   // Ostia
    choose (panel, 9.35, 41.31, true);              // Strait of Bonifacio
    QTRY_VERIFY (panel.landOnTheRoute ().empty ());
    QCOMPARE (panel.currentRoute ().track.front ().position.lat, 41.73);
    QVERIFY (! texts (&panel).contains ("The route touches land"));
}

//---------------------------------------------------------------------------
void TestRoutePanel::isAsItWasTheLastTime ()
{
    QMainWindow window;
    for (bool first : { true, false }) {
        RoutePanel panel (&window);
        window.addDockWidget (Qt::RightDockWidgetArea, &panel);
        window.show ();
        panel.show ();
        if (first) {
            comboWith (&panel, "From A to B")->setCurrentIndex (1);
            choose (panel, -9.5, 38.5);
            panel.pointPicked (-12, 37);
        }
        QTRY_VERIFY (! panel.currentRoute ().empty ());
        const Route &route = panel.currentRoute ();
        QVERIFY (close (route.track.front ().position.lon, -9.5, 1e-6));
        QVERIFY (close (route.track.back ().position.lat, 37, 1e-6));
    }
}

//---------------------------------------------------------------------------
void TestRoutePanel::currentIsDrawnApart ()
{
    const std::unique_ptr<GribPlot> plot = openWind ();
    QVERIFY (plot->isReaderOk ());
    QMainWindow window;
    RoutePanel panel (&window);
    window.addDockWidget (Qt::RightDockWidgetArea, &panel);
    window.show ();
    panel.show ();
    QCheckBox *use = buttonWith<QCheckBox> (&panel, "Take the sea current into account");
    QVERIFY (use);
    QTRY_VERIFY (! use->isEnabled ());              // no file
    plot->setCurrentDate (*plot->getListDates ()->begin ());
    panel.setPlotter (plot.get ());
    choose (panel, 8, 42);
    QTRY_VERIFY (! panel.currentRoute ().empty ());
    QVERIFY (use->isEnabled () && use->isChecked ());
    QVERIFY (panel.currentRoute ().driftMiles > 1);
    QVERIFY (texts (&panel).contains ("Current: carries the boat"));
    use->setChecked (false);
    QTRY_COMPARE (panel.currentRoute ().driftMiles, 0.0);
    QVERIFY (! texts (&panel).contains ("Current: carries the boat"));
    use->setChecked (true);

    // The file is closed, its data deleted.
    panel.setPlotter (nullptr);
    QVERIFY (! use->isEnabled ());
    QVERIFY (! panel.currentRoute ().empty ());     // with the speed typed
}

//---------------------------------------------------------------------------
void TestRoutePanel::tellsWhatIsUnderTheMouse ()
{
    const std::unique_ptr<GribPlot> plot = openWind ();
    QMainWindow window;
    RoutePanel panel (&window);
    window.addDockWidget (Qt::RightDockWidgetArea, &panel);
    window.show ();
    panel.show ();
    plot->setCurrentDate (*plot->getListDates ()->begin ());
    panel.setPlotter (plot.get ());
    choose (panel, 8, 42);
    QTRY_VERIFY (! panel.currentRoute ().empty ());

    Projection_ZYGRIB proj (mapSize.width (), mapSize.height (), 8, 42, 200);
    const Point &middle = panel.currentRoute ().track [panel.currentRoute ().track.size () / 2];
    int i, j;
    proj.map2screen (middle.position.lon, middle.position.lat, &i, &j);
    const QString text = panel.textUnderMouse (&proj, QPointF (i, j));
    for (const char *part : {"UTC", "NM from the departure", "TWA", "kt",
                             "Over the water, with the current: "})
        QVERIFY2 (text.contains (part), qPrintable (text));
    QCOMPARE (panel.textUnderMouse (&proj, QPointF (i, j + 60)), QString ());
    QCOMPARE (panel.textUnderMouse (&proj, QPointF (i, j - 60)), QString ());
}

//---------------------------------------------------------------------------
// Wind from 350° at 10 kt, that goes to 10° in 3 hours and to 90° in 12: to 26°
// in 6. Mirrored, from 10° to 334°.
//---------------------------------------------------------------------------
void TestRoutePanel::tellsTheVmgOnlyUnderSail ()
{
    const std::unique_ptr<GribPlot> plot = openWind ();
    const auto multiplyWind = [&] (int data, double k) {
        for (time_t date : *plot->getListDates ())
            if (GribRecord *record = plot->getReader ()->getRecord (
                                        DataCode (data, LV_ABOV_GND, 10), date))
                record->multiplyAllData (k);
    };
    multiplyWind (GRB_WIND_VX, 0.5);        // stronger, a dead run is as good
    multiplyWind (GRB_WIND_VY, 0.5);
    plot->setCurrentDate (*plot->getListDates ()->begin ());
    QMainWindow window;
    window.show ();
    // What the panel says at the departure, or at the end
    const auto described = [&] (Plan::Propulsion propulsion, double heading, const Position &to,
                                bool atTheEnd = false) {
        Util::setSettings ({ { "route_useCurrent", false }, { "route_propulsion", int (propulsion) },
                             { "route_engineBelow", 60 }, { "route_speed", 20 },
                             { "route_heading", heading },
                             { "route_toDestination", to.lat != 0 },
                             { "route_hasDeparture", false }, { "route_hasDestination", false } });
        RoutePanel panel (&window);
        window.addDockWidget (Qt::RightDockWidgetArea, &panel);
        panel.show ();
        panel.setPlotter (plot.get ());
        choose (panel, 8, 42);
        if (to.lat != 0)
            choose (panel, to.lon, to.lat, true);
        const bool done = QTest::qWaitFor ([&] {return ! panel.currentRoute ().empty ();});
        if (! done)
            return QString ();
        const auto &track = panel.currentRoute ().track;
        const Position p = (atTheEnd ? track.back () : track.front ()).position;
        Projection_ZYGRIB proj (mapSize.width (), mapSize.height (), p.lon, p.lat, 200);
        int i, j;
        proj.map2screen (p.lon, p.lat, &i, &j);
        return panel.textUnderMouse (&proj, QPointF (i, j));
    };
    const auto has = [] (const QString &text, const char *pattern) {
        if (text.contains (QRegularExpression (pattern)))
            return true;
        qWarning () << pattern << "is not in" << text;
        return false;
    };
    const Position none {0, 0}, north {8, 44}, south {8.4, 40};
    const char *vmgOnly = "about [\\d.]+ kt<br>VMG [\\d.]+ kt<br><i>";
    const char *best = "about [\\d.]+ kt<br>VMG [\\d.]+ kt; the best is [\\d.]+ kt at TWA \\d+°: true heading ";

    // By heading: against the wind, before it, across it
    for (double heading : {0, 172}) {
        const QString text = described (Plan::SAIL, heading, none);
        QVERIFY (has (text, best));
        QVERIFY (has (text, "Within 6 hours the wind goes from 350° to 026°<br><i>"));
        // the two headings have that angle to the wind, first the nearest one
        const auto match = QRegularExpression ("TWA (\\d+)°: true heading (\\d+)° \\((\\w+) tack\\)"
                                               " or (\\d+)° \\((\\w+) tack\\)").match (text);
        QVERIFY2 (match.hasMatch (), qPrintable (text));
        const bool starboardFirst = match.captured (3) == "starboard";
        QCOMPARE (starboardFirst, heading == 172);
        QCOMPARE (match.captured (5), starboardFirst ? "port" : "starboard");
        const double twa = match.captured (1).toDouble ();
        const double starboard = match.captured (starboardFirst ? 2 : 4).toDouble ();
        const double port = match.captured (starboardFirst ? 4 : 2).toDouble ();
        QCOMPARE (normalized180 (350 - starboard), twa);        // the wind on the right
        QCOMPARE (normalized180 (350 - port), -twa);            // and on the left
    }
    QVERIFY (has (described (Plan::SAIL, 80, none), vmgOnly));
    // To the destination the tack is told only against the wind
    QVERIFY (has (described (Plan::SAIL, 0, north), best));
    QVERIFY (has (described (Plan::SAIL, 0, north),
                  "the wind goes from 350° to 026°: port tack favoured<br><i>"));
    QVERIFY (has (described (Plan::SAIL, 0, south),
                  "the wind goes from 350° to 026°<br><i>"));
    multiplyWind (GRB_WIND_VX, -1);
    QVERIFY (has (described (Plan::SAIL, 0, north),
                  "the wind goes from 010° to 334°: starboard tack favoured<br><i>"));

    // With the engine, at a constant speed, without wind, becalmed
    const auto hasNothing = [&] (const QString &text) {
        return has (text, "TWA|Wind not known") && ! text.contains ("VMG")
                                                && ! text.contains ("Within");
    };
    QVERIFY (hasNothing (described (Plan::SAIL_AND_ENGINE, 0, north)));
    QVERIFY (hasNothing (described (Plan::CONSTANT_SPEED, 0, none)));
    Util::setSetting ("route_hours", 24);
    QVERIFY (hasNothing (described (Plan::SAIL, 0, none, true)));
    multiplyWind (GRB_WIND_VX, 0.1);
    multiplyWind (GRB_WIND_VY, 0.1);
    QVERIFY (hasNothing (described (Plan::SAIL, 0, none)));
}

//---------------------------------------------------------------------------
void TestRoutePanel::asksForTheWindOfTheRoute ()
{
    QMainWindow window;
    RoutePanel panel (&window);
    window.addDockWidget (Qt::RightDockWidgetArea, &panel);
    window.show ();
    panel.show ();
    QSignalSpy asked (&panel, &RoutePanel::downloadAsked);
    choose (panel, 9, 43);
    QTRY_VERIFY (! panel.currentRoute ().empty ());
    QPushButton *button = buttonWith<QPushButton> (&panel, "Download the wind for this route...");
    QVERIFY (button);
    button->click ();
    QCOMPARE (asked.size (), 1);
    const QVariantList a = asked[0];
    const Position end = panel.currentRoute ().track.back ().position;
    for (const Position &p : { Position {9, 43}, end }) {
        QVERIFY (a[0].toDouble () < p.lon - 0.9 && a[2].toDouble () > p.lon + 0.9);
        QVERIFY (a[1].toDouble () < p.lat - 0.9 && a[3].toDouble () > p.lat + 0.9);
    }
    QCOMPARE (a[4].toString (), "ICON-EU");
    QVERIFY (a[5].toInt () >= 1 && a[5].toInt () <= 2);
}

//===========================================================================
// Seabed
//===========================================================================
void TestRoutePanel::depthsAreInTheirPlace_data ()
{
    QTest::addColumn<int> ("projection");
    QTest::addColumn<double> ("lon");
    QTest::addColumn<double> ("lat");
    QTest::addColumn<double> ("scale");
    const int own = Projection::PROJ_ZYGRIB, mercator = Projection::PROJ_MERCATOR;
    QTest::newRow ("Mediterranean")     << own << 8.0 << 41.0 << 30.0;
    QTest::newRow ("detail")            << own << 9.8 << 44.0 << 700.0;
    QTest::newRow ("Mercator")          << mercator << 8.0 << 41.0 << 30.0;
    QTest::newRow ("Miller")            << int (Projection::PROJ_MILLER) << 8.0 << 41.0 << 30.0;
    QTest::newRow ("equidistant")       << int (Projection::PROJ_EQU_CYL) << 8.0 << 41.0 << 30.0;
    QTest::newRow ("date line")         << own << 179.0 << -20.0 << 20.0;
    QTest::newRow ("whole world")       << own << 0.0 << 0.0 << 1.4;
}

void TestRoutePanel::depthsAreInTheirPlace ()
{
    QFETCH (int, projection);
    QFETCH (double, lon);
    QFETCH (double, lat);
    QFETCH (double, scale);
    const int w = mapSize.width (), h = mapSize.height ();
    std::unique_ptr<Projection> proj;
    switch (projection) {
        case Projection::PROJ_MERCATOR :
            proj.reset (new Projection_MERCATOR (w, h, 0, 0, scale)); break;
        case Projection::PROJ_MILLER :
            proj.reset (new Projection_MILLER (w, h, 0, 0, scale)); break;
        case Projection::PROJ_EQU_CYL :
            proj.reset (new Projection_EQU_CYL (w, h, 0, 0, scale)); break;
        default :
            proj.reset (new Projection_ZYGRIB (w, h, 0, 0, scale));
    }
    proj->setMapPointInScreen (lon, lat, w/2, h/2);

    TileNetwork network;
    QTemporaryDir disk;
    DepthLayer depths (&network, disk.path ());
    depths.setDepths (true);
    const QImage image = drawnAtLast (depths, proj.get (), network);
    int checked = 0;
    for (int j = 5; j < h; j += 35)
        for (int i = 5; i < w; i += 35) {
            double x, y;
            proj->screen2map (i, j, &x, &y);
            if (std::fabs (y) > 84)
                continue;
            x = (x + 180) / 360;
            x -= std::floor (x);
            const double a = qDegreesToRadians (y);
            const double down = 0.5 - std::log (std::tan (M_PI/4 + a/2)) / (2*M_PI);
            const QRgb c = image.pixel (i, j);
            if (x > 0.01 && x < 0.99) {             // (where the red jumps back)
                QVERIFY2 (std::fabs (qRed (c) - 255*x) < 2.5, qPrintable (
                          QString ("%1 %2: %3, %4").arg (i).arg (j).arg (qRed (c)).arg (255*x)));
                QVERIFY2 (std::fabs (qGreen (c) - 255*down) < 2.5, qPrintable (
                          QString ("%1 %2: %3, %4").arg (i).arg (j).arg (qGreen (c)).arg (255*down)));
                checked ++;
            }
        }
    QVERIFY (checked > 60);
}

//---------------------------------------------------------------------------
void TestRoutePanel::depthsAreAskedOnlyWhenShown ()
{
    TileNetwork network;
    QTemporaryDir disk;
    DepthLayer depths (&network, disk.path ());
    Projection_ZYGRIB proj (mapSize.width (), mapSize.height (), 8, 41, 30);
    QVERIFY (isEmpty (drawnAtLast (depths, &proj, network)));
    QVERIFY (network.asked.isEmpty ());
    QCOMPARE (depths.credits (), QString ());

    depths.setDepths (true);
    QVERIFY (! isEmpty (drawnAtLast (depths, &proj, network)));
    QVERIFY (depths.credits ().contains ("EMODnet"));
    const qsizetype nb = network.asked.size ();
    QVERIFY (nb > 0 && nb < 60);
    for (const QString &url : network.asked)
        QVERIFY2 (url.contains ("emodnet-bathymetry.eu"), qPrintable (url));

    depths.setDepths (false);
    QVERIFY (isEmpty (drawnAtLast (depths, &proj, network)));
    depths.setDepths (true);                        // all is there already
    QVERIFY (! isEmpty (drawn (depths, &proj)));
    QTest::qWait (100);
    QCOMPARE (network.asked.size (), nb);

    // Over the weather, only a shadow.
    const QImage shadow = drawn (depths, &proj, true);
    QVERIFY (! isEmpty (shadow));
    for (int i = 0; i < mapSize.width (); i++)
        QCOMPARE (shadow.pixel (i, 100) & 0xffffff, 0u);

    depths.setSeamarks (true);                      // nothing on a wide map
    drawnAtLast (depths, &proj, network);
    QCOMPARE (network.asked.size (), nb);
    QVERIFY (depths.credits ().contains ("OpenSeaMap"));
}

//---------------------------------------------------------------------------
void TestRoutePanel::nothingIsSaidWithoutANetwork ()
{
    for (int status : { 0, 404, 503 }) {
        TileNetwork network;
        network.status = status;
        QTemporaryDir disk;
        DepthLayer depths (&network, disk.path ());
        QSignalSpy changes (&depths, &DepthLayer::changed);
        depths.setDepths (true);
        Projection_ZYGRIB proj (mapSize.width (), mapSize.height (), 8, 41, 30);
        QVERIFY (isEmpty (drawnAtLast (depths, &proj, network)));
        QCOMPARE (QApplication::topLevelWidgets ().size (), 0);
        // It does not insist: neither by itself, nor when the map is drawn.
        const qsizetype nb = network.asked.size ();
        for (int i = 0; i < 5; i++)
            drawn (depths, &proj);
        QTest::qWait (300);
        QCOMPARE (network.asked.size (), nb);
        QCOMPARE (changes.size (), 1);
        if (status == 0)
            QVERIFY (nb <= 8);
    }
}

//---------------------------------------------------------------------------
// The program is closed while the tiles arrive: the network goes away first or last.
//---------------------------------------------------------------------------
void TestRoutePanel::closesDuringADownload ()
{
    for (bool networkFirst : { true, false }) {
        auto network = std::make_unique<TileNetwork> ();
        QTemporaryDir disk;
        auto depths = std::make_unique<DepthLayer> (network.get (), disk.path ());
        depths->setDepths (true);
        Projection_ZYGRIB proj (mapSize.width (), mapSize.height (), 8, 41, 30);
        drawn (*depths, &proj);
        QVERIFY (! network->asked.isEmpty ());
        if (networkFirst)
            network.reset ();
        depths.reset ();
        QTest::qWait (50);
    }
}

//---------------------------------------------------------------------------
void TestRoutePanel::tilesStayOnTheDisk ()
{
    QTemporaryDir disk;
    Projection_ZYGRIB proj (mapSize.width (), mapSize.height (), 8, 41, 30);
    QImage before;
    {
        TileNetwork network;
        DepthLayer depths (&network, disk.path ());
        depths.setDepths (true);
        before = drawnAtLast (depths, &proj, network);
    }
    TileNetwork network;
    network.status = 0;                             // at sea
    DepthLayer depths (&network, disk.path ());
    depths.setDepths (true);
    QCOMPARE (drawn (depths, &proj), before);
    QVERIFY (network.asked.isEmpty ());
}

//---------------------------------------------------------------------------
void TestRoutePanel::diskIsNotFilled ()
{
    QTemporaryDir disk;
    QVERIFY (QDir (disk.path ()).mkpath ("old/3"));
    for (int i = 0; i < 20; i++) {
        QFile file (disk.filePath (QString ("old/3/%1_0.png").arg (i)));
        QVERIFY (file.open (QIODevice::WriteOnly));
        QCOMPARE (file.write (QByteArray (1000, 'x')), 1000);
        file.setFileTime (QDateTime::currentDateTime ().addDays (i - 30),
                          QFileDevice::FileModificationTime);
    }
    TileNetwork network;
    TileCache cache (&network, disk.path ());
    cache.maxDiskSize = 10000;
    TileCache::Source source;
    source.name = "new";
    source.address = [] (int level, int x, int y) {
        return QString ("http://tiles.test/%1/%2/%3.png").arg (level).arg (x).arg (y);
    };
    QSignalSpy arrived (&cache, &TileCache::arrived);
    cache.beginAsking ();
    QVERIFY (cache.tile (source, 1, 0, 0, true).isNull ());
    cache.endAsking ();
    QTRY_COMPARE (arrived.size (), 1);
    QVERIFY (! cache.tile (source, 1, 0, 0, false).isNull ());
    QVERIFY (! QFile::exists (disk.filePath ("old/3/0_0.png")));     // the oldest
    QVERIFY (QFile::exists (disk.filePath ("old/3/19_0.png")));
    QVERIFY (QFile::exists (disk.filePath ("new/1/0_0.png")));
}

//---------------------------------------------------------------------------
int main (int argc, char **argv)
{
    // An empty home for the settings, before anything reads them.
    QTemporaryDir home;
    for (const char *dir : {"XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME"})
        qputenv (dir, home.path ().toUtf8 ());
    QApplication app (argc, argv);
    TestRoutePanel test;
    return QTest::qExec (&test, argc, argv);
}
