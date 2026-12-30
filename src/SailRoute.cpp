/**********************************************************************
XyGrib: meteorological GRIB file viewer
Copyright (C) 2026 - Pietro Squilla - https://github.com/ScratchyCode/XyGrib

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
***********************************************************************/


#include "SailRoute.h"

#include <algorithm>
#include <cmath>

namespace SailRoute
{

namespace {

const double PI = 3.14159265358979323846;
const double RADIUS = 60 * 180 / PI;        // of the Earth, in nautical miles
const double MAX_LAT = 89.0;                // the rhumb line spirals beyond
const double TRACK_SECONDS = 600;

double rad (double degrees)  {return degrees * PI / 180;}
double deg (double radians)  {return radians * 180 / PI;}

double mercatorY (double lat)
{
    return std::log (std::tan (PI/4 + rad (lat)/2));
}
// Longitude equal to lon, but the nearest one to ref.
double nearLongitude (double lon, double ref)
{
    return ref + normalized180 (lon - ref);
}

} // namespace

//===========================================================================
// On the sphere
//===========================================================================
double normalized360 (double angle)
{
    const double a = std::fmod (angle, 360.0);
    const double positive = a < 0 ? a + 360 : a;
    return positive >= 360 ? 0 : positive;
}
double normalized180 (double angle)
{
    const double a = normalized360 (angle);
    return a > 180 ? a - 360 : a;
}

//---------------------------------------------------------------------------
double rhumbDistance (const Position &from, const Position &to)
{
    const double dlat = rad (to.lat - from.lat);
    const double dlon = rad (normalized180 (to.lon - from.lon));
    const double dy = mercatorY (to.lat) - mercatorY (from.lat);
    const double q = std::fabs (dy) > 1e-9 ? dlat/dy : std::cos (rad (from.lat));
    return std::hypot (dlat, q*dlon) * RADIUS;
}
double rhumbBearing (const Position &from, const Position &to)
{
    const double dlon = rad (normalized180 (to.lon - from.lon));
    const double dy = mercatorY (to.lat) - mercatorY (from.lat);
    return normalized360 (deg (std::atan2 (dlon, dy)));
}
Position rhumbPoint (const Position &from, double bearing, double miles)
{
    Position p;
    const double dlat = miles / RADIUS * std::cos (rad (bearing));
    p.lat = std::clamp (from.lat + deg (dlat), -MAX_LAT, MAX_LAT);
    const double dy = mercatorY (p.lat) - mercatorY (from.lat);
    const double q = std::fabs (dy) > 1e-9 ? rad (p.lat - from.lat)/dy
                                           : std::cos (rad (from.lat));
    p.lon = from.lon + deg (miles / RADIUS * std::sin (rad (bearing)) / q);
    return p;
}

//---------------------------------------------------------------------------
double greatCircleDistance (const Position &from, const Position &to)
{
    // (haversine: precise for the short distances too)
    const double a = std::sin (rad (to.lat - from.lat) / 2);
    const double b = std::sin (rad (to.lon - from.lon) / 2);
    const double h = a*a + std::cos (rad (from.lat)) * std::cos (rad (to.lat)) * b*b;
    return 2 * RADIUS * std::asin (std::sqrt (std::min (1.0, h)));
}
double greatCircleBearing (const Position &from, const Position &to)
{
    const double lat0 = rad (from.lat), lat1 = rad (to.lat);
    const double dlon = rad (to.lon - from.lon);
    return normalized360 (deg (std::atan2 (
                std::sin (dlon) * std::cos (lat1),
                std::cos (lat0) * std::sin (lat1)
                    - std::sin (lat0) * std::cos (lat1) * std::cos (dlon))));
}
Position greatCirclePoint (const Position &from, double bearing, double miles)
{
    const double d = miles / RADIUS;
    const double lat0 = rad (from.lat), b = rad (bearing);
    const double s = std::sin (lat0) * std::cos (d)
                   + std::cos (lat0) * std::sin (d) * std::cos (b);
    Position p;
    p.lat = deg (std::asin (std::clamp (s, -1.0, 1.0)));
    p.lon = from.lon + deg (std::atan2 (std::sin (b) * std::sin (d) * std::cos (lat0),
                                        std::cos (d) - std::sin (lat0) * s));
    return p;
}

//===========================================================================
// Wind and current
//===========================================================================
Flow Flow::fromComponents (double east, double north)
{
    Flow f;
    f.east = east;
    f.north = north;
    f.known = true;
    return f;
}
Flow Flow::blowingFrom (double direction, double speed)
{
    return fromComponents (-speed * std::sin (rad (direction)),
                           -speed * std::cos (rad (direction)));
}
double Flow::speed () const
{
    return std::sqrt (east*east + north*north);     // asked for each point of a map: not hypot
}
double Flow::from () const
{
    return normalized360 (deg (std::atan2 (-east, -north)));
}
double Flow::towards () const
{
    return normalized360 (deg (std::atan2 (east, north)));
}
Flow windOverWater (const Flow &wind, const Flow &current)
{
    if (! wind.known || ! current.known)
        return wind;
    return Flow::fromComponents (wind.east - current.east, wind.north - current.north);
}

Flow windBetween (const Flow &first, const Flow &second, double k)
{
    if (! first.known || ! second.known)
        return Flow ();
    Flow wind = Flow::fromComponents (first.east  + k*(second.east  - first.east),
                                      first.north + k*(second.north - first.north));
    const double strength = first.speed () + k*(second.speed () - first.speed ());
    // Opposite winds: halfway there is no direction, the nearest one is good
    double between = wind.speed ();
    if (between < 0.01 * strength) {
        wind = k < 0.5 ? first : second;
        between = wind.speed ();
    }
    const double scale = between > 0 ? strength / between : 0;
    return Flow::fromComponents (wind.east * scale, wind.north * scale);
}

//===========================================================================
// Boat
//===========================================================================
double hullFactor (HullProfile profile)
{
    switch (profile) {
        case HULL_CRUISING: return 0.85;
        case HULL_FAST:
        case HULL_PLANING:  return 1.1;
        default:            return 1.0;
    }
}
double waterlineLength (double lengthOverall)
{
    return 0.85 * lengthOverall;
}
double hullSpeed (double waterlineLength, double factor)
{
    return factor * 2.43 * std::sqrt (std::max (0.0, waterlineLength));
}

//---------------------------------------------------------------------------
double BoatModel::bestAngle (double tws, double first, double last, double sign) const
{
    double best = first, bestVmg = -1;
    for (double angle = first; angle <= last; angle += 1) {
        const double vmg = sign * speed (angle, tws) * std::cos (rad (angle));
        if (vmg > bestVmg + 1e-9) {
            bestVmg = vmg;
            best = angle;
        }
    }
    return best;
}
double BoatModel::bestUpwindAngle (double tws) const
{
    return bestAngle (tws, 20, 80, 1);
}
double BoatModel::bestDownwindAngle (double tws) const
{
    return bestAngle (tws, 100, 180, -1);
}
double BoatModel::progress (double twa, double tws, bool *zigzag) const
{
    double v = speed (twa, tws);
    if (zigzag)
        *zigzag = false;
    // Legs at the best angle on both sides, as long as it takes to stay on the
    // heading: along it they give v(best).cos(best)/cos(twa). They are equal only
    // with the wind right ahead or right astern.
    if (twa < 60 || twa > 120) {
        const double best = twa < 60 ? bestUpwindAngle (tws) : bestDownwindAngle (tws);
        const bool between = twa < 60 ? twa < best : twa > best;
        if (between) {
            const double made = speed (best, tws) * std::cos (rad (best))
                                                  / std::cos (rad (twa));
            if (made > v) {
                v = made;
                if (zigzag)
                    *zigzag = true;
            }
        }
    }
    return v;
}

//---------------------------------------------------------------------------
// Speeds as shares of 2.43 x square root of the LWL: written like that, the
// polars of boats of different lengths and of the same kind are nearly one.
// These are the rounded means of polars published for racing (calculated for a
// clean hull and a crew that makes no mistakes), hence the efficiency. They
// begin at 4 kt of wind: below, the boat slows down quickly.
//---------------------------------------------------------------------------
namespace {

template <size_t ANGLES, size_t WINDS>
struct Curves
{
    double winds  [WINDS];
    double angles [ANGLES];
    double shares [ANGLES][WINDS];

