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


#ifndef DISPERSION_H
#define DISPERSION_H

#include <QString>
#include <array>
#include <ctime>
#include <vector>

#include "Ensemble.h"

class EnsembleStore;
class GribRecord;

//---------------------------------------------------------------------------
// How much the models differ over an area, at a time (menu Ensemble, "Dispersion matrix").
// No window here.
//
// M models, N points of a common grid. X is the matrix of the anomalies: for the model m and
// the point i
//      X_mi = sqrt (w_i) (x_mi - mean_i) / sigma_i
// where w_i is the share of the area of the point (all together 1) and sigma_i its natural
// variability in that season. The dispersion matrix, transpose (X) X, would have N x N
// elements: only its diagonal is needed, the variance at each point.
//---------------------------------------------------------------------------
namespace Dispersion
{
// Nothing about precipitation: its natural variability is not that of a normal distribution.
const int QUANTITIES = Ensemble::PRECIPITATION;

// The common grid: that of ECMWF and GFS.
const double STEP = 0.25;
struct Grid
{
    double west = 0, south = 0;
    int    columns = 0, rows = 0;
    int    size () const        {return columns * rows;}
    double lon (int i) const    {return west + i * STEP;}
    double lat (int j) const    {return south + j * STEP;}
    GeoArea area () const       {return {west, south, lon (columns-1), lat (rows-1)};}
    bool   operator == (const Grid &other) const
        {return west == other.west && south == other.south && columns == other.columns && rows == other.rows;}
    // The nearest point, -1: outside
    int    indexOf (double lon, double lat) const;
};
// The part of an area where all the models are; without points: too small, or outside.
Grid gridIn (const GeoArea &area);

// The values of a model on the common grid, in the unit shown. Those of a finer grid are the
// mean around each point: its details do not count as a difference.
std::vector<float> onGrid (const GribRecord &record, int quantity, const Grid &grid);

//---------------------------------------------------------------------------
// Natural variability of the season, and height of the ground: from files of the program.
//---------------------------------------------------------------------------
class Climate
{
    public:
        explicit Climate (const QString &directory);
        static const Climate &ofTheProgram ();

        bool hasVariability () const    {return ! variability.values.empty ();}
        bool hasGround () const         {return ! ground.values.empty ();}
        // Between the points and between the months (the middle of each of them); empty: the
        // file is not there.
        std::vector<float> sigma (int quantity, time_t date, const Grid &grid) const;
        // The points where a quantity has no meaning, because the ground is higher.
        std::vector<bool> isUnderground (int quantity, const Grid &grid) const;
        // Metres; 0: no point is left out.
        static double highestGround (int quantity);

    private:
        struct Field
        {
            double west = 0, south = 0, step = 1;
            int    columns = 0, rows = 0;
            std::vector<float> values;              // one field after the other
            double at (int field, double lon, double lat) const;
        };
        Field variability;                          // quantity * 12 + month
        Field ground;
        static Field read (const QString &fileName, bool hasTitles);
};

//---------------------------------------------------------------------------
// The models at a time.
//---------------------------------------------------------------------------
struct Comparison
{
    int    hour = 0;
    bool   isNormalized = false;        // with the natural variability, or in the unit shown
    int    points = 0;                  // those used
    std::vector<int> models;            // in Ensemble::models (), those with a value
    // Of each point; NOTHING where one of the models has no value, or underground.
    std::vector<float> mean;
    std::vector<float> spread;          // standard deviation, in the unit shown
    std::vector<float> ratio;           // the same divided by the natural one, or empty
    std::vector<std::vector<float>> differences;    // of each model from the mean

    // chi2 = sum of w_i spread_i^2 / sigma_i^2: 0 equal models, 1 as different as two days
    // of the season taken at random. A statistic, not a test. Not normalized: the mean
    // variance, in the square of the unit.
    double chiSquare = Ensemble::NOTHING;
    std::vector<double> fromMean;       // of each model: sum over the points of X_mi^2
    std::vector<double> between;        // of each pair: sum of (X_ai - X_bi)^2, models x models

    double distance (size_t a, size_t b) const {return between [a * models.size () + b];}
};
// values: of each model, on the grid. sigma can be empty. The fields of the points are not
// kept if they are not wanted.
Comparison compare (const std::vector<int> &models, const std::vector<std::vector<float>> &values,
                    const Grid &grid, const std::vector<float> &sigma,
                    const std::vector<bool> &isExcluded, bool keepFields = true);

// From the fields downloaded. lastHours: see EnsembleStore::chart ().
Comparison compareAt (const EnsembleStore &store, int quantity, int hour, const Grid &grid,
                      const std::vector<int> &lastHours, const Climate &climate,
                      bool keepFields = true);
// One for each hour, without the fields of the points. known: those of the same grid and run
// calculated before; the ones that had all the models are still good.
std::vector<Comparison> compareInTime (const EnsembleStore &store, int quantity,
                      const std::vector<int> &hours, const Grid &grid,
                      const std::vector<int> &lastHours, const Climate &climate,
                      const std::vector<Comparison> &known = {});
// The curve goes from a time to the next one only if the models are the same.
bool isJoined (const std::vector<Comparison> &comparisons, size_t index);
}

#endif
