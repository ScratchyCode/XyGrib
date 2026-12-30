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


#include "RouteLayer.h"

#include <QFontMetricsF>
#include <QLineF>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

#include "Font.h"
#include "Projection.h"
#include "ShallowIsobaths.h"

using SailRoute::Point;

namespace {

const double MOUSE_DISTANCE = 9;            // pixels
const double GRIP_DISTANCE  = 11;

const QColor COLOR_MARK       (40, 40, 55);
const QColor COLOR_COMPARISON (0, 50, 90);
const QColor COLOR_LAND       (255, 215, 0);
const QColor COLOR_SHOAL      (ShallowIsobaths::DANGER_COLOR);

//---------------------------------------------------------------------------
double distanceToSegment (const QPointF &p, const QPointF &a, const QPointF &b,
                          double *place = nullptr)      // 0: a, 1: b
{
    const QPointF ab = b - a;
    const double length2 = QPointF::dotProduct (ab, ab);
    const double k = length2 > 0
            ? std::clamp (QPointF::dotProduct (p - a, ab) / length2, 0.0, 1.0) : 0;
    if (place)
        *place = k;
    const QPointF d = p - (a + k*ab);
    return std::hypot (d.x (), d.y ());
}

//---------------------------------------------------------------------------
// The same line on the screen with only the points it needs (Douglas-Peucker). A
// route has one every hour, and most of the time to draw a thick line goes in its
// joints: they took a third of the time to move the map.
//---------------------------------------------------------------------------
QPolygonF simplified (const QPolygonF &line)
{
    const double TOLERANCE = 0.15;          // pixels
    if (line.size () < 3)
        return line;
    std::vector<bool> needed (line.size (), false);
    needed.front () = needed.back () = true;
    std::vector<std::pair<int, int>> parts { {0, int (line.size ()) - 1} };
    while (! parts.empty ()) {
        const auto [first, last] = parts.back ();
        parts.pop_back ();
        double farthest = TOLERANCE;
        int place = -1;
        for (int i = first + 1; i < last; i++) {
            const double d = distanceToSegment (line [i], line [first], line [last]);
            if (d > farthest) {
                farthest = d;
                place = i;
            }
        }
        if (place < 0)
            continue;
        needed [place] = true;
        parts.push_back ({first, place});
        parts.push_back ({place, last});
    }
    QPolygonF result;
    for (int i = 0; i < line.size (); i++)
        if (needed [i])
            result << line [i];
    return result;
}

//---------------------------------------------------------------------------
bool crosses (const QPolygonF &line, const QRectF &box)
{
    for (int i = 0; i + 1 < line.size (); i++) {
        // The part of the segment that is inside: from first to last
        const QPointF a = line [i], d = line [i+1] - a;
        double first = 0, last = 1;
        const auto cut = [&] (double start, double step, double low, double high) {
            if (step == 0) {
                if (start < low || start > high)
                    last = -1;
                return;
            }
            const double k0 = (low - start) / step, k1 = (high - start) / step;
            first = std::max (first, std::min (k0, k1));
            last  = std::min (last,  std::max (k0, k1));
        };
        cut (a.x (), d.x (), box.left (), box.right ());
        cut (a.y (), d.y (), box.top (), box.bottom ());
        if (first <= last)
            return true;
    }
    return false;
}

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
    RouteLayer::forEachTurn (proj, west, east, f);
}

} // namespace

//---------------------------------------------------------------------------
QPointF RouteLayer::screenPoint (const Projection *proj, const SailRoute::Position &p,
                                 double turn)
{
    double u = 0, v = 0, sx = 1, sy = 1;
    proj->projUnits (p.lon + turn, p.lat, &u, &v);
    proj->screenScales (&sx, &sy);
    return QPointF (proj->getW ()/2 + sx*(u - proj->getCX ()),
                    proj->getH ()/2 - sy*(v - proj->getCY ()));
}
void RouteLayer::forEachTurn (const Projection *proj, double west, double east,
                              const std::function<void (double turn)> &f)
{
    for (double turn = -720; turn <= 720; turn += 360)
        if (east + turn >= proj->getXmin () - 1 && west + turn <= proj->getXmax () + 1)
            f (turn);
}

