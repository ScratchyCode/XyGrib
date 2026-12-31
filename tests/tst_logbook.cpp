#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QLabel>
#include <QMainWindow>
#include <QPainter>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QtTest>
#include <cmath>

#include "AngleSpinBox.h"
#include "Font.h"
#include "GribPlot.h"
#include "Logbook.h"
#include "LogbookPanel.h"
#include "Projection.h"
#include "RoutePanel.h"
#include "Settings.h"
#include "SheetText.h"
#include "Util.h"
#include "tst_logbook.h"

using namespace Logbook;
using SailRoute::Flow;
using SailRoute::Position;

namespace {

const double T0 = 1.8e9;            // 2027-01-15 08:00 UTC
const double HOUR = 3600;

bool close (double a, double b, double tolerance)
{
    if (std::fabs (a - b) <= tolerance)
        return true;
    qWarning ("%f instead of %f", a, b);
    return false;
}
bool closeAngle (double a, double b, double tolerance)
{
    return close (SailRoute::normalized180 (a - b), 0, tolerance);
}
Flow current (double towards, double speed)
{
    return Flow::blowingFrom (towards + 180, speed);
}

Fix start (double lon, double lat, double time = T0)
{
    Fix fix;
    fix.time = time;
    fix.position = { lon, lat };
    fix.start = true;
    return fix;
}

// The fix of a boat that keeps a heading, with a leeway and a current: moved a minute
// at a time, on a flat sea around it, without the functions of the program.
Fix sailed (const Fix &from, double hours, double heading, double speed, const Flow &sea,
            double leeway = 0, const Flow &wind = Flow ())
{
    const double RAD = 3.14159265358979 / 180;
    double course = heading;
    if (leeway != 0)
        course += SailRoute::normalized180 (wind.from () - heading) > 0 ? -leeway : leeway;
    // (the log measures along the bow)
    const double way = speed / std::cos (leeway*RAD);
    Fix fix = from;
    fix.start = false;
    const int minutes = int (std::lround (hours * 60));
    for (int i = 0; i < minutes; i++) {
        fix.position.lon += (way*std::sin (course*RAD) + sea.east) / 60 / 60
                                    / std::cos (fix.position.lat*RAD);
        fix.position.lat += (way*std::cos (course*RAD) + sea.north) / 60 / 60;
    }
    fix.time += minutes * 60;
    fix.compass = SailRoute::normalized360 (heading);
    fix.correction = 0;
    fix.log = Fix::KNOTS;
    fix.logValue = speed;
    fix.wind = wind;
    fix.forecastCurrent = Flow ();
    return fix;
}

template <class Button>
Button * buttonWith (const QWidget *widget, const QString &text, int number = 0)
{
    for (Button *button : widget->findChildren<Button *> ())
        if (button->text () == text && number-- == 0)
            return button;
    return nullptr;
}
QString textOf (const QWidget *panel, const char *label)
{
    return sheetText (panel->findChild<QLabel *> (label)->text ());
}

// Writes a fix in the panel and saves it.
void write (LogbookPanel &panel, const Fix &fix)
{
    QPushButton *pick = buttonWith<QPushButton> (&panel, "Choose on the map");
    pick->setChecked (true);
    panel.pointPicked (fix.position.lon, fix.position.lat);
    auto *time = panel.findChild<QDateTimeEdit *> ();
    time->setDateTime (QDateTime::fromSecsSinceEpoch (qint64 (fix.time), Qt::UTC));
    panel.findChild<QSpinBox *> ("heading")->setValue (int (std::lround (fix.compass)));
    panel.findChild<QDoubleSpinBox *> ("correction")->setValue (fix.correction);
    for (QComboBox *combo : panel.findChildren<QComboBox *> ())
        if (combo->findText ("No log") >= 0)
            combo->setCurrentIndex (combo->findData (int (fix.log)));
    panel.findChild<QDoubleSpinBox *> ("log")->setValue (fix.logValue);
    panel.findChild<QPushButton *> ("save")->click ();
}

struct Panels
{
    QTemporaryDir dir;
    QString file = dir.filePath ("logbook.csv");
    QMainWindow window;
    RoutePanel *route = new RoutePanel (&window);
    LogbookPanel *logbook = nullptr;
    explicit Panels (const std::vector<Fix> &fixes = {})
    {
        QFile f (file);
        if (! fixes.empty () && f.open (QIODevice::WriteOnly))
            f.write (toCsv (fixes));
        f.close ();
        logbook = new LogbookPanel (file, route, &window);
        window.addDockWidget (Qt::RightDockWidgetArea, route);
        window.addDockWidget (Qt::RightDockWidgetArea, logbook);
        window.tabifyDockWidget (route, logbook);
        route->hide ();
        window.show ();
        logbook->show ();
        logbook->raise ();
    }
};

} // namespace

