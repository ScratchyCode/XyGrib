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


#include "Dispersion.h"

#include <QDateTime>
#include <QFile>
#include <QTimeZone>
#include <algorithm>
#include <cmath>

#include "EnsembleStore.h"
#include "GribRecord.h"
#include "GribValues.h"
#include "Util.h"

namespace Dispersion
{
using Ensemble::NOTHING;

static const float MISSING = std::numeric_limits<float>::quiet_NaN ();

//---------------------------------------------------------------------------
// Grid
//---------------------------------------------------------------------------
int Grid::indexOf (double x, double y) const
{
    const int i = int (std::lround ((x - west) / STEP)), j = int (std::lround ((y - south) / STEP));
    return i >= 0 && i < columns && j >= 0 && j < rows ? j * columns + i : -1;
}

Grid gridIn (const GeoArea &area)
{
    GeoArea common = area;
    for (const Ensemble::Model &model : Ensemble::models ())
        if (! model.isWorld ()) {
            common.west  = std::max (common.west, model.domain.west);
            common.east  = std::min (common.east, model.domain.east);
            common.south = std::max (common.south, model.domain.south);
            common.north = std::min (common.north, model.domain.north);
        }
    Grid grid;
    const double t = 1e-6;
    grid.west  = std::ceil (common.west / STEP - t) * STEP;
    grid.south = std::ceil (common.south / STEP - t) * STEP;
    grid.columns = int (std::floor ((common.east - grid.west) / STEP + t)) + 1;
    grid.rows    = int (std::floor ((common.north - grid.south) / STEP + t)) + 1;
    if (grid.columns < 2 || grid.rows < 2)
        grid.columns = grid.rows = 0;
    return grid;
}

std::vector<float> onGrid (const GribRecord &record, int quantity, const Grid &grid)
{
    std::vector<float> values (size_t (grid.size ()), MISSING);
    const Ensemble::Quantity &q = Ensemble::quantity (quantity);
    const double dx = std::fabs (record.getDeltaX ()), dy = std::fabs (record.getDeltaY ());
    // Points of the record from the middle of the common cell to its border, and how much of
    // the cell of each one is inside
    const auto pointsIn = [] (double d) { return int (STEP / 2 / d + 0.5 - 1e-6); };
    const auto weight = [] (int k, double d)
                        { return std::clamp ((STEP / 2 - std::abs (k) * d) / d + 0.5, 0.0, 1.0); };
    const int halfX = pointsIn (dx), halfY = pointsIn (dy);
    const bool isFiner = halfX > 0 && halfY > 0;
    for (int j = 0; j < grid.rows; j++)
        for (int i = 0; i < grid.columns; i++) {
            const double lon = grid.lon (i), lat = grid.lat (j);
            float &result = values [size_t (j * grid.columns + i)];
            if (! isFiner) {
                const double value = record.getInterpolatedValue (lon, lat, true);
                if (GribDataIsDef (value))
                    result = float (q.fromRecord (value));
                continue;
            }
            double x, y;
            record.lonLat2XY (lon, lat, &x, &y);
            const int i0 = int (std::lround (x)), j0 = int (std::lround (y));
            double sum = 0, weights = 0;
            bool isWhole = true;
            for (int b = -halfY; b <= halfY && isWhole; b++)
                for (int a = -halfX; a <= halfX; a++) {
                    const double value = record.getValue (i0 + a, j0 + b);
                    // (at the borders of the domain there is nothing beyond)
                    if (! GribDataIsDef (value)) {
                        isWhole = i0 + a < 0 || i0 + a >= record.getNi ()
                               || j0 + b < 0 || j0 + b >= record.getNj ();
                        if (! isWhole)
                            break;
                        continue;
                    }
                    const double w = weight (a, dx) * weight (b, dy);
                    sum += w * value;
                    weights += w;
                }
            if (isWhole && weights > 0)
                result = float (q.fromRecord (sum / weights));
        }
    return values;
}

//---------------------------------------------------------------------------
// Climate
//---------------------------------------------------------------------------
// The words of the lines after the comments. hasTitles: each field after its title, for each
// quantity the twelve months.
Climate::Field Climate::read (const QString &fileName, bool hasTitles)
{
    QFile file (fileName);
    if (! file.open (QIODevice::ReadOnly))
        return {};
    QList<QByteArray> lines = file.readAll ().split ('\n');
    lines.removeIf ([] (const QByteArray &line) { return line.trimmed ().isEmpty () || line.startsWith ('#'); });
    if (lines.isEmpty ())
        return {};
    static const char * const names [] = { "pressure", "temperature850", "geopotential500" };
    static_assert (std::size (names) == QUANTITIES);
    Field field;
    const QList<QByteArray> head = lines.takeFirst ().simplified ().split (' ');
    if (head.size () != 5)
        return {};
    field.west = head [0].toDouble ();
    field.south = head [1].toDouble ();
    field.step = head [2].toDouble ();
    field.columns = head [3].toInt ();
    field.rows = head [4].toInt ();
    const int count = hasTitles ? QUANTITIES * 12 : 1;
    if (field.step <= 0 || field.columns < 2 || field.rows < 2 || field.columns > 1500
            || field.rows > 800 || lines.size () != count * (field.rows + (hasTitles ? 1 : 0)))
        return {};
    field.values.reserve (size_t (count) * size_t (field.columns * field.rows));
    qsizetype next = 0;
    for (int k = 0; k < count; k++) {
        if (hasTitles) {
            const QList<QByteArray> title = lines [next++].simplified ().split (' ');
            if (title.size () != 3 || title [0] != names [k / 12] || title [2].toInt () != k % 12 + 1)
                return {};
        }
        for (int j = 0; j < field.rows; j++) {
            const QList<QByteArray> words = lines [next++].simplified ().split (' ');
            if (words.size () != field.columns)
                return {};
            for (const QByteArray &word : words) {
                bool isNumber = false;
                const float value = word.toFloat (&isNumber);
                if (! isNumber || (hasTitles && ! (value > 0)))
                    return {};
                field.values.push_back (value);
            }
        }
    }
    return field;
}

double Climate::Field::at (int index, double lon, double lat) const
{
    const double x = std::clamp ((lon - west) / step, 0.0, columns - 1.0);
    const double y = std::clamp ((lat - south) / step, 0.0, rows - 1.0);
    const int i = std::min (int (x), columns - 2), j = std::min (int (y), rows - 2);
    const double a = x - i, b = y - j;
    const float *v = values.data () + size_t (index) * size_t (columns * rows) + j * columns + i;
    return (1-b) * ((1-a) * v [0] + a * v [1]) + b * ((1-a) * v [columns] + a * v [columns + 1]);
}

Climate::Climate (const QString &directory)
    : variability (read (directory + "/variability-era5.txt", true)),
      ground (read (directory + "/ground-era5.txt", false))
{
}

const Climate &Climate::ofTheProgram ()
{
    static const Climate climate (Util::pathData () + "data/ensemble");
    return climate;
}

std::vector<float> Climate::sigma (int quantity, time_t date, const Grid &grid) const
{
    if (! hasVariability () || quantity < 0 || quantity >= QUANTITIES)
        return {};
    // Months from the middle of January
    const QDate day = QDateTime::fromSecsSinceEpoch (date, QTimeZone::utc ()).date ();
    const double months = day.month () - 1 + (day.day () - 0.5) / day.daysInMonth () - 0.5;
    const int before = int (std::floor (months));
    const double share = months - before;
    const int a = quantity * 12 + (before + 12) % 12, b = quantity * 12 + (before + 1) % 12;
    std::vector<float> result (size_t (grid.size ()));
    for (int j = 0; j < grid.rows; j++)
        for (int i = 0; i < grid.columns; i++)
            result [size_t (j * grid.columns + i)] = float (
                    (1 - share) * variability.at (a, grid.lon (i), grid.lat (j))
                    + share * variability.at (b, grid.lon (i), grid.lat (j)));
    return result;
}

double Climate::highestGround (int quantity)
{
    // 850 hPa are at about 1500 m. The pressure at sea level is calculated through the ground,
    // each model in its way: above 1000 m the differences are of the calculation.
    return quantity == Ensemble::TEMPERATURE_850 ? 1500 : quantity == Ensemble::PRESSURE ? 1000 : 0;
}

std::vector<bool> Climate::isUnderground (int quantity, const Grid &grid) const
{
    std::vector<bool> result (size_t (grid.size ()), false);
    const double highest = highestGround (quantity);
    if (highest > 0 && hasGround ())
        for (int j = 0; j < grid.rows; j++)
            for (int i = 0; i < grid.columns; i++)
                result [size_t (j * grid.columns + i)]
                        = ground.at (0, grid.lon (i), grid.lat (j)) > highest;
    return result;
}

//---------------------------------------------------------------------------
// Comparison
//---------------------------------------------------------------------------
Comparison compare (const std::vector<int> &models, const std::vector<std::vector<float>> &values,
                    const Grid &grid, const std::vector<float> &sigma,
                    const std::vector<bool> &isExcluded, bool keepFields)
{
    Comparison c;
    c.models = models;
    c.isNormalized = ! sigma.empty ();
    const size_t count = models.size (), size = size_t (grid.size ());
    c.fromMean.assign (count, 0);
    c.between.assign (count * count, 0);
    if (count < 2) {
        c.fromMean.assign (count, NOTHING);
        c.between.assign (count * count, NOTHING);
        return c;
    }
    if (keepFields) {
        c.mean.assign (size, MISSING);
        c.spread.assign (size, MISSING);
        if (c.isNormalized)
            c.ratio.assign (size, MISSING);
        c.differences.assign (count, std::vector<float> (size, MISSING));
    }
    double weights = 0, chi = 0;
    std::vector<double> x (count);
    for (int j = 0; j < grid.rows; j++) {
        const double w = std::cos (grid.lat (j) * M_PI / 180);
        for (int i = 0; i < grid.columns; i++) {
            const size_t k = size_t (j * grid.columns + i);
            if (! isExcluded.empty () && isExcluded [k])
                continue;
            const double natural = c.isNormalized ? double (sigma [k]) : 1;
            double mean = 0;
            for (size_t m = 0; m < count; m++)
                mean += x [m] = double (values [m][k]);
            mean /= double (count);
            if (std::isnan (mean) || ! (natural > 0))
                continue;
            double squares = 0;
            for (size_t m = 0; m < count; m++) {
                x [m] -= mean;
                squares += x [m] * x [m];
            }
            const double variance = squares / double (count - 1);
            const double share = w / (natural * natural);
            chi += share * variance;
            weights += w;
            c.points ++;
            for (size_t a = 0; a < count; a++) {
                c.fromMean [a] += share * x [a] * x [a];
                for (size_t b = 0; b < a; b++)
                    c.between [a * count + b] += share * (x [a] - x [b]) * (x [a] - x [b]);
            }
            if (keepFields) {
                c.mean [k] = float (mean);
                c.spread [k] = float (std::sqrt (variance));
                if (c.isNormalized)
                    c.ratio [k] = float (std::sqrt (variance) / natural);
                for (size_t m = 0; m < count; m++)
                    c.differences [m][k] = float (x [m]);
            }
        }
    }
    // The weights are 1 all together, over the points used
    const double scale = c.points > 0 ? 1 / weights : NOTHING;
    c.chiSquare = chi * scale;
    for (double &d : c.fromMean)
        d *= scale;
    for (size_t a = 0; a < count; a++) {
        c.between [a * count + a] *= scale;
        for (size_t b = 0; b < a; b++)
            c.between [b * count + a] = c.between [a * count + b] *= scale;
    }
    return c;
}

Comparison compareAt (const EnsembleStore &store, int quantity, int hour, const Grid &grid,
                      const std::vector<int> &lastHours, const Climate &climate, bool keepFields)
{
    std::vector<int> models;
    std::vector<std::vector<float>> values;
    time_t date = 0;
    for (size_t m = 0; m < lastHours.size () && grid.size () > 0; m++) {
        if (hour > lastHours [m])
            continue;
        const auto record = store.record (int (m), quantity, hour, grid.area ());
        if (! record)
            continue;
        date = record->getRecordCurrentDate ();
        models.push_back (int (m));
        values.push_back (onGrid (*record, quantity, grid));
    }
    Comparison c = compare (models, values, grid, climate.sigma (quantity, date, grid),
                            climate.isUnderground (quantity, grid), keepFields);
    c.hour = hour;
    return c;
}

std::vector<Comparison> compareInTime (const EnsembleStore &store, int quantity,
                      const std::vector<int> &hours, const Grid &grid,
                      const std::vector<int> &lastHours, const Climate &climate,
                      const std::vector<Comparison> &known)
{
    std::vector<Comparison> list (hours.size ());
    std::vector<size_t> missing;
    for (size_t k = 0; k < hours.size (); k++) {
        const auto expected = std::count_if (lastHours.begin (), lastHours.end (),
                                             [&] (int last) { return last > 0 && last >= hours [k]; });
        const auto old = std::find_if (known.begin (), known.end (), [&] (const Comparison &c) {
                            return c.hour == hours [k] && c.models.size () == size_t (expected); });
        if (old != known.end ())
            list [k] = *old;
        else
            missing.push_back (k);
    }
    GribStore::inParallel (int (missing.size ()), [&] (int n) {
        const size_t k = missing [size_t (n)];
        list [k] = compareAt (store, quantity, hours [k], grid, lastHours, climate, false);
    });
    return list;
}

bool isJoined (const std::vector<Comparison> &comparisons, size_t index)
{
    return index > 0 && comparisons [index].models == comparisons [index - 1].models
        && ! std::isnan (comparisons [index].chiSquare) && ! std::isnan (comparisons [index - 1].chiSquare);
}
}
