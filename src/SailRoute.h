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


#ifndef SAILROUTE_H
#define SAILROUTE_H

#include <functional>
#include <optional>
#include <vector>

//---------------------------------------------------------------------------
// Projection of a route in time over the forecast: lengths, headings, wind
// angles, estimated speeds, drift. Only calculations: no window, no file, no
// map. The panel (RoutePanel) fills a Plan, the map (RouteLayer) draws a Route.
//
// Angles are true degrees, distances nautical miles (one minute of arc of a
// sphere), speeds knots, times seconds (UTC, as time_t) unless noted.
//---------------------------------------------------------------------------
namespace SailRoute
{

//---------------------------------------------------------------------------
// On the sphere
//---------------------------------------------------------------------------
struct Position
{
    double lon = 0;             // not limited to ±180: a route is continuous
    double lat = 0;
};

double normalized360 (double angle);        // 0 <= angle < 360
double normalized180 (double angle);        // -180 < angle <= 180

double   rhumbDistance (const Position &from, const Position &to);
double   rhumbBearing  (const Position &from, const Position &to);
Position rhumbPoint    (const Position &from, double bearing, double miles);

double   greatCircleDistance (const Position &from, const Position &to);
double   greatCircleBearing  (const Position &from, const Position &to);
Position greatCirclePoint    (const Position &from, double bearing, double miles);

//---------------------------------------------------------------------------
// Wind or current at a place and time. The components are those of the
// direction it goes to: that is what can be added and interpolated (halfway
// between 350° and 10° there is 0°, not 180°).
//---------------------------------------------------------------------------
struct Flow
{
    double east  = 0;           // kt
    double north = 0;
    bool   known = false;

    static Flow fromComponents (double east, double north);
    static Flow blowingFrom (double direction, double speed);
    double speed () const;
    double from () const;       // where a wind comes from
    double towards () const;    // where a current goes
};
using Sampler = std::function<Flow (const Position &, double time)>;

// Height of the waves in metres. Empty: not known there, or on land.
using WaveSampler = std::function<std::optional<double> (const Position &, double time)>;

// The forecast gives the wind over the ground; a boat sails with that over the
// water, that moves with the current. Drifting with a current of 2 kt in a flat
// calm, there are 2 kt of wind from ahead. Without a known current they are the
// same.
Flow windOverWater (const Flow &wind, const Flow &current);

// The wind between two times of the forecast: k = 0 the first one, 1 the second. The
// direction is that of the interpolated components, the strength is interpolated apart:
// between 25 kt from south and 25 from west there are not 18 kt, but 25 from south-west.
Flow windBetween (const Flow &first, const Flow &second, double k);

//---------------------------------------------------------------------------
// Boat
//---------------------------------------------------------------------------
// The first three push their own wave and go little beyond the hull speed; a
// planing one (light, with a flat stern) leaves it behind in a fresh wind.
enum HullProfile { HULL_CRUISING, HULL_STANDARD, HULL_FAST, HULL_PLANING };

double hullFactor (HullProfile profile);
double waterlineLength (double lengthOverall);              // metres
double hullSpeed (double waterlineLength, double factor = 1);

// Speed of a boat with a given true wind (over the water): angle from the bow (0-180) and
// speed. RoughBoat is an estimate; a class that reads a real polar (.pol) only
// has to provide speed().
class BoatModel
{
    public:
        virtual ~BoatModel () = default;
        virtual double speed (double twa, double tws) const = 0;

        // The angles that gain most against the wind and before the wind.
        double bestUpwindAngle (double tws) const;
        double bestDownwindAngle (double tws) const;
        // Speed made good along a heading: when tacking or gybing gains more
        // than sailing straight, that is the speed.
        double progress (double twa, double tws, bool *zigzag = nullptr) const;

    private:
        double bestAngle (double tws, double first, double last, double sign) const;
};

// Curves of real boats of each kind, for a hull of any length.
class RoughBoat : public BoatModel
{
    public:
        // efficiency: 1 is a racing crew with a clean hull.
        RoughBoat (double waterlineLength, HullProfile profile, double efficiency = 0.9);
        double speed (double twa, double tws) const override;

    private:
        HullProfile profile;
        double scale;               // kt
};

// What remains of the speed of a flat sea when it goes against the wind in the open
// sea: 1 up to 10 kt of wind, then less and less. Under sail it stands for leeway, waves
// and tacks, with the engine for waves and the wind on hull and mast. They are averages,
// to be corrected with the logs of real boats.
double upwindShare (double twa, double tws, bool engine = false);

//---------------------------------------------------------------------------
// Point of sail
//---------------------------------------------------------------------------
enum PointOfSail {
    SAIL_NO_GO,                 // < 35°
    SAIL_CLOSE_HAULED,          // 35° - 60°
    SAIL_BEAM_REACH,            // 60° - 110°
    SAIL_BROAD_REACH,           // 110° - 150°
    SAIL_RUNNING,               // 150° - 165°
    SAIL_DEAD_RUN               // > 165°, unstable
};
PointOfSail pointOfSail (double twa);

// The best speed made good against the wind, or before it. Only when the boat
// points higher than the angle that gives it, or sails lower, and loses at
// least minVmgGain.
struct BestVmg
{
    double twa = 0;             // 0-180
    double vmg = 0;             // kt, never negative
};
const double minVmgGain = 0.1;
std::optional<BestVmg> betterVmg (const BoatModel &boat, double twa, double tws);

//---------------------------------------------------------------------------
// What to calculate
//---------------------------------------------------------------------------
struct Plan
{
    enum Mode { BY_HEADING,         // rhumb line: heading and duration
                TO_DESTINATION };   // from A to B
    enum Path { GREAT_CIRCLE, RHUMB_LINE };         // to the destination
    enum Waypoints { NO_WAYPOINTS, BY_LEGS, BY_HOURS, BY_MILES };
    enum Propulsion { CONSTANT_SPEED,       // whatever the wind
                      SAIL,                 // no wind, no way
                      SAIL_AND_ENGINE };    // engine when the sails give too little