    double at (double twa, double tws) const
    {
        const auto place = [] (const double *values, size_t count, double value, double &k) {
            size_t i = 1;
            while (i + 1 < count && values [i] < value)
                i ++;
            k = std::clamp ((value - values [i-1]) / (values [i] - values [i-1]), 0.0, 1.0);
            return i;
        };
        double a, w;
        const size_t i = place (angles, ANGLES, twa, a);
        const size_t j = place (winds,  WINDS,  tws, w);
        return (1-a) * ((1-w)*shares [i-1][j-1] + w*shares [i-1][j])
                 + a * ((1-w)*shares [i]  [j-1] + w*shares [i]  [j]);
    }
};

// Cruiser-racers
const Curves<15, 8> displacementCurves = {
    {      1.5,   4,    6,    8,   10,   12,   16,   20 },
    { 0, 25, 30, 35, 40, 45, 52, 60, 75, 90, 110, 120, 135, 150, 180 },
    { {    0,     0,    0,    0,    0,    0,    0,    0 },      //   0
      {    0,     0,    0,    0,    0,    0,    0,    0 },      //  25
      {    0,  0.13, 0.18, 0.25, 0.32, 0.38, 0.42, 0.42 },      //  30
      {    0,  0.28, 0.38, 0.50, 0.60, 0.68, 0.74, 0.74 },      //  35
      {    0,  0.42, 0.57, 0.71, 0.80, 0.86, 0.89, 0.89 },      //  40
      {    0,  0.48, 0.65, 0.77, 0.85, 0.90, 0.92, 0.92 },      //  45
      {    0,  0.52, 0.70, 0.83, 0.90, 0.94, 0.96, 0.96 },      //  52
      {    0,  0.55, 0.74, 0.86, 0.93, 0.96, 0.99, 1.00 },      //  60
      {    0,  0.57, 0.77, 0.89, 0.95, 0.98, 1.04, 1.06 },      //  75
      {    0,  0.58, 0.78, 0.91, 0.97, 1.01, 1.06, 1.12 },      //  90
      {    0,  0.56, 0.77, 0.91, 0.98, 1.03, 1.13, 1.20 },      // 110
      {    0,  0.53, 0.75, 0.90, 0.97, 1.02, 1.13, 1.24 },      // 120
      {    0,  0.47, 0.67, 0.82, 0.92, 0.98, 1.09, 1.22 },      // 135
      {    0,  0.40, 0.58, 0.72, 0.84, 0.93, 1.03, 1.12 },      // 150
      {    0,  0.30, 0.44, 0.56, 0.69, 0.80, 0.95, 1.04 } } };  // 180

// A light racing boat of 11 m and 3.5 t
const Curves<15, 9> planingCurves = {
    {        1,   4,    6,    8,   10,   12,   16,   20,   24 },
    { 0, 25, 30, 35, 40, 45, 52, 60, 75, 90, 110, 120, 135, 150, 180 },
    { {    0,     0,    0,    0,    0,    0,    0,    0,    0 },      //   0
      {    0,     0,    0,    0,    0,    0,    0,    0,    0 },      //  25
      {    0,  0.14, 0.20, 0.28, 0.36, 0.42, 0.47, 0.48, 0.48 },      //  30
      {    0,  0.30, 0.42, 0.56, 0.68, 0.75, 0.80, 0.80, 0.78 },      //  35
      {    0,  0.44, 0.67, 0.86, 0.94, 0.97, 1.00, 1.01, 1.00 },      //  40
      {    0,  0.53, 0.77, 0.92, 0.99, 1.02, 1.04, 1.05, 1.05 },      //  45
      {    0,  0.60, 0.83, 0.98, 1.04, 1.07, 1.10, 1.12, 1.12 },      //  52
      {    0,  0.64, 0.88, 1.01, 1.08, 1.11, 1.16, 1.18, 1.19 },      //  60
      {    0,  0.68, 0.91, 1.03, 1.11, 1.18, 1.25, 1.29, 1.31 },      //  75
      {    0,  0.66, 0.90, 1.03, 1.11, 1.20, 1.33, 1.42, 1.48 },      //  90
      {    0,  0.64, 0.91, 1.06, 1.17, 1.24, 1.38, 1.53, 1.71 },      // 110
      {    0,  0.62, 0.89, 1.06, 1.18, 1.30, 1.47, 1.64, 1.81 },      // 120
      {    0,  0.55, 0.80, 1.00, 1.11, 1.23, 1.55, 1.85, 2.11 },      // 135
      {    0,  0.46, 0.67, 0.85, 0.99, 1.10, 1.34, 1.72, 2.22 },      // 150
      {    0,  0.33, 0.50, 0.66, 0.80, 0.92, 1.08, 1.25, 1.55 } } };  // 180

// 0 up to the first value, 1 from the last one
double between (double first, double last, double value)
{
    return std::clamp ((value - first) / (last - first), 0.0, 1.0);
}

} // namespace

//---------------------------------------------------------------------------
double upwindShare (double twa, double tws, bool engine)
{
    const double lost = engine ? 0.5  * between (10, 35, tws)       // 30 % at 25 kt
                               : 0.25 * between (10, 25, tws);
    return 1 - lost * (1 - between (60, 90, twa));
}

//---------------------------------------------------------------------------
RoughBoat::RoughBoat (double waterlineLength, HullProfile profile, double efficiency)
    : profile (profile),
      // (the curves of the planing hull have their own speeds)
      scale (efficiency * hullSpeed (waterlineLength, profile == HULL_PLANING
                                                        ? 1 : hullFactor (profile)))
{
}
double RoughBoat::speed (double twa, double tws) const
{
    twa = std::clamp (twa, 0.0, 180.0);
    double factor = 1;
    double curveAngle = twa;
    if (profile == HULL_CRUISING) {
        // It points 5° less, and has no spinnaker.
        curveAngle -= 5 * between (75, 60, twa);
        factor *= 1 - 0.1 * between (90, 135, twa);
    }
    // Reefed sails: they slow down a boat more when it goes against the wind.
    const double lossPerKnot = 0.02 - 0.01 * between (60, 120, twa);
    factor *= std::max (0.6, 1 - lossPerKnot * std::max (0.0, tws - 25));
    factor *= upwindShare (twa, tws);
    return scale * factor * (profile == HULL_PLANING
                                ? planingCurves.at (curveAngle, tws)
                                : displacementCurves.at (curveAngle, tws));
}

//===========================================================================
// Point of sail
//===========================================================================
PointOfSail pointOfSail (double twa)
{
    if (twa < 35)
        return SAIL_NO_GO;
    if (twa < 60)
        return SAIL_CLOSE_HAULED;
    if (twa < 110)
        return SAIL_BEAM_REACH;
    if (twa < 150)
        return SAIL_BROAD_REACH;
    if (twa <= 165)
        return SAIL_RUNNING;
    return SAIL_DEAD_RUN;
}

//---------------------------------------------------------------------------
std::optional<BestVmg> betterVmg (const BoatModel &boat, double twa, double tws)
{
    const auto vmg = [&] (double angle) {
        return std::fabs (boat.speed (angle, tws) * std::cos (rad (angle)));
    };
    const bool upwind = twa < 90;
    const double best = upwind ? boat.bestUpwindAngle (tws) : boat.bestDownwindAngle (tws);
    if (upwind ? twa >= best : twa <= best)
        return std::nullopt;
    if (vmg (best) - vmg (twa) < minVmgGain)
        return std::nullopt;
    return BestVmg {best, vmg (best)};
}

//===========================================================================
// Route
//===========================================================================
namespace {

class Calculation
{
    public:
        Calculation (const Plan &plan, const BoatModel &boat,
                     const Sampler &wind, const Sampler &current,
                     const WaveSampler &waves)
            : plan (plan), boat (boat), wind (wind), current (current), waves (waves) {}

