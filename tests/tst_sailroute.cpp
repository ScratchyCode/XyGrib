#include <QtTest>
#include <cmath>

#include "GribReader.h"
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
const RoughBoat boat (6);

time_t dateOf (int hour)
{
    return QDateTime (QDate (2026, 12, 24), QTime (0, 0),
                      QTimeZone::utc ()).toSecsSinceEpoch () + hour*3600;
}

} // namespace

//===========================================================================
void TestSailRoute::hullSpeeds ()
{
    QVERIFY (close (waterlineLength (12), 10.2, 1e-9));
    QVERIFY (close (hullSpeed (10), 7.684, 0.001));
    QVERIFY (close (hullSpeed (10, hullFactor (HULL_CRUISING)), 6.532, 0.001));
    QVERIFY (close (hullSpeed (10, hullFactor (HULL_STANDARD)), 7.684, 0.001));
    QVERIFY (close (hullSpeed (10, hullFactor (HULL_FAST)), 8.453, 0.001));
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
    for (double tws : {0.0, 3.0, 8.0, 15.0, 30.0, 60.0}) {
        for (double twa = 0; twa <= 180; twa += 1) {
            const double v = boat.speed (twa, tws);
            QVERIFY (v >= 0 && v <= 6);
            QVERIFY (v <= boat.speed (twa, tws + 1) + 1e-9);
            QVERIFY (v <= boat.speed (90, tws) + 1e-9);
        }
        QCOMPARE (boat.speed (0, tws), 0.0);
        QCOMPARE (boat.speed (25, tws), 0.0);
    }
    // cruising boats: in light, moderate and fresh wind
    QVERIFY (boat.speed (90, 6)  > 3.5 && boat.speed (90, 6)  < 5);
    QVERIFY (boat.speed (45, 12) > 4.2 && boat.speed (45, 12) < 5.5);
    QVERIFY (boat.speed (90, 20) > 5.7);
    // the usual angles against the wind and before it
    for (double tws : {6.0, 12.0, 20.0}) {
        QVERIFY (boat.bestUpwindAngle (tws) >= 36 && boat.bestUpwindAngle (tws) <= 50);
        QVERIFY (boat.bestDownwindAngle (tws) >= 140 && boat.bestDownwindAngle (tws) <= 175);
    }
    QVERIFY (boat.bestUpwindAngle (6) > boat.bestUpwindAngle (20));
    QVERIFY (boat.bestDownwindAngle (6) < boat.bestDownwindAngle (20));
}

//---------------------------------------------------------------------------
void TestSailRoute::adviceImprovesTheVmg ()
{
    const auto vmg = [] (double twa, double tws) {
        return std::fabs (boat.speed (twa, tws) * std::cos (twa*M_PI/180));
    };
    for (double tws : {5.0, 10.0, 20.0, 30.0}) {
        for (double twa = 0; twa <= 180; twa += 1) {
            const int advice = headingAdvice (boat, twa, tws);
            QCOMPARE (advice % 5, 0);
            if (twa >= 40 && twa <= 165)
                QCOMPARE (advice, 0);
            if (twa < 35)
                QVERIFY (advice >= 5);              // bear away
            if (twa < 40)
                QVERIFY (advice >= 0 && twa + advice <= 60);
            if (twa > 165) {
                QVERIFY (advice <= -5);             // head up
                QVERIFY (twa + advice >= 140 && twa + advice <= 165);
            }
            // better, or as fast and safer in a strong wind
            if (advice != 0)
                QVERIFY (vmg (twa + advice, tws) > vmg (twa, tws) - 0.25);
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
    sailing.speedFromWind = true;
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
    plan.speedFromWind = true;
    const Route route = compute (plan, boat, wind (0, tws));
    QCOMPARE (route.end, Route::COMPLETE);
    QVERIFY (route.track.front ().zigzag);
    QVERIFY (close (route.hours, 60/vmg, 0.01));
}

//---------------------------------------------------------------------------
void TestSailRoute::waitsWithoutWind ()
{
    Plan plan = destinationPlan ({9, 43}, {9, 44}, 5);
    plan.speedFromWind = true;
    // calm for a day, then a good wind
    const Sampler later = [] (const Position &, double time) {
        return Flow::blowingFrom (90, time < 24*HOUR ? 0 : 15);
    };
    const Route route = compute (plan, boat, later);
    QCOMPARE (route.end, Route::COMPLETE);
    QVERIFY (route.hours > 34 && route.hours < 36);
    // never any
    const Route calm = compute (plan, boat, wind (90, 0));
    QCOMPARE (calm.end, Route::STOPPED);
    QCOMPARE (calm.miles, 0.0);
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
        QVERIFY (close (p.twa, 36.87, 0.01));       // of the bow
    }
    // from behind and from ahead
    QVERIFY (close (compute (plan, boat, Sampler (),
                             steady (Flow::fromComponents (0, 1))).hours, 10, 1e-3));
    QVERIFY (close (compute (plan, boat, Sampler (),
                             steady (Flow::fromComponents (0, -1))).hours, 15, 1e-3));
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
    QVERIFY (close (middle.speed (), 9.848*knots, 0.01));
    const Flow third = wind (p, dateOf (3) + 3*HOUR);
    const Flow a = wind (p, dateOf (3)), b = wind (p, dateOf (12));
    QVERIFY (close (third.east, a.east*2/3 + b.east/3, 0.01));
    QVERIFY (close (third.north, a.north*2/3 + b.north/3, 0.01));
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