    Mode     mode = BY_HEADING;
    Position from;
    double   departure = 0;
    double   heading = 0;
    double   hours = 24;
    Position to;
    std::vector<Position> via;      // to the destination, passing from here in this order
    Path     path = GREAT_CIRCLE;   // of each leg
    Propulsion propulsion = CONSTANT_SPEED;
    double   speed = 5;             // through the water: the constant one, that of
                                    // the engine (on a flat sea), that where the
                                    // wind is unknown
    double   engineBelow = 3;       // speed under sail that is too little
    int      stepMinutes = 60;      // between the points
    Waypoints waypoints = NO_WAYPOINTS;
    double   waypointValue = 4;     // legs, hours or miles
};

//---------------------------------------------------------------------------
// The boat at a time
//---------------------------------------------------------------------------
struct Point
{
    Position position;
    double time = 0;
    double hours = 0;               // since the departure
    double miles = 0;               // over the ground
    double heading = 0;             // of the bow
    double course = 0;              // over the ground
    double speed = 0;               // through the water
    bool   engine = false;          // that of the engine, not of the sails
    double speedOverGround = 0;
    Flow   wind;                    // of the forecast, over the ground
    Flow   current;
    // With a known wind only
    Flow   windOnWater;             // see windOverWater()
    double twa = 0;                 // 0-180
    bool   starboard = true;        // side the wind comes from
    PointOfSail sail = SAIL_NO_GO;
    double expectedSpeed = 0;       // of the boat model at this angle
    double vmg = 0;                 // of that speed: > 0 against the wind,
                                    // < 0 before it
    bool   zigzag = false;          // the speed used is that of tacking/gybing
    std::optional<double> waves;    // significant height, m
    int    via = -1;                // which one of Plan::via is here
};

struct Route
{
    enum End { NOTHING,             // nothing to calculate
               COMPLETE,            // destination or duration reached
               STOPPED,             // no progress towards the destination
               TOO_LONG };          // longer than maxHours

    std::vector<Point> track;       // every 10 minutes, to draw the line
    std::vector<Point> points;      // every step, and the last one
    std::vector<Point> waypoints;   // those of Plan::via that were reached and those
                                    // to check; the last one is the end of the route
    End    end = NOTHING;
    double miles = 0;
    double hours = 0;
    double hoursWithoutWind = 0;    // no forecast there
    double hoursOfEngine = 0;       // SAIL_AND_ENGINE, where the wind is known
    double hoursBecalmed = 0;       // under sail, slower than becalmedSpeed
    double hoursWithoutCurrent = 0;
    double driftMiles = 0;          // by heading: from where the boat would be
    double driftBearing = 0;        // without current

    bool   empty () const {return track.size () < 2;}
};

const double becalmedSpeed = 1;
const double maxHours = 60*24;
const double maxHoursWaiting = 48;  // for wind, or for the current to turn

// How much the wind met by the boat turns in the shiftHours after a point of the
// route, or until the last hour known: degrees, > 0 to the right. 0 when it is
// less than minWindShift.
const double shiftHours = 6;
const double minWindShift = 20;
double windShift (const Route &route, const Point &from);

// An empty sampler: no wind, no current, no waves.
Route compute (const Plan &plan, const BoatModel &boat,
               const Sampler &wind, const Sampler &current = Sampler (),
               const WaveSampler &waves = WaveSampler ());

//---------------------------------------------------------------------------
// The weather met along a route, to compare it with another one
//---------------------------------------------------------------------------
struct Limits                       // more than this is too much
{
    double wind  = 30;              // kt
    double waves = 4;               // m
    bool exceededBy (const Point &p) const
    {
        return (p.wind.known && p.wind.speed () > wind) || (p.waves && *p.waves > waves);
    }
};
const double lightWind = 6;         // kt: less is little for most boats

struct Exposure
{
    std::optional<Point> strongest; // where the wind is
    std::optional<Point> highest;   // where the waves are
    double hoursBeyond = 0;         // of the limits, wind or waves
    double hoursOfLightWind = 0;
    double hoursWithoutWaves = 0;   // not known
};
Exposure exposure (const Route &route, const Limits &limits);

// The part of a list of places to pass from that is still ahead of a boat, that
// may be off the route.
std::vector<Position> stillAhead (const Route &route, const std::vector<Position> &via,
                                  const Position &boat);

} // namespace SailRoute

#endif
