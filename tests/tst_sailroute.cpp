#include <QtTest>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QtEndian>
#include <cmath>

#include "GribReader.h"
#include "GshhsReader.h"
#include "LandMap.h"
#include "RouteWeather.h"
#include "SailRoute.h"
#include "tst_sailroute.h"

using namespace SailRoute;

namespace {

const double HOUR = 3600;

// Los Angeles and New York, the example of the Aviation Formulary (E. Williams)
const Position LAX {-(118 + 24/60.0), 33 + 57/60.0};
const Position JFK {-(73 + 47/60.0), 40 + 38/60.0};

bool close (double a, double b, double tolerance)
{
    if (std::fabs (a - b) <= tolerance)
        return true;
    qWarning ("%f instead of %f", a, b);
    return false;
}

Sampler steady (const Flow &flow)
{
    return [flow] (const Position &, double) {return flow;};
}
Sampler wind (double from, double speed)
{
    return steady (Flow::blowingFrom (from, speed));
}

Plan headingPlan (double heading, double speed, double hours)
{
    Plan plan;
    plan.mode = Plan::BY_HEADING;
    plan.from = {9, 43};
    plan.departure = 1000000;
    plan.heading = heading;
    plan.speed = speed;
    plan.hours = hours;
    return plan;
}
Plan destinationPlan (const Position &from, const Position &to, double speed)
{
    Plan plan;
    plan.mode = Plan::TO_DESTINATION;
    plan.from = from;
    plan.to = to;
    plan.speed = speed;
    return plan;
}
const RoughBoat boat (9.35, HULL_STANDARD);      // about 11 m

time_t dateOf (int hour)
{
    return QDateTime (QDate (2026, 12, 24), QTime (0, 0),
                      QTimeZone::utc ()).toSecsSinceEpoch () + hour*3600;
}

//---------------------------------------------------------------------------
// Coastlines like those of the files gshhs_*.rim
//---------------------------------------------------------------------------
QByteArray coastline (int level, const std::vector<Position> &points)
{
    QByteArray data;
    const auto add = [&data] (qint32 value) {
        char bytes [4];
        qToLittleEndian (value, bytes);
        data.append (bytes, 4);
    };
    add (0);
    add (qint32 (points.size ()));
    add (level);
    for (int i = 0; i < 6; i++)     // limits, area, Greenwich and source
        add (0);
    for (const Position &p : points) {
        add (qint32 (std::lround (p.lon * 1e6)));
        add (qint32 (std::lround (p.lat * 1e6)));
    }
    return data;
}
QByteArray square (int level, double west, double south, double size)
{
    return coastline (level, { {west, south}, {west + size, south},
                               {west + size, south + size}, {west, south + size} });
}
QString written (const QTemporaryDir &dir, const QByteArray &data)
{
    QFile file (dir.filePath ("gshhs_2.rim"));
    if (! file.open (QIODevice::WriteOnly))
        return QString ();
    file.write (data);
    return file.fileName ();
}
const QString mapOfTheProgram = XYGRIB_SOURCE_DIR "/data/maps/gshhs/gshhs_2.rim";

} // namespace

//===========================================================================
void TestSailRoute::hullSpeeds ()
{
    QVERIFY (close (waterlineLength (12), 10.2, 1e-9));
    QVERIFY (close (hullSpeed (10), 7.684, 0.001));
    QVERIFY (close (hullSpeed (10, hullFactor (HULL_CRUISING)), 6.532, 0.001));
    QVERIFY (close (hullSpeed (10, hullFactor (HULL_STANDARD)), 7.684, 0.001));
    QVERIFY (close (hullSpeed (10, hullFactor (HULL_FAST)), 8.453, 0.001));
    QVERIFY (close (hullSpeed (10, hullFactor (HULL_PLANING)), 8.453, 0.001));
    QCOMPARE (hullSpeed (0), 0.0);
}

//---------------------------------------------------------------------------
void TestSailRoute::distancesAndBearings ()
{
    QVERIFY (close (greatCircleDistance (LAX, JFK), 2144, 1));
    QVERIFY (close (greatCircleBearing (LAX, JFK), 65.9, 0.1));
    QVERIFY (close (rhumbDistance (LAX, JFK), 2164.6, 1));
    QVERIFY (close (rhumbBearing (LAX, JFK), 79.3, 0.1));

    // one minute of latitude is one mile, one of longitude is less
    QVERIFY (close (greatCircleDistance ({9, 43}, {9, 44}), 60, 1e-6));
    QVERIFY (close (rhumbDistance ({9, 43}, {9, 44}), 60, 1e-6));
    QVERIFY (close (rhumbDistance ({9, 60}, {11, 60}), 60, 1e-6));
    QVERIFY (close (rhumbBearing ({9, 60}, {8, 60}), 270, 1e-6));

    // the short way across the date line
    QVERIFY (close (rhumbDistance ({179, 0}, {-179, 0}), 120, 1e-6));
    QVERIFY (close (rhumbBearing ({179, 0}, {-179, 0}), 90, 1e-6));
    QVERIFY (close (greatCircleDistance ({179, 0}, {-179, 0}), 120, 1e-6));
}

//---------------------------------------------------------------------------
void TestSailRoute::pointsAlongTheLines ()
{
    // (same example: 100 miles from Los Angeles, course 66°)
    Position p = greatCirclePoint (LAX, 66, 100);
    QVERIFY (close (p.lat, 34 + 37/60.0, 0.01));
    QVERIFY (close (p.lon, -(116 + 33/60.0), 0.01));

    for (double bearing : {0.0, 37.0, 90.0, 151.0, 180.0, 270.0, 333.0}) {
        for (double miles : {0.5, 50.0, 900.0}) {
            p = rhumbPoint ({9, 43}, bearing, miles);
            QVERIFY (close (rhumbDistance ({9, 43}, p), miles, 1e-6*miles + 1e-9));
            QVERIFY (close (normalized180 (rhumbBearing ({9, 43}, p) - bearing), 0, 1e-4));
            p = greatCirclePoint ({9, 43}, bearing, miles);
            QVERIFY (close (greatCircleDistance ({9, 43}, p), miles, 1e-6*miles + 1e-9));
            QVERIFY (close (normalized180 (greatCircleBearing ({9, 43}, p) - bearing), 0, 1e-4));
        }
    }
    // no farther than the pole
    p = rhumbPoint ({9, 80}, 0, 2000);
    QVERIFY (p.lat <= 89.0001 && std::isfinite (p.lon));
}

//===========================================================================
void TestSailRoute::windComesFrom ()
{
    for (double from : {0.0, 10.0, 90.0, 200.0, 359.0}) {
        const Flow f = Flow::blowingFrom (from, 12);
        QVERIFY (f.known);
        QVERIFY (close (f.speed (), 12, 1e-9));
        QVERIFY (close (normalized180 (f.from () - from), 0, 1e-9));
        QVERIFY (close (normalized180 (f.towards () - from - 180), 0, 1e-9));
    }
    // a north wind goes to the south
    QVERIFY (Flow::blowingFrom (0, 5).north < -4.99);
    QVERIFY (Flow::blowingFrom (270, 5).east > 4.99);
    QVERIFY (! Flow ().known);
}

//---------------------------------------------------------------------------
void TestSailRoute::pointsOfSail_data ()
{
    QTest::addColumn<double> ("heading");
    QTest::addColumn<double> ("twa");
    QTest::addColumn<bool>   ("starboard");
    QTest::addColumn<int>    ("sail");

    // the wind comes from 10°
    QTest::newRow ("in irons")        <<  10.0 <<   0.0 << true  << int (SAIL_NO_GO);
    QTest::newRow ("no go")           << 336.0 <<  34.0 << true  << int (SAIL_NO_GO);
    QTest::newRow ("close hauled")    << 335.0 <<  35.0 << true  << int (SAIL_CLOSE_HAULED);
    QTest::newRow ("close hauled, port") << 55.0 << 45.0 << false << int (SAIL_CLOSE_HAULED);
    QTest::newRow ("end of close hauled") << 311.0 << 59.0 << true << int (SAIL_CLOSE_HAULED);
    QTest::newRow ("reach")           << 310.0 <<  60.0 << true  << int (SAIL_BEAM_REACH);
    QTest::newRow ("reach, port")     << 100.0 <<  90.0 << false << int (SAIL_BEAM_REACH);
    QTest::newRow ("broad reach")     << 120.0 << 110.0 << false << int (SAIL_BROAD_REACH);
    QTest::newRow ("running")         << 220.0 << 150.0 << true  << int (SAIL_RUNNING);
    QTest::newRow ("end of running")  << 205.0 << 165.0 << true  << int (SAIL_RUNNING);
    QTest::newRow ("dead run")        << 176.0 << 166.0 << false << int (SAIL_DEAD_RUN);
}
void TestSailRoute::pointsOfSail ()
{
    QFETCH (double, heading);
    QFETCH (double, twa);
    QFETCH (bool, starboard);
    QFETCH (int, sail);
    // (a little beyond the limits: the angles are not whole numbers inside)
    const double side = starboard ? -1 : 1;
    const Route route = compute (headingPlan (heading + side*1e-7, 5, 1), boat, wind (10, 12));
    const Point &p = route.track.front ();
    QVERIFY (close (p.twa, twa, 1e-6));
    if (twa > 0)
        QCOMPARE (p.starboard, starboard);
    if (sail == SAIL_RUNNING && twa == 165.0)
        QCOMPARE (pointOfSail (165), SAIL_RUNNING);
    else
        QCOMPARE (int (p.sail), sail);
}

