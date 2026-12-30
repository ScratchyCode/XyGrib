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

#include "tst_dispersion.h"

#include <QTemporaryDir>
#include <cmath>
#include <random>

#include "Dispersion.h"
#include "EnsembleServers.h"
#include "GribReader.h"

using namespace Dispersion;
using EnsembleServers::near;

namespace {

using Field = std::vector<float>;

Grid gridOf (double west, double south, int columns, int rows)
{
    Grid grid;
    grid.west = west;
    grid.south = south;
    grid.columns = columns;
    grid.rows = rows;
    return grid;
}
Field field (const Grid &grid, const std::function<double (double lon, double lat)> &f)
{
    Field values;
    for (int j = 0; j < grid.rows; j++)
        for (int i = 0; i < grid.columns; i++)
            values.push_back (float (f (grid.lon (i), grid.lat (j))));
    return values;
}
// Sigma changes from place to place, as in the real one
double sigmaAt (double lon, double lat)
{
    return 5 + 0.1 * (lat - 30) + 0.02 * lon;
}
Comparison compareAll (const std::vector<Field> &values, const Grid &grid, const Field &sigma,
                       const std::vector<bool> &isExcluded = {})
{
    std::vector<int> models;
    for (size_t k = 0; k < values.size (); k++)
        models.push_back (int (k));
    return compare (models, values, grid, sigma, isExcluded);
}

std::shared_ptr<GribRecord> recordOf (const GribField &f)
{
    const QByteArray message = f.message ();
    const auto *bytes = reinterpret_cast<const unsigned char *> (message.constData ());
    auto records = GribReader::recordsOfMessage ({ bytes, bytes + message.size () });
    return records.empty () ? nullptr : std::shared_ptr<GribRecord> (std::move (records.front ()));
}

const Grid EUROPE = gridOf (-20, 30, 300, 150);

} // namespace

void TestDispersion::cleanup ()
{
    ModelRuns::clear ();
}

//===========================================================================
// Statistics
//===========================================================================
void TestDispersion::equalModels ()
{
    const Field one = field (EUROPE, [] (double lon, double lat) { return 1000 + lon - lat; });
    const Comparison c = compareAll ({ one, one, one }, EUROPE, field (EUROPE, sigmaAt));
    QCOMPARE (c.points, EUROPE.size ());
    QCOMPARE (c.chiSquare, 0.0);
    for (double d : c.fromMean)
        QCOMPARE (d, 0.0);
    for (double d : c.between)
        QCOMPARE (d, 0.0);
    QCOMPARE (*std::max_element (c.ratio.begin (), c.ratio.end ()), 0.f);
    QVERIFY (near (c.mean [0], 1000 - 20 - 30, 1e-3));
}

// Days taken at random: chi2 is 1, and the squared distance of two of them is 2
void TestDispersion::independentModels ()
{
    std::mt19937 random (7);
    std::normal_distribution<double> normal;
    for (int count : { 2, 3, 5 }) {
        std::vector<Field> values;
        for (int m = 0; m < count; m++)
            values.push_back (field (EUROPE, [&] (double lon, double lat) {
                return 1015 + sigmaAt (lon, lat) * normal (random); }));
        const Comparison c = compareAll (values, EUROPE, field (EUROPE, sigmaAt));
        QVERIFY2 (near (c.chiSquare, 1, 0.03), qPrintable (QString::number (c.chiSquare)));
        QVERIFY (near (c.distance (1, 0), 2, 0.05) && c.distance (0, 1) == c.distance (1, 0));
        QVERIFY (near (c.fromMean [0], (count - 1.0) / count, 0.04));
    }
}

void TestDispersion::distancesMakeTheChiSquare ()
{
    std::mt19937 random (3);
    std::normal_distribution<double> normal;
    for (int count : { 2, 3, 4 }) {
        std::vector<Field> values;
        for (int m = 0; m < count; m++)
            values.push_back (field (EUROPE, [&, m] (double lon, double) {
                return m * 2 + 0.1 * lon * m + normal (random); }));
        const Comparison c = compareAll (values, EUROPE, field (EUROPE, sigmaAt));
        double fromMean = 0, pairs = 0;
        for (size_t a = 0; a < size_t (count); a++) {
            fromMean += c.fromMean [a];
            for (size_t b = 0; b < a; b++)
                pairs += c.distance (a, b);
        }
        QVERIFY (near (fromMean, (count - 1) * c.chiSquare, 1e-6));
        QVERIFY (near (pairs, count * (count - 1) * c.chiSquare, 1e-6));
    }
}