//---------------------------------------------------------------------------
void TestLogbook::initTestCase ()
{
    Settings::initializeSettingsDir ();
    QVERIFY2 (Settings::getSettingsDir ().startsWith (qEnvironmentVariable ("XDG_CONFIG_HOME"))
                || qEnvironmentVariableIsSet ("CI"),        // a computer without a user
              "the tests must not touch the settings of the user");
    Settings::setUserSetting ("appDataDir", QStringLiteral (XYGRIB_SOURCE_DIR));
    QVERIFY (Settings::findAppDataDir ());
    Font::loadAllFonts ();
}
void TestLogbook::init ()
{
    Util::setSettings ({ { "logbook_hasDestination", false }, { "logbook_speed", 0 },
                         { "route_toDestination", false },
                         { "route_hasDeparture", false }, { "route_hasDestination", false } });
}

//===========================================================================
// Calculations
//===========================================================================
void TestLogbook::driftIsTheCurrent ()
{
    const Fix a = start (9, 43);
    const Fix b = sailed (a, 3, 200, 5.5, current (80, 0.9));
    const auto leg = legBetween (a, b);
    QVERIFY (leg && leg->hasLog && ! leg->hasForecast);
    QVERIFY (close (leg->hours, 3, 1e-9));
    QVERIFY (close (leg->drift.speed (), 0.9, 0.01));
    QVERIFY (closeAngle (leg->drift.towards (), 80, 0.5));
    // north, 5 kt, with 1 kt of current from behind
    const auto north = legBetween (a, sailed (a, 2, 0, 5, current (0, 1)));
    QVERIFY (close (north->miles, 12, 0.01));
    QVERIFY (close (north->speedOverGround, 6, 0.01));
    QVERIFY (closeAngle (north->course, 0, 0.01));
    QVERIFY (! legBetween (b, a));                      // back in time
}

void TestLogbook::compassAndMilesOfTheLog ()
{
    const Fix a = start (9, 43);
    Fix b = sailed (a, 4, 2, 5, Flow ());
    b.compass = 357;                                    // 5° east: 002° true
    b.correction = 5;
    b.log = Fix::MILES;
    b.logValue = 20;
    const auto leg = legBetween (a, b);
    QVERIFY (closeAngle (leg->heading, 2, 1e-9));
    QVERIFY (close (leg->speed, 5, 1e-9));
    QVERIFY (leg->drift.speed () < 0.01);
    QVERIFY (close (leg->uncertainty, 5 * std::hypot (0.0523, 0.05), 0.001));
}

void TestLogbook::leewayIsWhatTheForecastDoesNotExplain ()
{
    const Fix a = start (9, 43);
    for (const double windFrom : {310.0, 50.0}) {       // to port, to starboard
        const Flow wind = Flow::blowingFrom (windFrom, 18), sea = current (120, 0.6);
        Fix b = sailed (a, 2, 0, 5, sea, 6, wind);
        b.forecastCurrent = sea;
        const auto leg = legBetween (a, b);
        QVERIFY (leg->hasForecast && leg->hasSide);
        QCOMPARE (leg->starboard, windFrom == 50.0);
        QVERIFY (close (leg->leeway, 6, 0.1));
        QVERIFY (close (leg->restAhead, 0, 0.01));
        // The wind of the forecast, when nobody noted it
        b.wind = Flow ();
        b.forecastWind = wind;
        QVERIFY (close (legBetween (a, b)->leeway, 6, 0.1));
        // A log that shows 10 % less does not become leeway
        b.logValue = 4.5;
        QVERIFY (close (legBetween (a, b)->restAhead, 0.5, 0.01));
    }
}

void TestLogbook::windwardIsNotLeeway ()
{
    const Fix a = start (9, 43);
    Fix b = sailed (a, 2, 0, 5, current (90, 0.5), 0, Flow::blowingFrom (60, 15));
    b.forecastCurrent = current (0, 0);
    QVERIFY (legBetween (a, b)->leeway < -5);
}

void TestLogbook::noSideWithTheWindAhead ()
{
    const Fix a = start (9, 43);
    for (const double windFrom : {10.0, 190.0}) {
        Fix b = sailed (a, 2, 0, 5, current (90, 0.5), 0, Flow::blowingFrom (windFrom, 15));
        b.forecastCurrent = current (90, 0.2);
        const auto leg = legBetween (a, b);
        QVERIFY (leg->hasForecast && ! leg->hasSide);
        QVERIFY (close (leg->rest.speed (), 0.3, 0.01));
    }
}