//---------------------------------------------------------------------------
void TestSailRoute::roughBoatIsPlausible ()
{
    const HullProfile hulls [] = { HULL_CRUISING, HULL_STANDARD, HULL_FAST, HULL_PLANING };
    for (HullProfile hull : hulls) {
        const RoughBoat b (9.35, hull);
        for (double twa = 0; twa <= 180; twa += 1) {
            for (double tws = 0; tws <= 60; tws += 0.5) {
                const double v = b.speed (twa, tws);
                QVERIFY (std::isfinite (v) && v >= 0);
                QVERIFY (twa > 25 || v == 0);
                QVERIFY (tws > 1 || v == 0);            // drifting
                // more wind, more speed, until the sails are reefed (on a flat sea)
                if (tws < 20)
                    QVERIFY (v / upwindShare (twa, tws) <= b.speed (twa, tws + 0.5)
                                                    / upwindShare (twa, tws + 0.5) + 1e-9);
                else if (tws >= 25)
                    QVERIFY (v >= b.speed (twa, tws + 0.5) - 1e-9);
            }
            // no steps between the angles
            QVERIFY (std::fabs (b.speed (twa, 15) - b.speed (twa + 1, 15)) < 0.8);
        }
        // the usual angles against the wind and before it
        for (double tws : {6.0, 12.0, 20.0}) {
            QVERIFY (b.bestUpwindAngle (tws) >= 38 && b.bestUpwindAngle (tws) <= 52);
            QVERIFY (b.bestDownwindAngle (tws) >= 140 && b.bestDownwindAngle (tws) <= 175);
        }
    }
    const RoughBoat cruising (9.35, HULL_CRUISING), fast (9.35, HULL_FAST),
                    planing (9.35, HULL_PLANING);
    for (double tws : {3.0, 8.0, 15.0, 30.0})
        for (double twa = 30; twa <= 180; twa += 1) {
            QVERIFY (cruising.speed (twa, tws) < boat.speed (twa, tws));
            QVERIFY (boat.speed (twa, tws) < fast.speed (twa, tws));
        }
    // Only a planing hull leaves its hull speed behind.
    const double limit = hullSpeed (9.35, 1.1);
    QVERIFY (planing.speed (135, 20) > 1.4 * limit);
    QVERIFY (fast.speed (135, 20) < 1.15 * limit);
    // the efficiency, and the length
    QVERIFY (close (RoughBoat (9.35, HULL_FAST, 0.45).speed (90, 12),
                    fast.speed (90, 12) / 2, 1e-9));
    QVERIFY (close (RoughBoat (4*9.35, HULL_FAST).speed (90, 12),
                    fast.speed (90, 12) * 2, 1e-9));
}

//---------------------------------------------------------------------------
// Polars published by the ORC: a cruiser-racer of 9.18 m (Finngulf 28) and a
// light racing boat of 11.30 m (IC 37).
//---------------------------------------------------------------------------
void TestSailRoute::roughBoatIsLikeTheRealOnes ()
{
    struct Row { double twa; std::vector<double> speeds; };     // at 6, 8, 10, 12, 16, 20 kt
    const std::vector<Row> cruiser {
        {  52, {4.55, 5.39, 5.96, 6.27, 6.47, 6.47} }, {  75, {4.99, 5.89, 6.32, 6.56, 6.91, 7.08} },
        {  90, {5.22, 6.15, 6.56, 6.78, 7.03, 7.43} }, { 120, {5.07, 6.09, 6.57, 6.92, 7.69, 8.32} },
        { 135, {4.58, 5.61, 6.31, 6.68, 7.41, 8.23} }, { 150, {3.91, 4.87, 5.70, 6.22, 6.77, 7.36} } };
    const std::vector<Row> racer {
        {  52, {6.28, 7.36, 7.82, 8.03, 8.30, 8.43} }, {  75, {6.88, 7.78, 8.39, 8.86, 9.39, 9.72} },
        {  90, {6.75, 7.74, 8.37, 9.02, 10.05, 10.70} }, { 120, {6.69, 7.95, 8.88, 9.76, 11.06, 12.32} },
        { 135, {6.02, 7.50, 8.39, 9.30, 11.68, 13.91} }, { 150, {5.03, 6.38, 7.46, 8.31, 10.11, 12.98} } };
    const double winds [] = {6, 8, 10, 12, 16, 20};
    const auto compare = [&winds] (const RoughBoat &rough, const std::vector<Row> &real) {
        for (const Row &row : real)
            for (size_t i = 0; i < row.speeds.size (); i++)
                QVERIFY (close (rough.speed (row.twa, winds [i])
                                    / upwindShare (row.twa, winds [i]) / row.speeds [i], 1, 0.06));
    };
    compare (RoughBoat (waterlineLength (9.18),  HULL_STANDARD, 1), cruiser);
    compare (RoughBoat (waterlineLength (11.30), HULL_PLANING,  1), racer);
}

//---------------------------------------------------------------------------
// Leeway, waves and tacks: only against the wind, and only when it is fresh.
//---------------------------------------------------------------------------
void TestSailRoute::theSeaSlowsDownUpwind ()
{
    for (bool engine : {false, true}) {
        for (double twa = 0; twa <= 180; twa += 1)
            for (double tws = 0; tws <= 60; tws += 1) {
                const double share = upwindShare (twa, tws, engine);
                QVERIFY (share >= 0.5 && share <= 1);
                QCOMPARE (share < 1, twa < 90 && tws > 10);
                QVERIFY (share >= upwindShare (twa, tws + 1, engine));
                QVERIFY (share <= upwindShare (twa + 1, tws, engine));
            }
        // the wind on the beam or behind it changes nothing
        QCOMPARE (upwindShare (90, 40, engine), 1.0);
    }
    QVERIFY (close (upwindShare (45, 25), 0.75, 1e-9));
    QVERIFY (close (upwindShare (0, 25, true), 0.70, 1e-9));

    // A cruiser of 11 m gains 3 to 3.5 kt against a moderate wind, less in a strong one.
    const RoughBoat cruiser (waterlineLength (11), HULL_CRUISING, 0.9);
    const auto vmg = [&cruiser] (double tws) {return cruiser.progress (0, tws);};
    QVERIFY (vmg (12) > 3 && vmg (12) < 3.5);
    QVERIFY (vmg (25) > 2.4 && vmg (25) < 0.85 * vmg (12));
    QVERIFY (vmg (35) < vmg (25));
}

//---------------------------------------------------------------------------
void TestSailRoute::bestVmgIsNeverLower ()
{
    for (HullProfile hull : {HULL_CRUISING, HULL_STANDARD, HULL_FAST, HULL_PLANING}) {
        const RoughBoat rough (9.35, hull, 0.9);
        for (double tws = 4; tws <= 30; tws += 1) {
            const auto vmg = [&] (double twa) {
                return std::fabs (rough.speed (twa, tws) * std::cos (twa*M_PI/180));
            };
            const double upwind = rough.bestUpwindAngle (tws);
            const double downwind = rough.bestDownwindAngle (tws);
            for (double twa = 0; twa <= 180; twa += 0.5) {
                const auto best = betterVmg (rough, twa, tws);
                if (best) {
                    QCOMPARE (best->twa, twa < 90 ? upwind : downwind);
                    QVERIFY (twa < 90 ? twa < best->twa : twa > best->twa);
                    QVERIFY (close (best->vmg, vmg (best->twa), 1e-9));
                    QVERIFY (best->vmg >= vmg (twa) + 0.1 - 1e-9);
                }
                else if (twa < upwind || twa > downwind)
                    QVERIFY (vmg (twa < 90 ? upwind : downwind) < vmg (twa) + 0.1);
            }
            QVERIFY (betterVmg (rough, 10, tws));
            QVERIFY (! betterVmg (rough, 90, tws));
        }
    }
}