// The same low, in another place for one model: they differ around both places
void TestDispersion::aLowThatOneModelMoves ()
{
    const auto low = [] (double x) {
        return field (EUROPE, [x] (double lon, double lat) {
            return 1015 - 30 * std::exp (-(std::pow (lon - x, 2) + std::pow (lat - 45, 2)) / 8); }); };
    const Comparison c = compareAll ({ low (0), low (0), low (15) }, EUROPE, field (EUROPE, sigmaAt));
    const auto at = [&c] (double lon, double lat) { return c.ratio [size_t (EUROPE.indexOf (lon, lat))]; };
    QVERIFY (at (0, 45) > 1.5 && at (15, 45) > 1.5);
    QVERIFY (at (7.5, 45) < 0.1 && at (30, 60) < 0.01);
    // the third one is the one that goes away, the others are the same
    QVERIFY (c.fromMean [2] > 3 * c.fromMean [0] && c.distance (0, 1) == 0);
    // less than the mean here, more there
    QVERIFY (c.differences [2][size_t (EUROPE.indexOf (15, 45))] < -15
             && c.differences [2][size_t (EUROPE.indexOf (0, 45))] > 15);
}

void TestDispersion::weightsOfTheLatitudes ()
{
    // They differ only in a row: it counts as much as its share of the area
    const Grid grid = gridOf (0, 59.5, 4, 3);
    const Field zero (size_t (grid.size ()), 0.f);
    Field other = zero;
    for (int i = 0; i < 4; i++)
        other [size_t (8 + i)] = 2;                 // 60 N
    const Comparison c = compareAll ({ zero, other }, grid, Field (size_t (grid.size ()), 1.f));
    const auto cosine = [] (double lat) { return std::cos (lat * M_PI / 180); };
    QVERIFY (near (c.chiSquare, 2 * cosine (60) / (cosine (59.5) + cosine (59.75) + cosine (60)), 1e-9));
    QVERIFY (near (c.distance (0, 1), 2 * c.chiSquare, 1e-9));
}

void TestDispersion::pointsLeftOut ()
{
    const Grid grid = gridOf (0, 40, 10, 10);
    const Field zero (100, 0.f), one (100, 1.f);
    Field other = zero;
    std::vector<bool> isExcluded (100, false);
    for (size_t k = 0; k < 20; k++) {
        isExcluded [k] = true;
        other [k] = 1000;
    }
    other [50] = std::numeric_limits<float>::quiet_NaN ();      // one model has nothing there
    const Comparison c = compareAll ({ zero, other }, grid, one, isExcluded);
    QCOMPARE (c.points, 79);
    QCOMPARE (c.chiSquare, 0.0);
    QVERIFY (std::isnan (c.ratio [0]) && std::isnan (c.spread [50]) && std::isnan (c.mean [50]));
    QCOMPARE (c.ratio [51], 0.f);
    // nothing left, or one model only: there is no number
    QVERIFY (std::isnan (compareAll ({ zero, other }, grid, one, std::vector<bool> (100, true)).chiSquare));
    QVERIFY (std::isnan (compareAll ({ zero }, grid, one).chiSquare));
}

// Without the file of the natural variability: hPa, and nothing that looks like chi2
void TestDispersion::withoutTheVariability ()
{
    const Grid grid = gridOf (0, 40, 10, 10);
    const Comparison c = compareAll ({ Field (100, 1010.f), Field (100, 1014.f) }, grid, {});
    QVERIFY (! c.isNormalized && c.ratio.empty ());
    QVERIFY (near (c.spread [5], std::sqrt (8), 1e-5));
    QVERIFY (near (std::sqrt (c.chiSquare), std::sqrt (8), 1e-5));
    QVERIFY (near (std::sqrt (c.distance (0, 1)), 4, 1e-5));
}

//===========================================================================
// Common grid
//===========================================================================
void TestDispersion::gridInTheDomain ()
{
    Grid grid = gridIn ({ 5.1, 40.1, 10.2, 45 });
    QCOMPARE (grid.west, 5.25);
    QCOMPARE (grid.south, 40.25);
    QCOMPARE (grid.area ().east, 10.0);
    QCOMPARE (grid.area ().north, 45.0);
    QCOMPARE (grid.indexOf (5.5, 40.25), 1);
    QCOMPARE (grid.indexOf (5, 40.25), -1);
    // never beyond ICON-EU
    grid = gridIn ({ -90, -10, 100, 90 });
    QCOMPARE (grid.west, -23.5);
    QCOMPARE (grid.area ().east, 62.5);
    QCOMPARE (grid.area ().north, 70.5);
    QCOMPARE (gridIn ({ -80, 10, -60, 20 }).size (), 0);
}

