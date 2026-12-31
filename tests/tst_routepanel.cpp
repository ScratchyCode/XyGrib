#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QPushButton>
#include <QSpinBox>
#include <QtTest>
#include <cmath>

#include "AngleSpinBox.h"
#include "DepthLayer.h"
#include "FakeNetwork.h"
#include "Font.h"
#include "GebcoGrid.h"
#include "GribPlot.h"
#include "GridCells.h"
#include "GribReader.h"
#include "PanelTools.h"
#include "Projection.h"
#include "RoutePanel.h"
#include "Settings.h"
#include "ShallowIsobaths.h"
#include "SheetText.h"
#include "ShoalMap.h"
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
        list << sheetText (label->text ());
    return list.join ('\n');
}

// The button that takes the departure or the destination from the map.
QPushButton * pickButton (const RoutePanel &panel, bool destination)
{
    int number = destination ? 1 : 0;
    for (QPushButton *button : panel.findChildren<QPushButton *> ())
        if (dynamic_cast<PanelTools::PickButton *> (button) && number-- == 0)
            return button;
    return nullptr;
}
// A click on "Choose on the map" and then on the map.
void choose (RoutePanel &panel, double lon, double lat, bool destination = false)
{
    QPushButton *button = pickButton (panel, destination);
    QVERIFY (button);
    button->setChecked (true);
    panel.pointPicked (lon, lat);
}

//---------------------------------------------------------------------------
// Web maps whose colours tell the place: red grows towards east, green towards
// south, the whole world from 0 to 255. GEBCO: land north of 33.8° S, and south
// of it 5069 m of depth west of 151.6° E, 219 m east. EMODnet, in shades of grey:
// land west of 9.3° E, then a metre more each 0.001°.
//---------------------------------------------------------------------------
class TileNetwork : public QNetworkAccessManager
{
    public:
        QStringList asked;
        int  status = 200;          // 0: no network
        bool emodnetIsHere = true;  // or its detailed depths are elsewhere
        int  refusals = 0;          // of GEBCO, before it answers

        qsizetype askedTo (const QString &server) const
        {
            return asked.filter (server).size ();
        }

    private:
        QImage shallow (const QUrlQuery &query) const
        {
            const QStringList box = query.queryItemValue ("bbox").split (',');
            const double west = box [1].toDouble (), east = box [3].toDouble ();
            QImage image (query.queryItemValue ("width").toInt (),
                          query.queryItemValue ("height").toInt (), QImage::Format_ARGB32);
            image.fill (Qt::transparent);
            for (int i = 0; emodnetIsHere && i < image.width (); i++) {
                const double lon = west + (i + 0.5) * (east-west) / image.width ();
                const int grey = qBound (0, int (255 * (1 - 1000*(lon-9.3) / 51)), 255) / 2 * 2;
                for (int j = 0; j < image.height (); j++)
                    image.setPixel (i, j, lon < 9.3 ? qRgb (255, 0, 0) : qRgb (grey, grey, grey));
            }
            return image;
        }
        static QImage gebco (const QUrlQuery &query)
        {
            const QStringList box = query.queryItemValue ("bbox").split (',');
            const double south = box [0].toDouble (), west = box [1].toDouble ();
            const double north = box [2].toDouble (), east = box [3].toDouble ();
            QImage image (query.queryItemValue ("width").toInt (),
                          query.queryItemValue ("height").toInt (), QImage::Format_RGB32);
            for (int j = 0; j < image.height (); j++)
                for (int i = 0; i < image.width (); i++) {
                    const double lon = west + (i + 0.5) * (east-west) / image.width ();
                    const double lat = north - (j + 0.5) * (north-south) / image.height ();
                    image.setPixel (i, j, lat > -33.8 ? qRgb (188, 227, 146)
                                        : lon < 151.6 ? qRgb (14, 68, 133)
                                                      : qRgb (136, 240, 236));
                }
            return image;
        }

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
            if (url.contains ("wms.gebco.net")) {
                if (refusals > 0) {
                    refusals --;
                    return new FakeReply (request, 200, "<ServiceExceptionReport>", this);
                }
                image = gebco (QUrlQuery (request.url ()));
            }
            else if (url.contains ("SLD_BODY"))
                image = shallow (QUrlQuery (request.url ()));
            else if (m.hasMatch () && (emodnetIsHere || ! url.contains ("mean_atlas_land"))) {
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
    QVERIFY2 (Settings::getSettingsDir ().startsWith (qEnvironmentVariable ("XDG_CONFIG_HOME"))
                || qEnvironmentVariableIsSet ("CI"),        // a computer without a user
              "the tests must not touch the settings of the user");
    Settings::setUserSetting ("appDataDir", QStringLiteral (XYGRIB_SOURCE_DIR));
    QVERIFY (Settings::findAppDataDir ());
    Font::loadAllFonts ();
}

std::unique_ptr<GribPlot> TestRoutePanel::openWind (const QString &name) const
{
    auto plot = std::make_unique<GribPlot> ();
    plot->loadFile (XYGRIB_SOURCE_DIR "/tests/data/" + name, nullptr, 100);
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
                         { "route_hasDeparture", false }, { "route_hasDestination", false },
                         { "route_via", "" }, { "route_mapFollows", true },
                         { "route_maxWind", 30 }, { "route_maxWaves", 4 } });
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
    QVERIFY (pickButton (panel, true)->isChecked ());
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
// After the departure the button of the destination is on by itself: who does
// not notice it and clicks on it must not turn it off, and the button says what
// it is waiting for.
//---------------------------------------------------------------------------
void TestRoutePanel::oneClickIsEnough ()
{
    QMainWindow window;
    RoutePanel panel (&window);
    window.addDockWidget (Qt::RightDockWidgetArea, &panel);
    window.show ();
    panel.show ();
    QSignalSpy picking (&panel, &RoutePanel::pickingPoint);
    QComboBox *mode = comboWith (&panel, "From A to B");
    QPushButton *from = pickButton (panel, false), *to = pickButton (panel, true);
    QVERIFY (mode && from && to);
    mode->setCurrentIndex (1);

    const QString off = "Choose on the map", on = "Click on the map";
    QCOMPARE (from->text (), off);
    QTest::mouseClick (from, Qt::LeftButton);
    QCOMPARE (from->text (), on);
    panel.pointPicked (9, 43);
    QCOMPARE (from->text (), off);
    QCOMPARE (to->text (), on);

    QTest::mouseClick (to, Qt::LeftButton);         // it was on already
    QVERIFY (to->isChecked ());
    QCOMPARE (to->text (), on);
    QVERIFY (picking.last ()[0].toBool ());
    panel.pointPicked (6, 41);
    QTRY_VERIFY (! panel.currentRoute ().empty ());
    QVERIFY (! to->isChecked ());
    QCOMPARE (to->text (), off);

    // Asked by the user: the second click cancels.
    QTest::mouseClick (to, Qt::LeftButton);
    QVERIFY (to->isChecked ());
    QTest::mouseClick (to, Qt::LeftButton);
    QVERIFY (! to->isChecked ());
    QVERIFY (! picking.last ()[0].toBool ());

    // The departure is for both kinds of route, the destination is not.
    QTest::mouseClick (from, Qt::LeftButton);
    mode->setCurrentIndex (0);
    QVERIFY (from->isChecked ());
    QVERIFY (picking.last ()[0].toBool ());
    mode->setCurrentIndex (1);
    QTest::mouseClick (to, Qt::LeftButton);
    QVERIFY (to->isChecked () && ! from->isChecked ());
    mode->setCurrentIndex (0);
    QVERIFY (! to->isChecked ());
    QVERIFY (! picking.last ()[0].toBool ());
}