//===========================================================================
void TestSailRoute::byHeading ()
{
    Plan plan = headingPlan (90, 6, 10);
    const Route route = compute (plan, boat, Sampler ());
    QCOMPARE (route.end, Route::COMPLETE);
    QVERIFY (close (route.miles, 60, 1e-6));
    QVERIFY (close (route.hours, 10, 1e-9));
    QCOMPARE (route.points.size (), size_t (11));       // 0, 1, ... 10 h
    for (size_t i = 0; i < route.points.size (); i++) {
        const Point &p = route.points [i];
        QVERIFY (close (p.time, plan.departure + i*HOUR, 1e-6));
        QVERIFY (close (p.miles, 6.0*i, 1e-6));
        QVERIFY (close (p.position.lat, 43, 1e-9));
        QVERIFY (! p.wind.known);
    }
    QVERIFY (close (route.points.back ().position.lon,
                    9 + 1/std::cos (43*M_PI/180), 1e-4));
    QCOMPARE (route.driftMiles, 0.0);

    // every half hour, and the last one even if it is not a whole step
    plan.stepMinutes = 30;
    plan.hours = 2.75;
    const Route shorter = compute (plan, boat, Sampler ());
    QCOMPARE (shorter.points.size (), size_t (7));
    QVERIFY (close (shorter.points [5].hours, 2.5, 1e-9));
    QVERIFY (close (shorter.points.back ().hours, 2.75, 1e-9));

    // nothing to calculate
    plan.hours = 0;
    QVERIFY (compute (plan, boat, Sampler ()).empty ());
    QVERIFY (compute (headingPlan (90, 0, 10), boat, Sampler ()).empty ());
}

//---------------------------------------------------------------------------
void TestSailRoute::toADestination ()
{
    Plan plan = destinationPlan (LAX, JFK, 10);
    const Route great = compute (plan, boat, Sampler ());
    QCOMPARE (great.end, Route::COMPLETE);
    QVERIFY (close (great.miles, 2144, 1));
    QVERIFY (close (great.hours, 214.4, 0.1));
    const Position end = great.track.back ().position;
    QVERIFY (close (end.lon, JFK.lon, 1e-6));
    QVERIFY (close (end.lat, JFK.lat, 1e-6));
    // the heading changes, the northernmost point is beyond the destination
    QVERIFY (close (great.track.front ().heading, 65.9, 0.1));
    QVERIFY (close (great.track.back ().heading, 93.9, 0.5));
    for (const Point &p : great.points)
        QVERIFY (close (greatCircleDistance (LAX, p.position)
                        + greatCircleDistance (p.position, JFK), great.miles, 1e-3));

    plan.path = Plan::RHUMB_LINE;
    const Route rhumb = compute (plan, boat, Sampler ());
    QVERIFY (rhumb.miles > great.miles + 15);
    QVERIFY (close (rhumb.track.back ().position.lat, JFK.lat, 1e-4));
    QVERIFY (close (rhumb.track.back ().position.lon, JFK.lon, 1e-4));
    for (const Point &p : rhumb.points)
        QVERIFY (close (p.heading, 79.3, 0.1));

    // already there
    QVERIFY (compute (destinationPlan (LAX, LAX, 10), boat, Sampler ()).empty ());
    // too far for the speed
    QCOMPARE (compute (destinationPlan (LAX, JFK, 1), boat, Sampler ()).end,
              Route::TOO_LONG);
}

//---------------------------------------------------------------------------
void TestSailRoute::acrossTheDateLine ()
{
    for (Plan::Path path : {Plan::GREAT_CIRCLE, Plan::RHUMB_LINE}) {
        for (bool eastward : {true, false}) {
            Plan plan = destinationPlan ({eastward ? 170.0 : -170.0, 20},
                                       {eastward ? -170.0 : 170.0, 25}, 8);
            plan.path = path;
            const Route route = compute (plan, boat, Sampler ());
            QCOMPARE (route.end, Route::COMPLETE);
            for (size_t i = 1; i < route.track.size (); i++)
                QVERIFY (std::fabs (route.track [i].position.lon
                                    - route.track [i-1].position.lon) < 0.1);
            QVERIFY (close (route.track.back ().position.lon, eastward ? 190 : -190, 1e-3));
        }
    }
}

//---------------------------------------------------------------------------
// The wind is that of the time and place of the boat, not of the departure.
//---------------------------------------------------------------------------
void TestSailRoute::everyPointHasItsWind ()
{
    const Plan plan = headingPlan (0, 6, 12);
    // it veers by 10° each hour and grows with the latitude; unknown after 9 h
    const Sampler sampler = [&plan] (const Position &p, double time) {
        const double hours = (time - plan.departure) / HOUR;
        return hours > 9.0001 ? Flow ()
                              : Flow::blowingFrom (40 + 10*hours, 10 + (p.lat - 43)*10);
    };
    const Route route = compute (plan, boat, sampler);
    for (const Point &p : route.points) {
        QCOMPARE (p.wind.known, p.hours < 9.01);
        if (! p.wind.known)
            continue;
        QVERIFY (close (p.twa, 40 + 10*p.hours, 1e-6));
        QVERIFY (p.starboard);
        QVERIFY (close (p.wind.speed (), 10 + p.hours, 1e-3));
        QVERIFY (close (p.expectedSpeed, boat.speed (p.twa, p.wind.speed ()), 1e-9));
        QVERIFY (close (p.vmg, p.expectedSpeed * std::cos (p.twa*M_PI/180), 1e-9));
        QVERIFY (close (p.speed, 6, 1e-9));         // the one asked
    }
    QVERIFY (close (route.hoursWithoutWind, 12 - 9.0 - 1/6.0, 0.01));

    // with the speed of the wind, and the one asked where there is none
    Plan sailing = plan;
    sailing.propulsion = Plan::SAIL;
    sailing.speed = 4;
    const Route estimated = compute (sailing, boat, sampler);
    for (const Point &p : estimated.points)
        QVERIFY (close (p.speed, p.wind.known
                            ? boat.progress (p.twa, p.wind.speed ()) : 4, 1e-9));
}

//---------------------------------------------------------------------------
void TestSailRoute::tacksInTheNoGoZone ()
{
    const double tws = 12;
    bool zigzag = false;
    const double best = boat.bestUpwindAngle (tws);
    const double vmg = boat.speed (best, tws) * std::cos (best*M_PI/180);
    QVERIFY (close (boat.progress (0, tws, &zigzag), vmg, 1e-9));
    QVERIFY (zigzag);
    boat.progress (90, tws, &zigzag);
    QVERIFY (! zigzag);
    for (double twa = 0; twa <= 180; twa += 1)
        QVERIFY (boat.progress (twa, tws) >= boat.speed (twa, tws));

    Plan plan = destinationPlan ({9, 43}, {9, 44}, 5);
    plan.propulsion = Plan::SAIL;
    const Route route = compute (plan, boat, wind (0, tws));
    QCOMPARE (route.end, Route::COMPLETE);
    QVERIFY (route.track.front ().zigzag);
    QVERIFY (close (route.hours, 60/vmg, 0.01));
}

//---------------------------------------------------------------------------
void TestSailRoute::waitsWithoutWind ()
{
    Plan plan = destinationPlan ({9, 43}, {9, 44}, 5);
    plan.propulsion = Plan::SAIL;
    // calm for a day, then a good wind
    const Sampler later = [] (const Position &, double time) {
        return Flow::blowingFrom (90, time < 24*HOUR ? 0 : 15);
    };
    const Route route = compute (plan, boat, later);
    QCOMPARE (route.end, Route::COMPLETE);
    QVERIFY (close (route.hours, 24 + 60/boat.speed (90, 15), 0.01));
    // never any
    const Route calm = compute (plan, boat, wind (90, 0));
    QCOMPARE (calm.end, Route::STOPPED);
    QCOMPARE (calm.miles, 0.0);
}

