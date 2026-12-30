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


#include "Ensemble.h"

#include <QCoreApplication>
#include <QLocale>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

//---------------------------------------------------------------------------
// ICON-EU: the area for which the DWD publishes it on a regular grid. That of its cells is
// a little larger.
const std::vector<Ensemble::Model> &Ensemble::models ()
{
    static const std::vector<Model> list {
        { "ECMWF",   { -180, -90, 180, 90 } },
        { "GFS",     { -180, -90, 180, 90 } },
        { "ICON-EU", { -23.5, 29.5, 62.5, 70.5 } },
    };
    return list;
}

int Ensemble::indexOfModel (const char *name)
{
    const std::vector<Model> &list = models ();
    for (size_t k = 0; k < list.size (); k++)
        if (qstrcmp (list [k].name, name) == 0)
            return int (k);
    return -1;
}

bool Ensemble::Model::covers (double lon, double lat) const
{
    lon -= 360 * std::floor ((lon - domain.west) / 360);
    return lon <= domain.east && lat >= domain.south && lat <= domain.north;
}

//---------------------------------------------------------------------------
const Ensemble::Quantity &Ensemble::quantity (int index)
{
    static const Quantity list [QUANTITIES] = {
        { "P",    DataCode (GRB_PRESSURE_MSL, LV_MSL, 0),       0.01, 0,       "hPa", 1, 4, false },
        { "T850", DataCode (GRB_TEMP,         LV_ISOBARIC, 850), 1,   -273.15, "°C",  1, 2, false },
        { "Z500", DataCode (GRB_GEOPOT_HGT,   LV_ISOBARIC, 500), 0.1, 0,       "dam", 1, 4, false },
        { "R",    DataCode (GRB_PRECIP_TOT,   LV_GND_SURF, 0),   1,    0,      "mm",  1, 5, true },
    };
    return list [index];
}

QString Ensemble::name (int quantity)
{
    static const char * const names [QUANTITIES] = {
        QT_TRANSLATE_NOOP ("Ensemble", "Pressure at sea level"),
        QT_TRANSLATE_NOOP ("Ensemble", "Temperature at 850 hPa"),
        QT_TRANSLATE_NOOP ("Ensemble", "Geopotential at 500 hPa"),
        QT_TRANSLATE_NOOP ("Ensemble", "Precipitation"),
    };
    return QCoreApplication::translate ("Ensemble", names [quantity]);
}

QString Ensemble::valueText (int index, double value, bool withUnit)
{
    if (std::isnan (value))
        return QStringLiteral ("–");
    const Quantity &q = quantity (index);
    // (never "-0.0")
    const double rounded = std::round (value * std::pow (10, q.decimals)) / std::pow (10, q.decimals);
    QLocale locale;
    locale.setNumberOptions (QLocale::OmitGroupSeparator);
    const QString text = locale.toString (rounded == 0 ? 0 : rounded, 'f', q.decimals);
    return withUnit ? text + " " + QString::fromUtf8 (q.unit) : text;
}

//---------------------------------------------------------------------------
std::vector<int> Ensemble::forecastHours (int days)
{
    std::vector<int> hours;
    const int last = std::clamp (days, 1, MOST_DAYS) * 24;
    for (int h = 0; h <= last; h += h < LAST_WITH_STEP ? STEP : STEP_AFTER)
        hours.push_back (h);
    return hours;
}

//---------------------------------------------------------------------------
// Every total is a step between two hours, forwards adding it and backwards taking it away.
// The way with the fewest steps, and then with the shortest periods, is the most exact: every
// total is rounded in its file.
//---------------------------------------------------------------------------
double Ensemble::amountBetween (const std::vector<Total> &totals, int from, int to)
{
    struct Place
    {
        double cost = std::numeric_limits<double>::infinity ();
        double amount = 0;
        bool   isDone = false;
    };
    std::map<int, Place> places;
    places [from].cost = 0;
    for (;;) {
        // the nearest one not done yet: they are a few dozens
        auto next = places.end ();
        for (auto p = places.begin (); p != places.end (); ++p)
            if (! p->second.isDone && (next == places.end () || p->second.cost < next->second.cost))
                next = p;
        if (next == places.end ())
            return NOTHING;
        next->second.isDone = true;
        const int hour = next->first;
        const Place place = next->second;
        if (hour == to)
            // differences of rounded totals: less than nothing cannot fall
            return to >= from ? std::max (0.0, place.amount) : place.amount;
        for (const Total &total : totals) {
            if (std::isnan (total.amount) || total.from >= total.to
                    || (total.from != hour && total.to != hour))
                continue;
            const bool isForwards = total.from == hour;
            Place &other = places [isForwards ? total.to : total.from];
            const double cost = place.cost + 1000 + (total.to - total.from);
            if (cost < other.cost) {
                other.cost = cost;
                other.amount = place.amount + (isForwards ? total.amount : -total.amount);
            }
        }
    }
}

std::vector<double> Ensemble::precipitation (const std::vector<Total> &totals,
                                             const std::vector<int> &hours, Precipitation kind)
{
    std::vector<double> values;
    for (size_t k = 0; k < hours.size (); k++) {
        if (kind == SINCE_START)
            values.push_back (totals.empty () ? NOTHING
                                              : amountBetween (totals, hours.front (), hours [k]));
        else
            values.push_back (k == 0 ? NOTHING : amountBetween (totals, hours [k-1], hours [k]));
    }
    return values;
}

//---------------------------------------------------------------------------
bool Ensemble::Line::isEmpty () const
{
    return std::all_of (values.begin (), values.end (),
                        [] (double v) { return std::isnan (v); });
}

void Ensemble::Chart::computeMean ()
{
    mean.assign (hours.size (), NOTHING);
    expected.assign (hours.size (), 0);
    for (size_t k = 0; k < hours.size (); k++) {
        double sum = 0;
        for (const Line &line : lines) {
            if (hours [k] > line.lastHour)
                continue;
            expected [k] ++;
            sum += line.values [k];         // NOTHING if one is missing
        }
        if (expected [k] >= 2)              // of one model alone it is not a mean
            mean [k] = sum / expected [k];
    }
}

bool Ensemble::Chart::isMeanJoined (size_t index) const
{
    return index > 0 && expected [index] == expected [index-1]
        && ! std::isnan (mean [index]) && ! std::isnan (mean [index-1]);
}