void TestLogbook::withoutALog ()
{
    const Fix a = start (9, 43);
    Fix b = sailed (a, 2, 0, 5, Flow ());
    b.log = Fix::NO_LOG;
    const auto leg = legBetween (a, b);
    QVERIFY (leg && ! leg->hasLog);
    QVERIFY (close (leg->speedOverGround, 5, 0.01));
    b.position = { 19, 43 };                            // a degree typed wrong
    QVERIFY (legBetween (a, b)->isImplausible ());
}

void TestLogbook::acrossTheDateLine ()
{
    const Fix a = start (179.9, -20);
    Fix b = sailed (a, 4, 90, 6, current (180, 0.5));
    b.position.lon -= 360;
    const auto leg = legBetween (a, b);
    QVERIFY (close (leg->miles, 24.1, 0.1));
    QVERIFY (close (leg->drift.speed (), 0.5, 0.01));
    QVERIFY (closeAngle (leg->drift.towards (), 180, 1));
}

//---------------------------------------------------------------------------
void TestLogbook::twoTacksTellCurrentFromLeeway ()
{
    const Flow wind = Flow::blowingFrom (0, 16), sea = current (110, 0.7);
    std::vector<Fix> fixes { start (9, 43) };
    fixes.push_back (sailed (fixes.back (), 1.5, 48, 5.2, sea, 7, wind));
    QVERIFY (! separate (fixes, 1));
    fixes.push_back (sailed (fixes.back (), 1, 312, 4.8, sea, 7, wind));
    auto s = separate (fixes, 2);
    QVERIFY (s && s->isPlausible ());
    QVERIFY (close (s->leeway, 7, 0.1));
    QVERIFY (close (s->current.speed (), 0.7, 0.02));
    QVERIFY (closeAngle (s->current.towards (), 110, 1.5));
    QVERIFY (s->disagreement < 0.02);
    QCOMPARE (s->firstTime, fixes [1].time);
    // another leg on the same tack: still compared with the first one
    fixes.push_back (sailed (fixes.back (), 1, 312, 4.8, sea, 7, wind));
    s = separate (fixes, 3);
    QVERIFY (s);
    QCOMPARE (s->firstTime, fixes [1].time);
    // too long ago, another passage, engine
    std::vector<Fix> other = fixes;
    other.back ().time += maxHoursApart*HOUR;
    QVERIFY (! separate (other, 3));
    other = fixes;
    other [2].start = true;
    QVERIFY (! separate (other, 3));
    other = fixes;
    other.back ().engine = true;
    QVERIFY (! separate (other, 3));
}

void TestLogbook::sameTackTellsNothing ()
{
    const Flow wind = Flow::blowingFrom (0, 16), sea = current (110, 0.7);
    std::vector<Fix> fixes { start (9, 43) };
    fixes.push_back (sailed (fixes.back (), 1, 48, 5, sea, 7, wind));
    fixes.push_back (sailed (fixes.back (), 1, 70, 5, sea, 7, wind));
    QVERIFY (! separate (fixes, 2));
    QVERIFY (! separate (fixes, 0));
    QVERIFY (! separate (fixes, 9));
    QVERIFY (! separate ({}, 0));
}

void TestLogbook::aCurrentThatChangesIsNotHidden ()
{
    const Flow wind = Flow::blowingFrom (0, 16);
    std::vector<Fix> fixes { start (9, 43) };
    fixes.push_back (sailed (fixes.back (), 1, 45, 5, current (0, 1), 5, wind));
    fixes.push_back (sailed (fixes.back (), 1, 315, 5, current (180, 1), 5, wind));
    const auto s = separate (fixes, 2);
    QVERIFY (s);
    QVERIFY (close (s->disagreement, 2, 0.05));
    QVERIFY (! s->isPlausible ());
}

//---------------------------------------------------------------------------
void TestLogbook::steersAgainstTheCurrent_data ()
{
    QTest::addColumn<double> ("course");
    QTest::addColumn<double> ("set");
    QTest::addColumn<double> ("heading");
    QTest::addColumn<double> ("ground");
    // 5 kt, 3 kt of current: the triangle 3, 4, 5
    QTest::newRow ("from the left")  << 0.0   << 90.0  << 323.13 << 4.0;
    QTest::newRow ("from the right") << 0.0   << 270.0 << 36.87  << 4.0;
    QTest::newRow ("behind")         << 90.0  << 90.0  << 90.0   << 8.0;
    QTest::newRow ("ahead")          << 270.0 << 90.0  << 270.0  << 2.0;
}
void TestLogbook::steersAgainstTheCurrent ()
{
    QFETCH (double, course);
    QFETCH (double, set);
    QFETCH (double, heading);
    QFETCH (double, ground);
    const auto s = steer (course, 5, current (set, 3));
    QVERIFY (s);
    QVERIFY (closeAngle (s->heading, heading, 0.01));
    QVERIFY (close (s->speedOverGround, ground, 0.001));
}

