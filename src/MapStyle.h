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

#ifndef MAPSTYLE_H
#define MAPSTYLE_H

#include <QColor>

// Default look of the map: the values used until the user picks others in the
// graphics dialog. The map, that dialog and the colour scale all read them
// from here, so they cannot drift apart.
//
// A dark, neutral base: the weather colours are the only saturated thing on
// the map, and thin outlines keep the coast readable under them.
namespace MapStyle
{
    inline QColor background ()  {return QColor (18, 28, 38);}
    inline QColor sea ()         {return QColor (31, 58, 77);}
    inline QColor land ()        {return QColor (217, 214, 204);}

    inline QColor seaBordersColor ()   {return QColor (48, 48, 48);}
    inline QColor boundariesColor ()   {return QColor (85, 85, 85);}
    inline QColor riversColor ()       {return QColor (70, 110, 160);}
    inline QColor isobarsColor ()      {return QColor (60, 60, 60);}
    inline QColor isotherms0Color ()   {return QColor (200, 120, 100);}
    inline QColor isothermsColor ()    {return QColor (40, 40, 150);}
    inline QColor thetaEColor ()       {return QColor (40, 140, 40);}
    inline QColor geopotentialsColor () {return QColor (0, 140, 0);}

    constexpr double seaBordersWidth    = 0.8;
    constexpr double boundariesWidth    = 0.6;
    constexpr double riversWidth        = 0.6;
    constexpr double isobarsWidth       = 1.0;
    constexpr double isotherms0Width    = 1.2;
    constexpr double isothermsWidth     = 1.2;
    constexpr double thetaEWidth        = 1.2;
    constexpr double geopotentialsWidth = 1.2;

    constexpr int    isobarsStep        = 4;       // hPa
    constexpr bool   isobarsLabels      = true;
}

#endif
