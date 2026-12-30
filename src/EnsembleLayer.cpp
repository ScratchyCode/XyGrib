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


#include "EnsembleLayer.h"

#include <QFontMetrics>
#include <QImage>
#include <algorithm>
#include <cmath>

#include "Font.h"
#include "GriddedRecord.h"
#include "IsoLine.h"
#include "PanelTools.h"
#include "Projection.h"
#include "RouteLayer.h"

using Dispersion::Grid;

namespace {

const QColor NOT_COMPARED (150, 150, 150);
const int COLORS = 256;

// Sequential, light where the models agree; and from less than the mean to more than it
const std::vector<QColor> SEQUENTIAL { "#e9f1fb", "#cce3fd", "#9cc7f7", "#6aa6ec", "#3f82d6",
                                       "#2560b0", "#0e3d7e" };
const std::vector<QColor> DIVERGING  { "#1f5fb0", "#5b93d6", "#a9c8ec", "#f2f2f2", "#f3b9a6",
                                       "#dd7660", "#b0312a" };

std::vector<QRgb> tableOf (const std::vector<QColor> &steps)
{
    std::vector<QRgb> table;
    for (int k = 0; k < COLORS; k++) {
        const double x = double (k) / (COLORS - 1) * double (steps.size () - 1);
        const size_t i = std::min (size_t (x), steps.size () - 2);
        const double b = x - double (i), a = 1 - b;
        const QColor &c = steps [i], &d = steps [i + 1];
        table.push_back (qRgb (int (std::lround (a*c.red () + b*d.red ())),
                               int (std::lround (a*c.green () + b*d.green ())),
                               int (std::lround (a*c.blue () + b*d.blue ()))));
    }
    return table;
}

// The last colour, in the unit shown: always the same, so that the times can be compared
double highestOf (int quantity)
{
    return quantity == Ensemble::TEMPERATURE_850 ? 6 : 10;      // hPa, degrees, dam
}

// The mean of the models, for the isolines
class MeanRecord : public GriddedRecord
{
    public:
        MeanRecord (const Grid &grid, const std::vector<float> &values) : grid (grid), values (values)
        {
            entireWorldInLongitude = false;
            xmin = grid.area ().west;
            xmax = grid.area ().east;
            ymin = grid.area ().south;
            ymax = grid.area ().north;
        }
        bool isOk () const override                         {return true;}
        int  getIdCenter () const override                  {return 0;}
        int  getIdModel () const override                   {return 0;}
        int  getIdGrid () const override                    {return 0;}
        bool isRegularGrid () const override                {return true;}
        int  getNi () const override                        {return grid.columns;}
        int  getNj () const override                        {return grid.rows;}
        double getDeltaX () const override                  {return Dispersion::STEP;}
        double getDeltaY () const override                  {return Dispersion::STEP;}
        int  getTotalNumberOfPoints () const override       {return grid.size ();}
        double getAveragePointsDensity () const override    {return 1;}
        time_t getRecordRefDate () const override           {return 0;}
        time_t getRecordCurrentDate () const override       {return 0;}
        void getXY (int i, int j, double *lon, double *lat) const override
            { *lon = grid.lon (i); *lat = grid.lat (j); }
        void lonLat2XY (double lon, double lat, double *x, double *y) const override
            { *x = (lon - grid.west) / Dispersion::STEP; *y = (lat - grid.south) / Dispersion::STEP; }
        data_t getValueOnRegularGrid (int i, int j) const override
        {
            if (i < 0 || j < 0 || i >= grid.columns || j >= grid.rows)
                return GRIB_NOTDEF;
            const float value = values [size_t (j * grid.columns + i)];
            return std::isnan (value) ? data_t (GRIB_NOTDEF) : value;
        }
        data_t getInterpolatedValue (double lon, double lat, bool interpolate) const override
            { return getInterpolatedValueUsingRegularGrid (lon, lat, interpolate); }
    private:
        const Grid &grid;
        const std::vector<float> &values;
};

} // namespace