// Sailed as told, with that current and leeway, the boat gets there.
void TestLogbook::steeringArrives ()
{
    const Fix a = start (9, 43);
    const Position to { 9.4, 43.35 };
    const double miles = SailRoute::greatCircleDistance (a.position, to);
    const double course = SailRoute::greatCircleBearing (a.position, to);
    const Flow sea = current (150, 0.8);
    for (const double windFrom : {320.0, 110.0}) {
        const Flow wind = Flow::blowingFrom (windFrom, 15);
        const auto s = steer (course, 5, sea, 6, wind);
        QVERIFY (s);
        const Fix end = sailed (a, miles / s->speedOverGround, s->heading, 5, sea, 6, wind);
        // (27 NM; the leeway makes the way a little longer than the log tells)
        QVERIFY (close (SailRoute::greatCircleDistance (end.position, to), 0, 0.25));
    }
}

void TestLogbook::currentStrongerThanTheBoat ()
{
    QVERIFY (! steer (0, 3, current (90, 3.5)));
    QVERIFY (! steer (0, 3, current (180, 3.5)));
    QVERIFY (steer (0, 3, current (0, 3.5)));
    QVERIFY (! steer (0, 0, Flow ()));
}

void TestLogbook::offTheLine ()
{
    const Position a {9, 0}, b {12, 0};                 // along the equator
    OffTrack off = offTrack (a, b, {10, 0.05});
    QVERIFY (close (off.miles, 3, 0.001));
    QVERIFY (closeAngle (off.towards, 0, 0.01));
    off = offTrack (a, b, {10, -0.05});
    QVERIFY (close (off.miles, 3, 0.001));
    QVERIFY (closeAngle (off.towards, 180, 0.01));
    QVERIFY (offTrack (a, b, {11, 0}).miles < 1e-6);
}

void TestLogbook::passagesAreApart ()
{
    std::vector<Fix> fixes;
    for (int i = 0; i < 6; i++) {
        fixes.push_back (start (9 + 0.1*i, 43, T0 + i*HOUR));
        fixes.back ().start = i == 0 || i == 3;
    }
    QCOMPARE (passageOf (fixes, 1).first, size_t (0));
    QCOMPARE (passageOf (fixes, 1).last, size_t (2));
    QCOMPARE (passageOf (fixes, 3).first, size_t (3));
    QCOMPARE (passageOf (fixes, 5).first, size_t (3));
    QCOMPARE (passageOf (fixes, 4).last, size_t (5));
    QVERIFY (! legBetween (fixes [2], fixes [3]));
}

void TestLogbook::efficiencyIsThatOfTheBoat ()
{
    const SailRoute::RoughBoat best (9, SailRoute::HULL_CRUISING, 1);
    const Flow wind = Flow::blowingFrom (110, 14);
    std::vector<Fix> fixes { start (9, 43) };
    fixes.push_back (sailed (fixes.back (), 2, 0, 0.8 * best.speed (110, 14), Flow (), 0, wind));
    // close hauled, and with the engine: not these
    fixes.push_back (sailed (fixes.back (), 2, 70, 2, Flow (), 0, wind));
    fixes.push_back (sailed (fixes.back (), 2, 0, 9, Flow (), 0, wind));
    fixes.back ().engine = true;
    const Efficiency e = efficiencyOf (fixes, passageOf (fixes, 0), best);
    QCOMPARE (e.legs, 1);
    QVERIFY (close (e.share, 0.8, 0.001));
    QVERIFY (close (e.hours, 2, 0.001));
}

