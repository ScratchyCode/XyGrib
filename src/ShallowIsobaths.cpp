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


#include "ShallowIsobaths.h"

#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QUrl>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <iterator>
#include <vector>

#include "Font.h"

namespace {

const double PER_DEGREE = 960;                  // cells of the grid
const double DEEPEST = -51;                     // m: black, then nothing changes
const int    DEPTHS [] = {ShallowIsobaths::DANGER, 10, 20, 30};     // m
const QColor LINE (15, 25, 85);                 // as the others: see darkIsobaths ()
const int    LABEL_SIZE = 12;                   // pixels
const double LABEL_LINE = 130;                  // pixels: a shorter one has none
const double LABEL_SPACE = 26;                  // pixels, from the others

//---------------------------------------------------------------------------
// The depths of the cells, one row after the other
//---------------------------------------------------------------------------
std::vector<float> depthsOf (const QImage &answer)
{
    const QImage image = answer.convertToFormat (QImage::Format_ARGB32);
    const int W = image.width (), H = image.height ();
    std::vector<float> z;
    z.reserve (size_t (W) * size_t (H));
    for (int j = 0; j < H; j++) {
        const auto *line = reinterpret_cast<const QRgb *> (image.constScanLine (j));
        std::transform (line, line + W, std::back_inserter (z), ShallowIsobaths::depthOf);
    }
    return z;
}

//---------------------------------------------------------------------------
// The mean with the neighbours: lines without steps
//---------------------------------------------------------------------------
std::vector<float> smoothed (const std::vector<float> &z, int W, int H)
{
    std::vector<float> smooth (z.size (), NAN);
    const auto at = [W] (int i, int j) {return size_t (j) * size_t (W) + size_t (i);};
    for (int j = 0; j < H; j++)
        for (int i = 0; i < W; i++) {
            if (std::isnan (z [at (i, j)]))
                continue;
            float sum = 0, weights = 0;
            for (int dj = -1; dj <= 1; dj++)
                for (int di = -1; di <= 1; di++) {
                    const float v = z [at (qBound (0, i+di, W-1), qBound (0, j+dj, H-1))];
                    const float w = float ((2 - qAbs (di)) * (2 - qAbs (dj)));
                    if (! std::isnan (v)) {
                        sum += v*w;
                        weights += w;
                    }
                }
            smooth [at (i, j)] = sum / weights;
        }
    return smooth;
}

//---------------------------------------------------------------------------
// The lines where the grid has a value, in cells. Each line enters a square of
// four cells from a side and goes out from another.
//---------------------------------------------------------------------------
QList<QPolygonF> linesAt (const std::vector<float> &z, int W, int H, float value)
{
    const auto at = [&] (int i, int j) {return z [size_t (j) * size_t (W) + size_t (i)];};
    QHash<int, QPointF> points;                 // on the sides, by their number
    QHash<int, QList<int>> next;                // one or two for each point
    for (int j = 0; j+1 < H; j++)
        for (int i = 0; i+1 < W; i++) {
            const float corners [4] = {at (i, j), at (i+1, j), at (i+1, j+1), at (i, j+1)};
            const QPointF places [4] = {QPointF (i, j), QPointF (i+1, j),
                                        QPointF (i+1, j+1), QPointF (i, j+1)};
            const int sides [4] = {2*(j*W + i), 2*(j*W + i+1) + 1, 2*((j+1)*W + i), 2*(j*W + i) + 1};
            int crossed [4], nb = 0;
            bool known = true;
            for (float v : corners)
                known = known && ! std::isnan (v);
            for (int k = 0; known && k < 4; k++) {
                const float a = corners [k], b = corners [(k+1) % 4];
                if ((a < value) == (b < value))
                    continue;
                points.insert (sides [k], places [k] + (places [(k+1) % 4] - places [k])
                                                        * double ((value-a) / (b-a)));
                crossed [nb ++] = sides [k];
            }
            const auto join = [&] (int a, int b) {next [a] << b; next [b] << a;};
            if (nb == 2)
                join (crossed [0], crossed [1]);
            else if (nb == 4) {
                // Two lines: around the corners that are not as the middle
                const float middle = (corners [0]+corners [1]+corners [2]+corners [3]) / 4;
                const bool first = (corners [0] < value) == (middle < value);
                join (crossed [0], crossed [first ? 1 : 3]);
                join (crossed [2], crossed [first ? 3 : 1]);
            }
        }

    QList<QPolygonF> lines;
    const auto follow = [&] (int from) {
        QPolygonF line;
        for (int p = from; ; ) {
            line << points.value (p);
            QList<int> &others = next [p];
            if (others.isEmpty ())
                break;
            const int q = others.takeFirst ();
            next [q].removeOne (p);
            p = q;
        }
        lines << line;
    };
    const QList<int> all = points.keys ();
    for (int p : all)
        if (next.value (p).size () == 1)        // from the border first
            follow (p);
    for (int p : all)
        if (! next.value (p).isEmpty ())        // then the closed ones
            follow (p);
    return lines;
}

//---------------------------------------------------------------------------
// Without corners (Chaikin). The ends stay.
//---------------------------------------------------------------------------
QPolygonF rounded (const QPolygonF &line)
{
    if (line.size () < 3)
        return line;
    const bool closed = line.isClosed ();
    QPolygonF result;
    if (! closed)
        result << line.first ();
    for (int i = 0; i+1 < line.size (); i++)
        result << line [i]*0.75 + line [i+1]*0.25 << line [i]*0.25 + line [i+1]*0.75;
    result << (closed ? result.first () : line.last ());
    return result;
}

} // namespace