//---------------------------------------------------------------------------
// The kind of route comes right after the boat, before what depends on it, and
// only the fields of that kind are there.
//---------------------------------------------------------------------------
void TestRoutePanel::kindOfRouteComesFirst ()
{
    QMainWindow window;
    RoutePanel panel (&window);
    window.addDockWidget (Qt::RightDockWidgetArea, &panel);
    window.show ();
    panel.show ();
    QComboBox *mode = comboWith (&panel, "From A to B");
    QGroupBox *boat = nullptr;
    for (QGroupBox *box : panel.findChildren<QGroupBox *> ())
        if (box->title () == "Boat data")
            boat = box;
    QSpinBox *heading = nullptr;
    for (QSpinBox *box : panel.findChildren<QSpinBox *> ())
        if (box->maximum () == 359)
            heading = box;
    QPushButton *from = pickButton (panel, false), *to = pickButton (panel, true);
    QVERIFY (mode && boat && heading && from && to);
    const auto y = [&panel] (const QWidget *w) {return w->mapTo (&panel, QPoint ()).y ();};

    for (int kind : {0, 1, 0}) {
        mode->setCurrentIndex (kind);
        QTest::qWait (50);
        QCOMPARE (heading->isVisible (), kind == 0);
        QCOMPARE (to->isVisible (), kind == 1);
        QVERIFY (y (boat) + boat->height () < y (mode));
        QVERIFY (y (mode) < y (from));
        QVERIFY (y (from) < y (kind == 0 ? static_cast<QWidget *> (heading) : to));
    }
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
    QTRY_VERIFY (texts (&panel).contains ("Rhumb line (dashed) | 2,978"));

    QComboBox *line = comboWith (&panel, "Rhumb line (constant heading)");
    line->setCurrentIndex (1);
    QTRY_VERIFY (texts (&panel).contains ("Great circle (dashed) | 2,910"));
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
    QTRY_VERIFY (texts (&panel).contains ("Engine | not needed"));
    QVERIFY (engineBelow->isEnabled ());
    QVERIFY (texts (&panel).contains ("With the engine:"));
    engineBelow->setValue (60);
    speed->setValue (20);
    QTRY_VERIFY (texts (&panel).contains ("Engine | 1"));
    QVERIFY (close (panel.currentRoute ().hoursOfEngine, 12, 0.01));
    QVERIFY (texts (&panel).contains ("With the sails only | "));

    propulsion->setCurrentIndex (propulsion->findText ("Constant speed"));
    QTRY_VERIFY (! texts (&panel).contains ("Engine | 1"));
    QVERIFY (texts (&panel).contains ("With the sails only | "));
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
    QVERIFY (texts (&panel).contains ("Without a forecast | 12 h"));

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
    QVERIFY (texts (&panel).contains ("Under sail | "));
    QVERIFY (texts (&panel).contains ("Weather that the boat meets"));
    for (int ahead : { 5, 190 }) {
        heading->setValue (ahead);
        QTRY_COMPARE (panel.currentRoute ().track.front ().heading, double (ahead));
        QVERIFY (hasColour (RouteLayer::WIND_AHEAD_OR_BEHIND));
        QVERIFY (texts (&panel).contains ("Wind ahead or right behind | "));
    }
    // Close hauled, but higher than the boat points well: it tacks
    heading->setValue (48);
    QTRY_COMPARE (panel.currentRoute ().track.front ().heading, 48.0);
    QVERIFY (panel.currentRoute ().track [15].twa > 35);
    QVERIFY (hasColour (RouteLayer::TACKING));
    QVERIFY (texts (&panel).contains ("With tacks or gybes | "));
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
    const char *land = "Land and shoals are checked only on the line drawn";
    const QString across = told ("sailing_hole.grb", 90, Plan::SAIL);
    QVERIFY2 (across.contains (hole) && across.contains ("with more than 6 hours"), qPrintable (across));
    QVERIFY (across.contains ("The file has no wind for 8 h 50 min"));
    QVERIFY (across.contains ("Without a forecast | 8 h 50 min"));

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
// The sea north of Corsica, where the network of the tests has land west of 9.3° E
// and less than 5 m until 9.305° E.
//---------------------------------------------------------------------------
void TestRoutePanel::warnsAboutTheShoals ()
{
    TileNetwork network;
    QTemporaryDir disk;
    QMainWindow window;
    RoutePanel panel (&window);
    window.addDockWidget (Qt::RightDockWidgetArea, &panel);
    window.show ();
    panel.show ();
    panel.setNetwork (&network, disk.path ());
    comboWith (&panel, "From A to B")->setCurrentIndex (1);
    choose (panel, 9.6, 43.5);
    panel.pointPicked (9.1, 43.5);
    QTRY_VERIFY (! panel.currentRoute ().empty ());
    QVERIFY (panel.shoalsOnTheRoute ().loading);
    QVERIFY (texts (&panel).contains ("the depths are arriving"));
    QVERIFY (! texts (&panel).contains ("never found"));

    QTRY_COMPARE (panel.shoalsOnTheRoute ().missing, 0.0);
    const std::vector<LandMap::Stretch> shoals = panel.shoalsOnTheRoute ().shoals;
    QCOMPARE (shoals.size (), size_t (1));
    // (with the cells beside them, one is 0.001°)
    QVERIFY (close (shoals [0].first.lon, 9.306, 0.0012));
    QVERIFY (close (shoals [0].from, (9.6 - 9.306) * 60 * std::cos (43.5 * M_PI/180), 0.06));
    QVERIFY (close (shoals [0].to, panel.currentRoute ().miles, 0.01));
    QVERIFY (texts (&panel).contains ("Danger: shoals"));
    QVERIFY (texts (&panel).contains ("less than 5 m of water"));
    QVERIFY (! texts (&panel).contains ("never found"));
    QVERIFY (! texts (&panel).contains ("not checked"));
    QVERIFY (panel.landOnTheRoute ().empty ());         // the two are not the same
    QVERIFY (! texts (&panel).contains ("The route touches land"));
    QVERIFY (network.asked.size () <= 3);
    QCOMPARE (network.asked.removeDuplicates (), 0);

    // On the map with its own colour, and under the mouse
    Projection_ZYGRIB proj (mapSize.width (), mapSize.height (), 0, 0, 1000);
    proj.setMapPointInScreen (9.35, 43.5, mapSize.width ()/2, mapSize.height ()/2);
    const auto pixelsOfDanger = [&] {
        QImage image (mapSize, QImage::Format_ARGB32_Premultiplied);
        image.fill (Qt::white);
        QPainter pnt (&image);
        panel.routeLayer ()->draw (pnt, &proj, 0);
        int nb = 0;
        for (int j = 0; j < image.height (); j++)
            for (int i = 0; i < image.width (); i++)
                nb += image.pixel (i, j) == ShallowIsobaths::DANGER_COLOR;
        return nb;
    };
    QVERIFY (pixelsOfDanger () > 100);
    int i, j;
    proj.map2screen (9.25, 43.5, &i, &j);
    QVERIFY (panel.textUnderMouse (&proj, QPointF (i, j)).contains ("shoals here"));
    proj.map2screen (9.42, 43.5, &i, &j);
    const QString away = panel.textUnderMouse (&proj, QPointF (i, j));
    QVERIFY2 (! away.isEmpty () && ! away.contains ("shoals"), qPrintable (away));

    // Always in deep water. The same squares are not asked again.
    choose (panel, 9.35, 43.5, true);
    QTRY_VERIFY (texts (&panel).contains ("never found on the line"));
    QVERIFY (panel.shoalsOnTheRoute ().shoals.empty ());
    QVERIFY (! texts (&panel).contains ("Danger: shoals"));
    QCOMPARE (pixelsOfDanger (), 0);
    QCOMPARE (network.asked.removeDuplicates (), 0);
}

//---------------------------------------------------------------------------
// No warning is not the same as no shoals.
//---------------------------------------------------------------------------
void TestRoutePanel::tellsWhereTheShoalsAreNotKnown ()
{
    const struct {int status; bool emodnetIsHere; double lon; const char *text; int asked;} cases [] = {
        {0,   true,  9.6, "the depths do not arrive", 3},           // no network
        {502, true,  9.6, "the depths do not arrive", 3},
        {200, false, 9.6, "EMODnet has no depths there", 3},
        {200, true,  -45, "EMODnet has no depths there", 0}};       // in the ocean
    for (const auto &c : cases) {
        TileNetwork network;
        network.status = c.status;
        network.emodnetIsHere = c.emodnetIsHere;
        QTemporaryDir disk;
        QMainWindow window;
        RoutePanel panel (&window);
        window.addDockWidget (Qt::RightDockWidgetArea, &panel);
        window.show ();
        panel.show ();
        panel.setNetwork (&network, disk.path ());
        comboWith (&panel, "From A to B")->setCurrentIndex (1);
        choose (panel, c.lon, 43.5);
        choose (panel, c.lon - 0.5, 43.5, true);
        QTest::qWait (50);                              // not the route of before
        QTRY_VERIFY2 (texts (&panel).contains (c.text), c.text);
        const ShoalMap::Result &result = panel.shoalsOnTheRoute ();
        QVERIFY (result.shoals.empty ());
        QCOMPARE (result.known, 0.0);
        QVERIFY (close (result.missing + result.outside, panel.currentRoute ().miles, 0.01));
        QVERIFY (! texts (&panel).contains ("never found"));
        QTest::qWait (700);                             // it does not insist
        QVERIFY2 (network.asked.size () <= c.asked, qPrintable (network.asked.join ('\n')));
        QVERIFY (c.asked == 0 || ! network.asked.isEmpty ());

        // Nothing more without a route
        const qsizetype nb = network.asked.size ();
        panel.hide ();
        QTRY_VERIFY (panel.currentRoute ().empty ());
        QCOMPARE (panel.shoalsOnTheRoute ().missing, 0.0);
        QCOMPARE (network.asked.size (), nb);
    }
}

//---------------------------------------------------------------------------
void TestRoutePanel::shoalsAreOnlyThoseOfTheRoute ()
{
    TileNetwork network;
    QTemporaryDir disk;
    ShoalMap map (&network, disk.path ());
    const auto routeBetween = [] (double from, double to) {
        Plan plan;
        plan.mode = Plan::TO_DESTINATION;
        plan.propulsion = Plan::CONSTANT_SPEED;
        plan.speed = 6;
        plan.from.lon = from;
        plan.to.lon = to;
        plan.from.lat = plan.to.lat = 43.5;
        return compute (plan, RoughBoat (10, HULL_CRUISING), Sampler (), Sampler ());
    };
    const auto shoalsOf = [&] (const Route &route, bool harbour,
                               const std::vector<LandMap::Stretch> &land = {}) {
        QSignalSpy changes (&map, &ShoalMap::changed);
        ShoalMap::Result result = map.along (route, harbour, land);
        while (result.missing > 0 && changes.wait (3000))
            result = map.along (route, harbour, land);
        return result.shoals;
    };
    // Out of a harbour, into it, or stopped just there
    const Route out = routeBetween (9.303, 9.5), in = routeBetween (9.5, 9.303);
    QVERIFY (out.miles > 8);
    QVERIFY (shoalsOf (out, true).empty ());
    QVERIFY (shoalsOf (in, true).empty ());
    QCOMPARE (shoalsOf (in, false).size (), size_t (1));
    // The shoal goes on for more than the mile of the harbour
    QCOMPARE (shoalsOf (routeBetween (9.27, 9.5), true).size (), size_t (1));

    // Where the land is already a warning
    const Route across = routeBetween (9.5, 9.1);
    const auto all = shoalsOf (across, true);
    QCOMPARE (all.size (), size_t (1));
    LandMap::Stretch land;
    land.from = all [0].from - 0.1;
    land.to = across.miles;
    QVERIFY (shoalsOf (across, true, {land}).empty ());
    land.from = all [0].from + 0.4;
    land.to = all [0].from + 2.4;
    const auto beside = shoalsOf (across, true, {land});
    QCOMPARE (beside.size (), size_t (2));
    QVERIFY (close (beside [0].miles (), 0.4, 0.05));
    QVERIFY (close (beside [1].from, land.to, 0.05));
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
    QVERIFY (texts (&panel).contains ("Current | carries the boat"));
    use->setChecked (false);
    QTRY_COMPARE (panel.currentRoute ().driftMiles, 0.0);
    QVERIFY (! texts (&panel).contains ("Current | carries the boat"));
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
    const QString text = sheetText (panel.textUnderMouse (&proj, QPointF (i, j)));
    for (const char *part : {"UTC", "Boat | Speed | ", "Wind | Forecast | from ", "From the bow (TWA) | ",
                             "Over the water, with the current | from ", "Way | Done | "})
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
        return sheetText (panel.textUnderMouse (&proj, QPointF (i, j)));
    };
    const auto has = [] (const QString &text, const char *pattern) {
        if (text.contains (QRegularExpression (pattern)))
            return true;
        qWarning () << pattern << "is not in" << text;
        return false;
    };
    const Position none {0, 0}, north {8, 44}, south {8.4, 40};
    const char *vmgOnly = "\\| VMG \\| [\\d.]+ kt\nWay ";
    const char *best = "\\| VMG \\| [\\d.]+ kt( on this heading)?\n \\| Best VMG \\| [\\d.]+ kt at TWA \\d+°\n";

    // By heading: against the wind, before it, across it
    for (double heading : {0, 172}) {
        const QString text = described (Plan::SAIL, heading, none);
        QVERIFY (has (text, best));
        QVERIFY (has (text, "\\| Within 6 hours \\| from 350° to 026°\nWay "));
        // the two headings have that angle to the wind, first the nearest one
        const auto match = QRegularExpression ("TWA (\\d+)°\n \\| Its true heading \\| "
                                               "(\\d+)° \\((\\w+) tack\\) or (\\d+)° \\((\\w+) tack\\)").match (text);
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
                  "from 350° to 026°: port tack favoured\nWay "));
    QVERIFY (has (described (Plan::SAIL, 0, south),
                  "from 350° to 026°\nWay "));
    multiplyWind (GRB_WIND_VX, -1);
    QVERIFY (has (described (Plan::SAIL, 0, north),
                  "from 010° to 334°: starboard tack favoured\nWay "));

    // With the engine, at a constant speed, without wind, becalmed
    const auto hasNothing = [&] (const QString &text) {
        return has (text, "TWA|not known at this time") && ! text.contains ("VMG")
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
    QCOMPARE (a[6].toBool (), false);
    // The same area
    buttonWith<QPushButton> (&panel, "Light file, for the open sea...")->click ();
    QCOMPARE (asked.size (), 2);
    QCOMPARE (asked[1].mid (0, 6), a.mid (0, 6));
    QCOMPARE (asked[1][6].toBool (), true);
}