//---------------------------------------------------------------------------
void TestSailRoute::engineWhenTheSailsAreNotEnough ()
{
    Plan plan = destinationPlan ({9, 43}, {9, 45}, 6);
    plan.propulsion = Plan::SAIL_AND_ENGINE;
    plan.engineBelow = 4;
    // calm for five hours, then a good wind on the beam
    const Sampler later = [] (const Position &, double time) {
        return Flow::blowingFrom (90, time < 5*HOUR - 1 ? 0 : 15);
    };
    const Route route = compute (plan, boat, later);
    QCOMPARE (route.end, Route::COMPLETE);
    QVERIFY (close (route.hoursOfEngine, 5, 1e-6));
    QVERIFY (close (route.hours, 5 + 90/boat.speed (90, 15), 1e-3));
    QCOMPARE (route.hoursBecalmed, 0.0);
    for (const Point &p : route.points) {
        QCOMPARE (p.engine, p.hours < 4.99);
        QVERIFY (close (p.speed, p.engine ? 6 : boat.speed (90, 15), 1e-9));
    }
    // the same without engine: five hours later
    plan.propulsion = Plan::SAIL;
    const Route sailing = compute (plan, boat, later);
    QVERIFY (close (sailing.hours, 5 + 120/boat.speed (90, 15), 1e-3));
    QVERIFY (close (sailing.hoursBecalmed, 5, 1e-6));
    QCOMPARE (sailing.hoursOfEngine, 0.0);
    // at a constant speed the wind changes nothing
    plan.propulsion = Plan::CONSTANT_SPEED;
    const Route constant = compute (plan, boat, later);
    QVERIFY (close (constant.hours, 20, 1e-6));
    QCOMPARE (constant.hoursOfEngine + constant.hoursBecalmed, 0.0);

    // Straight against the wind, without tacks
    plan.propulsion = Plan::SAIL_AND_ENGINE;
    const Route upwind = compute (plan, boat, wind (0, 6));
    QVERIFY (upwind.track.front ().engine && ! upwind.track.front ().zigzag);
    QVERIFY (close (upwind.hoursOfEngine, 20, 1e-6));
    // It is never used to go slower than under sail.
    plan.speed = 2;
    plan.engineBelow = 9;
    QCOMPARE (compute (plan, boat, wind (90, 15)).hoursOfEngine, 0.0);
    // Against a strong wind the engine is slower too, not before it
    plan.speed = 6;
    const Route rough = compute (plan, boat, wind (0, 25));
    QVERIFY (rough.track.front ().engine);
    QVERIFY (close (rough.track.front ().speed, 6*0.7, 1e-9));
    QVERIFY (close (rough.hours, 120/(6*0.7), 1e-3));
    plan.speed = 3.5;               // 2.45: the sails do better
    QCOMPARE (compute (plan, boat, wind (0, 25)).hoursOfEngine, 0.0);
    plan.speed = 9;
    QVERIFY (close (compute (plan, boat, wind (180, 25)).track.front ().speed, 9, 1e-9));
    // where the wind is not known nobody can tell
    plan.speed = 6;
    const Route unknown = compute (plan, boat, Sampler ());
    QVERIFY (close (unknown.hours, 20, 1e-6));
    QCOMPARE (unknown.hoursOfEngine, 0.0);
}

//---------------------------------------------------------------------------
void TestSailRoute::windTurnsAlongTheRoute_data ()
{
    QTest::addColumn<double> ("from");
    QTest::addColumn<double> ("turn");              // degrees every hour
    QTest::addColumn<double> ("known");             // hours of forecast
    QTest::addColumn<double> ("shift");
    QTest::newRow ("right")              << 100.0 <<  5.0 << 24.0 <<  30.0;
    QTest::newRow ("left")               << 100.0 << -5.0 << 24.0 << -30.0;
    QTest::newRow ("right, past north")  << 350.0 <<  5.0 << 24.0 <<  30.0;
    QTest::newRow ("left, past north")   <<  10.0 << -5.0 << 24.0 << -30.0;
    QTest::newRow ("more than half")     << 100.0 << 35.0 << 24.0 << 210.0;
    QTest::newRow ("until the last hour") << 350.0 << 5.0 <<  5.0 <<  25.0;
    QTest::newRow ("just enough")        << 350.0 <<  3.5 << 24.0 <<  21.0;
    QTest::newRow ("too little, right")  << 350.0 <<  3.2 << 24.0 <<   0.0;
    QTest::newRow ("too little, left")   <<  10.0 << -3.2 << 24.0 <<   0.0;
    QTest::newRow ("ends too soon")      << 350.0 <<  5.0 <<  3.0 <<   0.0;
    QTest::newRow ("no wind after")      << 350.0 <<  5.0 <<  0.0 <<   0.0;
    QTest::newRow ("no wind")            << 350.0 <<  5.0 << -1.0 <<   0.0;
}

void TestSailRoute::windTurnsAlongTheRoute ()
{
    QFETCH (double, from);
    QFETCH (double, turn);
    QFETCH (double, known);
    QFETCH (double, shift);
    const Plan plan = headingPlan (90, 5, 12);
    const Sampler turning = [&] (const Position &, double time) {
        const double hours = (time - plan.departure) / HOUR;
        return hours <= known ? Flow::blowingFrom (from + turn*hours, 12) : Flow ();
    };
    const Route route = compute (plan, boat, turning);
    QVERIFY (close (windShift (route, route.track.front ()), shift, 1e-6));
    QCOMPARE (windShift (route, route.track.back ()), 0.0);     // nothing after
}

// Steady in time, it turns with the place: 30 miles in 6 hours.
void TestSailRoute::windTurnsWithThePlace ()
{
    const Sampler places = [] (const Position &p, double) {
        return Flow::blowingFrom (350 + 60*(p.lon - 9), 12);
    };
    const Route route = compute (headingPlan (90, 5, 12), boat, places);
    const double turn = 60 * (route.track [36].position.lon - 9);
    QVERIFY (turn > 35);
    QVERIFY (close (windShift (route, route.track.front ()), turn, 1e-6));
}

//---------------------------------------------------------------------------
void TestSailRoute::waypoints_data ()
{
    QTest::addColumn<int>    ("rule");
    QTest::addColumn<double> ("value");
    QTest::addColumn<QList<double>> ("hours");

    // 60 miles in 10 hours
    QTest::newRow ("none")     << int (Plan::NO_WAYPOINTS) << 4.0 << QList<double> ();
    QTest::newRow ("4 legs")   << int (Plan::BY_LEGS)  << 4.0  << QList<double> {2.5, 5, 7.5, 10};
    QTest::newRow ("1 leg")    << int (Plan::BY_LEGS)  << 1.0  << QList<double> {10};
    QTest::newRow ("3 hours")  << int (Plan::BY_HOURS) << 3.0  << QList<double> {3, 6, 9, 10};
    QTest::newRow ("5 hours")  << int (Plan::BY_HOURS) << 5.0  << QList<double> {5, 10};
    QTest::newRow ("20 hours") << int (Plan::BY_HOURS) << 20.0 << QList<double> {10};
    QTest::newRow ("20 miles") << int (Plan::BY_MILES) << 20.0 << QList<double> {20/6.0, 40/6.0, 10};
    QTest::newRow ("25 miles") << int (Plan::BY_MILES) << 25.0 << QList<double> {25/6.0, 50/6.0, 10};
}
void TestSailRoute::waypoints ()
{
    QFETCH (int, rule);
    QFETCH (double, value);
    QFETCH (QList<double>, hours);
    const Position a {9, 43}, b {9, 44};
    for (Plan plan : {headingPlan (0, 6, 10), destinationPlan (a, b, 6)}) {
        plan.waypoints = Plan::Waypoints (rule);
        plan.waypointValue = value;
        const Route route = compute (plan, boat, wind (90, 10));
        QCOMPARE (route.waypoints.size (), size_t (hours.size ()));
        for (int i = 0; i < hours.size (); i++) {
            const Point &p = route.waypoints [i];
            QVERIFY (close (p.hours, hours [i], 1e-4));
            QVERIFY (close (p.time, plan.departure + hours [i]*HOUR, 0.5));
            QVERIFY (close (p.miles, 6*hours [i], 1e-3));
            QVERIFY (close (p.position.lat, 43 + hours [i]/10, 1e-5));
            QVERIFY (p.wind.known);
        }
    }
    // never thousands of them
    Plan plan = headingPlan (0, 6, 1000);
    plan.waypoints = Plan::BY_MILES;
    plan.waypointValue = 0.1;
    QVERIFY (compute (plan, boat, Sampler ()).waypoints.size () <= 200);
}

//===========================================================================
//---------------------------------------------------------------------------
// Places to pass from
//---------------------------------------------------------------------------
void TestSailRoute::passesFromEveryPlace ()
{
    for (const Plan::Path path : { Plan::GREAT_CIRCLE, Plan::RHUMB_LINE }) {
        Plan plan = destinationPlan ({-16, 28}, {-61, 14}, 6);
        plan.path = path;
        plan.via = { {-25, 20}, {-40, 25} };
        const Route route = compute (plan, boat, Sampler ());
        QCOMPARE (route.end, Route::COMPLETE);
        // As long as its three legs, each one the shortest
        const auto distance = path == Plan::GREAT_CIRCLE ? greatCircleDistance : rhumbDistance;
        QVERIFY (close (route.miles, distance (plan.from, plan.via [0])
                            + distance (plan.via [0], plan.via [1])
                            + distance (plan.via [1], plan.to), 1e-6));
        QVERIFY (close (route.hours, route.miles / 6, 1e-6));
        int found = 0;
        double last = -1;
        for (const Point &p : route.track) {
            QVERIFY (p.miles > last);
            last = p.miles;
            if (p.via < 0)
                continue;
            QCOMPARE (p.via, found);                // in their order
            QVERIFY (greatCircleDistance (p.position, plan.via [found]) < 1e-6);
            found ++;
        }
        QCOMPARE (found, 2);
        QVERIFY (greatCircleDistance (route.track.back ().position, plan.to) < 1e-6);
        // ... and they are among the waypoints, though none is asked
        QCOMPARE (route.waypoints.size (), size_t (3));
        QCOMPARE (route.waypoints [1].via, 1);
    }
    // Across the date line the longitudes go on
    Plan plan = destinationPlan ({170, -20}, {-160, -20}, 6);
    plan.via = { {179, -25}, {-175, -15} };
    const Route route = compute (plan, boat, Sampler ());
    for (size_t i = 1; i < route.track.size (); i++)
        QVERIFY (std::fabs (route.track [i].position.lon - route.track [i-1].position.lon) < 1);
    QVERIFY (close (route.track.back ().position.lon, 200, 1e-6));
}