//---------------------------------------------------------------------------
RouteLayer::Section RouteLayer::sectionOf (const Point &p)
{
    if (! p.wind.known)
        return WITHOUT_WIND;
    if (p.engine)
        return ENGINE;
    if (p.sail == SailRoute::SAIL_NO_GO || p.sail == SailRoute::SAIL_DEAD_RUN)
        return WIND_AHEAD_OR_BEHIND;
    // The boat could go straight, but tacking or gybing it gains more: the speed
    // is that one, and the line is not the one sailed.
    return p.zigzag ? TACKING : SAILING;
}
// Different in lightness too, for those who do not tell red from green.
QColor RouteLayer::colorOf (Section section)
{
    switch (section) {
        case SAILING:              return QColor (0, 175, 65);
        case TACKING:              return QColor (255, 140, 0);
        case WIND_AHEAD_OR_BEHIND: return QColor (205, 0, 0);
        case ENGINE:               return QColor (140, 40, 225);
        default:                   return QColor (110, 110, 110);
    }
}

//---------------------------------------------------------------------------
void RouteLayer::setRoute (const SailRoute::Route &newRoute,
                           const SailRoute::Route &newComparison,
                           const std::vector<Mark> &newMarks,
                           const std::vector<LandMap::Stretch> &newLand)
{
    highlighted = nullptr;
    route = newRoute;
    comparison = newComparison;
    marks = newMarks;
    land = newLand;
    shoals.clear ();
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
    ::forEachTurn (proj, comparison, [&] (double turn) {
        QPolygonF line;
        for (const Point &p : comparison.track)
            line << screenPoint (proj, p.position, turn);
        line = simplified (line);
        pnt.setPen (QPen (QColor (255, 255, 255, 170), 4));
        pnt.drawPolyline (line);
        QPen pen (COLOR_COMPARISON, 1.8);
        pen.setDashPattern ({5, 4});
        pen.setCapStyle (Qt::FlatCap);
        pnt.setPen (pen);
        pnt.drawPolyline (line);
    });
    ::forEachTurn (proj, route, [&] (double turn) {
        drawBeyondLimits (pnt, proj, turn);
        drawLines (pnt, proj, turn);
        const std::vector<Triangle> triangles = drawDangers (pnt, proj, turn);
        drawBoat (pnt, proj, turn, date);
        drawMarks (pnt, proj, turn);
        drawTriangles (pnt, triangles);         // nothing hides them
    });
    pnt.restore ();
}

//---------------------------------------------------------------------------
void RouteLayer::drawLines (QPainter &pnt, const Projection *proj, double turn) const
{
    // The whole line on a light border and a dark one: the wind has the same
    // colours as the sections, and they must not be lost on it.
    QPolygonF line;
    for (const Point &p : route.track)
        line << screenPoint (proj, p.position, turn);
    const QPolygonF wholeLine = simplified (line);
    pnt.setBrush (Qt::NoBrush);
    for (const QPen &border : { QPen (QColor (20, 20, 30), 8.4), QPen (Qt::white, 6.8) }) {
        QPen pen (border);
        pen.setCapStyle (Qt::RoundCap);
        pen.setJoinStyle (Qt::RoundJoin);
        pnt.setPen (pen);
        pnt.drawPolyline (wholeLine);
    }

    // Each section with its colour
    for (int i = 0; i + 1 < line.size (); ) {
        const Section section = sectionOf (route.track [i]);
        QPolygonF part;
        part << line [i];
        while (i + 1 < line.size () && sectionOf (route.track [i]) == section)
            part << line [++i];
        QPen pen (colorOf (section), 4.4);
        pen.setJoinStyle (Qt::RoundJoin);
        pen.setCapStyle (Qt::FlatCap);
        if (section == WITHOUT_WIND)
            pen.setDashPattern ({2, 1.5});
        pnt.setPen (pen);
        pnt.drawPolyline (simplified (part));
    }

    // The points, when there is room for them
    const QPointF first = screenPoint (proj, route.points.front ().position, turn);
    const QPointF last  = screenPoint (proj, route.points.back ().position, turn);
    if (QLineF (first, last).length () > 18.0 * route.points.size ()) {
        pnt.setPen (Qt::NoPen);
        pnt.setBrush (QColor (20, 20, 30));
        for (const Point &p : route.points)
            pnt.drawEllipse (screenPoint (proj, p.position, turn), 1.8, 1.8);
    }
}