//===========================================================================
// Waypoints moved on the map
//===========================================================================
namespace {

// A route across the Atlantic, from 18 W to 34 W along 40 N, over a map.
struct Crossing
{
    QMainWindow window;
    RoutePanel panel {&window};
    Projection_ZYGRIB proj {800, 600, -26, 38, 25};

    explicit Crossing (GribPlot *plot = nullptr)
    {
        window.addDockWidget (Qt::RightDockWidgetArea, &panel);
        window.show ();
        panel.show ();
        comboWith (&panel, "From A to B")->setCurrentIndex (1);
        comboWith (&panel, "Rhumb line (constant heading)")->setCurrentIndex (1);
        if (plot) {
            plot->setCurrentDate (*plot->getListDates ()->begin ());
            panel.setPlotter (plot);
        }
        choose (panel, -18, 40);
        panel.pointPicked (-34, 40);
        wait ();
    }
    static void wait () {QTest::qWait (20);}
    QPointF at (double lon, double lat) const
    {
        return RouteLayer::screenPoint (&proj, {lon, lat}, 0);
    }
    bool drag (const Position &from, const Position &to)
    {
        if (! panel.grab (&proj, at (from.lon, from.lat)))
            return false;
        for (double k : { 0.3, 0.7, 1.0 }) {
            panel.dragTo (&proj, at (from.lon + k*(to.lon - from.lon),
                                     from.lat + k*(to.lat - from.lat)));
            wait ();
        }
        panel.drop (true);
        wait ();
        return true;
    }
    bool isAt (size_t i, const Position &p) const           // to the pixel
    {
        const auto &places = panel.waypointsMoved ();
        return i < places.size () && close (places [i].lon, p.lon, 0.05)
                                  && close (places [i].lat, p.lat, 0.05);
    }
    QAction *menuAction (QMenu &menu, const Position &p, const QString &text)
    {
        panel.fillMenu (&menu, &proj, at (p.lon, p.lat));
        for (QAction *action : menu.actions ())
            if (action->text () == text)
                return action;
        return nullptr;
    }
};

} // namespace