//---------------------------------------------------------------------------
// The course of a place is already that of the next leg.
//---------------------------------------------------------------------------
void TestSailRoute::legsTurnExactlyThere ()
{
    Plan plan = destinationPlan ({9, 40}, {11, 40}, 6);
    plan.path = Plan::RHUMB_LINE;
    plan.via = { {9, 41}, {11, 41} };               // north, east, south
    const Route route = compute (plan, boat, wind (0, 12));
    for (const Point &p : route.track) {
        const double course = p.miles < 60 - 1e-6 ? 0 : p.position.lon < 11 - 1e-6 ? 90 : 180;
        QVERIFY (close (p.course, course, 1e-3));
    }
    // The points of every hour are on the line too
    for (const Point &p : route.points)
        QVERIFY (std::fabs (p.position.lon - 9) < 1e-6 || std::fabs (p.position.lat - 41) < 0.01
                 || std::fabs (p.position.lon - 11) < 1e-6);
}

//---------------------------------------------------------------------------
void TestSailRoute::placesOneOverTheOther ()
{
    Plan plan = destinationPlan ({9, 40}, {9, 42}, 6);
    plan.via = { {9, 40}, {9, 41}, {9, 41}, {9, 42} };
    const Route route = compute (plan, boat, Sampler ());
    QCOMPARE (route.end, Route::COMPLETE);
    QVERIFY (close (route.miles, 120, 1e-6));
    // From A to A, but going somewhere
    plan.to = plan.from;
    plan.via = { {9, 41} };
    QVERIFY (close (compute (plan, boat, Sampler ()).miles, 120, 1e-6));
    plan.via.clear ();
    QVERIFY (compute (plan, boat, Sampler ()).empty ());
}

//---------------------------------------------------------------------------
void TestSailRoute::checkWaypointsAmongThePlaces ()
{
    Plan plan = destinationPlan ({9, 40}, {9, 44}, 6);
    plan.waypoints = Plan::BY_LEGS;
    plan.waypointValue = 4;
    plan.via = { {9, 42.05} };                      // near the second one to check
    const Route route = compute (plan, boat, Sampler ());
    QCOMPARE (route.waypoints.size (), size_t (4));
    QVERIFY (close (route.waypoints [0].miles, 60, 0.1));
    QCOMPARE (route.waypoints [1].via, 0);
    QVERIFY (close (route.waypoints [2].miles, 180, 0.1));
    QCOMPARE (route.waypoints [2].via, -1);
}

//---------------------------------------------------------------------------
void TestSailRoute::weatherMetAlongTheRoute ()
{
    // 10 hours eastwards: 3 kt of wind in the first 2, 35 between the hours 4 and 7;
    // waves of 5 m after the hour 6, not known after 8.
    Plan plan = headingPlan (90, 6, 10);
    const double start = plan.departure;
    const Route route = compute (plan, boat,
        [start] (const Position &, double t) {
            const double h = (t - start) / HOUR + 1e-6;
            return Flow::blowingFrom (0, h < 2 ? 3 : h >= 4 && h < 7 ? 35 : 15);
        }, Sampler (),
        [start] (const Position &, double t) -> std::optional<double> {
            const double h = (t - start) / HOUR + 1e-6;
            return h >= 8 ? std::nullopt : std::optional<double> (h < 6 ? 1 : 5);
        });
    const Exposure e = exposure (route, Limits ());
    QVERIFY (e.strongest && e.highest);
    QVERIFY (close (e.strongest->wind.speed (), 35, 1e-6));
    QVERIFY (close (e.strongest->hours, 4, 1e-6));
    QCOMPARE (*e.highest->waves, 5.0);
    QVERIFY (close (e.highest->hours, 6, 1e-6));
    QVERIFY (close (e.hoursBeyond, 4, 1e-6));       // wind or waves, from 4 to 8
    QVERIFY (close (e.hoursOfLightWind, 2, 1e-6));
    QVERIFY (close (e.hoursWithoutWaves, 2, 1e-6));
    QCOMPARE (exposure (route, {1e9, 1e9}).hoursBeyond, 0.0);
    // Nothing is made up without a forecast
    const Exposure nothing = exposure (compute (plan, boat, Sampler ()), Limits ());
    QVERIFY (! nothing.strongest && ! nothing.highest);
    QCOMPARE (nothing.hoursBeyond, 0.0);
}

//---------------------------------------------------------------------------
// A real file: the storm crosses the direct route, and the boat goes south of it.
//---------------------------------------------------------------------------
void TestSailRoute::goingAroundTheStorm ()
{
    GribReader reader;
    reader.openFile (XYGRIB_SOURCE_DIR "/tests/data/storm.grb", 100);
    QVERIFY (reader.isOk ());
    const WaveSampler waves = RouteWeather::waves (&reader);
    QVERIFY (waves);
    const Position calm {-36, 30}, storm {-34, 40};
    QVERIFY (close (*waves (calm, dateOf (3)), 1, 0.01));
    QVERIFY (close (*waves (storm, dateOf (0)), 6, 0.01));
    QVERIFY (close (*waves (storm, dateOf (39)), 3.5, 0.02));   // it is leaving
    QVERIFY (! waves (calm, dateOf (97)));          // no waves after the hour 96
    QVERIFY (! waves (calm, dateOf (-1)));
    QVERIFY (! waves ({20, 30}, dateOf (3)));       // outside

    Plan plan = destinationPlan ({-18, 40}, {-34, 40}, 7);
    plan.departure = double (dateOf (0));
    const Sampler wind = RouteWeather::wind (&reader);
    const Exposure direct = exposure (compute (plan, boat, wind, Sampler (), waves), Limits ());
    QVERIFY (close (direct.strongest->wind.speed (), 45, 0.1));
    QVERIFY (close (*direct.highest->waves, 6, 0.01));
    QVERIFY (direct.hoursBeyond > 20);
    plan.via = { {-26, 32} };
    const Exposure around = exposure (compute (plan, boat, wind, Sampler (), waves), Limits ());
    QVERIFY (around.hoursBeyond < direct.hoursBeyond);

    reader.openFile (XYGRIB_SOURCE_DIR "/tests/data/sailing.grb", 100);
    QVERIFY (! RouteWeather::waves (&reader));      // the file has none
    QVERIFY (! RouteWeather::waves (nullptr));
}

//---------------------------------------------------------------------------
void TestSailRoute::placesStillAhead ()
{
    Plan plan = destinationPlan ({0, 40}, {0, 44}, 6);
    plan.via = { {1, 41}, {1, 43} };
    const Route route = compute (plan, boat, Sampler ());
    const auto ahead = [&] (const Position &boat) {
        return stillAhead (route, plan.via, boat).size ();
    };
    QCOMPARE (ahead ({0, 40}), size_t (2));
    QCOMPARE (ahead ({0.6, 40.4}), size_t (2));     // a little off the line
    QCOMPARE (ahead ({1, 41}), size_t (1));
    QCOMPARE (ahead ({1.1, 42}), size_t (1));
    QCOMPARE (ahead ({0.5, 43.5}), size_t (0));
    QCOMPARE (stillAhead (Route (), plan.via, {1, 42}).size (), size_t (2));
}

//---------------------------------------------------------------------------
void TestSailRoute::currentCarriesTheBoat ()
{
    // Heading north at 5 kt, a current of 2 kt towards the east
    const Route route = compute (headingPlan (0, 5, 10), boat, Sampler (),
                                 steady (Flow::fromComponents (2, 0)));
    const Point &end = route.track.back ();
    QVERIFY (close (end.speedOverGround, std::sqrt (29.0), 1e-6));
    QVERIFY (close (end.course, 21.80, 0.01));
    QVERIFY (close (end.heading, 0, 1e-9));
    QVERIFY (close (route.miles, 10*std::sqrt (29.0), 1e-3));
    QVERIFY (close (end.position.lat, 43 + 50/60.0, 1e-4));
    QVERIFY (close (route.driftMiles, 20, 0.2));
    QVERIFY (close (route.driftBearing, 90, 0.5));

    // where it is not known the boat goes straight, and the route says so
    const double half = 1000000 + 5*HOUR;
    const Route partly = compute (headingPlan (0, 5, 10), boat, Sampler (),
                [half] (const Position &, double time) {
                    return time < half - 1 ? Flow::fromComponents (2, 0) : Flow ();});
    QVERIFY (close (partly.driftMiles, 10, 0.2));
    QVERIFY (close (partly.hoursWithoutCurrent, 5, 0.01));
}