//---------------------------------------------------------------------------
// A band under the line, that keeps its colours.
//---------------------------------------------------------------------------
QColor RouteLayer::colorBeyondLimits ()
{
    return QColor (230, 0, 50);
}
void RouteLayer::drawBeyondLimits (QPainter &pnt, const Projection *proj, double turn) const
{
    pnt.setBrush (Qt::NoBrush);
    for (size_t i = 0; i + 1 < route.track.size (); ) {
        if (! limits.exceededBy (route.track [i])) {
            i ++;
            continue;
        }
        QPolygonF part;
        part << screenPoint (proj, route.track [i].position, turn);
        while (i + 1 < route.track.size () && limits.exceededBy (route.track [i]))
            part << screenPoint (proj, route.track [++i].position, turn);
        part = simplified (part);
        for (const auto &[color, width] : { std::pair (QColor (20, 20, 30), 22.0),
                                            std::pair (colorBeyondLimits (), 19.0) }) {
            QPen pen (color, width);
            pen.setCapStyle (Qt::RoundCap);
            pen.setJoinStyle (Qt::RoundJoin);
            pnt.setPen (pen);
            pnt.drawPolyline (part);
        }
    }
}

//---------------------------------------------------------------------------
// Where the route is on land, or over a shoal. A stretch can be shorter than a
// pixel: a triangle shows it at any scale. Those of the land are over the others.
//---------------------------------------------------------------------------
std::vector<RouteLayer::Triangle> RouteLayer::drawDangers (QPainter &pnt,
                                        const Projection *proj, double turn) const
{
    std::vector<Triangle> triangles;
    const auto drawStretch = [&] (const LandMap::Stretch &stretch, bool isLand) {
        QPolygonF line;
        line << screenPoint (proj, stretch.first, turn);
        for (const Point &p : route.track)
            if (p.miles > stretch.from && p.miles < stretch.to)
                line << screenPoint (proj, p.position, turn);
        line << screenPoint (proj, stretch.last, turn);
        QPen pen (Qt::black, 8.4);
        pen.setCapStyle (Qt::FlatCap);
        pnt.setPen (pen);
        pnt.drawPolyline (line);
        pen = QPen (isLand ? COLOR_LAND : COLOR_SHOAL, 6);
        pen.setCapStyle (Qt::FlatCap);
        pen.setDashPattern ({1.4, 1.2});
        pnt.setPen (pen);
        pnt.drawPolyline (line);

        const QPointF middle = line [line.size () / 2];
        if (std::none_of (triangles.begin (), triangles.end (), [&] (const Triangle &t) {
                return QLineF (t.place, middle).length () < 20;}))
            triangles.push_back ({middle, isLand});
    };
    for (const LandMap::Stretch &stretch : land)
        drawStretch (stretch, true);
    for (const LandMap::Stretch &stretch : shoals)
        drawStretch (stretch, false);
    return triangles;
}