        Route run ();

    private:
        const Plan &plan;
        const BoatModel &boat;
        const Sampler &wind;
        const Sampler &current;
        const WaveSampler &waves;
        struct Leg
        {
            Position from, to;
            double start = 0, end = 0;      // miles from the departure
            double bearing = 0;             // at its beginning
            int    via = -1;                // the place where it ends
        };
        std::vector<Leg> legs;      // to the destination, never empty then
        double length = 0;          // of all of them
        Route route;

        void     chooseLegs ();
        const Leg &legAt (double miles) const;
        Position positionAt (double miles) const;
        double   courseAt (const Position &p, double miles) const;
        Point    look (const Position &p, double time, double course) const;
        void     setSpeeds (Point &p, double heading) const;
        void     searchHeading (Point &p, double course, double along, double across) const;
        void     follow ();
        Point    at (double value, bool hours) const;
        void     choosePoints ();
        void     chooseWaypoints ();
};

//---------------------------------------------------------------------------
// To the destination
//---------------------------------------------------------------------------
void Calculation::chooseLegs ()
{
    const bool greatCircle = plan.path == Plan::GREAT_CIRCLE;
    Position from = plan.from;
    for (size_t i = 0; i <= plan.via.size (); i++) {
        const bool last = i == plan.via.size ();
        Leg leg;
        leg.from = from;
        leg.to = last ? plan.to : plan.via [i];
        leg.via = last ? -1 : int (i);
        const double miles = greatCircle ? greatCircleDistance (leg.from, leg.to)
                                         : rhumbDistance (leg.from, leg.to);
        // (two places one over the other have no direction between them)
        if (miles < 0.01)
            continue;
        leg.bearing = greatCircle ? greatCircleBearing (leg.from, leg.to)
                                  : rhumbBearing (leg.from, leg.to);
        leg.start = length;
        length += miles;
        leg.end = length;
        legs.push_back (leg);
        from = leg.to;
    }
}
// Where two legs meet it is the second one: there the boat already goes that way.
const Calculation::Leg &Calculation::legAt (double miles) const
{
    size_t i = 0;
    while (i + 1 < legs.size () && miles > legs [i].end - 1e-6)
        i ++;
    return legs [i];
}
Position Calculation::positionAt (double miles) const
{
    const Leg &leg = legAt (miles);
    return plan.path == Plan::GREAT_CIRCLE
                    ? greatCirclePoint (leg.from, leg.bearing, miles - leg.start)
                    : rhumbPoint (leg.from, leg.bearing, miles - leg.start);
}
double Calculation::courseAt (const Position &p, double miles) const
{
    const Leg &leg = legAt (miles);
    if (plan.path == Plan::RHUMB_LINE)
        return leg.bearing;
    // The bearing of the end of the leg is not defined once there.
    if (leg.end - miles > 0.01)
        return greatCircleBearing (p, leg.to);
    return normalized360 (greatCircleBearing (leg.to, leg.from) + 180);
}

//---------------------------------------------------------------------------
void Calculation::setSpeeds (Point &p, double heading) const
{
    p.heading = normalized360 (heading);
    p.speed = plan.speed;
    p.zigzag = p.engine = false;
    if (p.wind.known) {
        const double tws = p.windOnWater.speed ();
        const double angle = normalized180 (p.windOnWater.from () - p.heading);
        p.starboard = angle >= 0;
        p.twa = std::fabs (angle);
        if (plan.propulsion == Plan::CONSTANT_SPEED)
            return;
        const double sailing = boat.progress (p.twa, tws, &p.zigzag);
        const double motoring = plan.speed * upwindShare (p.twa, tws, true);
        p.engine = plan.propulsion == Plan::SAIL_AND_ENGINE
                    && sailing < std::min (plan.engineBelow, motoring);
        if (p.engine)
            p.zigzag = false;
        p.speed = p.engine ? motoring : sailing;
    }
}

//---------------------------------------------------------------------------
// The heading that keeps the boat on the line with the best speed, looked for all
// around: with little wind and a strong current it can be far from the course, where
// the sails give enough speed to make up for the current. along and across are the
// current. Without such a heading the point does not change.
//---------------------------------------------------------------------------
void Calculation::searchHeading (Point &p, double course, double along, double across) const
{
    Point tried = p;
    // How fast it leaves the line, to the right, with a heading of course + angle
    const auto leaving = [&] (double angle) {
        setSpeeds (tried, course + angle);
        return tried.speed * std::sin (rad (angle)) + across;
    };
    const double step = 5;
    double before = leaving (-180);
    for (double angle = -180; angle < 180; angle += step) {
        const double after = leaving (angle + step);
        if ((before > 0) != (after > 0)) {
            double a = angle, b = angle + step;
            for (int i = 0; i < 20; i++) {
                const double middle = (a + b) / 2;
                ((leaving (middle) > 0) == (before > 0) ? a : b) = middle;
            }
            // (the engine that starts is a jump, not a heading that stays on the line)
            if (std::fabs (leaving (b)) < 0.01) {
                const double made = tried.speed * std::cos (rad (b)) + along;
                if (made > p.speedOverGround) {
                    p = tried;
                    p.speedOverGround = made;
                }
            }
        }
        before = after;
    }
}

//---------------------------------------------------------------------------
// The boat at a place. By heading the current carries it away; to the
// destination the heading is corrected to stay on the line.
//---------------------------------------------------------------------------
Point Calculation::look (const Position &position, double time, double course) const
{
    Point p;
    p.position = position;
    p.time = time;
    p.hours = (time - plan.departure) / 3600;
    if (wind)
        p.wind = wind (position, time);
    if (current)
        p.current = current (position, time);
    if (waves)
        p.waves = waves (position, time);
    p.windOnWater = windOverWater (p.wind, p.current);
    const double east  = p.current.known ? p.current.east : 0;
    const double north = p.current.known ? p.current.north : 0;

    setSpeeds (p, course);
    if (plan.mode == Plan::BY_HEADING) {
        const double e = east  + p.speed * std::sin (rad (p.heading));
        const double n = north + p.speed * std::cos (rad (p.heading));
        p.speedOverGround = std::hypot (e, n);
        p.course = p.speedOverGround > 0.01 ? normalized360 (deg (std::atan2 (e, n)))
                                            : p.heading;
    }
    else {
        const double along  = east*std::sin (rad (course)) + north*std::cos (rad (course));
        const double across = east*std::cos (rad (course)) - north*std::sin (rad (course));
        double correction = 0;
        p.speedOverGround = p.speed + along;
        if (std::fabs (across) > 1e-6) {        // (rounding is not a current)
            // (twice: the speed can depend on the heading)
            for (int i = 0; i < 2; i++) {
                const double s = p.speed > 0 ? -across / p.speed : 1;
                if (std::fabs (s) >= 1) {
                    p.speedOverGround = 0;      // carried off the line
                    break;
                }
                correction = std::asin (s);
                setSpeeds (p, course + deg (correction));
                p.speedOverGround = p.speed * std::cos (correction) + along;
            }
            if (p.speedOverGround < 0.05 && p.wind.known
                    && plan.propulsion != Plan::CONSTANT_SPEED)
                searchHeading (p, course, along, across);
        }
        p.course = course;
    }

    if (p.wind.known) {
        const double tws = p.windOnWater.speed ();
        p.sail = pointOfSail (p.twa);
        p.expectedSpeed = boat.speed (p.twa, tws);
        p.vmg = p.expectedSpeed * std::cos (rad (p.twa));
    }
    return p;
}

//---------------------------------------------------------------------------
void Calculation::follow ()
{
    const bool byHeading = plan.mode == Plan::BY_HEADING;
    const double limit = byHeading ? std::min (plan.hours, maxHours) : maxHours;
    Position position = plan.from;
    Position still = plan.from;         // without current
    double miles = 0;
    double seconds = 0;
    double waiting = 0;
    int reached = -1;                   // the place of plan.via where the boat is

    route.end = Route::COMPLETE;
    while (true) {
        Point p = look (position, plan.departure + seconds,
                        byHeading ? plan.heading : courseAt (position, miles));
        p.miles = miles;
        p.via = reached;
        reached = -1;
        route.track.push_back (p);

        double dt = TRACK_SECONDS;
        double next = 0;                // the end of this leg, when it is near
        bool last = false;
        if (! byHeading) {
            if (length - miles < 1e-6)
                break;                  // arrived
            if (p.speedOverGround < 0.05) {
                p.speedOverGround = 0;
                waiting += dt/3600;
                if (waiting > maxHoursWaiting) {
                    route.end = Route::STOPPED;
                    break;
                }
            }
            else {
                waiting = 0;
                // (the line turns exactly there)
                next = legAt (miles).end;
                const double toArrival = (next - miles) / p.speedOverGround * 3600;
                if (toArrival <= dt) {
                    dt = toArrival;
                    last = true;
                }
            }
        }
        const double left = limit*3600 - seconds;
        if (left < 0.5) {
            if (! byHeading || plan.hours > maxHours)
                route.end = Route::TOO_LONG;
            break;
        }
        if (left < dt) {
            dt = left;
            last = false;
        }

        if (wind && ! p.wind.known)
            route.hoursWithoutWind += dt/3600;
        if (current && ! p.current.known)
            route.hoursWithoutCurrent += dt/3600;
        if (p.engine)
            route.hoursOfEngine += dt/3600;
        else if (p.wind.known && plan.propulsion != Plan::CONSTANT_SPEED
                 && p.speed < becalmedSpeed)
            route.hoursBecalmed += dt/3600;
        const double step = p.speedOverGround * dt/3600;
        miles = last ? next : miles + step;
        seconds += dt;
        if (byHeading) {
            position = rhumbPoint (position, p.course, step);
            still = rhumbPoint (still, p.heading, p.speed * dt/3600);
        }
        else {
            const double lon = position.lon;
            if (last) {
                const Leg &leg = legAt (next - 0.001);
                position = leg.to;
                reached = leg.via;
            }
            else
                position = positionAt (miles);
            position.lon = nearLongitude (position.lon, lon);
        }
    }

    route.miles = miles;
    route.hours = seconds / 3600;
    if (byHeading && current) {
        route.driftMiles = greatCircleDistance (still, position);
        route.driftBearing = greatCircleBearing (still, position);
    }
}

//---------------------------------------------------------------------------
// The boat after some hours or miles, between two points of the track.
//---------------------------------------------------------------------------
Point Calculation::at (double value, bool hours) const
{
    const auto measure = [hours] (const Point &p) {return hours ? p.hours : p.miles;};
    const auto &track = route.track;
    const auto next = std::lower_bound (track.begin (), track.end (), value,
                        [&] (const Point &p, double v) {return measure (p) < v;});
    if (next == track.begin ())
        return track.front ();
    if (next == track.end ())
        return track.back ();
    const Point &a = *(next - 1);
    const Point &b = *next;
    const double k = (value - measure (a)) / (measure (b) - measure (a));
    if (k > 1 - 1e-6)
        return b;
    if (k < 1e-6)
        return a;

    Position position;
    position.lon = a.position.lon + k*(b.position.lon - a.position.lon);
    position.lat = a.position.lat + k*(b.position.lat - a.position.lat);
    const double miles = a.miles + k*(b.miles - a.miles);
    Point p = look (position, a.time + k*(b.time - a.time),
                    plan.mode == Plan::BY_HEADING ? plan.heading
                                                  : courseAt (position, miles));
    p.miles = miles;
    return p;
}

//---------------------------------------------------------------------------
void Calculation::choosePoints ()
{
    const double step = std::max (10, plan.stepMinutes) / 60.0;
    // (not a point one minute before the last one)
    for (int i = 0; i*step < route.hours - 1/60.0; i++)
        route.points.push_back (at (i*step, true));
    route.points.push_back (route.track.back ());
}

//---------------------------------------------------------------------------
void Calculation::chooseWaypoints ()
{
    const int MAX_WAYPOINTS = 200;
    double step = plan.waypointValue;
    const bool hours = plan.waypoints == Plan::BY_HOURS;
    const double total = hours ? route.hours : route.miles;
    if (plan.waypoints == Plan::BY_LEGS)
        step = total / std::max (1.0, std::round (plan.waypointValue));
    // Where the boat must pass
    for (const Point &p : route.track)
        if (p.via >= 0)
            route.waypoints.push_back (p);
    const size_t passages = route.waypoints.size ();
    if (plan.waypoints == Plan::NO_WAYPOINTS || step <= 0) {
        if (passages > 0)
            route.waypoints.push_back (route.track.back ());
        return;
    }
    // (the last leg is the shorter one; no waypoint right before the end, and none
    // to check near those above)
    const auto measure = [hours] (const Point &p) {return hours ? p.hours : p.miles;};
    for (int i = 1; i*step < total - 0.02*step && i < MAX_WAYPOINTS; i++) {
        const bool isNear = std::any_of (route.waypoints.begin (),
                                route.waypoints.begin () + passages, [&] (const Point &p) {
                                    return std::fabs (measure (p) - i*step) < 0.3*step;});
        if (! isNear)
            route.waypoints.push_back (at (i*step, hours));
    }
    std::stable_sort (route.waypoints.begin (), route.waypoints.end (),
                      [] (const Point &a, const Point &b) {return a.miles < b.miles;});
    route.waypoints.push_back (route.track.back ());
}

//---------------------------------------------------------------------------
Route Calculation::run ()
{
    if (plan.mode == Plan::TO_DESTINATION) {
        chooseLegs ();
        if (legs.empty ())
            return route;
    }
    else if (plan.hours <= 0)
        return route;
    if (plan.speed <= 0 && plan.propulsion != Plan::SAIL)
        return route;

    follow ();
    choosePoints ();
    chooseWaypoints ();
    return route;
}

} // namespace

//---------------------------------------------------------------------------
double windShift (const Route &route, const Point &from)
{
    const double minWind = 1;       // kt: the direction of less means nothing
    if (! from.wind.known || from.windOnWater.speed () < minWind)
        return 0;
    // Step by step, the sum tells the side also when the wind goes past 0°/360°
    double shift = 0, last = from.windOnWater.from ();
    for (const Point &p : route.track) {
        if (p.time <= from.time)
            continue;
        if (! p.wind.known || p.time > from.time + shiftHours*3600)
            break;
        if (p.windOnWater.speed () < minWind)
            continue;
        shift += normalized180 (p.windOnWater.from () - last);
        last = p.windOnWater.from ();
    }
    return std::fabs (shift) < minWindShift ? 0 : shift;
}

//---------------------------------------------------------------------------
Route compute (const Plan &plan, const BoatModel &boat,
               const Sampler &wind, const Sampler &current, const WaveSampler &waves)
{
    return Calculation (plan, boat, wind, current, waves).run ();
}

//===========================================================================
// Weather met
//===========================================================================
Exposure exposure (const Route &route, const Limits &limits)
{
    Exposure e;
    for (size_t i = 0; i < route.track.size (); i++) {
        const Point &p = route.track [i];
        if (p.wind.known && (! e.strongest || p.wind.speed () > e.strongest->wind.speed ()))
            e.strongest = p;
        if (p.waves && (! e.highest || *p.waves > *e.highest->waves))
            e.highest = p;
        if (i + 1 == route.track.size ())
            break;
        const double hours = route.track [i+1].hours - p.hours;
        if (limits.exceededBy (p))
            e.hoursBeyond += hours;
        if (p.wind.known && p.wind.speed () < lightWind)
            e.hoursOfLightWind += hours;
        if (! p.waves)
            e.hoursWithoutWaves += hours;
    }
    return e;
}

//---------------------------------------------------------------------------
std::vector<Position> stillAhead (const Route &route, const std::vector<Position> &via,
                                  const Position &boat)
{
    size_t passed = 0, passedAtNearest = 0;
    double nearest = 1e9;
    for (const Point &p : route.track) {
        const double d = greatCircleDistance (p.position, boat);
        if (d < nearest) {
            nearest = d;
            // (on the place itself: it is reached)
            passedAtNearest = p.via >= 0 ? size_t (p.via) + 1 : passed;
        }
        if (p.via >= 0)
            passed = size_t (p.via) + 1;
    }
    return std::vector<Position> (via.begin () + std::min (passedAtNearest, via.size ()), via.end ());
}

} // namespace SailRoute