void TestRoutePanel::draggingTheLineMakesAWaypoint ()
{
    Crossing sea;
    const double direct = sea.panel.currentRoute ().miles;
    QVERIFY (sea.panel.isHandle (&sea.proj, sea.at (-26, 40)));
    QVERIFY (! sea.panel.isHandle (&sea.proj, sea.at (-26, 38)));
    QVERIFY (sea.drag ({-26, 40}, {-26, 34}));
    QCOMPARE (sea.panel.waypointsMoved ().size (), size_t (1));
    QVERIFY (sea.isAt (0, {-26, 34}));
    QVERIFY (sea.panel.currentRoute ().miles > direct + 100);
    // Again the same one, then others before it and after it
    QVERIFY (sea.drag ({-26, 34}, {-27, 35}));
    QCOMPARE (sea.panel.waypointsMoved ().size (), size_t (1));
    QVERIFY (sea.isAt (0, {-27, 35}));
    const auto place = [&] (double share) {
        const auto &track = sea.panel.currentRoute ().track;
        return track [size_t (share * track.size ())].position;
    };
    QVERIFY (sea.drag (place (0.8), {-32, 36}));
    QVERIFY (sea.drag (place (0.2), {-20, 37}));
    QCOMPARE (sea.panel.waypointsMoved ().size (), size_t (3));
    QVERIFY (sea.isAt (0, {-20, 37}));
    QVERIFY (sea.isAt (1, {-27, 35}));
    QVERIFY (sea.isAt (2, {-32, 36}));

    // A click is not a waypoint
    QVERIFY (sea.panel.grab (&sea.proj, sea.at (place (0.1).lon, place (0.1).lat)));
    sea.panel.drop (false);
    QCOMPARE (sea.panel.waypointsMoved ().size (), size_t (3));
    // The route can go away while the mouse holds it
    QVERIFY (sea.panel.grab (&sea.proj, sea.at (-27, 35)));
    sea.panel.dragTo (&sea.proj, sea.at (-27, 34));
    buttonWith<QPushButton> (&sea.panel, "Clear the route")->click ();
    sea.panel.dragTo (&sea.proj, sea.at (-27, 33));
    sea.panel.drop (true);
    sea.wait ();
    QVERIFY (sea.panel.waypointsMoved ().empty ());
    QVERIFY (sea.panel.currentRoute ().empty ());
}