void TestLogbook::averageOfTheForecast ()
{
    const Fix a = start (9, 43);
    const Fix b = sailed (a, 4, 90, 5, Flow ());
    // From 0 to 2 kt while the time goes on
    const SailRoute::Sampler growing = [] (const Position &, double t) {
        return current (45, 2 * (t - T0) / (4*HOUR));
    };
    const Flow mean = averageBetween (a, b, growing, false);
    QVERIFY (close (mean.speed (), 1, 0.001));
    QVERIFY (closeAngle (mean.towards (), 45, 0.01));
    // A wind of 20 kt that turns by 90° is still of 20 kt
    const SailRoute::Sampler turning = [] (const Position &, double t) {
        return Flow::blowingFrom (180 + 90 * (t - T0) / (4*HOUR), 20);
    };
    const Flow wind = averageBetween (a, b, turning, true);
    QVERIFY (close (wind.speed (), 20, 0.001));
    QVERIFY (closeAngle (wind.from (), 225, 0.5));
    // It ends before the leg: not known
    const SailRoute::Sampler shorter = [] (const Position &, double t) {
        return t < T0 + 3*HOUR ? current (45, 1) : Flow ();
    };
    QVERIFY (! averageBetween (a, b, shorter, false).known);
    QVERIFY (! averageBetween (a, b, SailRoute::Sampler (), false).known);
}

//===========================================================================
// File
//===========================================================================
void TestLogbook::fileIsReadAsWritten ()
{
    const QLocale before;
    QLocale::setDefault (QLocale (QLocale::Italian));   // where 1.5 is 1,5
    Fix a = start (-9.123456, -43.654321);
    a.note = "Partenza, con \"vento\"\nseconda riga; più tardi";
    Fix b = sailed (a, 2, 355, 5.4, Flow (), 0, Flow::blowingFrom (215, 17));
    b.correction = -3.5;
    b.engine = true;
    b.log = Fix::MILES;
    b.logValue = 10.8;
    b.note.clear ();
    b.forecastWind = Flow::blowingFrom (200, 15);
    b.forecastCurrent = current (75, 0.45);
    int bad = -1;
    const auto fixes = fromCsv (toCsv ({ a, b }), &bad);
    QLocale::setDefault (before);
    QCOMPARE (bad, 0);
    QCOMPARE (fixes.size (), size_t (2));
    QCOMPARE (fixes [0].note, a.note);
    QVERIFY (fixes [0].start && ! fixes [1].start);
    QVERIFY (! fixes [0].wind.known && ! fixes [0].forecastCurrent.known);
    QVERIFY (close (fixes [0].position.lon, a.position.lon, 1e-7));
    QVERIFY (close (fixes [1].position.lat, b.position.lat, 1e-7));
    QCOMPARE (fixes [1].time, b.time);
    QCOMPARE (fixes [1].compass, 355.0);
    QCOMPARE (fixes [1].correction, -3.5);
    QVERIFY (fixes [1].engine);
    QCOMPARE (fixes [1].log, Fix::MILES);
    QCOMPARE (fixes [1].logValue, 10.8);
    QVERIFY (closeAngle (fixes [1].wind.from (), 215, 0.01));
    QVERIFY (closeAngle (fixes [1].forecastWind.from (), 200, 0.01));
    QVERIFY (closeAngle (fixes [1].forecastCurrent.towards (), 75, 0.02));
    QVERIFY (close (fixes [1].forecastCurrent.speed (), 0.45, 0.001));
    QCOMPARE (toCsv (fixes), toCsv ({ a, b }));
}

void TestLogbook::fileOfASpreadsheet ()
{
    // Another order, other ends of line, columns missing, a mark at the beginning
    int bad = -1;
    const auto fixes = fromCsv ("\xEF\xBB\xBFlongitude,latitude,time_utc\r\n"
                                "9.5,43.5,2027-01-15T10:00:00Z\r\n"
                                "9,43,2027-01-15T08:00:00Z\r\n", &bad);
    QCOMPARE (bad, 0);
    QCOMPARE (fixes.size (), size_t (2));
    QCOMPARE (fixes [0].time, T0);
    QVERIFY (fixes [0].start);
    QCOMPARE (fixes [1].position.lon, 9.5);
    QVERIFY (fromCsv ("", &bad).empty ());
    QCOMPARE (bad, 0);
}

void TestLogbook::damagedLinesAreKept ()
{
    QTemporaryDir dir;
    const QString name = dir.filePath ("logbook.csv");
    QByteArray data = toCsv ({ start (9, 43), start (9.1, 43, T0 + HOUR) });
    data += "2027-01-15T10:00:00Z,abc,9,0\n2027-01-15T11:00:00Z,95,9,0\n";
    const auto onDisk = [] (const QString &f) {
        QFile file (f);
        return file.open (QIODevice::ReadOnly) ? file.readAll () : QByteArray ();
    };
    QFile file (name);
    QVERIFY (file.open (QIODevice::WriteOnly));
    file.write (data);
    file.close ();
    {
        Book book (name);
        QCOMPARE (book.fixes ().size (), size_t (2));
        QCOMPARE (onDisk (book.damagedCopy ()), data);
        QVERIFY (book.put (start (9.2, 43, T0 + 5*HOUR)));
        QCOMPARE (book.fixes ().size (), size_t (3));
        QCOMPARE (onDisk (book.damagedCopy ()), data);
    }
    QCOMPARE (Book (name).damagedCopy (), QString ());
    // Not a logbook at all
    QVERIFY (file.open (QIODevice::WriteOnly));
    file.write ("something else");
    file.close ();
    Book other (name);
    QVERIFY (other.fixes ().empty ());
    QCOMPARE (onDisk (other.damagedCopy ()), QByteArray ("something else"));
}

