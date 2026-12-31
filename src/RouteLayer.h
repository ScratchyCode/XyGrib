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


#ifndef ROUTELAYER_H
#define ROUTELAYER_H

#include <QPainter>
#include <QPoint>
#include <QString>
#include <functional>
#include <optional>
#include <vector>

#include "LandMap.h"
#include "SailRoute.h"

class Projection;

//---------------------------------------------------------------------------
// Draws a route over the map, and finds its point under the mouse. It has
// nothing to do with the layers of the map: it is drawn on the finished image,
// so a change of the route costs nothing.
//---------------------------------------------------------------------------
class RouteLayer
{
    public:
        // A place marked on the line, with its label
        struct Mark
        {
            SailRoute::Point point;
            QString label;
        };
        // What moves the boat: each one has its colour on the line, the same
        // one in the results of the panel.
        enum Section { SAILING, TACKING, WIND_AHEAD_OR_BEHIND, ENGINE, WITHOUT_WIND };
        static const int SECTIONS = WITHOUT_WIND + 1;
        static Section sectionOf (const SailRoute::Point &point);
        static QColor  colorOf (Section section);

        // Fractions of a pixel, unlike Projection::map2screen: the lines are smooth.
        static QPointF screenPoint (const Projection *proj, const SailRoute::Position &p,
                                    double turn);
        // The map can show the same place more than once, one turn of the Earth away.
        static void forEachTurn (const Projection *proj, double west, double east,
                                 const std::function<void (double turn)> &f);

        // comparison: dashed line, can be empty. marks: the departure first.
        // land: the stretches on land, yellow and black. Without shoals.
        void setRoute (const SailRoute::Route &route,
                       const SailRoute::Route &comparison,
                       const std::vector<Mark> &marks,
                       const std::vector<LandMap::Stretch> &land = {});
        // The stretches over the shoals (see ShoalMap), that are known later:
        // the colour of the isobath of 5 metres.
        void setShoals (const std::vector<LandMap::Stretch> &newShoals) {shoals = newShoals;}
        // Where the weather is beyond them the line has a red band, and the worst wind
        // and waves are written.
        void setLimits (const SailRoute::Limits &newLimits) {limits = newLimits;}
        static QColor colorBeyondLimits ();
        void clear ();
        bool isEmpty () const {return route.empty ();}

        // date: the boat is drawn where it will be at that time.
        void draw (QPainter &pnt, const Projection *proj, double date) const;

        // The point of the route nearest to the mouse if this one is on the
        // line, or nullptr. mark: its label, when it has one.
        const SailRoute::Point *pointNear (const Projection *proj, const QPointF &mouse,
                                           QString *mark = nullptr) const;
        // What the mouse can move: a place where the boat must pass (Plan::via), or
        // the line, that gets a new one. Not the departure and the end.
        struct Grip
        {
            size_t index = 0;           // in Plan::via: where it is, or would be
            bool   isNew = false;
            SailRoute::Position position;
        };
        std::optional<Grip> gripNear (const Projection *proj, const QPointF &mouse) const;

        // The point shown with a ring. True: changed.
        bool highlight (const SailRoute::Point *point);

    private:
        SailRoute::Route route;
        SailRoute::Route comparison;
        std::vector<Mark> marks;
        std::vector<LandMap::Stretch> land;
        std::vector<LandMap::Stretch> shoals;
        SailRoute::Limits limits;
        const SailRoute::Point *highlighted = nullptr;      // one of the above

        void drawLines (QPainter &pnt, const Projection *proj, double turn) const;
        struct Triangle {QPointF place; bool isLand{};};
        std::vector<Triangle> drawDangers (QPainter &pnt, const Projection *proj,
                                           double turn) const;
        void drawTriangles (QPainter &pnt, const std::vector<Triangle> &triangles) const;
        void drawBeyondLimits (QPainter &pnt, const Projection *proj, double turn) const;
        void drawMarks (QPainter &pnt, const Projection *proj, double turn) const;
        void drawBoat  (QPainter &pnt, const Projection *proj, double turn,
                        double date) const;
};

#endif