//---------------------------------------------------------------------------
void RouteLayer::drawTriangles (QPainter &pnt, const std::vector<Triangle> &triangles) const
{
    for (const auto &[p, isLand] : triangles) {
        const QPolygonF triangle { p + QPointF (0, -11), p + QPointF (11, 8), p + QPointF (-11, 8) };
        QPen pen (Qt::black, 1.8);
        pen.setJoinStyle (Qt::RoundJoin);
        pnt.setPen (pen);
        pnt.setBrush (isLand ? COLOR_LAND : COLOR_SHOAL);
        pnt.drawPolygon (triangle);
        pnt.setPen (QPen (isLand ? Qt::black : Qt::white, 2.4, Qt::SolidLine, Qt::RoundCap));
        pnt.drawLine (p + QPointF (0, -3.5), p + QPointF (0, 1.5));
        pnt.drawPoint (p + QPointF (0, 5.2));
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
        pnt.setPen (QPen (COLOR_MARK, 2.4));
        pnt.setBrush (Qt::white);
        if (marks [i].point.via >= 0) {         // can be moved
            const QPointF &p = places [i];
            pnt.setPen (QPen (Qt::white, 1.6));
            pnt.setBrush (QColor (0, 90, 220));
            pnt.drawPolygon (QPolygonF { p + QPointF (0, -9), p + QPointF (9, 0),
                                         p + QPointF (0, 9), p + QPointF (-9, 0) });
        }
        else if (isEnd && ! isDeparture)
            pnt.drawRect (QRectF (places [i] - QPointF (5, 5), QSizeF (10, 10)));
        else
            pnt.drawEllipse (places [i], 5.5, 5.5);
    }
    QPolygonF line;
    for (const Point &p : route.track)
        line << screenPoint (proj, p.position, turn);
    line = simplified (line);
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
        // Beside the line if possible, otherwise on it
        QRectF place;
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
            const bool onTheLine = crosses (line, box);
            if (! onTheLine || place.isEmpty ())
                place = box;
            if (! onTheLine)
                break;
        }
        if (! place.isEmpty ()) {
            used.push_back (place);
            pnt.setPen (Qt::NoPen);
            pnt.setBrush (QColor (255, 255, 255, 225));
            pnt.drawRoundedRect (place, 3, 3);
            pnt.setPen (Qt::black);
            pnt.drawText (place, Qt::AlignCenter, marks [i].label);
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
    ::forEachTurn (proj, route, [&] (double turn) {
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
std::optional<RouteLayer::Grip> RouteLayer::gripNear (const Projection *proj,
                                                      const QPointF &mouse) const
{
    std::optional<Grip> grip;
    ::forEachTurn (proj, route, [&] (double turn) {
        if (grip && ! grip->isNew)
            return;
        const auto distance = [&] (const Point &p) {
            return QLineF (mouse, screenPoint (proj, p.position, turn)).length ();
        };
        double best = GRIP_DISTANCE;
        for (const Point &p : route.track)
            if (p.via >= 0 && distance (p) <= best) {
                best = distance (p);
                grip = Grip { size_t (p.via), false, p.position };
            }
        if (grip || distance (route.track.front ()) <= GRIP_DISTANCE
                 || distance (route.track.back ()) <= GRIP_DISTANCE)
            return;
        // On the line: between the place before it and the one after
        best = MOUSE_DISTANCE;
        size_t index = 0;
        QPointF previous;
        for (size_t i = 0; i < route.track.size (); i++) {
            const Point &p = route.track [i];
            const QPointF place = screenPoint (proj, p.position, turn);
            double k = 0;
            const double d = i > 0 ? distanceToSegment (mouse, previous, place, &k) : 1e9;
            if (d < best) {
                best = d;
                const SailRoute::Position &a = route.track [i-1].position, &b = p.position;
                grip = Grip { index, true, { a.lon + k*(b.lon - a.lon),
                                             a.lat + k*(b.lat - a.lat) } };
            }
            if (p.via >= 0)
                index = size_t (p.via) + 1;
            previous = place;
        }
    });
    return grip;
}

//---------------------------------------------------------------------------
bool RouteLayer::highlight (const Point *point)
{
    if (point == highlighted)
        return false;
    highlighted = point;
    return true;
}