void TestLogbook::forecastStaysWithItsLeg ()
{
    QTemporaryDir dir;
    Book book (dir.filePath ("logbook.csv"));
    std::vector<Fix> fixes { start (9, 43) };
    for (int i = 0; i < 3; i++) {
        fixes.push_back (sailed (fixes.back (), 1, 90, 5, Flow ()));
        QVERIFY (book.put (fixes [i]));
    }
    QVERIFY (book.put (fixes [3]));
    const SailRoute::Sampler sea = [] (const Position &, double) {return current (90, 0.5);};
    QVERIFY (book.fillForecast (SailRoute::Sampler (), sea));
    QVERIFY (! book.fillForecast (SailRoute::Sampler (), sea));     // nothing left
    // Another file, another forecast: the old one stays
    const SailRoute::Sampler later = [] (const Position &, double) {return current (90, 2);};
    QVERIFY (! book.fillForecast (SailRoute::Sampler (), later));
    // The heading does not change the leg
    fixes [2].compass = 80;
    QVERIFY (book.put (fixes [2], fixes [2].time));
    QCOMPARE (book.fixes () [2].compass, 80.0);
    QVERIFY (book.fixes () [2].forecastCurrent.known);
    // The place changes this leg and the next one
    fixes [2].position.lat += 0.1;
    QVERIFY (book.put (fixes [2], fixes [2].time));
    QVERIFY (book.fixes () [1].forecastCurrent.known);
    QVERIFY (! book.fixes () [2].forecastCurrent.known);
    QVERIFY (! book.fixes () [3].forecastCurrent.known);
    // Written and read again
    QCOMPARE (toCsv (Book (book.fileName ()).fixes ()), toCsv (book.fixes ()));
    // Moved in time: one fix, not two
    Fix moved = fixes [3];
    moved.time += HOUR;
    QVERIFY (book.put (moved, fixes [3].time));
    QCOMPARE (book.fixes ().size (), size_t (4));
}

void TestLogbook::removingAStart ()
{
    QTemporaryDir dir;
    Book book (dir.filePath ("logbook.csv"));
    for (int i = 0; i < 6; i++) {
        Fix fix = start (9 + 0.1*i, 43, T0 + i*HOUR);
        fix.start = i == 3;
        QVERIFY (book.put (fix));
    }
    QVERIFY (book.fixes () [0].start);
    QVERIFY (book.remove (T0 + 3*HOUR));
    QVERIFY (book.fixes () [3].start);                  // not joined to the one before
    QVERIFY (book.remove (T0));
    QVERIFY (book.fixes () [0].start);
    QCOMPARE (book.fixes ().size (), size_t (4));
}

void TestLogbook::twoProgramsAtTheSameTime ()
{
    QTemporaryDir dir;
    const QString name = dir.filePath ("logbook.csv");
    Book one (name), two (name);
    QVERIFY (one.put (start (9, 43)));
    QVERIFY (two.put (start (9.1, 43, T0 + HOUR)));
    QCOMPARE (two.fixes ().size (), size_t (2));
    QVERIFY (one.remove (T0));
    QCOMPARE (one.fixes ().size (), size_t (1));
    QCOMPARE (Book (name).fixes ().size (), size_t (1));
}

void TestLogbook::notWrittenIsNotChanged ()
{
    QTemporaryDir dir;
    Book book (dir.filePath ("missing/logbook.csv"));
    QVERIFY (! book.put (start (9, 43)));
    QVERIFY (book.fixes ().empty ());
    QVERIFY (! book.error ().isEmpty ());
}