//---------------------------------------------------------------------------
void TestSailRoute::headingAgainstTheCurrent ()
{
    // To the north with a current of 3 kt towards the east: heading corrected
    // to the west, 4 kt of the 5 are left
    const Plan plan = destinationPlan ({9, 43}, {9, 44}, 5);
    const Route route = compute (plan, boat, wind (0, 10),
                                 steady (Flow::fromComponents (3, 0)));
    QCOMPARE (route.end, Route::COMPLETE);
    QVERIFY (close (route.hours, 15, 1e-3));
    QVERIFY (close (route.miles, 60, 1e-6));
    for (const Point &p : route.points) {
        QVERIFY (close (p.position.lon, 9, 1e-6));
        QVERIFY (close (p.heading, 360 - 36.87, 0.01));
        QVERIFY (close (normalized180 (p.course), 0, 1e-6));
        QVERIFY (close (p.speedOverGround, 4, 1e-6));
        // of the bow, in the wind over the water: from 16.7° at 10.4 kt
        QVERIFY (close (p.wind.from (), 0, 1e-6));
        QVERIFY (close (p.windOnWater.speed (), std::sqrt (109.0), 1e-6));
        QVERIFY (close (p.twa, 36.87 + 16.70, 0.01));
    }
    // from behind and from ahead
    QVERIFY (close (compute (plan, boat, Sampler (),
                             steady (Flow::fromComponents (0, 1))).hours, 10, 1e-3));
    QVERIFY (close (compute (plan, boat, Sampler (),
                             steady (Flow::fromComponents (0, -1))).hours, 15, 1e-3));
}

//---------------------------------------------------------------------------
void TestSailRoute::sailsWithTheWindOverTheWater ()
{
    const Flow known = Flow::blowingFrom (0, 6);
    QVERIFY (close (windOverWater (known, Flow::fromComponents (0, 2)).speed (), 8, 1e-9));
    QVERIFY (close (windOverWater (known, Flow::fromComponents (0, -2)).speed (), 4, 1e-9));
    const Flow across = windOverWater (known, Flow::fromComponents (3, 0));
    QVERIFY (close (across.from (), 26.57, 0.01));      // it turns towards the current
    QVERIFY (close (windOverWater (known, Flow ()).speed (), 6, 1e-9));
    QVERIFY (! windOverWater (Flow (), Flow::fromComponents (3, 0)).known);

    // 6 kt of wind on the beam, on a current of 2 kt against it or with it
    Plan plan = headingPlan (90, 5, 1);
    plan.propulsion = Plan::SAIL;
    const Flow wind = Flow::blowingFrom (0, 6);
    const auto speedWith = [&] (const Flow &current) {
        const Route route = compute (plan, boat, steady (wind), steady (current));
        // the forecast is told as it is
        for (const Point &p : route.track)
            if (! close (p.wind.speed (), 6, 1e-9) || ! close (p.wind.from (), 0, 1e-6))
                return -1.0;
        return route.track.front ().speed;
    };
    QVERIFY (close (speedWith (Flow::fromComponents (0, 2)),  boat.speed (90, 8), 1e-9));
    QVERIFY (close (speedWith (Flow::fromComponents (0, -2)), boat.speed (90, 4), 1e-9));
    QVERIFY (close (speedWith (Flow ()), boat.speed (90, 6), 1e-9));

    // no wind over the water: the boat drifts with the wind and the current
    const Route calm = compute (plan, boat, steady (wind),
                                steady (Flow::fromComponents (0, -6)));
    QVERIFY (close (calm.track.front ().speed, 0, 1e-9));
    QVERIFY (close (calm.miles, 6, 1e-3));
    QVERIFY (close (calm.hoursBecalmed, 1, 1e-6));
}

//---------------------------------------------------------------------------
void TestSailRoute::currentTooStrong ()
{
    const Plan plan = destinationPlan ({9, 43}, {9, 44}, 2);
    for (const Flow &current : {Flow::fromComponents (3, 0), Flow::fromComponents (0, -3)}) {
        const Route route = compute (plan, boat, Sampler (), steady (current));
        QCOMPARE (route.end, Route::STOPPED);
        QCOMPARE (route.miles, 0.0);
    }
    // it turns every six hours: wait for it
    const Route tide = compute (plan, boat, Sampler (),
            [] (const Position &, double time) {
                return Flow::fromComponents (0, 2.5*std::cos (time/HOUR/6*M_PI));});
    QCOMPARE (tide.end, Route::COMPLETE);
}

//---------------------------------------------------------------------------
// With little wind the sails make up for the current only with a heading far from the
// course: the boat must not be still when such a heading exists.
//---------------------------------------------------------------------------
void TestSailRoute::strongCurrentAndLittleWind ()
{
    Plan plan = destinationPlan ({5, 40}, {5, 40.1}, 5);
    plan.path = Plan::RHUMB_LINE;
    plan.propulsion = Plan::SAIL;
    const RoughBoat ten (8.5, HULL_FAST);
    const Route known = compute (plan, ten, wind (10, 4), steady (Flow::blowingFrom (60, 2)));
    QCOMPARE (known.end, Route::COMPLETE);
    QVERIFY (close (known.track.front ().speedOverGround, 0.8, 0.1));

    plan.to = {5, 40.001};
    for (int windFrom = 0; windFrom < 360; windFrom += 30) {
        for (double strength : {2.0, 4.0, 6.0, 12.0}) {
            for (int currentFrom = 0; currentFrom < 360; currentFrom += 30) {
                const Flow blowing = Flow::blowingFrom (windFrom, strength);
                const Flow current = Flow::blowingFrom (currentFrom, 2);
                const Route route = compute (plan, boat, steady (blowing), steady (current));
                const Point &p = route.track.front ();
                // the best of all the headings that stay on the line
                const Flow onWater = windOverWater (blowing, current);
                double best = 0;
                for (double heading = 0; heading < 360; heading += 0.5) {
                    const double twa = std::fabs (std::remainder (onWater.from () - heading, 360));
                    const double speed = boat.progress (twa, onWater.speed ());
                    const double angle = heading * M_PI/180;
                    if (std::fabs (speed * std::sin (angle) + current.east) < 0.02)
                        best = std::max (best, speed * std::cos (angle) + current.north);
                }
                if (best > 0.1)
                    QVERIFY (p.speedOverGround > 0.05);
                if (p.speedOverGround > 0.05)       // it does stay on the line
                    QVERIFY (std::fabs (p.speed * std::sin (p.heading * M_PI/180)
                                        + current.east) < 0.35);
            }
        }
    }
}

//---------------------------------------------------------------------------
// A front: the wind turns between two times, and does not drop.
//---------------------------------------------------------------------------
void TestSailRoute::windBetweenTwoTimes ()
{
    const Flow south = Flow::blowingFrom (180, 25), west = Flow::blowingFrom (270, 25);
    const Flow half = windBetween (south, west, 0.5);
    QVERIFY (close (half.speed (), 25, 1e-9));
    QVERIFY (close (half.from (), 225, 1e-9));
    for (double turn : {0.0, 30.0, 90.0, 179.0, 180.0, 181.0, 300.0})
        for (double strong : {0.0, 5.0, 25.0}) {
            const Flow end = Flow::blowingFrom (180 + turn, strong);
            for (double k = 0; k <= 1.0001; k += 0.05) {
                const Flow wind = windBetween (south, end, k);
                QVERIFY (wind.known);
                QVERIFY (close (wind.speed (), 25 + k*(strong - 25), 1e-6));
            }
            QVERIFY (close (windBetween (south, end, 0).from (), 180, 1e-6));
            if (strong > 0)
                QVERIFY (close (normalized180 (windBetween (south, end, 1).from () - 180 - turn),
                                0, 1e-6));
        }
    QCOMPARE (windBetween (Flow::blowingFrom (0, 0), Flow::blowingFrom (0, 0), 0.5).speed (), 0.0);
    QVERIFY (! windBetween (south, Flow (), 0.5).known);
    QVERIFY (! windBetween (Flow (), south, 0.5).known);
}