//===========================================================================
GridCells ShallowIsobaths::cellsOf (int level, int x, int y)
{
    return GridCells (PER_DEGREE, WHOLE_LEVEL, level, x, y);
}
//---------------------------------------------------------------------------
TileCache::Source ShallowIsobaths::source ()
{
    TileCache::Source s;
    s.name = "emodnet-shallow";
    s.size = TILE_SIZE;
    s.minLevel = MIN_LEVEL;
    s.maxLevel = MAX_LEVEL;
    s.days = 365;
    s.address = address;
    s.adapt = tile;
    return s;
}

//---------------------------------------------------------------------------
float ShallowIsobaths::depthOf (QRgb c)
{
    if (qAlpha (c) < 255)
        return NAN;
    if (qGreen (c) < qRed (c))
        return 0;
    // The shades come two by two, always the darker one
    return float (DEEPEST * (1 - qMin (255, qRed (c) + 1) / 255.0));
}

//---------------------------------------------------------------------------
QString ShallowIsobaths::address (int level, int x, int y, int)
{
    // A shade of grey for each depth, the land red, nothing where there is nothing
    static const QByteArray style = QUrl::toPercentEncoding (QString (
        "<StyledLayerDescriptor version=\"1.0.0\" xmlns=\"http://www.opengis.net/sld\">"
        "<NamedLayer><Name>emodnet:mean</Name><UserStyle><FeatureTypeStyle><Rule>"
        "<RasterSymbolizer><ColorMap><ColorMapEntry color=\"#000000\" quantity=\"%1\"/>"
        "<ColorMapEntry color=\"#ffffff\" quantity=\"0\"/>"
        "<ColorMapEntry color=\"#ff0000\" quantity=\"0.01\"/></ColorMap></RasterSymbolizer>"
        "</Rule></FeatureTypeStyle></UserStyle></NamedLayer></StyledLayerDescriptor>")
            .arg (DEEPEST));
    return "https://ows.emodnet-bathymetry.eu/wms?service=WMS&version=1.3.0&request=GetMap"
           "&format=image/png&transparent=true" + cellsOf (level, x, y).request ()
            + "&SLD_BODY=" + QString::fromLatin1 (style);
}

