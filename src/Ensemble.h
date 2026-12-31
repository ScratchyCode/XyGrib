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


#ifndef ENSEMBLE_H
#define ENSEMBLE_H

#include <QString>
#include <limits>
#include <vector>

#include "DataDefines.h"
#include "GridWindow.h"

//---------------------------------------------------------------------------
// The comparison of different models (menu Ensemble): what is compared, and the
// calculations at one point. No window and no network here.
//
// A new model is a line of models (), a new quantity a line of quantities (): the
// download, the panels and the charts take them from there.
//---------------------------------------------------------------------------
namespace Ensemble
{
const double NOTHING = std::numeric_limits<double>::quiet_NaN ();       // a missing value

struct Model
{
    const char *name;               // that of GribProvider::forModel ()
    GeoArea     domain;
    bool isWorld () const {return domain.east - domain.west >= 360;}
    bool covers (double lon, double lat) const;
};
const std::vector<Model> &models ();
int indexOfModel (const char *name);        // -1: it is not there

struct Quantity
{
    const char *request{};            // the word of GribRequestParams::atmParams
    DataCode    code;               // of the records
    double      factor{}, offset{};     // from the unit of the records to the one shown
    const char *unit{};
    int         decimals{};
    double      isolines{};           // step on a map, in the unit shown
    bool        isAccumulated{};      // the total of a period, or the value of a moment
    double      fromRecord (double value) const {return value*factor + offset;}
};
enum { PRESSURE, TEMPERATURE_850, GEOPOTENTIAL_500, PRECIPITATION, QUANTITIES };
const Quantity &quantity (int index);
QString name (int quantity);                // "Pressure at sea level"
QString valueText (int quantity, double value, bool withUnit = true);

// The hours of the forecast that are compared: every three, and every six when one of the
// models has nothing in between.
const int STEP = 3, LAST_WITH_STEP = 144, STEP_AFTER = 6;
const int MOST_DAYS = 10;
std::vector<int> forecastHours (int days);

//---------------------------------------------------------------------------
// Precipitation. The models publish totals of different periods: since the start of the
// run, or since some hours before. Hours of the forecast.
//---------------------------------------------------------------------------
struct Total
{
    int    from, to;
    double amount;
};
// What falls between two hours, from sums and differences of the totals known. NOTHING: they
// do not tell it.
double amountBetween (const std::vector<Total> &totals, int from, int to);

//---------------------------------------------------------------------------
// The chart of a quantity at a point: a line for each model, and their mean.
//---------------------------------------------------------------------------
struct Line
{
    int model;                      // in models ()
    int lastHour;                   // of its forecast
    std::vector<double> values;     // one for each hour of the chart, or NOTHING
    bool isEmpty () const;
};

struct Chart
{
    int quantity = 0;
    std::vector<int>    hours;
    std::vector<Line>   lines;      // the models that have something here
    std::vector<double> mean;       // only where all the models expected have a value
    std::vector<int>    expected;   // how many models should be there at each hour

    void computeMean ();            // of the lines: also expected
    // The mean is not drawn from an hour to the next one when it is not of the same models.
    bool isMeanJoined (size_t index) const;     // to the previous hour
};

enum Precipitation { SINCE_START, EACH_INTERVAL };
std::vector<double> precipitation (const std::vector<Total> &totals, const std::vector<int> &hours,
                                   Precipitation kind);
}

#endif
