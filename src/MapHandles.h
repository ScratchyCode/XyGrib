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


#ifndef MAPHANDLES_H
#define MAPHANDLES_H

#include <QPointF>

class Projection;

//---------------------------------------------------------------------------
// Things drawn over the map that the mouse can move. Terrain asks here before it
// drags the map or selects an area. Always in this order: grab(), dragTo() while the
// mouse moves, drop().
//---------------------------------------------------------------------------
class MapHandles
{
    public:
        virtual ~MapHandles () = default;
        virtual bool isHandle (const Projection *proj, const QPointF &mouse) const = 0;
        // False: nothing to move here.
        virtual bool grab (const Projection *proj, const QPointF &mouse) = 0;
        virtual void dragTo (const Projection *proj, const QPointF &mouse) = 0;
        // moved: false for a simple click.
        virtual void drop (bool moved) = 0;
};

#endif
