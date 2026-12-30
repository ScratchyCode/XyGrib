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


#ifndef GEBCOGRID_H
#define GEBCOGRID_H

#include <QImage>
#include <QString>

//---------------------------------------------------------------------------
// The depths of the whole world from the grid of GEBCO, a value each 15" (463 m
// at most), as squares of the web maps ("tiles") of 512 pixels.
//
// Their web map gives the latest edition (in 2026, the GEBCO_2026 Grid; the
// next ones without changing the program), but only in its own bright colours.
// Each colour tells the elevation: the cells of the grid are asked one for each
// pixel, their elevations are read from the colours, and then drawn in relief
// with the colours of EMODnet, that is beside them on the map.
//---------------------------------------------------------------------------
namespace GebcoGrid {

const int TILE_SIZE = 512;
const int MIN_LEVEL = 6;            // one cell out of two
const int MAX_LEVEL = 8;            // after it, nothing more to see

// Often its server can't write the file of a picture with all the colours: every
// other time after a refusal it is asked with 256 colours, that need no file. They
// are enough for the open sea.
QString address (int level, int x, int y, int refusals = 0);

// From the answer to the address above. Null: not good, to be asked again.
QImage tile (const QImage &answer, int level, int x, int y);

// Metres, below the sea negative. Exact within about 1 % of the depth.
double elevation (QRgb colour);

}

#endif