//===========================================================================
// Panel
//===========================================================================
void TestLogbook::panelSavesAFix ()
{
    Panels p;
    QVERIFY (textOf (p.logbook, "result").contains ("Save the fix of the departure"));
    const Fix a = start (9, 43);
    const Fix b = sailed (a, 2, 45, 5, current (130, 0.8));
    write (*p.logbook, a);
    QCOMPARE (textOf (p.logbook, "message"), QString ());
    write (*p.logbook, b);
    QCOMPARE (p.logbook->logbook ().fixes ().size (), size_t (2));
    const Fix &saved = p.logbook->logbook ().fixes () [1];
    QCOMPARE (saved.time, b.time);
    QVERIFY (! saved.start && ! saved.wind.known);
    QVERIFY (textOf (p.logbook, "result").contains ("0.8 kt towards 130°"));
    QVERIFY (textOf (p.logbook, "result").contains ("not known"));
    QCOMPARE (Book (p.file).fixes ().size (), size_t (2));
    // The next one is for now, with the heading of the last one
    auto *time = p.logbook->findChild<QDateTimeEdit *> ();
    QVERIFY (std::llabs (time->dateTime ().secsTo (QDateTime::currentDateTimeUtc ())) < 14*HOUR);
    QCOMPARE (p.logbook->findChild<QSpinBox *> ("heading")->value (), 45);
}

void TestLogbook::panelRefusesWhatIsMissing ()
{
    Panels p ({ start (9, 43) });
    p.logbook->findChild<QPushButton *> ("save")->click ();
    QVERIFY (textOf (p.logbook, "message").contains ("Write the position"));
    write (*p.logbook, start (9.5, 43));                // the same time
    QVERIFY (textOf (p.logbook, "message").contains ("already a fix"));
    QCOMPARE (p.logbook->logbook ().fixes ().size (), size_t (1));
    QCOMPARE (p.logbook->logbook ().fixes () [0].position.lon, 9.0);
    p.logbook->pointPicked (1, 1);                      // a click for something else
    QVERIFY (p.logbook->findChild<AngleSpinBox *> ()->value () > 40);
}

void TestLogbook::panelChangesAFix ()
{
    const Fix a = start (9, 43);
    Panels p ({ a, sailed (a, 2, 45, 5, Flow ()), start (10, 43, T0 + 9*HOUR) });
    auto *table = p.logbook->findChild<QTableWidget *> ();
    QCOMPARE (table->currentRow (), 2);
    table->selectRow (1);
    buttonWith<QPushButton> (p.logbook, "Change")->click ();
    QCOMPARE (p.logbook->findChild<QSpinBox *> ("heading")->value (), 45);
    p.logbook->findChild<QSpinBox *> ("heading")->setValue (50);
    p.logbook->findChild<QPushButton *> ("save")->click ();
    QCOMPARE (p.logbook->logbook ().fixes ().size (), size_t (3));
    QCOMPARE (p.logbook->logbook ().fixes () [1].compass, 50.0);
    QCOMPARE (table->currentRow (), 1);
    QCOMPARE (p.logbook->findChild<QPushButton *> ("save")->text (), QString ("Save the fix"));
}

void TestLogbook::panelTellsWhatToSteer ()
{
    Util::setSettings ({ { "logbook_hasDestination", true },
                         { "logbook_destinationLon", 9.0 }, { "logbook_destinationLat", 44.0 } });
    const Fix a = start (9, 43);
    Fix b = sailed (a, 1, 0, 5, current (90, 3));
    b.position = { 9, 43 + 5/60.0 };
    b.position.lon += 3 / 60.0 / std::cos (b.position.lat * 3.14159265 / 180);
    b.correction = 4;
    b.compass = 356;
    Panels p ({ a, b });
    const QString text = textOf (p.logbook, "result");
    // 55 NM to go, nearly north; from 3 kt of current from the west
    QVERIFY2 (text.contains ("Off the line from the start | 3.0 NM towards 090°"),
              qPrintable (text));
    QVERIFY2 (text.contains ("true heading 320° / (compass 316°)"), qPrintable (text));
    // Remembered at once, not when the program ends
    p.logbook->findChildren<AngleSpinBox *> ().at (2)->setValue (43.9);
    QCOMPARE (Util::getSetting ("logbook_destinationLat", 0).toDouble (), 43.9);
    // An older fix is only looked at
    p.logbook->findChild<QTableWidget *> ()->selectRow (0);
    QVERIFY (! textOf (p.logbook, "result").contains ("true heading "));
    p.logbook->findChild<QTableWidget *> ()->selectRow (1);
    p.logbook->findChild<QDoubleSpinBox *> ("speedToKeep")->setValue (2.5);
    QVERIFY (textOf (p.logbook, "result").contains ("stronger than the boat"));
}