//---------------------------------------------------------------------------
void TestRoutePanel::waypointsAreRemovedAndUndone ()
{
    Crossing sea;
    QPushButton *undo = buttonWith<QPushButton> (&sea.panel, "Undo");
    QPushButton *direct = buttonWith<QPushButton> (&sea.panel, "Direct route");
    QVERIFY (undo && ! undo->isEnabled () && direct && ! direct->isEnabled ());
    QVERIFY (sea.drag ({-26, 40}, {-26, 34}));
    QVERIFY (undo->isEnabled () && direct->isEnabled ());
    QVERIFY (sea.drag ({-26, 34}, {-24, 36}));
    undo->click ();                                 // a whole movement, not a step of it
    sea.wait ();
    QVERIFY (sea.isAt (0, {-26, 34}));

    QMenu menu, onTheLine, atSea;
    QAction *remove = sea.menuAction (menu, {-26, 34}, "Remove this waypoint");
    QVERIFY (remove);
    remove->trigger ();
    sea.wait ();
    QVERIFY (sea.panel.waypointsMoved ().empty ());
    undo->click ();
    sea.wait ();
    QCOMPARE (sea.panel.waypointsMoved ().size (), size_t (1));
    direct->click ();
    sea.wait ();
    QVERIFY (sea.panel.waypointsMoved ().empty ());

    QAction *add = sea.menuAction (onTheLine, {-22, 40}, "Add a waypoint here");
    QVERIFY (add);
    add->trigger ();
    sea.wait ();
    QVERIFY (sea.isAt (0, {-22, 40}));
    QVERIFY (! sea.panel.fillMenu (&atSea, &sea.proj, sea.at (-22, 35)));
    QVERIFY (atSea.isEmpty ());
}

//---------------------------------------------------------------------------
void TestRoutePanel::endsAndHeadingsAreNotDragged ()
{
    Crossing sea;
    QVERIFY (! sea.panel.grab (&sea.proj, sea.at (-18, 40)));
    QVERIFY (! sea.panel.grab (&sea.proj, sea.at (-34, 40)));
    comboWith (&sea.panel, "From A to B")->setCurrentIndex (0);     // heading 90
    sea.wait ();
    const Position p = sea.panel.currentRoute ().track.back ().position;
    QVERIFY (! sea.panel.grab (&sea.proj, sea.at ((p.lon - 18)/2, p.lat)));
}

