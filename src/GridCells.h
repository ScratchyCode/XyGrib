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


#ifndef GRIDCELLS_H
#define GRIDCELLS_H

#include <QString>
#include <QtMath>
#include <cmath>

//---------------------------------------------------------------------------
// The cells of a grid in degrees (aligned to 180° W and 90° N) under a square of
// the web maps ("tile"), that is in Mercator projection. Asked to a map server
// one for each pixel, they tell their own values: no stripes, no steps.
//---------------------------------------------------------------------------
struct GridCells
{
    static const int MARGIN = 3;    // a relief and a line need the neighbours

    double perDegree;               // cells of the grid
    int step;                       // one asked each "step" of them
    int column, row, width, height;

    // wholeLevel: the first level where all of them are asked
    GridCells (double perDegree, int wholeLevel, int level, int x, int y)
        : perDegree (perDegree), step (1 << qMax (0, wholeLevel - level))
    {
        const int count = 1 << level;
        const double nb = perDegree / step;
        column = int (std::floor (360.0*x/count * nb)) - MARGIN;
        width  = int (std::ceil (360.0*(x+1)/count * nb)) + MARGIN - column;
        row    = int (std::floor ((90 - latitudeOf (y, count)) * nb)) - MARGIN;
        height = int (std::ceil ((90 - latitudeOf (y+1, count)) * nb)) + MARGIN - row;
    }

    // y: 0 at the top of the web maps, count at the bottom
    static double latitudeOf (double y, int count)
    {
        return qRadiansToDegrees (std::atan (std::sinh (M_PI * (1 - 2*y/count))));
    }
    static double yOf (double lat, int count)
    {
        return (0.5 - std::asinh (std::tan (qDegreesToRadians (lat))) / (2*M_PI)) * count;
    }

    // Of the centre of a cell, in degrees from 180° W or from 90° N, and back
    double centre (double index) const      {return (index*step + 0.5) / perDegree;}
    double indexAt (double degrees) const   {return (degrees*perDegree - 0.5) / step;}

    // For a map server (WMS 1.3.0). The pixels are around the centres of the cells.
    QString request () const
    {
        double west = centre (column - 0.5) - 180;
        if (west < -180)
            west += 360;
        const double east = west + width * step / perDegree;
        const double north = 90 - centre (row - 0.5);
        const double south = north - height * step / perDegree;
        const auto degrees = [] (double v) {return QString::number (v, 'f', 8);};
        return "&crs=EPSG:4326&width=" + QString::number (width)
                + "&height=" + QString::number (height)
                + "&bbox=" + degrees (south) + "," + degrees (west) + ","
                + degrees (north) + "," + degrees (east);
    }
};

#endif