//---------------------------------------------------------------------------
DispersionMap::DispersionMap (int quantity, const Grid &grid, Dispersion::Comparison newComparison,
                              int newModel, const QString &title, const QString &subtitle)
    : quantity (quantity), model (newModel), grid (grid), comparison (std::move (newComparison)),
      title (title), subtitle (subtitle)
{
    const auto place = std::find (comparison.models.begin (), comparison.models.end (), model);
    if (place == comparison.models.end ())
        model = ALL_MODELS;
    else
        row = size_t (place - comparison.models.begin ());
    colors = tableOf (isDifference () ? DIVERGING : SEQUENTIAL);
    highest = ! isDifference () && comparison.isNormalized ? 1 : highestOf (quantity);

    if (comparison.points == 0)
        return;
    MeanRecord mean (this->grid, comparison.mean);
    float low = INFINITY, high = -INFINITY;
    for (float v : comparison.mean)
        if (! std::isnan (v)) {
            low = std::min (low, v);
            high = std::max (high, v);
        }
    const double step = Ensemble::quantity (quantity).isolines;
    for (double v = std::ceil (low / step) * step; v <= high; v += step)
        isolines.push_back (std::make_unique<IsoLine> (v, &mean, 1, 1));
}
DispersionMap::~DispersionMap () = default;

double DispersionMap::value (int point) const
{
    if (point < 0 || comparison.points == 0)
        return Ensemble::NOTHING;
    const std::vector<float> &values = isDifference () ? comparison.differences [row]
                        : comparison.isNormalized ? comparison.ratio : comparison.spread;
    return double (values [size_t (point)]);
}

QColor DispersionMap::colorOf (double value) const
{
    if (std::isnan (value))
        return NOT_COMPARED;
    const double x = isDifference () ? (value / highest + 1) / 2 : value / highest;
    return colors [size_t (std::lround (std::clamp (x, 0.0, 1.0) * (COLORS - 1)))];
}

bool DispersionMap::contains (double lon, double lat) const
{
    const GeoArea area = grid.area ();
    return lon >= area.west && lon <= area.east && lat >= area.south && lat <= area.north;
}

QRgb DispersionMap::colorAt (double lon, double lat) const
{
    lon = std::remainder (lon, 360);
    if (! contains (lon, lat))
        return qRgba (0, 0, 0, 0);
    const double x = (lon - grid.west) / Dispersion::STEP, y = (lat - grid.south) / Dispersion::STEP;
    const int i = std::min (int (x), grid.columns - 2), j = std::min (int (y), grid.rows - 2);
    const double a = x - i, b = y - j;
    const int k = j * grid.columns + i;
    const double v = (1-b) * ((1-a) * value (k) + a * value (k + 1))
                       + b * ((1-a) * value (k + grid.columns) + a * value (k + grid.columns + 1));
    // (beside a point that is not compared: as the nearest one)
    return colorOf (std::isnan (v) ? value (grid.indexOf (lon, lat)) : v).rgb ();
}

//---------------------------------------------------------------------------
void DispersionMap::drawColors (QPainter &painter, const Projection *proj) const
{
    const int STEP = 2;                 // pixels of the screen
    QImage image ((proj->getW () + STEP - 1) / STEP, (proj->getH () + STEP - 1) / STEP,
                  QImage::Format_ARGB32_Premultiplied);
    std::vector<double> lons (size_t (image.width ()));
    const bool isCylindrical = proj->isCylindrical ();
    double lat = 0;
    for (int x = 0; isCylindrical && x < image.width (); x++)
        proj->screen2map (x*STEP + STEP/2, 0, &lons [size_t (x)], &lat);
    for (int y = 0; y < image.height (); y++) {
        auto *line = reinterpret_cast<QRgb *> (image.scanLine (y));
        double lon = 0;
        if (isCylindrical)
            proj->screen2map (0, y*STEP + STEP/2, &lon, &lat);
        for (int x = 0; x < image.width (); x++) {
            if (! isCylindrical)
                proj->screen2map (x*STEP + STEP/2, y*STEP + STEP/2, &lons [size_t (x)], &lat);
            line [x] = colorAt (lons [size_t (x)], lat);
        }
    }
    painter.save ();
    painter.setRenderHint (QPainter::SmoothPixmapTransform);
    painter.setOpacity (0.9);
    painter.drawImage (QRect (0, 0, image.width () * STEP, image.height () * STEP), image);
    painter.restore ();
}