//===========================================================================
// See tests/data/make_sailing_grib.py
//===========================================================================
void TestSailRoute::readsTheWindOfTheFile ()
{
    GribReader reader;
    reader.openFile (QStringLiteral (XYGRIB_SOURCE_DIR "/tests/data/sailing.grb"), 100);
    QVERIFY (reader.isOk ());
    time_t first = 0, last = 0;
    QVERIFY (RouteWeather::windPeriod (&reader, &first, &last));
    QCOMPARE (first, dateOf (0));
    QCOMPARE (last, dateOf (12));

    const Sampler wind = RouteWeather::wind (&reader);
    QVERIFY (bool (wind));
    const double knots = 3600/1852.0;
    const Position p {8.3, 41.7};
    QVERIFY (close (wind (p, dateOf (0)).from (), 350, 0.01));
    QVERIFY (close (wind (p, dateOf (0)).speed (), 10*knots, 0.01));
    QVERIFY (close (wind (p, dateOf (3)).from (), 10, 0.01));
    // between 350° and 10° there is the north; the weights are those of the time
    const Flow middle = wind (p, dateOf (0) + 1.5*HOUR);
    QVERIFY (close (normalized180 (middle.from ()), 0, 0.01));
    QVERIFY (close (middle.speed (), 10*knots, 0.01));      // it turns, it does not drop
    const Flow third = wind (p, dateOf (3) + 2*HOUR);
    const Flow a = wind (p, dateOf (3)), b = wind (p, dateOf (9));
    QVERIFY (close (third.speed (), a.speed ()*2/3 + b.speed ()/3, 0.01));
    QVERIFY (close (third.from (), Flow::fromComponents (a.east*2 + b.east,
                                                         a.north*2 + b.north).from (), 0.01));
    // The hour 6 is not there, but 6 hours are not too many
    const std::vector<RouteWeather::Gap> gaps = RouteWeather::windGaps (&reader);
    QCOMPARE (gaps.size (), size_t (1));
    QCOMPARE (gaps [0].from, dateOf (3));
    QVERIFY (! gaps [0].isTooLong ());
    // not known before, after, outside
    QVERIFY (! wind (p, dateOf (-1)).known);
    QVERIFY (wind (p, dateOf (12)).known);
    QVERIFY (! wind (p, dateOf (13)).known);
    QVERIFY (! wind ({20, 42}, dateOf (3)).known);
    QVERIFY (! wind ({8, 50}, dateOf (3)).known);
    // the same place one turn of the Earth away
    QVERIFY (wind ({368.3, 41.7}, dateOf (3)).known);
}

//---------------------------------------------------------------------------
// The hour 9 was not on the server: from 3 to 12 the wind is not known.
//---------------------------------------------------------------------------
void TestSailRoute::aHoleIsNotFilled ()
{
    GribReader reader;
    reader.openFile (QStringLiteral (XYGRIB_SOURCE_DIR "/tests/data/sailing_hole.grb"), 100);
    QVERIFY (reader.isOk ());
    const std::vector<RouteWeather::Gap> gaps = RouteWeather::windGaps (&reader);
    QCOMPARE (gaps.size (), size_t (1));
    QCOMPARE (gaps [0].from, dateOf (3));
    QCOMPARE (gaps [0].to, dateOf (12));
    QCOMPARE (gaps [0].hours (), 9);
    QVERIFY (gaps [0].isTooLong ());

    const Sampler wind = RouteWeather::wind (&reader);
    const Position p {8.3, 41.7};
    for (double hour : {0.0, 1.5, 3.0, 12.0})
        QVERIFY (wind (p, dateOf (0) + hour*HOUR).known);
    for (double hour : {3.5, 9.0, 11.5})
        QVERIFY (! wind (p, dateOf (0) + hour*HOUR).known);
    // The current changes slowly: it is known until its last time
    const Sampler current = RouteWeather::current (&reader);
    QVERIFY (current (p, dateOf (4)).known);

    // There the boat has the speed written, and the hours are told
    Plan plan = headingPlan (90, 5, 12);
    plan.from = p;
    plan.departure = dateOf (0);
    plan.propulsion = Plan::SAIL;
    const Route route = compute (plan, boat, wind);
    QVERIFY (close (route.hoursWithoutWind, 9 - 1/6.0, 0.01));
    for (const Point &point : route.points)
        if (! point.wind.known)
            QVERIFY (close (point.speed, 5, 1e-9));

    // Up to 6 hours between two times is what the models give
    QVERIFY (! (RouteWeather::Gap {dateOf (0), dateOf (6)}).isTooLong ());
    QVERIFY ((RouteWeather::Gap {dateOf (0), dateOf (7)}).isTooLong ());
    QVERIFY (RouteWeather::windGaps (nullptr).empty ());
}

//---------------------------------------------------------------------------
// The option "Interpolate missing records": the file has the hour 6 only for the current.
//---------------------------------------------------------------------------
void TestSailRoute::theMapInterpolatesLikeTheRoute ()
{
    const Position p {8.3, 41.7};
    const DataCode east (GRB_WIND_VX, LV_ABOV_GND, 10), north (GRB_WIND_VY, LV_ABOV_GND, 10);
    for (const char *file : {"sailing.grb", "sailing_hole.grb"}) {
        const bool isWhole = QString (file) == "sailing.grb";
        GribReader reader;
        reader.openFile (QStringLiteral (XYGRIB_SOURCE_DIR "/tests/data/") + file, 100);
        QVERIFY (reader.isOk ());
        const auto windAt6 = [&] {return RouteWeather::wind (&reader) (p, dateOf (6));};
        const Flow route = windAt6 ();
        QVERIFY (! reader.getRecord (east, dateOf (6)));
        reader.interpolateMissingRecords ();

        const GribRecord *x = reader.getRecord (east, dateOf (6)), *y = reader.getRecord (north, dateOf (6));
        QCOMPARE (x != nullptr, isWhole);           // never over 9 hours
        QCOMPARE (route.known, isWhole);
        if (isWhole) {
            QVERIFY (x->isInterpolated () && y->isInterpolated ());
            const double knots = 3600/1852.0;
            QVERIFY (close (x->getInterpolatedValue (p.lon, p.lat) * knots, route.east, 0.01));
            QVERIFY (close (y->getInterpolatedValue (p.lon, p.lat) * knots, route.north, 0.01));
        }
        // What is made for the map does not hide the holes, nor change the route
        const std::vector<RouteWeather::Gap> gaps = RouteWeather::windGaps (&reader);
        QCOMPARE (gaps.size (), size_t (1));
        QCOMPARE (gaps [0].isTooLong (), ! isWhole);
        const Flow again = windAt6 ();
        QCOMPARE (again.known, route.known);
        QCOMPARE (again.east, route.east);
        const std::pair<int, int> steps = RouteWeather::windSteps (&reader, dateOf (0), dateOf (12));
        QCOMPARE (steps.first, 3);
        QCOMPARE (steps.second, isWhole ? 6 : 3);
        // The current goes from 0.5 at the hour 0 to 1 at the hour 6
        const GribRecord *current = reader.getRecord (DataCode (GRB_CUR_VX, LV_GND_SURF, 0), dateOf (3));
        QVERIFY (current && close (current->getInterpolatedValue (p.lon, p.lat), 0.75, 0.001));
        QVERIFY (! reader.getRecord (DataCode (GRB_CUR_VX, LV_GND_SURF, 0), dateOf (12)));

        reader.removeInterpolateRecords ();
        QVERIFY (! reader.getRecord (east, dateOf (6)));
    }
}

void TestSailRoute::whatIsBetweenTwoTimes ()
{
    GribReader reader;
    reader.openFile (QStringLiteral (XYGRIB_SOURCE_DIR "/tests/data/sailing.grb"), 100);
    const DataCode east (GRB_WIND_VX, LV_ABOV_GND, 10);
    GribRecord *a = reader.getRecord (east, dateOf (0)), *b = reader.getRecord (east, dateOf (3));
    QVERIFY (a && b);
    const auto between = [&] (int type, double first, double second, double share) {
        a->setValue (1, 1, first);
        b->setValue (1, 1, second);
        GribRecord record (*b, false);
        record.setDataType (zuchar (type));
        return record.interpolateInTime (*a, *b, share) ? double (record.getValue (1, 1)) : -1;
    };
    QVERIFY (close (between (GRB_TEMP, 280, 286, 1/3.0), 282, 1e-3));
    // Directions go the short way, through the north
    QVERIFY (close (between (GRB_WAV_DIR, 350, 20, 0.5), 5, 1e-3));
    QVERIFY (close (between (GRB_WAV_DIR, 20, 350, 0.9), 353, 1e-3));
    QVERIFY (close (between (GRB_WAV_DIR, 10, 350, 0.25), 5, 1e-3));
    // Known only between two known values
    QCOMPARE (between (GRB_TEMP, GRIB_NOTDEF, 286, 0.5), double (GRIB_NOTDEF));
    QCOMPARE (between (GRB_WAV_DIR, 10, GRIB_NOTDEF, 0.5), double (GRIB_NOTDEF));
}

//---------------------------------------------------------------------------
void TestSailRoute::readsTheCurrentOfTheFile ()
{
    GribReader reader;
    reader.openFile (QStringLiteral (XYGRIB_SOURCE_DIR "/tests/data/sailing.grb"), 100);
    const Sampler current = RouteWeather::current (&reader);
    QVERIFY (bool (current));
    const Flow f = current ({8.3, 41.7}, dateOf (3));
    QVERIFY (f.known);
    QVERIFY (close (f.speed (), 0.75*3600/1852, 0.01));
    QVERIFY (close (f.towards (), 90, 0.01));
    QVERIFY (! current ({14, 41.7}, dateOf (3)).known);     // land
    QVERIFY (! current ({8.3, 41.7}, dateOf (7)).known);
}

