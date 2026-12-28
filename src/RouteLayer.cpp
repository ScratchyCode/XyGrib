/**********************************************************************
XyGrib: meteorological GRIB file viewer
Copyright (C) 2008-2012 - Jacques Zaninetti - http://www.zygrib.org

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


#include "RouteLayer.h"

#include <QFontMetricsF>
#include <QLineF>
#include <QPainterPath>
#include <algorithm>
#include <cmath>
#include <functional>

#include "Font.h"
#include "Projection.h"

using SailRoute::Point;

namespace {

const double MOUSE_DISTANCE = 9;            // pixels

const QColor COLOR_LINE        (200, 0, 130);
const QColor COLOR_INEFFICIENT (255, 120, 0);
const QColor COLOR_ENGINE      (10, 30, 170);
const QColor COLOR_NO_WIND     (110, 110, 110);
const QColor COLOR_COMPARISON  (0, 50, 90);

//---------------------------------------------------------------------------
// Fractions of a pixel, unlike Projection::map2screen: the lines are smooth.
//---------------------------------------------------------------------------
QPointF screenPoint (const Projection *proj, const SailRoute::Position &p, double turn)
{
    double u = 0, v = 0, sx = 1, sy = 1;
    proj->projUnits (p.lon + turn, p.lat, &u, &v);
    proj->screenScales (&sx, &sy);
    return QPointF (proj->getW ()/2 + sx*(u - proj->getCX ()),
                    proj->getH ()/2 - sy*(v - proj->getCY ()));
}

//---------------------------------------------------------------------------
// The map can show the same place more than once, one turn of the Earth away.
//---------------------------------------------------------------------------
void forEachTurn (const Projection *proj, const SailRoute::Route &route,
                  const std::function<void (double turn)> &f)
{
    if (route.empty ())
        return;
    double west = route.track.front ().position.lon, east = west;
    for (const Point &p : route.track) {
        west = std::min (west, p.position.lon);
        east = std::max (east, p.position.lon);
    }
    for (double turn = -720; turn <= 720; turn += 360)
        if (east + turn >= proj->getXmin () - 1 && west + turn <= proj->getXmax () + 1)
            f (turn);
}

//---------------------------------------------------------------------------
enum Section { NORMAL, INEFFICIENT, ENGINE, WITHOUT_WIND };

Section sectionOf (const Point &p, bool fileHasWind)
{
    if (! p.wind.known)
        return fileHasWind ? WITHOUT_WIND : NORMAL;
    if (p.engine)
        return ENGINE;
    return p.sail == SailRoute::SAIL_NO_GO || p.sail == SailRoute::SAIL_DEAD_RUN
                ? INEFFICIENT : NORMAL;
}

//---------------------------------------------------------------------------
double distanceToSegment (const QPointF &p, const QPointF &a, const QPointF &b)
{
    const QPointF ab = b - a;
    const double length2 = QPointF::dotProduct (ab, ab);
    const double k = length2 > 0
            ? std::clamp (QPointF::dotProduct (p - a, ab) / length2, 0.0, 1.0) : 0;
    const QPointF d = p - (a + k*ab);
    return std::hypot (d.x (), d.y ());
}

} // namespace

//---------------------------------------------------------------------------
void RouteLayer::setRoute (const SailRoute::Route &newRoute,
                           const SailRoute::Route &newComparison,
                           const std::vector<Mark> &newMarks)
{
    highlighted = nullptr;
    route = newRoute;
    comparison = newComparison;
    marks = newMarks;
}
void RouteLayer::clear ()
{
    setRoute (SailRoute::Route (), SailRoute::Route (), {});
}

//---------------------------------------------------------------------------
void RouteLayer::draw (QPainter &pnt, const Projection *proj, double date) const
{
    if (isEmpty ())
        return;
    pnt.save ();
    pnt.setRenderHint (QPainter::Antialiasing, true);
    forEachTurn (proj, comparison, [&] (double turn) {
        QPolygonF line;
        for (const Point &p : comparison.track)
            line << screenPoint (proj, p.position, turn);
        pnt.setPen (QPen (QColor (255, 255, 255, 170), 4));
        pnt.drawPolyline (line);
        QPen pen (COLOR_COMPARISON, 1.8);
        pen.setDashPattern ({5, 4});
        pen.setCapStyle (Qt::FlatCap);
        pnt.setPen (pen);
        pnt.drawPolyline (line);
    });
    forEachTurn (proj, route, [&] (double turn) {
        drawLines (pnt, proj, turn);
        drawBoat (pnt, proj, turn, date);
        drawMarks (pnt, proj, turn);
    });
    pnt.restore ();
}

//---------------------------------------------------------------------------
void RouteLayer::drawLines (QPainter &pnt, const Projection *proj, double turn) const
{
    // The whole line on a light border, that makes it visible on any colour
    QPolygonF line;
    for (const Point &p : route.track)
        line << screenPoint (proj, p.position, turn);
    pnt.setBrush (Qt::NoBrush);
    pnt.setPen (QPen (QColor (255, 255, 255, 210), 5.5, Qt::SolidLine,
                      Qt::RoundCap, Qt::RoundJoin));
    pnt.drawPolyline (line);

    // Each section with its colour
    const bool fileHasWind = std::any_of (route.track.begin (), route.track.end (),
                                          [] (const Point &p) {return p.wind.known;});
    for (int i = 0; i + 1 < line.size (); ) {
        const Section section = sectionOf (route.track [i], fileHasWind);
        QPolygonF part;
        part << line [i];
        while (i + 1 < line.size () && sectionOf (route.track [i], fileHasWind) == section)
            part << line [++i];
        QPen pen (section == NORMAL ? COLOR_LINE
                    : section == INEFFICIENT ? COLOR_INEFFICIENT
                    : section == ENGINE ? COLOR_ENGINE : COLOR_NO_WIND, 2.8);
        pen.setJoinStyle (Qt::RoundJoin);
        pen.setCapStyle (Qt::FlatCap);
        if (section == WITHOUT_WIND)
            pen.setDashPattern ({2, 1.5});
        pnt.setPen (pen);
        pnt.drawPolyline (part);
    }

    // The points, when there is room for them
    const QPointF first = screenPoint (proj, route.points.front ().position, turn);
    const QPointF last  = screenPoint (proj, route.points.back ().position, turn);
    if (QLineF (first, last).length () > 12.0 * route.points.size ()) {
        pnt.setPen (Qt::NoPen);
        pnt.setBrush (QColor (60, 0, 40));
        for (const Point &p : route.points)
            pnt.drawEllipse (screenPoint (proj, p.position, turn), 2.2, 2.2);
    }
}

//---------------------------------------------------------------------------
// The boat at the time of the map: the route can be followed with the weather.
//---------------------------------------------------------------------------
void RouteLayer::drawBoat (QPainter &pnt, const Projection *proj, double turn,
                           double date) const
{
    const auto &track = route.track;
    const auto next = std::lower_bound (track.begin (), track.end (), date,
                        [] (const Point &p, double t) {return p.time < t;});
    if (next == track.end () || (next == track.begin () && next->time > date))
        return;
    QPointF place = screenPoint (proj, next->position, turn);
    if (next != track.begin ()) {
        const Point &previous = *(next - 1);
        const double k = (date - previous.time) / (next->time - previous.time);
        const QPointF p = screenPoint (proj, previous.position, turn);
        place = p + k*(place - p);
    }
    QPainterPath boat;
    boat.moveTo (0, -11);
    boat.cubicTo (6, -4, 6, 4, 4, 9);
    boat.lineTo (-4, 9);
    boat.cubicTo (-6, 4, -6, -4, 0, -11);
    pnt.save ();
    pnt.translate (place);
    pnt.rotate (next->heading);
    pnt.setPen (QPen (Qt::black, 1.4));
    pnt.setBrush (QColor (255, 230, 60));
    pnt.drawPath (boat);
    pnt.restore ();
}

//---------------------------------------------------------------------------
void RouteLayer::drawMarks (QPainter &pnt, const Projection *proj, double turn) const
{
    const QFont font = Font::getFont (FONT_MapInfo_Small);
    const QFontMetricsF metrics (font);
    const QRectF screen (0, 0, proj->getW (), proj->getH ());
    pnt.setFont (font);

    std::vector<QPointF> places;
    std::vector<QRectF> used;
    for (const Mark &mark : marks) {
        places.push_back (screenPoint (proj, mark.point.position, turn));
        used.push_back (QRectF (places.back () - QPointF (5, 5), QSizeF (10, 10)));
    }
    for (size_t i = 0; i < marks.size (); i++) {
        if (! screen.contains (places [i]))
            continue;
        const bool isDeparture = i == 0, isEnd = i + 1 == marks.size ();
        pnt.setPen (QPen (isDeparture ? QColor (0, 110, 40) : COLOR_LINE, 2.4));
        pnt.setBrush (Qt::white);
        if (isEnd && ! isDeparture)
            pnt.drawRect (QRectF (places [i] - QPointF (5, 5), QSizeF (10, 10)));
        else
            pnt.drawEllipse (places [i], 5.5, 5.5);
    }
    // A label where there is room for it. The first ones and the last one are
    // the most important; those that do not fit appear when zooming in.
    std::vector<size_t> order;
    if (! marks.empty ())
        order.push_back (marks.size () - 1);
    for (size_t i = 0; i + 1 < marks.size (); i++)
        order.push_back (i);
    for (size_t i : order) {
        if (marks [i].label.isEmpty () || ! screen.contains (places [i]))
            continue;
        const QSizeF size (metrics.horizontalAdvance (marks [i].label) + 8,
                           metrics.height () + 2);
        const QPointF p = places [i];
        const double w = size.width (), h = size.height ();
        for (const QPointF &corner : { p + QPointF (10, -h/2), p + QPointF (-10-w, -h/2),
                                       p + QPointF (-w/2, -10-h), p + QPointF (-w/2, 10),
                                       p + QPointF (8, -8-h), p + QPointF (8, 8),
                                       p + QPointF (-8-w, -8-h), p + QPointF (-8-w, 8) }) {
            const QRectF box (corner, size);
            const bool free = screen.contains (box)
                    && std::none_of (used.begin (), used.end (),
                            [&box] (const QRectF &r) {return r.intersects (box);});
            if (! free)
                continue;
            used.push_back (box);
            pnt.setPen (Qt::NoPen);
            pnt.setBrush (QColor (255, 255, 255, 225));
            pnt.drawRoundedRect (box, 3, 3);
            pnt.setPen (Qt::black);
            pnt.drawText (box, Qt::AlignCenter, marks [i].label);
            break;
        }
    }

    if (highlighted) {
        pnt.setPen (QPen (Qt::black, 1.2));
        pnt.setBrush (QColor (255, 255, 0));
        pnt.drawEllipse (screenPoint (proj, highlighted->position, turn), 5, 5);
    }
}

//---------------------------------------------------------------------------
const Point *RouteLayer::pointNear (const Projection *proj, const QPointF &mouse,
                                    QString *mark) const
{
    const Point *nearest = nullptr;
    if (mark)
        mark->clear ();
    forEachTurn (proj, route, [&] (double turn) {
        double lineDistance = MOUSE_DISTANCE;
        bool onTheLine = false;
        QPointF previous;
        for (size_t i = 0; i < route.track.size () && ! onTheLine; i++) {
            const QPointF p = screenPoint (proj, route.track [i].position, turn);
            if (i > 0)
                onTheLine = distanceToSegment (mouse, previous, p) <= lineDistance;
            previous = p;
        }
        if (! onTheLine || nearest)
            return;
        double best = 0;
        const auto consider = [&] (const Point &point, double advantage) {
            const double d = QLineF (mouse, screenPoint (proj, point.position, turn)).length ()
                             - advantage;
            if (nearest && d >= best)
                return false;
            best = d;
            nearest = &point;
            return true;
        };
        for (const Point &point : route.points)
            consider (point, 0);
        // (a waypoint is easier to point at than the points around it)
        for (const Mark &m : marks)
            if (consider (m.point, 4) && mark)
                *mark = m.label;
    });
    return nearest;
}

//---------------------------------------------------------------------------
bool RouteLayer::highlight (const Point *point)
{
    if (point == highlighted)
        return false;
    highlighted = point;
    return true;
}