void DispersionMap::draw (QPainter &painter, const Projection *proj) const
{
    if (grid.size () == 0)
        return;
    drawColors (painter, proj);
    painter.save ();
    for (const QPen &pen : { QPen (QColor (255, 255, 255, 190), 3.4), QPen (QColor (30, 30, 30), 1.3) })
        for (const auto &line : isolines) {
            painter.setPen (pen);
            line->drawIsoLine (painter, proj);
        }
    std::vector<QRect> used;
    QColor ink (0, 0, 0);
    int first = 0;
    for (const auto &line : isolines)
        line->drawIsoLineLabels (painter, used, ink, proj, 60, first += 20, 1, 0);
    painter.restore ();
}

//---------------------------------------------------------------------------
void DispersionMap::drawLegend (QPainter &painter, int mapWidth) const
{
    painter.save ();
    const QFont font = Font::getFont (FONT_LonLatGridLabel);
    QFont bold = font;
    bold.setBold (true);
    const QFontMetrics metrics (font, painter.device ()), boldMetrics (bold, painter.device ());
    const int line = metrics.height (), margin = 8;

    const Ensemble::Quantity &q = Ensemble::quantity (quantity);
    const bool isRatio = ! isDifference () && comparison.isNormalized;
    QStringList notes;
    if (! isRatio)
        notes << tr ("Colours: %1").arg (q.unit);
    if (isRatio)
        notes << tr ("0: equal. 1: as different as two days of this season taken at random.");
    else if (isDifference ())
        notes << tr ("Red: higher than the mean. Blue: lower.");
    notes << tr ("Lines: mean of the models (%1)").arg (q.unit);
    const bool hasGrey = comparison.points < grid.size ();
    if (hasGrey)
        notes << tr ("Grey: not compared");

    // As wide as the texts, or less where the map is narrow: then they go on in other lines
    const int ends = metrics.horizontalAdvance ("0.00") / 2 + 4;      // of the scale, on each side
    int width = std::max ({ boldMetrics.horizontalAdvance (title), metrics.horizontalAdvance (subtitle),
                            14 * line + 2*ends }) + 2;
    for (const QString &note : notes)
        width = std::max (width, metrics.horizontalAdvance (note) + 2);
    width = std::max (8 * line, std::min (width, mapWidth - 2*margin - 13));
    const int bar = std::min (14 * line, width - 2*ends);
    const auto heightOf = [width] (const QFontMetrics &m, const QString &text) {
        return m.boundingRect (QRect (0, 0, width, 10000), Qt::TextWordWrap, text).height ();
    };
    int height = heightOf (boldMetrics, title) + heightOf (metrics, subtitle) + 6 + 17 + line + 5;
    for (const QString &note : notes)
        height += heightOf (metrics, note);
    painter.setPen (QPen (QColor (60, 60, 60), 1));
    painter.setBrush (QColor (255, 255, 255, 232));
    painter.drawRect (QRectF (6.5, 6.5, width + 2*margin, height + 2*margin));
    painter.translate (6 + margin, 6 + margin);

    painter.setPen (QColor (20, 20, 20));
    int y = 0;
    const auto write = [&] (const QFont &textFont, const QFontMetrics &m, const QString &text) {
        const int high = heightOf (m, text);
        painter.setFont (textFont);
        painter.drawText (QRect (0, y, width, high), Qt::TextWordWrap, text);
        y += high;
    };
    write (bold, boldMetrics, title);
    write (font, metrics, subtitle);
    y += 6;
    const int left = ends;
    for (int x = 0; x < bar; x++) {
        painter.fillRect (left + x, y, 1, 14, QColor (colors [size_t (x * (COLORS - 1) / (bar - 1))]));
    }
    painter.setBrush (Qt::NoBrush);
    painter.drawRect (left - 1, y - 1, bar + 1, 15);
    y += 17;
    const double low = isDifference () ? -highest : 0;
    for (int k = 0; k <= 4; k++) {
        const double value = low + (highest - low) * k / 4;
        QString text = PanelTools::number (value, isRatio ? 2 : isDifference () ? 0 : 1);
        if (k == 4)                             // this and all those beyond
            text = isDifference () ? "+" + text : "≥ " + text;
        // (narrow or with a large text: only the ends and the middle)
        if (k % 2 == 0 || metrics.horizontalAdvance ("0.000") < bar / 4)
            painter.drawText (QRect (left + bar * k / 4 - 40, y, 80, line),
                              Qt::AlignCenter | Qt::TextDontClip, text);
    }
    y += line + 5;
    for (const QString &note : notes)
        write (font, metrics, note);
    painter.restore ();
}

