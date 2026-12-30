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

#ifndef GRIDWINDOW_H
#define GRIDWINDOW_H

#include <algorithm>
#include <cmath>

//---------------------------------------------------------------------------
// The rows and the columns of a regular grid that an area needs: those inside
// it and the next one on each side, so that every point of the area, its
// borders too, lies between known values.
//---------------------------------------------------------------------------
struct GeoArea
{
    double west, south, east, north;    // degrees; west < east, south < north
};

struct GridSpan
{
    int first = 0;
    int count = 0;                      // 0: the area is outside the grid
};

// n points from start, step (> 0) apart, on [from, to]. At least two, or
// there would be no grid any more.
inline GridSpan pointsCovering (double start, double step, int n,
                                double from, double to)
{
    // A point on the border counts as such whatever its last decimals.
    const double tolerance = 0.01;
    const double a = (from - start) / step - tolerance;
    const double b = (to - start) / step + tolerance;
    GridSpan span;
    if (n < 2 || b < 0 || a > n-1)
        return span;
    int first = int (std::max (0.0, std::floor (a)));
    int last  = int (std::min (n-1.0, std::ceil (b)));
    first = std::min (first, n-2);
    last  = std::max (last, first+1);
    span.first = first;
    span.count = last - first + 1;
    return span;
}

// The same for longitudes, which can be written in more than one way. When
// the grid goes around the world the columns wanted can go on from the last
// one to the first: first + count is then more than n.
inline GridSpan columnsCovering (double start, double step, int n, bool around,
                                 double west, double east)
{
    if (around) {
        const double first = std::floor ((west - start) / step - 0.01);
        const double last  = std::ceil ((east - start) / step + 0.01);
        GridSpan span;
        if (last - first + 1 >= n) {
            span.count = n;
            return span;
        }
        span.first = int (first - n * std::floor (first / n));
        span.count = std::max (2, int (last - first) + 1);
        return span;
    }
    GridSpan all;
    for (int turn = -3; turn <= 3; turn++) {
        const GridSpan span = pointsCovering (start, step, n,
                                              west + 360*turn, east + 360*turn);
        if (span.count == 0)
            continue;
        if (all.count == 0) {
            all = span;
            continue;
        }
        const int last = std::max (all.first + all.count, span.first + span.count);
        all.first = std::min (all.first, span.first);
        all.count = last - all.first;
    }
    return all;
}

//---------------------------------------------------------------------------
// The points of the grid of a model, from its south-west corner.
//---------------------------------------------------------------------------
struct RegularGrid
{
    double west, south;
    double stepX, stepY;
    int    columns, rows;

    long long points () const
    { return static_cast<long long> (columns) * rows; }

    long long pointsIn (const GeoArea& area) const
    {
        const bool around = columns * stepX > 360 - stepX/2;
        const GridSpan x = columnsCovering (west, stepX, columns, around,
                                            area.west, area.east);
        const GridSpan y = pointsCovering (south, stepY, rows,
                                           area.south, area.north);
        return static_cast<long long> (x.count) * y.count;
    }
};

#endif