//---------------------------------------------------------------------------
void TestRoutePanel::comparesWithTheDirectRoute ()
{
    const std::unique_ptr<GribPlot> plot = openWind ("storm.grb");
    Crossing sea (plot.get ());
    QVERIFY2 (texts (&sea.panel).contains ("Beyond your limits"), qPrintable (texts (&sea.panel)));
    QVERIFY (texts (&sea.panel).contains (" to 45 kt\nStrongest on | "));
    QVERIFY (texts (&sea.panel).contains ("up to 6.0 m\nHighest on | "));
    QVERIFY (! texts (&sea.panel).contains (" | Direct"));

    QStringList shown;
    connect (&sea.panel, &RoutePanel::dragged, this, [&] (const QString &text) {shown << text;});
    QVERIFY (sea.drag ({-24, 40}, {-24, 33}));
    QString text = texts (&sea.panel);
    QVERIFY (! text.contains ("Beyond your limits"));
    for (const char *part : { " | Waypoints | Direct", "17 kt", "45 kt", "1.3 m", "6.0 m",
                              "Beyond the limits" })
        QVERIFY2 (text.contains (part), qPrintable (text));
    // Near the mouse, then nothing
    QVERIFY (shown.size () >= 4);
    QVERIFY (shown.last ().isEmpty ());
    const QString last = sheetText (shown [shown.size () - 2]);
    for (const char *part : { "UTC", "Wind | from 000°, 15", "Against the direct one | +",
                              "The worst on it | 17 kt" })
        QVERIFY2 (last.contains (part), qPrintable (last));

    // Without waves only the wind is looked at, and the panel tells it
    const std::unique_ptr<GribPlot> noWaves = openWind ();
    sea.panel.setPlotter (noWaves.get ());
    choose (sea.panel, 7, 42);
    choose (sea.panel, 11, 42, true);
    sea.wait ();
    QVERIFY (texts (&sea.panel).contains ("The file has no waves on this route"));
    sea.panel.setPlotter (nullptr);
}

//---------------------------------------------------------------------------
void TestRoutePanel::mapGoesToTheTimeOfTheWaypoint ()
{
    const std::unique_ptr<GribPlot> plot = openWind ("storm.grb");
    Crossing sea (plot.get ());
    QSignalSpy asked (&sea.panel, &RoutePanel::timeAsked);
    const auto timeThere = [&] {
        for (const Point &p : sea.panel.currentRoute ().track)
            if (p.via == 0)
                return p.time;
        return 0.0;
    };
    QVERIFY (sea.drag ({-26, 40}, {-26, 34}));
    QVERIFY (! asked.isEmpty ());
    QCOMPARE (asked.last () [0].toDouble (), timeThere ());
    // The mouse that stops is enough, it need not leave it
    asked.clear ();
    QVERIFY (sea.panel.grab (&sea.proj, sea.at (-26, 34)));
    sea.panel.dragTo (&sea.proj, sea.at (-29, 33));
    QTRY_COMPARE (asked.size (), 1);
    QCOMPARE (asked.last () [0].toDouble (), timeThere ());
    sea.panel.drop (true);
    sea.wait ();
    // A click on a waypoint too
    asked.clear ();
    QVERIFY (sea.panel.grab (&sea.proj, sea.at (-29, 33)));
    sea.panel.drop (false);
    QCOMPARE (asked.size (), 1);
    // ... unless it is not wanted
    buttonWith<QCheckBox> (&sea.panel, "Weather of when the boat gets there")->setChecked (false);
    asked.clear ();
    QVERIFY (sea.drag ({-29, 33}, {-26, 34}));
    QVERIFY (asked.isEmpty ());
    sea.panel.setPlotter (nullptr);
}

//---------------------------------------------------------------------------
void TestRoutePanel::waypointsStayUntilAnotherRoute ()
{
    {
        Crossing sea;
        QVERIFY (sea.drag ({-23, 40}, {-23, 36}));
        QVERIFY (sea.drag ({-29, 38}, {-29, 36}));
        QCOMPARE (sea.panel.waypointsMoved ().size (), size_t (2));
        sea.panel.pointPicked (0, 0);                       // not for it
    }
    QMainWindow window;
    RoutePanel panel (&window);
    QCOMPARE (panel.waypointsMoved ().size (), size_t (2));
    window.addDockWidget (Qt::RightDockWidgetArea, &panel);
    window.show ();
    panel.show ();
    QTRY_VERIFY (! panel.currentRoute ().empty ());

    // The logbook: to the first one that is ahead, then to the destination
    QVERIFY (close (panel.nextPlace ({-18.1, 39.9})->lon, -23, 0.05));
    QVERIFY (close (panel.nextPlace ({-26, 36})->lon, -29, 0.05));
    QVERIFY (close (panel.nextPlace ({-33, 39})->lon, -34, 1e-6));
    panel.startFrom ({-26, 36}, 1766534400);
    QCOMPARE (panel.waypointsMoved ().size (), size_t (1));

    choose (panel, -34.2, 40, true);                        // a little farther
    QCOMPARE (panel.waypointsMoved ().size (), size_t (1));
    choose (panel, -60, 20, true);                          // another route
    QVERIFY (panel.waypointsMoved ().empty ());
}