// The cells of ICON-EU: the mean over the common one, not the value in the middle
void TestDispersion::finerGridsAreAveraged ()
{
    GribField f;
    f.run = EnsembleServers::RUN;
    f.center = 78;
    f.process = 2;
    f.west = 0;
    f.south = 40;
    f.step = 0.0625;
    f.ni = f.nj = 81;
    // a plane, and a detail from a point to the next one
    f.value = [] (double lon, double lat) {
        const int i = int (std::lround (lon / 0.0625));
        return 101500 + 100 * lon + 50 * (lat - 40) + (i % 2 ? 400 : -400); };
    const auto record = recordOf (f);
    QVERIFY (record != nullptr);
    const Grid grid = gridIn ({ 0, 40, 5, 45 });
    QCOMPARE (grid.size (), 21 * 21);
    const Field values = onGrid (*record, Ensemble::PRESSURE, grid);
    for (double lon : { 1.0, 1.25, 4.75 })
        QVERIFY (near (values [size_t (grid.indexOf (lon, 42))], 1015 + lon + 1, 0.01));
    // at the border there is only half of it
    QVERIFY (! std::isnan (values [0]));
}

void TestDispersion::sameGridIsRead ()
{
    GribField f;
    f.run = EnsembleServers::RUN;
    f.value = [] (double lon, double lat) { return 101500 + 1000 * std::sin (lon * 40 + lat * 70); };
    const auto record = recordOf (f);
    QVERIFY (record != nullptr);
    const Grid grid = gridIn ({ 0, 40, 5, 45 });
    const Field values = onGrid (*record, Ensemble::PRESSURE, grid);
    for (int k : { 0, 17, 200, 440 })
        QVERIFY (near (values [size_t (k)],
                       f.value (grid.lon (k % grid.columns), grid.lat (k / grid.columns)) / 100, 0.01));
}

//===========================================================================
// Natural variability
//===========================================================================
static void write (const QString &name, const QByteArray &contents)
{
    QFile file (name);
    QVERIFY (file.open (QIODevice::WriteOnly));
    file.write (contents);
}
// sigma = month + 10 * quantity at the west border, one more at the east one
static QByteArray variabilityFile ()
{
    QByteArray text = "# a comment\n0 40 5 2 2\n";
    static const char * const names [] = { "pressure hPa", "temperature850 C", "geopotential500 dam" };
    for (int q = 0; q < 3; q++)
        for (int month = 1; month <= 12; month++) {
            text += QByteArray (names [q]) + " " + QByteArray::number (month) + "\n";
            const QByteArray low = QByteArray::number (month + 10*q), high = QByteArray::number (month + 10*q + 1);
            text += low + " " + high + "\n" + low + " " + high + "\n";
        }
    return text;
}

void TestDispersion::variabilityBetweenPointsAndMonths ()
{
    QTemporaryDir folder;
    write (folder.filePath ("variability-era5.txt"), variabilityFile ());
    const Climate climate (folder.path ());
    QVERIFY (climate.hasVariability () && ! climate.hasGround ());
    const Grid grid = gridOf (0, 40, 21, 21);
    const auto sigma = [&] (int quantity, int month, int day, double lon) {
        const QDateTime date (QDate (2027, month, day), QTime (0, 0), QTimeZone::utc ());
        return climate.sigma (quantity, date.toSecsSinceEpoch (), grid) [size_t (grid.indexOf (lon, 42))]; };
    QVERIFY (near (sigma (0, 6, 15, 0), 6, 0.05));
    QVERIFY (near (sigma (1, 6, 15, 2.5), 16.5, 0.05));
    QVERIFY (near (sigma (0, 7, 1, 0), 6.5, 0.05));             // half way
    QVERIFY (near (sigma (0, 1, 1, 0), 6.5, 0.3));              // between December and January
    // no mountains known: no point is left out
    const auto under = climate.isUnderground (Ensemble::PRESSURE, grid);
    QCOMPARE (std::count (under.begin (), under.end (), true), 0);
}

void TestDispersion::aWrongFileIsNotUsed ()
{
    QTemporaryDir folder;
    const QByteArray good = variabilityFile ();
    for (QByteArray text : { good.left (good.size () - 5), good + "1 2\n", QByteArray (good).replace ("12", "x"),
                             QByteArray (), QByteArray ("0 40 5 2 2\n") }) {
        write (folder.filePath ("variability-era5.txt"), text);
        QVERIFY (! Climate (folder.path ()).hasVariability ());
    }
    QVERIFY (Climate (folder.path ()).sigma (0, 0, EUROPE).empty ());
}