//---------------------------------------------------------------------------
QString DispersionMap::textAt (double lon, double lat) const
{
    lon = std::remainder (lon, 360);
    if (! contains (lon, lat) || comparison.points == 0)
        return {};
    const int point = grid.indexOf (lon, lat);
    PanelTools::Sheet sheet (PanelTools::Sheet::BESIDE);
    sheet.section (PanelTools::positionText ({ lon, lat }));
    const float mean = comparison.mean [size_t (point)];
    if (std::isnan (mean)) {
        sheet.wide (tr ("Not compared: the ground is too high, or a model has no data"));
        return sheet.html ();
    }
    if (comparison.isNormalized)
        sheet.row (tr ("Dispersion"), PanelTools::Sheet::bold (
                        PanelTools::number (double (comparison.ratio [size_t (point)]), 2)));
    const auto text = [this] (double v) { return Ensemble::valueText (quantity, v); };
    sheet.row (tr ("Standard deviation"), text (double (comparison.spread [size_t (point)])));
    sheet.row (tr ("Mean"), text (double (mean)));
    for (size_t m = 0; m < comparison.models.size (); m++)
        sheet.row (Ensemble::models () [size_t (comparison.models [m])].name,
                   text (double (mean + comparison.differences [m][size_t (point)])));
    return sheet.html ();
}

//---------------------------------------------------------------------------
// A cross in a ring, black on white: it is seen on every colour of the map
void EnsembleLayer::drawPoint (QPainter &painter, const Projection *proj) const
{
    if (! point)
        return;
    painter.save ();
    painter.setRenderHint (QPainter::Antialiasing);
    painter.setBrush (Qt::NoBrush);
    RouteLayer::forEachTurn (proj, point->lon, point->lon, [&] (double turn) {
        const QPointF p = RouteLayer::screenPoint (proj, *point, turn);
        for (const QPen &pen : { QPen (Qt::white, 5), QPen (Qt::black, 2) }) {
            painter.setPen (pen);
            painter.drawEllipse (p, 9, 9);
            painter.drawLine (p - QPointF (14, 0), p - QPointF (4, 0));
            painter.drawLine (p + QPointF (4, 0), p + QPointF (14, 0));
            painter.drawLine (p - QPointF (0, 14), p - QPointF (0, 4));
            painter.drawLine (p + QPointF (0, 4), p + QPointF (0, 14));
        }
    });
    painter.restore ();
}