//---------------------------------------------------------------------------
// With a real file: the forecast is noted with the leg, and stays after it is closed.
//---------------------------------------------------------------------------
void TestLogbook::panelComparesWithTheForecast ()
{
    GribPlot plot;
    plot.loadFile (QStringLiteral (XYGRIB_SOURCE_DIR "/tests/data/sailing.grb"), nullptr, 100);
    QVERIFY (plot.isReaderOk ());
    const double t = double (*plot.getListDates ()->begin ());
    const Fix a = start (9, 43, t);
    Panels p ({ a, sailed (a, 2, 0, 5, current (90, 1)) });
    QVERIFY (! p.logbook->logbook ().fixes () [1].forecastWind.known);
    p.logbook->setPlotter (&plot);
    const Fix &fix = p.logbook->logbook ().fixes () [1];
    QVERIFY (fix.forecastWind.known);
    p.logbook->setPlotter (nullptr);
    QVERIFY (Book (p.file).fixes () [1].forecastWind.known);
    // 0.5 m/s at the hour 0, 1 at the hour 6: from 0 to 2, 0.583 on average
    QVERIFY (close (fix.forecastCurrent.speed (), 0.583 * 3600/1852, 0.01));
    QVERIFY (closeAngle (fix.forecastCurrent.towards (), 90, 0.1));
    QVERIFY (textOf (p.logbook, "result").contains ("Forecast current | 1.1 kt towards 090°"));
}

void TestLogbook::routeStartsFromTheLastFix ()
{
    const Fix a = start (9, 43);
    const Fix b = sailed (a, 2, 45, 5, Flow ());
    Panels p ({ a, b });
    connect (p.logbook, &LogbookPanel::routeAsked, p.route, &QWidget::show);
    buttonWith<QPushButton> (p.logbook, "Weather routing from the last fix")->click ();
    QTRY_VERIFY (! p.route->currentRoute ().empty ());
    const auto &first = p.route->currentRoute ().track.front ();
    QCOMPARE (first.time, b.time);
    QVERIFY (close (first.position.lon, b.position.lon, 1e-4));
    QVERIFY (close (first.position.lat, b.position.lat, 1e-4));
}

void TestLogbook::isDrawnOnlyWithThePanel ()
{
    const Fix a = start (9, 43);
    const Fix b = sailed (a, 6, 45, 5, current (130, 2));
    Panels p ({ a, b });
    QVERIFY (! p.logbook->logbookLayer ()->isEmpty ());
    Projection_ZYGRIB proj (400, 300, 9.3, 43.2, 100);
    proj.setVisibleArea (8.8, 42.8, 9.9, 43.6);
    const auto drawn = [&] {
        QImage image (400, 300, QImage::Format_ARGB32_Premultiplied);
        image.fill (Qt::black);
        QPainter pnt (&image);
        p.logbook->logbookLayer ()->draw (pnt, &proj);
        return image;
    };
    const auto count = [] (const QImage &image, const QColor &color) {
        int n = 0;
        for (int j = 0; j < image.height (); j++)
            for (int i = 0; i < image.width (); i++)
                n += image.pixelColor (i, j) == color;
        return n;
    };
    QVERIFY (count (drawn (), LogbookLayer::trackColor ()) > 50);
    QVERIFY (count (drawn (), LogbookLayer::driftColor ()) > 20);
    // Behind another panel it is still open
    p.route->show ();
    p.route->raise ();
    QTest::qWait (50);
    p.logbook->findChild<QTableWidget *> ()->selectRow (0);
    p.logbook->findChild<QTableWidget *> ()->selectRow (1);
    QVERIFY (! p.logbook->logbookLayer ()->isEmpty ());
    p.logbook->hide ();
    QVERIFY (p.logbook->logbookLayer ()->isEmpty ());
    QCOMPARE (count (drawn (), LogbookLayer::trackColor ()), 0);

    // Closed before the window is there, as when the program starts
    QMainWindow window;
    auto *closed = new LogbookPanel (p.file, nullptr, &window);
    window.addDockWidget (Qt::RightDockWidgetArea, closed);
    closed->hide ();
    window.show ();
    QTest::qWait (50);
    QVERIFY (closed->logbookLayer ()->isEmpty ());
    closed->show ();
    QVERIFY (! closed->logbookLayer ()->isEmpty ());
}

//---------------------------------------------------------------------------
int main (int argc, char **argv)
{
    QTemporaryDir home;
    for (const char *dir : {"XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME"})
        qputenv (dir, home.path ().toUtf8 ());
    qputenv ("TZ", "UTC");
    QApplication app (argc, argv);
    TestLogbook test;
    return QTest::qExec (&test, argc, argv);
}