//---------------------------------------------------------------------------
void TestRoutePanel::bandsShowTheLimits ()
{
    const std::unique_ptr<GribPlot> plot = openWind ("storm.grb");
    Crossing sea (plot.get ());
    const auto redPixels = [&] {
        QImage image (800, 600, QImage::Format_ARGB32_Premultiplied);
        image.fill (Qt::black);
        QPainter pnt (&image);
        sea.panel.routeLayer ()->draw (pnt, &sea.proj, 0);
        pnt.end ();
        int count = 0;
        for (int j = 0; j < image.height (); j++)
            for (int i = 0; i < image.width (); i++)
                count += image.pixelColor (i, j) == RouteLayer::colorBeyondLimits ();
        return count;
    };
    QVERIFY (redPixels () > 300);
    auto *wind = sea.panel.findChild<QDoubleSpinBox *> ("maxWind");
    auto *waves = sea.panel.findChild<QDoubleSpinBox *> ("maxWaves");
    wind->setValue (50);
    sea.wait ();
    QVERIFY (redPixels () > 300);                           // the waves
    waves->setValue (0);                                    // none
    sea.wait ();
    QCOMPARE (redPixels (), 0);
    wind->setValue (0);
    sea.wait ();
    QCOMPARE (redPixels (), 0);
    sea.panel.setPlotter (nullptr);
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
    qsizetype nb = network.asked.size ();
    QVERIFY (nb > 0 && nb < 60);
    for (const QString &url : network.asked)
        QVERIFY2 (url.contains ("emodnet-bathymetry.eu"), qPrintable (url));

    depths.setDepths (false);
    QVERIFY (isEmpty (drawnAtLast (depths, &proj, network)));
    depths.setDepths (true);                        // all is there already
    QVERIFY (! isEmpty (drawn (depths, &proj)));
    QTest::qWait (100);
    QCOMPARE (network.asked.size (), nb);

    // Close to the coast the detailed ones of EMODnet are enough.
    Projection_ZYGRIB close (mapSize.width (), mapSize.height (), 0, 0, 400);
    close.setMapPointInScreen (9.3, 41.3, mapSize.width ()/2, mapSize.height ()/2);
    drawnAtLast (depths, &close, network);
    QVERIFY (network.askedTo ("mean_atlas_land") > 0);
    QCOMPARE (network.askedTo ("gebco"), 0);
    nb = network.asked.size ();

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
// Elevations told by the server for some of its colours.
//---------------------------------------------------------------------------
void TestRoutePanel::gebcoColoursTellTheDepth ()
{
    const struct {int elevation, r, g, b;} asked [] = {
        {-6505, 0, 25, 78}, {-5607, 6, 53, 112}, {-4460, 19, 81, 154}, {-3478, 23, 112, 184},
        {-2562, 22, 148, 203}, {-1525, 37, 183, 221}, {-1068, 51, 196, 228}, {-715, 72, 213, 239},
        {-388, 106, 231, 242}, {-251, 130, 239, 237}, {-173, 152, 245, 236}, {-102, 184, 254, 236},
        {-49, 202, 255, 237}, {-8, 217, 255, 237}, {137, 101, 212, 118}, {307, 211, 225, 159},
        {877, 245, 206, 148}, {1417, 232, 186, 96}, {3671, 160, 130, 16}};
    for (const auto &a : asked) {
        const double z = GebcoGrid::elevation (qRgb (a.r, a.g, a.b));
        QVERIFY2 (std::fabs (z - a.elevation) < 5 + std::abs (a.elevation) * 0.03,
                  qPrintable (QString ("%1 m: %2").arg (a.elevation).arg (z)));
        QCOMPARE (z < 0, a.elevation < 0);
    }
    QVERIFY (GebcoGrid::elevation (qRgb (51, 204, 102)) > 0);        // low land
}

//---------------------------------------------------------------------------
// One pixel for each cell of 15" (or one out of two), or the relief gets stripes.
//---------------------------------------------------------------------------
void TestRoutePanel::gebcoCellsAreAskedOneByOne ()
{
    const struct {int level, x, y;} tiles [] = {
        {6, 0, 0}, {6, 63, 63}, {6, 20, 31}, {7, 0, 40}, {7, 127, 64}, {8, 0, 200}, {8, 235, 153}};
    for (const auto &t : tiles) {
        const QUrlQuery query (QUrl (GebcoGrid::address (t.level, t.x, t.y)));
        const QStringList box = query.queryItemValue ("bbox").split (',');
        QCOMPARE (box.size (), 4);
        const double south = box [0].toDouble (), west = box [1].toDouble ();
        const double north = box [2].toDouble (), east = box [3].toDouble ();
        const int width = query.queryItemValue ("width").toInt ();
        const int height = query.queryItemValue ("height").toInt ();
        const int step = t.level == 6 ? 2 : 1;
        QVERIFY (std::fabs ((east-west) * 240 - width*step) < 1e-3);
        QVERIFY (std::fabs ((north-south) * 240 - height*step) < 1e-3);
        const double cell = (west + (east-west)/width/2 + 180) * 240 - 0.5;
        QVERIFY (std::fabs (cell - std::round (cell)) < 1e-3);      // its centre
        QVERIFY (west >= -180 && east <= 360 && south > -90 && north < 90);
        QVERIFY (width < 700 && height < 700);
        // What is not of that size is not used
        QVERIFY (GebcoGrid::tile (QImage (width+1, height, QImage::Format_RGB32),
                                  t.level, t.x, t.y).isNull ());
    }
}

//---------------------------------------------------------------------------
// With 256 colours only what did not need more of them.
//---------------------------------------------------------------------------
void TestRoutePanel::gebcoNeedsAllItsColours ()
{
    const QUrlQuery query (QUrl (GebcoGrid::address (8, 235, 153, 1)));
    QVERIFY (query.queryItemValue ("format", QUrl::FullyDecoded).contains ("8bit"));
    QVERIFY (! GebcoGrid::address (8, 235, 153).contains ("8bit"));
    QImage image (query.queryItemValue ("width").toInt (),
                  query.queryItemValue ("height").toInt (), QImage::Format_Indexed8);
    image.fill (0);
    for (int colours : { 100, 256 }) {
        image.setColorTable (QList<QRgb> (colours, qRgb (22, 90, 168)));
        QCOMPARE (GebcoGrid::tile (image, 8, 235, 153).isNull (), colours == 256);
    }
}

//---------------------------------------------------------------------------
void TestRoutePanel::gebcoIsWhereEmodnetIsNot ()
{
    for (double scale : { 100.0, 200.0, 400.0, 3000.0 }) {
        TileNetwork network;
        network.emodnetIsHere = false;
        QTemporaryDir disk;
        DepthLayer depths (&network, disk.path ());
        depths.setDepths (true);
        const int w = mapSize.width (), h = mapSize.height ();
        Projection_ZYGRIB proj (w, h, 0, 0, scale);
        proj.setMapPointInScreen (151.6, -33.8, w/2, h/2);
        const QImage image = drawnAtLast (depths, &proj, network);
        QVERIFY (network.askedTo ("wms.gebco.net") > 0);
        QVERIFY (network.askedTo ("wms.gebco.net") < 30);
        // Far enough from the limits: two cells, smoothed
        const int d = 3 + int (scale * 2 / 240);
        for (int i : { 5, w/2 - d, w/2 + d, w - 5 }) {
            const QRgb land = image.pixel (i, h/2 - d);
            QVERIFY2 (qRed (land) > qBlue (land) + 8, qPrintable (QString::number (scale)));
            const QRgb sea = image.pixel (i, h/2 + d + 2);
            QVERIFY2 (qBlue (sea) > qRed (sea) + 40, qPrintable (QString::number (scale)));
        }
        const QRgb deep = image.pixel (w/2 - d - 2, h - 10), low = image.pixel (w/2 + d + 2, h - 10);
        QVERIFY2 (std::abs (qRed (deep) - 124) < 8 && std::abs (qRed (low) - 164) < 8,
                  qPrintable (QString ("%1: %2 %3").arg (scale).arg (qRed (deep)).arg (qRed (low))));
    }
}

//---------------------------------------------------------------------------
// Its server often has a problem for a moment. The older edition is there until then.
//---------------------------------------------------------------------------
void TestRoutePanel::gebcoIsAskedAgain ()
{
    TileNetwork network;
    network.emodnetIsHere = false;
    network.refusals = 1000;
    QTemporaryDir disk;
    DepthLayer depths (&network, disk.path ());
    depths.setDepths (true);
    Projection_ZYGRIB proj (mapSize.width (), mapSize.height (), 0, 0, 400);
    proj.setMapPointInScreen (151.6, -33.8, mapSize.width ()/2, mapSize.height ()/2);
    const QImage before = drawnAtLast (depths, &proj, network);
    QVERIFY (! isEmpty (before));
    const qsizetype nb = network.askedTo ("wms.gebco.net");
    QVERIFY (nb > 0);
    QCOMPARE (1000 - network.refusals, int (nb));   // once each, for the moment

    QCOMPARE (network.askedTo ("8bit"), 0);

    network.refusals = 0;                           // now with fewer colours
    QObject::connect (&depths, &DepthLayer::changed, &depths, [&] {drawn (depths, &proj);});
    QTRY_VERIFY_WITH_TIMEOUT (network.askedTo ("wms.gebco.net") >= 2*nb, 8000);
    QCOMPARE (network.askedTo ("8bit"), nb);
    QVERIFY (drawnAtLast (depths, &proj, network) != before);
}

//---------------------------------------------------------------------------
// Whole, from a tile to the other, and nothing where EMODnet has no depths.
//---------------------------------------------------------------------------
void TestRoutePanel::shallowIsobathsAreInTheirPlace ()
{
    const QImage none (GridCells (960, 9, 10, 538, 382).width,
                       GridCells (960, 9, 10, 538, 382).height, QImage::Format_ARGB32);
    QImage empty = none;
    empty.fill (Qt::transparent);
    QVERIFY (isEmpty (ShallowIsobaths::tile (empty, 10, 538, 382)));
    QVERIFY (ShallowIsobaths::tile (empty.copy (0, 0, 20, 20), 10, 538, 382).isNull ());

    TileNetwork network;
    QTemporaryDir disk;
    DepthLayer depths (&network, disk.path ());
    depths.setDepths (true);
    const int w = mapSize.width (), h = mapSize.height ();
    for (double scale : { 1000.0, 3000.0, 9000.0 }) {
        Projection_ZYGRIB proj (w, h, 0, 0, scale);
        proj.setMapPointInScreen (9.32, 41.3, w/2, h/2);
        const QImage image = drawnAtLast (depths, &proj, network);
        for (double lon : { 9.310, 9.320, 9.330 }) {
            int i = 0, j = 0, found = 0, away = 0;
            proj.map2screen (lon, 41.3, &i, &j);
            for (int y = 0; y < h; y++) {
                const auto isDark = [&] (int x) {return qGray (image.pixel (x, y)) < 75;};
                found += isDark (i-1) || isDark (i) || isDark (i+1) || isDark (i+2) || isDark (i-2);
                away += isDark (i-6) && isDark (i+6);
            }
            // (all, except for the numbers and their white border)
            QVERIFY2 (found > h - 90, qPrintable (QString ("%1 %2: %3").arg (scale).arg (lon).arg (found)));
            QVERIFY (away < 60);
        }
        // That of 5 metres, with its colour
        int i = 0, j = 0, found = 0;
        proj.map2screen (9.305, 41.3, &i, &j);
        for (int y = 0; y < h; y++) {
            bool red = false;
            for (int x = i-2; x <= i+2; x++) {
                const QRgb c = image.pixel (x, y);
                red = red || (qRed (c) > 150 && qGreen (c) < 90 && qBlue (c) > 80);
            }
            found += red;
        }
        QVERIFY2 (found > h - 90, qPrintable (QString ("%1: %2").arg (scale).arg (found)));
    }
    QVERIFY (network.askedTo ("SLD_BODY") > 0);
    QCOMPARE (network.askedTo ("gebco"), 0);
}

//---------------------------------------------------------------------------
// One cell of 3 metres in water of 30: its mean with the others is not shallow.
//---------------------------------------------------------------------------
void TestRoutePanel::smallShoalsHaveTheirIsobath ()
{
    const GridCells cells = ShallowIsobaths::cellsOf (11, 1076, 764);
    QImage answer (cells.width, cells.height, QImage::Format_ARGB32);
    const auto shade = [] (double depth) {
        const int grey = int (255 * (1 - depth/51));
        return qRgb (grey, grey, grey);
    };
    answer.fill (shade (30.5));
    const auto dangers = [&] {
        const QImage tile = ShallowIsobaths::tile (answer, 11, 1076, 764);
        int nb = 0;
        for (int j = 0; j < tile.height (); j++)
            for (int i = 0; i < tile.width (); i++)
                nb += tile.pixel (i, j) == ShallowIsobaths::DANGER_COLOR;
        return nb;
    };
    QCOMPARE (dangers (), 0);
    answer.setPixel (cells.width/2, cells.height/2, shade (3));
    QVERIFY (dangers () > 10);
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
    source.address = [] (int level, int x, int y, int) {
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
