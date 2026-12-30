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


#include "ShoalMap.h"

#include <QHash>
#include <algorithm>
#include <cmath>
#include <iterator>

#include "GridCells.h"
#include "ShallowIsobaths.h"

using Stretch = LandMap::Stretch;
using SailRoute::Point;
using SailRoute::Position;

namespace {

const int LEVEL = ShallowIsobaths::WHOLE_LEVEL;
// The grid of EMODnet, in two parts: Europe with the Atlantic islands, and the
// Caribbean Sea. Nothing is asked elsewhere.
const struct {double west, east, south, north;} AREAS [] = {
        {-36, 43, 15, 85}, {-70.5, -59.5, 11, 19}};
const double STEPS = 2;                     // for each cell
const double SAME_SHOAL = 0.2;              // miles between two parts of it

enum Ground {NOTHING, DEEP, SHOAL, NOT_HERE};       // the first 3 in the pictures

//---------------------------------------------------------------------------
// From the answer of the server. A cell is a shoal also when the one beside it is
// one: the line passes at less than 200 metres from it.
//---------------------------------------------------------------------------
QImage groundsOf (const QImage &answer, int level, int x, int y)
{
    const GridCells cells = ShallowIsobaths::cellsOf (level, x, y);
    if (answer.width () != cells.width || answer.height () != cells.height)
        return QImage ();
    const QImage image = answer.convertToFormat (QImage::Format_ARGB32);
    QImage result (image.size (), QImage::Format_Grayscale8);
    result.fill (NOTHING);
    const int W = image.width (), H = image.height ();
    for (int j = 0; j < H; j++) {
        const auto *line = reinterpret_cast<const QRgb *> (image.constScanLine (j));
        uchar *own = result.scanLine (j);
        for (int i = 0; i < W; i++) {
            const float depth = ShallowIsobaths::depthOf (line [i]);
            if (depth > -ShallowIsobaths::DANGER)
                for (int row = std::max (0, j-1); row <= std::min (H-1, j+1); row++)
                    std::fill (result.scanLine (row) + std::max (0, i-1),
                               result.scanLine (row) + std::min (W, i+2), uchar (SHOAL));
            else if (! std::isnan (depth) && own [i] == NOTHING)
                own [i] = DEEP;
        }
    }
    return result;
}

} // namespace

//---------------------------------------------------------------------------
ShoalMap::ShoalMap (QNetworkAccessManager *manager, const QString &cacheDirectory,
                    QObject *parent)
    : QObject (parent), tiles (manager, cacheDirectory), grounds (ShallowIsobaths::source ())
{
    // (the same files on the disk: a square seen on the map is already here)
    grounds.adapt = groundsOf;
    tiles.maxRunning = 3;                   // a crossing needs many, and the map more
    timerChanged.setSingleShot (true);
    timerChanged.setInterval (300);
    connect (&timerChanged, &QTimer::timeout, this, &ShoalMap::changed);
    const auto soon = [this] {
        if (! timerChanged.isActive ())
            timerChanged.start ();
    };
    connect (&tiles, &TileCache::arrived, this, soon);
    connect (&tiles, &TileCache::allAnswered, this, soon);
}

//---------------------------------------------------------------------------
ShoalMap::Result ShoalMap::along (const SailRoute::Route &route, bool endsInHarbour,
                                  const std::vector<Stretch> &land)
{
    const int count = 1 << LEVEL;
    struct Square {QImage grounds; GridCells cells;};
    QHash<int, Square> squares;             // each one asked once
    const auto groundAt = [&] (const Position &p) {
        const double degrees = p.lon + 180 - 360*std::floor ((p.lon + 180) / 360);
        if (std::none_of (std::begin (AREAS), std::end (AREAS), [&] (const auto &a) {
                return degrees > a.west + 180 && degrees < a.east + 180
                        && p.lat > a.south && p.lat < a.north;}))
            return NOTHING;
        const int x = int (degrees/360 * count);
        const int y = int (GridCells::yOf (p.lat, count));
        auto square = squares.constFind (y*count + x);
        if (square == squares.constEnd ())
            square = squares.insert (y*count + x, {tiles.tile (grounds, LEVEL, x, y, true),
                                                   ShallowIsobaths::cellsOf (LEVEL, x, y)});
        const auto &[image, cells] = *square;
        if (image.isNull ())
            return NOT_HERE;
        const int i = int (std::lround (cells.indexAt (degrees))) - cells.column;
        const int j = int (std::lround (cells.indexAt (90 - p.lat))) - cells.row;
        return image.valid (i, j) ? Ground (image.constScanLine (j) [i]) : NOTHING;
    };
    const auto isLand = [&land] (double miles) {
        return std::any_of (land.begin (), land.end (), [miles] (const Stretch &s) {
            return miles > s.from && miles < s.to;});
    };

    Result result;
    tiles.beginAsking ();
    for (size_t i = 0; i + 1 < route.track.size (); i++) {
        const Point &a = route.track [i], &b = route.track [i+1];
        const double dlon = b.position.lon - a.position.lon;
        const double dlat = b.position.lat - a.position.lat;
        const double perDegree = ShallowIsobaths::cellsOf (LEVEL, 0, 0).perDegree * STEPS;
        const int steps = int (std::ceil (std::max (std::fabs (dlon), std::fabs (dlat))
                                            * perDegree));
        const auto placeAt = [&] (double k) {
            Position p;
            p.lon = a.position.lon + dlon*k/steps;
            p.lat = a.position.lat + dlat*k/steps;
            return p;
        };
        for (int k = 0; k < steps; k++) {
            const double from = a.miles + (b.miles - a.miles)*k/steps;
            const double to = a.miles + (b.miles - a.miles)*(k+1)/steps;
            const Ground ground = groundAt (placeAt (k + 0.5));
            if (isLand ((from + to) / 2))
                continue;
            (ground == NOTHING ? result.outside
                : ground == NOT_HERE ? result.missing : result.known) += to - from;
            if (ground != SHOAL)
                continue;
            if (result.shoals.empty () || from - result.shoals.back ().to > SAME_SHOAL)
                result.shoals.push_back ({from, to, placeAt (k), placeAt (k+1)});
            result.shoals.back ().to = to;
            result.shoals.back ().last = placeAt (k+1);
        }
    }
    tiles.endAsking ();
    result.loading = tiles.isLoading () && ! tiles.isOffline ();

    // In the harbours there is always little water.
    const double end = endsInHarbour ? route.miles - LandMap::harbourMiles : route.miles + 1;
    result.shoals.erase (std::remove_if (result.shoals.begin (), result.shoals.end (),
            [end] (const Stretch &s) {return s.to < LandMap::harbourMiles || s.from > end;}),
            result.shoals.end ());
    return result;
}