//---------------------------------------------------------------------------
void TestSailRoute::nothingWithoutAFile ()
{
    time_t first = 0, last = 0;
    QVERIFY (! RouteWeather::wind (nullptr));
    QVERIFY (! RouteWeather::current (nullptr));
    QVERIFY (! RouteWeather::windPeriod (nullptr, &first, &last));

    GribReader reader;          // a file without wind or currents
    reader.openFile (QStringLiteral (XYGRIB_SOURCE_DIR "/tests/data/iconeu.grb"), 100);
    QVERIFY (reader.isOk ());
    QVERIFY (! RouteWeather::wind (&reader));
    QVERIFY (! RouteWeather::current (&reader));
}

QTEST_MAIN (TestSailRoute)

//===========================================================================
// Land
//===========================================================================
void TestSailRoute::landIsInsideTheCoastlines ()
{
    QTemporaryDir dir;
    LandMap map;
    QVERIFY (map.isEmpty ());
    QVERIFY (! map.isLand ({0, 0}));
    QVERIFY (map.load (written (dir,
              square (1, 10, 40, 4)                 // an island with a lake,
            + square (2, 11, 41, 2)                 // that has an island
            + square (3, 11.5, 41.5, 1)
            + square (1, 358, 10, 4)                // across Greenwich
            + square (1, 178, -20, 4)               // and across the date line
            + coastline (1, { {0, -70}, {120, -72}, {240, -72}, {360, -70} }))));
    QVERIFY (map.isLand ({10.5, 40.5}));
    QVERIFY (! map.isLand ({11.2, 41.2}));
    QVERIFY (map.isLand ({12, 42}));
    QVERIFY (! map.isLand ({9.9, 42}));
    QVERIFY (! map.isLand ({12, 44.1}));
    QVERIFY (! map.isLand ({12, 39.9}));
    for (double lon : {-1.0, 0.0, 1.0, 359.0, 361.0})
        QVERIFY (map.isLand ({lon, 12}));
    QVERIFY (! map.isLand ({-3, 12}));
    for (double lon : {179.0, 180.0, -179.0, 181.0})
        QVERIFY (map.isLand ({lon, -18}));
    for (double lon : {-180.0, -10.0, 0.0, 90.0, 200.0}) {
        QVERIFY (map.isLand ({lon, -85}));
        QVERIFY (! map.isLand ({lon, -60}));
    }
}

//---------------------------------------------------------------------------
// The same answer as the coastlines that are drawn, looked at one by one
//---------------------------------------------------------------------------
void TestSailRoute::landLikeThatOfTheMap ()
{
    LandMap map;
    QVERIFY (map.load (mapOfTheProgram));
    std::vector<std::unique_ptr<GshhsPolygon>> polygons;
    ZUFILE *file = zu_open (qPrintable (mapOfTheProgram), "rb");
    QVERIFY (file);
    while (true) {
        auto p = std::make_unique<GshhsPolygon> (file);
        if (! p->isOk ())
            break;
        polygons.push_back (std::move (p));
    }
    zu_close (file);
    QVERIFY (polygons.size () > 1000);
    const auto isLand = [&polygons] (double lon, double lat) {
        int around = 0;
        for (const auto &p : polygons) {
            if (lat < p->south || lat > p->north)
                continue;
            for (double x : {lon - 360, lon, lon + 360}) {
                bool inside = false;
                for (size_t i = 0, j = p->lsPoints.size () - 1; i < p->lsPoints.size (); j = i++) {
                    const GshhsPoint &a = *p->lsPoints [i], &b = *p->lsPoints [j];
                    if ((a.lat > lat) != (b.lat > lat)
                            && x < (b.lon - a.lon) * (lat - a.lat) / (b.lat - a.lat) + a.lon)
                        inside = ! inside;
                }
                around += inside;
            }
        }
        return around % 2 == 1;
    };
    QRandomGenerator random (7);
    int land = 0, wrong = 0;
    for (int i = 0; i < 1500; i++) {
        // half of them in Europe
        const double lon = i%2 ? random.generateDouble () * 360 - 180
                               : random.generateDouble () * 45 - 10;
        const double lat = i%2 ? random.generateDouble () * 160 - 85
                               : random.generateDouble () * 30 + 30;
        const bool expected = isLand (lon, lat);
        land += expected;
        if (map.isLand ({lon, lat}) != expected) {
            qWarning ("%f %f", lon, lat);
            wrong ++;
        }
    }
    QCOMPARE (wrong, 0);
    QVERIFY (land > 400 && land < 1100);
}

//---------------------------------------------------------------------------
void TestSailRoute::landAlongTheRoute ()
{
    QTemporaryDir dir;
    LandMap map;
    QVERIFY (map.load (written (dir, square (1, 10, 40, 1) + square (1, 10, 41.5, 0.01))));
    // North along 10.005: 60 miles of the first island, 0.6 of the second one
    Plan plan = headingPlan (0, 6, 20);
    plan.from = {10.005, 39.8};
    const Route route = compute (plan, boat, Sampler ());
    std::vector<LandMap::Stretch> land = map.along (route, false);
    QCOMPARE (land.size (), size_t (2));
    QVERIFY (close (land [0].from, 12, 1e-3));
    QVERIFY (close (land [0].to, 72, 1e-3));
    QVERIFY (close (land [0].first.lat, 40, 1e-5));
    QVERIFY (close (land [0].last.lat, 41, 1e-5));
    QVERIFY (close (land [1].from, 102, 1e-3));
    QVERIFY (close (land [1].miles (), 0.6, 1e-3));

    // exactly through a corner, along a side, and nothing at all
    for (double lon : {10.0, 11.0}) {
        plan.from.lon = lon;
        const auto side = map.along (compute (plan, boat, Sampler ()), false);
        for (const LandMap::Stretch &s : side)
            QVERIFY (s.to < 103);           // it does not go on after the island
    }
    plan.from.lon = 9.9;
    QVERIFY (map.along (compute (plan, boat, Sampler ()), false).empty ());
    QVERIFY (map.along (Route (), false).empty ());

    // With the coastlines of the program: the straight line from Genoa to
    // Palma crosses Mallorca, that from Ostia to the Strait of Bonifacio is
    // free, across the date line there is Fiji.
    QVERIFY (map.load (mapOfTheProgram));
    land = map.along (compute (destinationPlan ({8.92, 44.38}, {2.62, 39.53}, 6),
                               boat, Sampler ()), true);
    QVERIFY (! land.empty ());
    double miles = 0;
    for (const LandMap::Stretch &s : land)
        miles += s.miles ();
    QVERIFY2 (miles > 20 && miles < 35, qPrintable (QString::number (miles)));
    land = map.along (compute (destinationPlan ({12.22, 41.73}, {9.35, 41.31}, 6),
                               boat, Sampler ()), true);
    QVERIFY (land.empty ());
    land = map.along (compute (destinationPlan ({176, -16.6}, {-178, -16.6}, 6),
                               boat, Sampler ()), true);
    QVERIFY (! land.empty ());
}

//---------------------------------------------------------------------------
void TestSailRoute::harboursAreNotLand ()
{
    QTemporaryDir dir;
    LandMap map;
    QVERIFY (map.load (written (dir, square (1, 10, 40, 1) + square (1, 10, 42, 1))));
    // From half a mile inside the first island to half a mile inside the second
    const double half = 0.5/60;
    const Route route = compute (destinationPlan ({10.5, 41 - half}, {10.5, 42 + half}, 6),
                                 boat, Sampler ());
    QVERIFY (map.along (route, true).empty ());
    // A place on land reached by dead reckoning is no harbour
    QCOMPARE (map.along (route, false).size (), size_t (1));
    // Two miles inside are too many
    const Route inside = compute (destinationPlan ({10.5, 41 - 4*half}, {10.5, 42 + 4*half}, 6),
                                  boat, Sampler ());
    const auto land = map.along (inside, true);
    QCOMPARE (land.size (), size_t (2));
    QCOMPARE (land [0].from, 0.0);
    QVERIFY (close (land [1].to, inside.miles, 1e-9));
}

//---------------------------------------------------------------------------
void TestSailRoute::damagedCoastlines ()
{
    QTemporaryDir dir;
    LandMap map;
    QVERIFY (! map.load (QString ()));
    QVERIFY (! map.load (dir.filePath ("missing")));
    QVERIFY (! map.load (written (dir, "")));
    QVERIFY (! map.load (written (dir, QByteArray (1000, '\xff'))));
    // what comes before the damage is good
    const QByteArray good = square (1, 10, 40, 1);
    QVERIFY (map.load (written (dir, good + square (1, 20, 40, 1).left (50))));
    QVERIFY (map.isLand ({10.5, 40.5}));
    QVERIFY (! map.isLand ({20.5, 40.5}));
    QVERIFY (! map.load (written (dir, good.left (30))));
    QVERIFY (map.isEmpty ());
    QVERIFY (! map.isLand ({10.5, 40.5}));
}
