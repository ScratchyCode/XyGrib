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


#ifndef SHOALMAP_H
#define SHOALMAP_H

#include <QObject>
#include <QTimer>
#include <vector>

#include "LandMap.h"
#include "TileCache.h"

//---------------------------------------------------------------------------
// Where a route passes over a shoal: less than 5 metres of water, or a rock and an
// islet that the coastlines of LandMap do not have. From the grid of EMODnet, the
// same of the isobaths (see ShallowIsobaths): its cells of 115 m have the mean of
// the depths, and a rock can be missing. So a route without shoals is not a safe
// one, and it is always told where the depths are not known.
//
// The depths come from the network, a square of the web maps after the other, and
// then stay on the disk.
//---------------------------------------------------------------------------
class ShoalMap : public QObject
{
    Q_OBJECT

    public:
        struct Result
        {
            std::vector<LandMap::Stretch> shoals;
            double known = 0;               // miles looked at
            double missing = 0;             // miles whose depths are not here (yet)
            double outside = 0;             // miles where EMODnet has nothing
            bool   loading = false;         // the missing ones are coming
        };

        ShoalMap (QNetworkAccessManager *manager, const QString &cacheDirectory,
                  QObject *parent = nullptr);

        // With the depths that are here; the others are asked, see changed ().
        // land: nothing is told there, it is already a warning.
        // The end is a harbour too, or a place reached by dead reckoning.
        Result along (const SailRoute::Route &route, bool endsInHarbour,
                      const std::vector<LandMap::Stretch> &land);

    signals:
        void changed ();                    // along () tells something else

    private:
        TileCache tiles;
        TileCache::Source grounds;          // one pixel for each cell
        QTimer timerChanged;                // many squares, one signal
};

#endif
