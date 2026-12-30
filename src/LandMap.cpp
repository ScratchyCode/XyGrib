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

#include "LandMap.h"

#include <QFile>
#include <QtEndian>
#include <algorithm>
#include <cmath>

#include "Util.h"

using SailRoute::Position;

namespace {

const double UNIT = 1e6;                    // of the files, for one degree
const qint32 TURN = 360000000;
const int COLUMNS = 360, ROWS = 180;

//---------------------------------------------------------------------------
int rowOf (double lat)          // 1e-6 degrees
{
    return std::clamp (int (std::floor (lat / UNIT)) + 90, 0, ROWS - 1);
}
int columnOf (int degree)
{
    const int c = degree % COLUMNS;
    return c < 0 ? c + COLUMNS : c;
}

//---------------------------------------------------------------------------
// Side of the line a-b where p is. A point of the line itself is on one of
// the two, always the same: a corner of the coast is crossed once.
//---------------------------------------------------------------------------
double sideOf (double ax, double ay, double bx, double by, double px, double py)
{
    return (bx - ax)*(py - ay) - (by - ay)*(px - ax);
}

// Turns to add to a longitude to bring it near another one
double turnsTo (double lon, double other)
{
    return std::round ((other - lon) / TURN) * TURN;
}

} // namespace

//---------------------------------------------------------------------------
QString LandMap::bestFile ()
{
    for (const QString &file : { Util::pathGshhsExtra () + "gshhs_1.rim",
                                 Util::pathGshhs () + "gshhs_2.rim",
                                 Util::pathGshhs () + "gshhs_3.rim",
                                 Util::pathGshhs () + "gshhs_4.rim" })
        if (QFile::exists (file))
            return file;
    return QString ();
}

//---------------------------------------------------------------------------
// See GshhsPolygon: 8 integers, 2 short ones, then the points.
//---------------------------------------------------------------------------
bool LandMap::load (const QString &fileName)
{
    pieces.clear ();
    starts.clear ();
    cells.clear ();
    QFile file (fileName);
    if (fileName.isEmpty () || ! file.open (QIODevice::ReadOnly))
        return false;
    const QByteArray data = file.readAll ();
    const qsizetype HEADER = 36, POINT = 8;
    const auto integer = [&data] (qsizetype place) {
        return qFromLittleEndian<qint32> (data.constData () + place);
    };

    pieces.reserve (size_t (data.size () / POINT));
    qsizetype place = 0;
    while (place + HEADER <= data.size ()) {
        const qint64 count = integer (place + 4);
        const int level = integer (place + 8) & 255;
        place += HEADER;
        if (count <= 0 || count > (data.size () - place) / POINT)
            break;                          // damaged: what was read is good
        if (level >= 1 && level <= 4) {
            for (qint64 i = 0; i < count; i++) {
                const qsizetype a = place + i*POINT;
                const qsizetype b = place + (i + 1)%count * POINT;
                Piece piece { integer (a), integer (a + 4), integer (b), integer (b + 4) };
                // (the line that closes Antarctica goes around the Earth: the
                // two ends of its coast are the same place)
                piece.lon1 += qint32 (turnsTo (piece.lon1, piece.lon0));
                if (piece.lon0 != piece.lon1 || piece.lat0 != piece.lat1)
                    pieces.push_back (piece);
            }
        }
        place += count*POINT;
    }

    // The pieces of every cell, one cell after the other
    const auto forEachCell = [] (const Piece &p, const auto &f) {
        const int west = int (std::floor (std::min (p.lon0, p.lon1) / UNIT));
        const int east = int (std::floor (std::max (p.lon0, p.lon1) / UNIT));
        const int south = rowOf (std::min (p.lat0, p.lat1));
        const int north = rowOf (std::max (p.lat0, p.lat1));
        for (int row = south; row <= north; row++)
            for (int column = west; column <= east; column++)
                f (size_t (row*COLUMNS + columnOf (column)));
    };
    starts.assign (ROWS*COLUMNS + 1, 0);
    for (const Piece &p : pieces)
        forEachCell (p, [this] (size_t cell) {starts [cell + 1] ++;});
    for (size_t i = 1; i < starts.size (); i++)
        starts [i] += starts [i-1];
    cells.resize (starts.back ());
    std::vector<quint32> next (starts.begin (), starts.end () - 1);
    for (size_t i = 0; i < pieces.size (); i++)
        forEachCell (pieces [i], [&] (size_t cell) {cells [next [cell] ++] = quint32 (i);});
    return ! pieces.empty ();
}

