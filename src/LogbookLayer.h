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


#ifndef LOGBOOKLAYER_H
#define LOGBOOKLAYER_H

#include <QPainter>
#include <QString>
#include <optional>
#include <vector>

#include "SailRoute.h"

class Projection;

//---------------------------------------------------------------------------
// The fixes of a passage on the finished map, like RouteLayer: circles with their
// time. For the one chosen, the place by dead reckoning (a square) and, from there
// to the fix, the arrow of the drift.
//---------------------------------------------------------------------------
class LogbookLayer
{
    public:
        struct Mark
        {
            SailRoute::Position position;
            QString label;
        };
        void setFixes (const std::vector<Mark> &newMarks, size_t newChosen,
                       const std::optional<SailRoute::Position> &newEstimated);
        void clear () {marks.clear (); estimated.reset ();}
        bool isEmpty () const {return marks.empty ();}

        void draw (QPainter &pnt, const Projection *proj) const;

        static QColor trackColor () {return QColor (0, 95, 215);}
        static QColor driftColor () {return QColor (225, 0, 110);}

    private:
        std::vector<Mark> marks;            // longitudes without jumps
        size_t chosen = 0;
        std::optional<SailRoute::Position> estimated;
};

#endif
