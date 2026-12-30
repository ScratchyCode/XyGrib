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

#ifndef LANDMAP_H
#define LANDMAP_H

#include <QString>
#include <array>
#include <vector>

#include "SailRoute.h"

//---------------------------------------------------------------------------
// Where a route crosses the land, from the coastlines of the map. They are
// about 1 km precise (200 m with the detailed maps) and have no small islands,
// rocks or shoals: a route without stretches on land is not a safe one.
//
// A place is on land when an odd number of coastlines goes around it: islands
// are 1, their lakes 2, the islands in a lake 3. The parity changes at every
// coastline crossed. So only the pieces of coast near the route are looked at.
//---------------------------------------------------------------------------
class LandMap
{
    public:
        struct Stretch
        {
            double from = 0, to = 0;            // miles from the departure
            SailRoute::Position first, last;
            double miles () const {return to - from;}
        };
        // Near the departure and the destination: a harbour can be on the land
        // of a coastline that is not precise.
        static constexpr double harbourMiles = 1;

        // The coastlines of a file gshhs_*.rim. False: not readable.
        bool load (const QString &file);
        // The most detailed file installed that is not huge
        static QString bestFile ();
        bool isEmpty () const {return pieces.empty ();}

        bool isLand (const SailRoute::Position &p) const;
        // The end is a harbour too, or a place reached by dead reckoning
        std::vector<Stretch> along (const SailRoute::Route &route,
                                    bool endsInHarbour) const;

    private:
        struct Piece {qint32 lon0, lat0, lon1, lat1;};      // 1e-6 degrees
        std::vector<Piece>   pieces;
        // Pieces of each cell of 1° x 1°: cells [starts [i]] .. [starts [i+1]]
        std::vector<quint32> starts;
        std::vector<quint32> cells;

        void collect (double west, double east, double south, double north,
                      std::vector<quint32> &found) const;
};

#endif