void TestDispersion::filesOfTheProgram ()
{
    const Climate climate (XYGRIB_SOURCE_DIR "/data/ensemble");
    QVERIFY (climate.hasGround () && climate.hasVariability ());
    const Grid grid = gridIn (Ensemble::models () [size_t (Ensemble::indexOfModel ("ICON-EU"))].domain);
    const auto pressure = climate.isUnderground (Ensemble::PRESSURE, grid);
    const auto temperature = climate.isUnderground (Ensemble::TEMPERATURE_850, grid);
    const auto geopotential = climate.isUnderground (Ensemble::GEOPOTENTIAL_500, grid);
    const auto at = [&grid] (const std::vector<bool> &mask, double lon, double lat)
                                    { return bool (mask [size_t (grid.indexOf (lon, lat))]); };
    QVERIFY (at (pressure, 7.75, 46) && at (temperature, 7.75, 46));        // Alps
    QVERIFY (! at (geopotential, 7.75, 46));
    QVERIFY (! at (pressure, 9.5, 45.25) && ! at (pressure, 10, 38));       // Milan, sea
    // The weather changes more in winter than in summer, and more in the north
    const auto sigma = [&] (int quantity, int month, double lon, double lat) {
        const QDateTime date (QDate (2027, month, 15), QTime (0, 0), QTimeZone::utc ());
        return climate.sigma (quantity, date.toSecsSinceEpoch (), grid) [size_t (grid.indexOf (lon, lat))]; };
    QVERIFY (sigma (0, 1, 10, 60) > 1.5 * sigma (0, 7, 10, 60));
    QVERIFY (sigma (0, 1, 10, 60) > 1.3 * sigma (0, 1, 10, 36));
    QVERIFY (sigma (0, 1, 10, 45) > 5 && sigma (0, 1, 10, 45) < 15);        // hPa
    QVERIFY (sigma (1, 1, 10, 45) > 2 && sigma (1, 1, 10, 45) < 8);         // degrees
    QVERIFY (sigma (2, 1, 10, 45) > 5 && sigma (2, 1, 10, 45) < 20);        // dam
}

//===========================================================================
// In time, from the fields of the servers
//===========================================================================
void TestDispersion::fromThreeModelsToTwo ()
{
    using namespace EnsembleServers;
    FakeNetwork network;
    fill (network, 6, { PRESSURE });
    allHaveTheRun ({ "ECMWF", "GFS", "ICON-EU" });
    EnsembleDownload d (&network, nullptr);
    QVERIFY (download (d, { PRESSURE }, 6));
    QTemporaryDir nothing;
    const Climate climate (nothing.path ());
    const Grid grid = gridIn ({ 0, 35, 20, 50 });
    const std::vector<int> lastHours = d.lastHours (grid.area ()), hours = forecastHours (6);
    const auto list = compareInTime (d.store (), PRESSURE, hours, grid, lastHours, climate);
    QCOMPARE (list.size (), hours.size ());
    for (size_t k = 0; k < hours.size (); k++) {
        QCOMPARE (list [k].hour, hours [k]);
        QCOMPARE (list [k].models.size (), size_t (hours [k] <= 120 ? 3 : 2));
        // The models are one hPa apart (see weather ()): variance 1 with three, 0.5 with two
        QVERIFY2 (near (list [k].chiSquare, hours [k] <= 120 ? 1 : 0.5, 0.02),
                  qPrintable (QString ("%1 %2").arg (hours [k]).arg (list [k].chiSquare)));
        QCOMPARE (isJoined (list, k), k > 0 && hours [k] != 123);
        QVERIFY (list [k].spread.empty ());         // only the numbers
    }
    const Comparison c = compareAt (d.store (), PRESSURE, 24, grid, lastHours, climate);
    QCOMPARE (c.points, grid.size ());
    QVERIFY (near (c.differences [M_ICON][0], 1, 0.02) && near (c.spread [0], 1, 0.02));
    QCOMPARE (c.chiSquare, list [8].chiSquare);

    // One model alone, or none (its fields are still to come): no number, but the same shape
    for (int count : { 0, 1 }) {
        std::vector<int> alone (3, 0);
        if (count == 1)
            alone [M_GFS] = 240;
        const Comparison one = compareAt (d.store (), PRESSURE, 24, grid, alone, climate);
        QCOMPARE (one.points, 0);
        QVERIFY (std::isnan (one.chiSquare));
        QCOMPARE (one.models.size (), size_t (count));
        QCOMPARE (one.fromMean.size (), size_t (count));
        QCOMPARE (one.between.size (), size_t (count * count));
    }
}

QTEST_MAIN (TestDispersion)
