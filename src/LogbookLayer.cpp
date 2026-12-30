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


#include "LogbookLayer.h"

#include <QFontMetricsF>
#include <QLineF>
#include <algorithm>
#include <cmath>

#include "Font.h"
#include "Projection.h"
#include "RouteLayer.h"

using SailRoute::Position;

//---------------------------------------------------------------------------
void LogbookLayer::setFixes (const std::vector<Mark> &newMarks, size_t newChosen,
                             const std::optional<Position> &newEstimated)
{
    marks = newMarks;
    chosen = newChosen;
    estimated = newEstimated;
    const auto continueFrom = [] (Position &p, const Position &previous) {
        p.lon = previous.lon + SailRoute::normalized180 (p.lon - previous.lon);
    };
    for (size_t i = 1; i < marks.size (); i++)
        continueFrom (marks [i].position, marks [i-1].position);
    if (estimated && chosen < marks.size ())
        continueFrom (*estimated, marks [chosen].position);
}

//---------------------------------------------------------------------------
void LogbookLayer::draw (QPainter &pnt, const Projection *proj) const
{
    if (marks.empty ())
        return;
    pnt.save ();
    pnt.setRenderHint (QPainter::Antialiasing, true);
    const QFont font = Font::getFont (FONT_MapInfo_Small);
    const QFontMetricsF metrics (font);
    pnt.setFont (font);
    const auto byLongitude = [] (const Mark &a, const Mark &b) {
        return a.position.lon < b.position.lon;
    };
    const auto [west, east] = std::minmax_element (marks.begin (), marks.end (), byLongitude);
    const auto drawBordered = [&pnt] (const QPolygonF &line, const QColor &color, double width,
                                      bool dashed = false) {
        pnt.setBrush (Qt::NoBrush);
        pnt.setPen (QPen (Qt::white, width + 2.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        pnt.drawPolyline (line);
        QPen pen (color, width, Qt::SolidLine, dashed ? Qt::FlatCap : Qt::RoundCap, Qt::RoundJoin);
        if (dashed)
            pen.setDashPattern ({4, 3});
        pnt.setPen (pen);
        pnt.drawPolyline (line);
    };

    RouteLayer::forEachTurn (proj, west->position.lon, east->position.lon, [&] (double turn) {
        QPolygonF line;
        for (const Mark &mark : marks)
            line << RouteLayer::screenPoint (proj, mark.position, turn);
        drawBordered (line, trackColor (), 2.4);

        if (estimated && chosen > 0 && chosen < marks.size ()) {
            const QPointF place = RouteLayer::screenPoint (proj, *estimated, turn);
            const QPointF fix = line [chosen];
            drawBordered (QPolygonF () << line [chosen-1] << place, driftColor (), 1.4, true);
            const QLineF drift (place, fix);
            if (drift.length () > 10) {
                const QPointF along = (fix - place) / drift.length ();
                const QPointF side (-along.y (), along.x ());
                const QPointF tip = fix - 6*along;
                drawBordered (QPolygonF () << place << tip, driftColor (), 2.2);
                drawBordered (QPolygonF () << tip - 7*along + 4.5*side << tip
                                           << tip - 7*along - 4.5*side, driftColor (), 2.2);
            }
            pnt.setPen (QPen (driftColor (), 2));
            pnt.setBrush (Qt::white);
            pnt.drawRect (QRectF (place - QPointF (3.5, 3.5), QSizeF (7, 7)));
        }

        for (size_t i = 0; i < marks.size (); i++) {
            const bool isChosen = i == chosen;
            pnt.setPen (QPen (trackColor ().darker (150), isChosen ? 2.6 : 1.8));
            pnt.setBrush (isChosen ? QColor (255, 230, 60) : QColor (Qt::white));
            pnt.drawEllipse (line [i], isChosen ? 6 : 4.5, isChosen ? 6 : 4.5);
            pnt.setPen (Qt::NoPen);
            pnt.setBrush (trackColor ().darker (150));
            pnt.drawEllipse (line [i], 1.4, 1.4);
        }

        // Labels where there is room: that of the one chosen, then the latest ones.
        std::vector<size_t> order;
        if (chosen < marks.size ())
            order.push_back (chosen);
        for (size_t i = marks.size (); i-- > 0; )
            if (i != chosen)
                order.push_back (i);
        std::vector<QRectF> used;
        const QRectF screen (0, 0, proj->getW (), proj->getH ());
        for (size_t i : order) {
            const QSizeF size (metrics.horizontalAdvance (marks [i].label) + 6, metrics.height ());
            const double w = size.width (), h = size.height ();
            for (const QPointF &corner : { line [i] + QPointF (-w/2, -9 - h), line [i] + QPointF (-w/2, 9),
                                           line [i] + QPointF (9, -h/2), line [i] + QPointF (-9 - w, -h/2) }) {
                const QRectF box (corner, size);
                if (! screen.contains (box) || std::any_of (used.begin (), used.end (),
                                [&box] (const QRectF &r) {return r.intersects (box);}))
                    continue;
                used.push_back (box);
                pnt.setPen (Qt::NoPen);
                pnt.setBrush (QColor (255, 255, 255, 215));
                pnt.drawRoundedRect (box, 3, 3);
                pnt.setPen (trackColor ().darker (170));
                pnt.drawText (box, Qt::AlignCenter, marks [i].label);
                break;
            }
        }
    });
    pnt.restore ();
}
