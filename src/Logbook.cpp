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


#include "Logbook.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QSaveFile>
#include <QStringList>
#include <algorithm>
#include <array>
#include <cmath>

using SailRoute::Flow;
using SailRoute::Position;

namespace Logbook
{

namespace {

const double PI = 3.14159265358979323846;
const double HOUR = 3600;

double rad (double degrees)  {return degrees * PI / 180;}
double deg (double radians)  {return radians * 180 / PI;}

Flow towards (double direction, double speed)
{
    return Flow::fromComponents (speed * std::sin (rad (direction)),
                                 speed * std::cos (rad (direction)));
}
Flow difference (const Flow &a, const Flow &b)
{
    return Flow::fromComponents (a.east - b.east, a.north - b.north);
}
double product (const Flow &a, const Flow &b)
{
    return a.east*b.east + a.north*b.north;
}

// Degrees from the bow to where the wind comes from: > 0 to starboard.
double windAngle (double heading, const Flow &wind)
{
    return SailRoute::normalized180 (wind.from () - heading);
}
// With the wind right ahead or right behind there is no lee side.
bool comesFromASide (double angle)
{
    return std::fabs (angle) >= 20 && std::fabs (angle) <= 160;
}
// Across the bow, where the leeway goes.
double leewardOf (double heading, bool starboard)
{
    return heading + (starboard ? -90 : 90);
}

} // namespace

//===========================================================================
// Calculations
//===========================================================================
std::optional<Leg> legBetween (const Fix &from, const Fix &to)
{
    if (to.start || to.time <= from.time)
        return std::nullopt;
    Leg leg;
    leg.hours = (to.time - from.time) / HOUR;
    leg.miles = SailRoute::rhumbDistance (from.position, to.position);
    leg.course = SailRoute::rhumbBearing (from.position, to.position);
    leg.speedOverGround = leg.miles / leg.hours;
    leg.heading = to.heading ();
    if (to.log == Fix::NO_LOG)
        return leg;

    leg.hasLog = true;
    leg.speed = to.log == Fix::MILES ? to.logValue / leg.hours : to.logValue;
    leg.estimated = SailRoute::rhumbPoint (from.position, leg.heading, leg.speed * leg.hours);
    leg.drift = towards (SailRoute::rhumbBearing (leg.estimated, to.position),
                         SailRoute::rhumbDistance (leg.estimated, to.position) / leg.hours);
    leg.uncertainty = leg.speed * std::hypot (std::sin (rad (COMPASS_ERROR)), LOG_ERROR);
    if (! to.forecastCurrent.known)
        return leg;

    leg.hasForecast = true;
    leg.rest = difference (leg.drift, to.forecastCurrent);
    leg.restAhead = product (leg.rest, towards (leg.heading, 1));
    const Flow &wind = to.bestWind ();
    const double angle = wind.known ? windAngle (leg.heading, wind) : 0;
    if (wind.known && wind.speed () >= 1 && comesFromASide (angle) && leg.speed >= 0.5) {
        leg.hasSide = true;
        leg.starboard = angle > 0;
        leg.leeway = deg (std::atan2 (
                product (leg.rest, towards (leewardOf (leg.heading, leg.starboard), 1)),
                leg.speed));
        const double twa = std::fabs (angle);
        leg.usualLeeway = twa < 60 ? 12 : twa < 110 ? 6 : 3;
    }
    return leg;
}
bool Leg::isImplausible () const
{
    return speedOverGround > 40 || (hasLog && drift.speed () > 6);
}

//---------------------------------------------------------------------------
// drift = current + k * leeward, for each leg, where leeward is as long as the speed
// and k is the tangent of the leeway. The difference of the two has only k.
//---------------------------------------------------------------------------
std::optional<Separation> separate (const std::vector<Fix> &fixes, size_t index)
{
    struct Tack { Flow drift, leeward; bool starboard; };
    const auto tackAt = [&fixes] (size_t i) -> std::optional<Tack> {
        if (i == 0)
            return std::nullopt;
        const auto leg = legBetween (fixes [i-1], fixes [i]);
        const Flow &wind = fixes [i].bestWind ();
        // (under engine there is little leeway, and it is not that of the sails)
        if (! leg || ! leg->hasLog || leg->speed < 1 || fixes [i].engine
                  || leg->isImplausible () || ! wind.known || wind.speed () < 1)
            return std::nullopt;
        const double angle = windAngle (leg->heading, wind);
        if (! comesFromASide (angle))
            return std::nullopt;
        return Tack { leg->drift, towards (leewardOf (leg->heading, angle > 0), leg->speed),
                      angle > 0 };
    };
    if (index >= fixes.size ())
        return std::nullopt;
    const auto last = tackAt (index);
    if (! last)
        return std::nullopt;
    const size_t first = passageOf (fixes, index).first;
    for (size_t i = index - 1; i > first; i--) {
        if (fixes [index].time - fixes [i].time > maxHoursApart*HOUR)
            break;
        const auto other = tackAt (i);
        if (! other || other->starboard == last->starboard)
            continue;
        const Flow dDrift = difference (last->drift, other->drift);
        const Flow dLeeward = difference (last->leeward, other->leeward);
        const double length2 = product (dLeeward, dLeeward);
        // Nearly the same lee side: the two legs tell the same thing
        const double shorter = std::min (last->leeward.speed (), other->leeward.speed ());
        if (length2 < shorter*shorter)
            continue;
        const double k = product (dDrift, dLeeward) / length2;
        Separation s;
        s.leeway = deg (std::atan (k));
        s.current = Flow::fromComponents (
                (last->drift.east  + other->drift.east  - k*(last->leeward.east  + other->leeward.east)) / 2,
                (last->drift.north + other->drift.north - k*(last->leeward.north + other->leeward.north)) / 2);
        s.disagreement = std::hypot (dDrift.east  - k*dLeeward.east,
                                     dDrift.north - k*dLeeward.north);
        s.firstTime = fixes [i].time;
        return s;
    }
    return std::nullopt;
}
bool Separation::isPlausible () const
{
    return leeway > -2 && leeway < 25 && disagreement < 1;
}

//---------------------------------------------------------------------------
std::optional<Steering> steer (double course, double speed, const Flow &current,
                               double leeway, const Flow &wind)
{
    const Flow flow = current.known ? current : Flow ();
    const double across = product (flow, towards (course + 90, 1));
    const double along  = product (flow, towards (course, 1));
    if (speed <= 0 || std::fabs (across) >= speed)
        return std::nullopt;
    const double correction = deg (std::asin (-across / speed));
    Steering s;
    s.speedOverGround = speed * std::cos (rad (correction)) + along;
    if (s.speedOverGround < 0.1)
        return std::nullopt;
    s.heading = SailRoute::normalized360 (course + correction);
    if (leeway != 0 && wind.known) {
        const double angle = windAngle (s.heading, wind);
        if (comesFromASide (angle))
            s.heading = SailRoute::normalized360 (s.heading + (angle > 0 ? leeway : -leeway));
    }
    return s;
}

//---------------------------------------------------------------------------
OffTrack offTrack (const Position &from, const Position &to, const Position &boat)
{
    const double course = SailRoute::greatCircleBearing (from, to);
    const double toBoat = SailRoute::greatCircleBearing (from, boat);
    const double radius = 60 * 180 / PI;
    const double d = SailRoute::greatCircleDistance (from, boat) / radius;
    const double angle = rad (toBoat - course);
    OffTrack off;
    off.miles = std::fabs (std::asin (std::clamp (std::sin (d) * std::sin (angle), -1.0, 1.0)))
                    * radius;
    const double along = std::atan2 (std::sin (d) * std::cos (angle), std::cos (d)) * radius;
    off.towards = SailRoute::greatCircleBearing (
                        SailRoute::greatCirclePoint (from, course, along), boat);
    return off;
}

//---------------------------------------------------------------------------
Passage passageOf (const std::vector<Fix> &fixes, size_t index)
{
    Passage p { index, index };
    while (p.first > 0 && ! fixes [p.first].start)
        p.first --;
    while (p.last + 1 < fixes.size () && ! fixes [p.last + 1].start)
        p.last ++;
    return p;
}

//---------------------------------------------------------------------------
Efficiency efficiencyOf (const std::vector<Fix> &fixes, const Passage &passage,
                         const SailRoute::BoatModel &boat)
{
    Efficiency e;
    double sailed = 0, possible = 0;
    for (size_t i = passage.first + 1; i <= passage.last && i < fixes.size (); i++) {
        const Fix &fix = fixes [i];
        const auto leg = legBetween (fixes [i-1], fix);
        if (! leg || ! leg->hasLog || fix.engine || leg->isImplausible () || ! fix.bestWind ().known)
            continue;
        const Flow wind = SailRoute::windOverWater (fix.bestWind (), fix.forecastCurrent);
        const double angle = std::fabs (windAngle (leg->heading, wind));
        if (angle < 90 || angle > 150 || wind.speed () < 5)
            continue;
        sailed   += leg->speed * leg->hours;
        possible += boat.speed (angle, wind.speed ()) * leg->hours;
        e.hours  += leg->hours;
        e.legs   ++;
    }
    if (possible > 0)
        e.share = sailed / possible;
    return e;
}

//---------------------------------------------------------------------------
Flow averageBetween (const Fix &from, const Fix &to, const SailRoute::Sampler &sampler,
                     bool isWind)
{
    if (! sampler || to.time <= from.time)
        return Flow ();
    const int steps = int (std::clamp (std::ceil ((to.time - from.time) / 600), 1.0, 300.0));
    const double miles = SailRoute::rhumbDistance (from.position, to.position);
    const double course = SailRoute::rhumbBearing (from.position, to.position);
    double east = 0, north = 0, strength = 0;
    for (int i = 0; i < steps; i++) {
        const double k = (i + 0.5) / steps;
        const Flow f = sampler (SailRoute::rhumbPoint (from.position, course, k*miles),
                                from.time + k*(to.time - from.time));
        if (! f.known)
            return Flow ();
        east += f.east / steps;
        north += f.north / steps;
        strength += f.speed () / steps;
    }
    // A wind that turns does not get weaker (see SailRoute::windBetween).
    const double length = std::hypot (east, north);
    const double scale = isWind && length > 0.01 ? strength / length : 1;
    return Flow::fromComponents (east*scale, north*scale);
}

//===========================================================================
// File
//===========================================================================
namespace {

const QStringList COLUMNS {
    "time_utc", "latitude", "longitude", "passage_start", "compass_heading",
    "compass_correction", "log_kind", "log_value", "engine", "wind_from", "wind_kt",
    "forecast_wind_from", "forecast_wind_kt", "forecast_current_towards",
    "forecast_current_kt", "note" };
const std::array<const char *, 3> LOG_KINDS { "none", "kt", "nm" };
const char *const TIME_FORMAT = "yyyy-MM-dd'T'HH:mm:ss'Z'";

QString number (double value, int decimals)
{
    return QString::number (value, 'f', decimals);          // a point, in every language
}
QString quoted (QString text)
{
    if (! text.contains (',') && ! text.contains ('"') && ! text.contains ('\n')
                              && ! text.contains ('\r'))
        return text;
    return '"' + text.replace ("\"", "\"\"") + '"';
}

// Lines of cells. A cell between quotes can have commas and new lines.
QList<QStringList> cellsOf (const QString &text)
{
    QList<QStringList> lines;
    QStringList line;
    QString cell;
    bool inside = false;
    const auto endOfLine = [&] {
        line << cell;
        cell.clear ();
        if (line != QStringList (QString ()))
            lines << line;
        line.clear ();
    };
    for (qsizetype i = 0; i < text.size (); i++) {
        const QChar c = text [i];
        if (inside) {
            if (c != '"')
                cell += c;
            else if (i + 1 < text.size () && text [i+1] == '"') {
                cell += c;
                i ++;
            }
            else
                inside = false;
        }
        else if (c == '"')
            inside = true;
        else if (c == ',') {
            line << cell;
            cell.clear ();
        }
        else if (c == '\n')
            endOfLine ();
        else if (c != '\r')
            cell += c;
    }
    endOfLine ();
    return lines;
}

bool sameLeg (const Fix &from1, const Fix &to1, const Fix &from2, const Fix &to2)
{
    const auto same = [] (const Fix &a, const Fix &b) {
        return a.time == b.time && std::fabs (a.position.lon - b.position.lon) < 1e-6
                                && std::fabs (a.position.lat - b.position.lat) < 1e-6;
    };
    return same (from1, from2) && same (to1, to2);
}

// In order, the first one a start, and no forecast where there is no leg.
void arrange (std::vector<Fix> &fixes)
{
    std::stable_sort (fixes.begin (), fixes.end (), [] (const Fix &a, const Fix &b) {
                                                        return a.time < b.time;});
    if (! fixes.empty ())
        fixes.front ().start = true;
    for (Fix &fix : fixes)
        if (fix.start)
            fix.forecastWind = fix.forecastCurrent = Flow ();
}

} // namespace

//---------------------------------------------------------------------------
QByteArray toCsv (const std::vector<Fix> &fixes)
{
    QString text = COLUMNS.join (',') + "\n";
    for (const Fix &fix : fixes) {
        QStringList cells;
        const auto addFlow = [&cells] (const Flow &flow, bool isWind) {
            cells << (flow.known ? number (isWind ? flow.from () : flow.towards (), 2) : QString ())
                  << (flow.known ? number (flow.speed (), 3) : QString ());
        };
        cells << QDateTime::fromSecsSinceEpoch (std::llround (fix.time), Qt::UTC).toString (TIME_FORMAT)
              << number (fix.position.lat, 7) << number (fix.position.lon, 7)
              << (fix.start ? "1" : "0")
              << number (fix.compass, 1) << number (fix.correction, 1)
              << LOG_KINDS [fix.log] << number (fix.logValue, 2)
              << (fix.engine ? "1" : "0");
        addFlow (fix.wind, true);
        addFlow (fix.forecastWind, true);
        addFlow (fix.forecastCurrent, false);
        cells << quoted (fix.note);
        text += cells.join (',') + "\n";
    }
    return text.toUtf8 ();
}

//---------------------------------------------------------------------------
std::vector<Fix> fromCsv (const QByteArray &data, int *badLines)
{
    std::vector<Fix> fixes;
    int bad = 0;
    QString text = QString::fromUtf8 (data);
    if (text.startsWith (QChar (0xFEFF)))                   // added by a spreadsheet
        text.remove (0, 1);
    QList<QStringList> lines = cellsOf (text);
    const QStringList header = lines.isEmpty () ? QStringList () : lines.takeFirst ();
    // Not only some lines, but the whole file is something else
    const bool isLogbook = header.contains ("time_utc") && header.contains ("latitude")
                                                        && header.contains ("longitude");
    if (! isLogbook) {
        if (badLines)
            *badLines = text.trimmed ().isEmpty () ? 0 : int (lines.size ()) + 1;
        return fixes;
    }
    for (const QStringList &line : lines) {
        bool ok = true;
        const auto cell = [&] (const char *name) {
            const qsizetype i = header.indexOf (name);
            return i >= 0 && i < line.size () ? line [i].trimmed () : QString ();
        };
        const auto value = [&] (const char *name, double low, double high, bool needed = false) {
            const QString s = cell (name);
            if (s.isEmpty ()) {
                ok = ok && ! needed;
                return 0.0;
            }
            bool isNumber = false;
            const double v = s.toDouble (&isNumber);
            ok = ok && isNumber && v >= low && v <= high;
            return v;
        };
        const auto flow = [&] (const char *direction, const char *speed, bool isWind) {
            const double angle = value (direction, 0, 360), kt = value (speed, 0, 300);
            if (cell (direction).isEmpty () || cell (speed).isEmpty ())
                return Flow ();
            return isWind ? Flow::blowingFrom (angle, kt) : towards (angle, kt);
        };
        Fix fix;
        QDateTime t = QDateTime::fromString (cell ("time_utc"), TIME_FORMAT);
        t.setTimeSpec (Qt::UTC);
        ok = t.isValid ();
        fix.time = double (t.toSecsSinceEpoch ());
        fix.position.lat = value ("latitude", -90, 90, true);
        fix.position.lon = value ("longitude", -180, 180, true);
        fix.start = cell ("passage_start") == "1";
        fix.compass = value ("compass_heading", 0, 360);
        fix.correction = value ("compass_correction", -180, 180);
        const auto kind = std::find (LOG_KINDS.begin (), LOG_KINDS.end (), cell ("log_kind"));
        fix.log = kind == LOG_KINDS.end () ? Fix::NO_LOG : Fix::Log (kind - LOG_KINDS.begin ());
        fix.logValue = value ("log_value", 0, 100000);
        fix.engine = cell ("engine") == "1";
        fix.wind = flow ("wind_from", "wind_kt", true);
        fix.forecastWind = flow ("forecast_wind_from", "forecast_wind_kt", true);
        fix.forecastCurrent = flow ("forecast_current_towards", "forecast_current_kt", false);
        const qsizetype note = header.indexOf ("note");
        if (note >= 0 && note < line.size ())
            fix.note = line [note];
        ok = ok && std::none_of (fixes.begin (), fixes.end (), [&fix] (const Fix &other) {
                                        return other.time == fix.time;});
        if (ok)
            fixes.push_back (fix);
        else
            bad ++;
    }
    arrange (fixes);
    if (badLines)
        *badLines = bad;
    return fixes;
}

//---------------------------------------------------------------------------
Book::Book (const QString &fileName)
    : name (fileName)
{
    read ();
}

//---------------------------------------------------------------------------
void Book::read ()
{
    list.clear ();
    onDisk.clear ();
    readable = true;
    QFile file (name);
    if (! file.exists ())
        return;
    readable = file.open (QIODevice::ReadOnly);
    if (! readable) {
        lastError = file.errorString ();
        return;
    }
    onDisk = file.readAll ();
    int bad = 0;
    list = fromCsv (onDisk, &bad);
    if (bad == 0)
        return;
    // The next change would write only what was understood
    for (int i = 1; ; i++) {
        copy = QString ("%1.%2").arg (name).arg (i);
        QFile other (copy);
        if (! other.exists ())
            break;
        if (other.open (QIODevice::ReadOnly) && other.readAll () == onDisk)
            return;                             // already kept
    }
    if (! QFile::copy (name, copy)) {
        readable = false;
        lastError = QCoreApplication::translate ("LogbookPanel",
                        "some lines can not be read, and no copy can be made");
        copy.clear ();
    }
}
bool Book::readAgain ()
{
    QFile file (name);
    if (! readable || (file.exists () && ! file.open (QIODevice::ReadOnly))) {
        read ();
        return readable;
    }
    // (a file that is not there any more is written again)
    if (file.isOpen () && file.readAll () != onDisk)
        read ();
    return readable;
}

//---------------------------------------------------------------------------
// The forecasts stay with the legs that did not change.
//---------------------------------------------------------------------------
bool Book::write (std::vector<Fix> newList)
{
    arrange (newList);
    for (size_t i = 1; i < newList.size (); i++) {
        Fix &fix = newList [i];
        const Flow wind = fix.forecastWind, current = fix.forecastCurrent;
        fix.forecastWind = fix.forecastCurrent = Flow ();
        if (fix.start)
            continue;
        for (size_t j = 1; j < list.size (); j++)
            if (! list [j].start && sameLeg (newList [i-1], fix, list [j-1], list [j])) {
                fix.forecastWind    = wind.known    ? wind    : list [j].forecastWind;
                fix.forecastCurrent = current.known ? current : list [j].forecastCurrent;
            }
    }
    const QByteArray data = toCsv (newList);
    QSaveFile file (name);
    if (! file.open (QIODevice::WriteOnly) || file.write (data) != data.size ()
                                           || ! file.commit ()) {
        lastError = file.errorString ();
        return false;
    }
    onDisk = data;
    list = std::move (newList);
    lastError.clear ();
    return true;
}

//---------------------------------------------------------------------------
bool Book::hasFixAt (double time) const
{
    return std::any_of (list.begin (), list.end (), [time] (const Fix &f) {return f.time == time;});
}
bool Book::put (const Fix &fix, std::optional<double> replaced)
{
    if (! readAgain ())
        return false;
    std::vector<Fix> newList;
    for (const Fix &f : list)
        if (f.time != fix.time && ! (replaced && f.time == *replaced))
            newList.push_back (f);
    newList.push_back (fix);
    return write (std::move (newList));
}
bool Book::remove (double time)
{
    if (! readAgain ())
        return false;
    std::vector<Fix> newList;
    bool start = false;
    for (const Fix &f : list) {
        if (f.time == time) {
            start = f.start;
            continue;
        }
        newList.push_back (f);
        // Without its start a passage would be joined to the one before.
        if (start)
            newList.back ().start = true;
        start = false;
    }
    return write (std::move (newList));
}

//---------------------------------------------------------------------------
bool Book::fillForecast (const SailRoute::Sampler &wind, const SailRoute::Sampler &current)
{
    if ((! wind && ! current) || ! readAgain ())
        return false;
    std::vector<Fix> newList = list;
    bool changed = false;
    for (size_t i = 1; i < newList.size (); i++) {
        Fix &fix = newList [i];
        if (fix.start)
            continue;
        const auto fill = [&] (Flow &flow, const SailRoute::Sampler &sampler, bool isWind) {
            if (flow.known)
                return;
            flow = averageBetween (newList [i-1], fix, sampler, isWind);
            changed = changed || flow.known;
        };
        fill (fix.forecastWind, wind, true);
        fill (fix.forecastCurrent, current, false);
    }
    return changed && write (std::move (newList));
}

} // namespace Logbook