//---------------------------------------------------------------------------
QImage ShallowIsobaths::tile (const QImage &answer, int level, int x, int y)
{
    const GridCells cells = cellsOf (level, x, y);
    if (answer.width () != cells.width || answer.height () != cells.height)
        return QImage ();
    const std::vector<float> depths = depthsOf (answer);
    const std::vector<float> smooth = smoothed (depths, cells.width, cells.height);
    // What is shallow stays so, without the mean with the deep water around it, and
    // is as large as its cell even where the bottom is steep
    std::vector<float> highest = smooth;
    for (size_t i = 0; i < highest.size (); i++)
        if (! std::isnan (depths [i]))
            highest [i] = std::clamp (std::max (depths [i], smooth [i]),
                                      -DANGER - 2.0f, -DANGER + 2.0f);
    const int count = 1 << level;
    const auto place = [&] (const QPointF &p) {
        const double lon = cells.centre (cells.column + p.x ());
        const double lat = 90 - cells.centre (cells.row + p.y ());
        return QPointF ((lon/360*count - x) * TILE_SIZE,
                        (GridCells::yOf (lat, count) - y) * TILE_SIZE);
    };

    QImage result (TILE_SIZE, TILE_SIZE, QImage::Format_ARGB32_Premultiplied);
    result.fill (Qt::transparent);
    QPainter pnt (&result);
    pnt.setRenderHint (QPainter::Antialiasing);
    QFont font = Font::getFont (FONT_Default);
    font.setPixelSize (LABEL_SIZE);
    font.setBold (true);
    // Far enough from the borders to be whole
    const QRectF inside = QRectF (0, 0, TILE_SIZE, TILE_SIZE).adjusted (20, 20, -20, -20);
    const double thin = level > MIN_LEVEL ? 1.2 : 0.8;
    QList<QPointF> labels;
    for (int depth : DEPTHS) {
        const bool danger = depth == DANGER;
        const QColor color = danger ? QColor (DANGER_COLOR) : LINE;
        const double width = danger ? thin + 0.5 : thin;
        QPointF label;
        double longest = LABEL_LINE, angle = 0;
        // Where the bottom is steep the lines are close: not all at the same height
        const double share = 0.2 + depth/60.0;
        QList<QPolygonF> lines = linesAt (danger ? highest : smooth,
                                          cells.width, cells.height, float (-depth));
        for (QPolygonF &line : lines) {
            for (QPointF &p : line)
                p = place (p);
            line = rounded (rounded (line));
            pnt.setPen (QPen (color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            pnt.drawPolyline (line);
            // The number is on the longest one
            double length = 0;
            for (int i = 0; i+1 < line.size (); i++)
                if (inside.contains (line [i]))
                    length += QLineF (line [i], line [i+1]).length ();
            if (length <= longest)
                continue;
            longest = length;
            double done = 0;
            for (int i = 0; i+1 < line.size () && done < length*share; i++)
                if (inside.contains (line [i])) {
                    const QLineF part (line [i], line [i+1]);
                    done += part.length ();
                    label = line [i];
                    angle = -part.angle ();
                }
        }
        const bool crowded = std::any_of (labels.cbegin (), labels.cend (), [&] (const QPointF &p) {
            return QLineF (p, label).length () < LABEL_SPACE;});
        if (label.isNull () || crowded)
            continue;
        labels << label;
        angle = std::remainder (angle, 180);        // never upside down
        QPainterPath text;
        text.addText (0, 0, font, QString::number (depth));
        const QPointF middle = text.boundingRect ().center ();
        pnt.save ();
        pnt.translate (label);
        pnt.rotate (angle);
        pnt.translate (-middle);
        pnt.strokePath (text, QPen (QColor (255, 255, 255, 230), 5, Qt::SolidLine,
                                    Qt::RoundCap, Qt::RoundJoin));
        pnt.fillPath (text, color);
        pnt.restore ();
    }
    return result;
}