//---------------------------------------------------------------------------
// The pieces of the cells of an area, each one once
//---------------------------------------------------------------------------
void LandMap::collect (double west, double east, double south, double north,
                       std::vector<quint32> &found) const
{
    found.clear ();
    if (starts.empty ())
        return;
    const int first = int (std::floor (west / UNIT));
    const int last = std::min (first + COLUMNS - 1, int (std::floor (east / UNIT)));
    for (int row = rowOf (south); row <= rowOf (north); row++)
        for (int degree = first; degree <= last; degree++) {
            const size_t cell = size_t (row*COLUMNS + columnOf (degree));
            found.insert (found.end (), cells.begin () + starts [cell],
                                        cells.begin () + starts [cell + 1]);
        }
    std::sort (found.begin (), found.end ());
    found.erase (std::unique (found.begin (), found.end ()), found.end ());
}

//---------------------------------------------------------------------------
// The coastlines between the place and the north pole, that is on the sea
//---------------------------------------------------------------------------
bool LandMap::isLand (const Position &position) const
{
    const double x = position.lon * UNIT, y = position.lat * UNIT;
    std::vector<quint32> found;
    collect (x, x, y, 90*UNIT, found);
    bool land = false;
    for (quint32 i : found) {
        const Piece &p = pieces [i];
        const double turns = turnsTo (p.lon0, x);
        const double ax = p.lon0 + turns, bx = p.lon1 + turns;
        if ((ax > x) == (bx > x))
            continue;
        if (p.lat0 + (x - ax) / (bx - ax) * (double (p.lat1) - p.lat0) > y)
            land = ! land;
    }
    return land;
}

//---------------------------------------------------------------------------
std::vector<LandMap::Stretch> LandMap::along (const SailRoute::Route &route,
                                              bool endsInHarbour) const
{
    std::vector<Stretch> stretches;
    if (route.empty () || isEmpty ())
        return stretches;

    bool land = isLand (route.track.front ().position);
    Stretch stretch;
    stretch.first = route.track.front ().position;
    std::vector<quint32> found;
    std::vector<double> crossings;              // 0-1, along the step
    for (size_t i = 0; i + 1 < route.track.size (); i++) {
        const SailRoute::Point &a = route.track [i], &b = route.track [i+1];
        const double px = a.position.lon * UNIT, py = a.position.lat * UNIT;
        const double qx = b.position.lon * UNIT, qy = b.position.lat * UNIT;
        if (px == qx && py == qy)
            continue;
        collect (std::min (px, qx), std::max (px, qx),
                 std::min (py, qy), std::max (py, qy), found);
        crossings.clear ();
        for (quint32 k : found) {
            const Piece &c = pieces [k];
            const double turns = turnsTo (c.lon0, px);
            const double ax = c.lon0 + turns, bx = c.lon1 + turns;
            const double from = sideOf (ax, c.lat0, bx, c.lat1, px, py);
            const double to   = sideOf (ax, c.lat0, bx, c.lat1, qx, qy);
            if ((from > 0) == (to > 0)
                    || (sideOf (px, py, qx, qy, ax, c.lat0) > 0)
                        == (sideOf (px, py, qx, qy, bx, c.lat1) > 0))
                continue;
            crossings.push_back (from / (from - to));
        }
        std::sort (crossings.begin (), crossings.end ());
        for (double k : crossings) {
            Position p;
            p.lon = a.position.lon + k*(b.position.lon - a.position.lon);
            p.lat = a.position.lat + k*(b.position.lat - a.position.lat);
            const double miles = a.miles + k*(b.miles - a.miles);
            if (land) {
                stretch.to = miles;
                stretch.last = p;
                stretches.push_back (stretch);
            }
            else {
                stretch.from = miles;
                stretch.first = p;
            }
            land = ! land;
        }
    }
    if (land) {
        stretch.to = route.miles;
        stretch.last = route.track.back ().position;
        stretches.push_back (stretch);
    }
    // In the harbours
    const double end = endsInHarbour ? route.miles - harbourMiles : route.miles + 1;
    stretches.erase (std::remove_if (stretches.begin (), stretches.end (),
            [end] (const Stretch &s) {return s.to < harbourMiles || s.from > end;}),
            stretches.end ());
    return stretches;
}
