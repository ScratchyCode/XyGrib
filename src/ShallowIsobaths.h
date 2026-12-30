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


#ifndef SHALLOWISOBATHS_H
#define SHALLOWISOBATHS_H

#include <QImage>

#include "GridCells.h"
#include "TileCache.h"

//---------------------------------------------------------------------------
// The isobaths of 5, 10, 20 and 30 metres, as squares of the web maps ("tiles")
// of 512 pixels. Those ready made by EMODnet begin at 50 metres: these are drawn
// here, from the depths of its grid (a value each 1/16', about 115 m, from the
// lowest astronomical tide).
//
// That of 5 metres has the colour of the shoals on the route (see ShoalMap). A
// value is the mean of a cell: a rock can be missing, but not a cell that is
// shallow, even alone.
//---------------------------------------------------------------------------
namespace ShallowIsobaths {

const int TILE_SIZE = 512;
const int MIN_LEVEL = 8;            // before, they are one on the other
const int MAX_LEVEL = 12;
const int WHOLE_LEVEL = 9;          // from here all the cells of the grid
const int DANGER = 5;               // m
const QRgb DANGER_COLOR = qRgb (205, 0, 120);

GridCells cellsOf (int level, int x, int y);

// The answers of the server, one pixel for each cell; adapted by tile ().
TileCache::Source source ();
QString address (int level, int x, int y, int refusals = 0);

// The depth told by a pixel of an answer, negative: 0 on the land, NaN where
// EMODnet has nothing, never below -51.
float depthOf (QRgb pixel);

// From the answer to the address above. Null: not good, to be asked again.
QImage tile (const QImage &answer, int level, int x, int y);

}

#endif
