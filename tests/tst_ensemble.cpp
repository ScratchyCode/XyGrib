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


#include "tst_ensemble.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <cmath>

#include "EnsembleDownload.h"
#include "EnsembleServers.h"
#include "GribReader.h"

using namespace Ensemble;
using namespace EnsembleServers;

//---------------------------------------------------------------------------
void TestEnsemble::cleanup ()
{
    ModelRuns::clear ();
}

//---------------------------------------------------------------------------
void TestEnsemble::hoursOfTheComparison ()
{
    const std::vector<int> five = forecastHours (5), ten = forecastHours (10);
    QCOMPARE (five.size (), size_t (41));
    QCOMPARE (five.back (), 120);
    QCOMPARE (ten.back (), 240);
    for (size_t k = 1; k < ten.size (); k++)
        QCOMPARE (ten [k] - ten [k-1], ten [k] <= 144 ? 3 : 6);
}

//---------------------------------------------------------------------------
void TestEnsemble::precipitationOfAnyPeriod ()
{
    // since the start
    const std::vector<Total> start { {0,3,1}, {0,6,1.5}, {0,9,4} };
    QCOMPARE (amountBetween (start, 0, 9), 4.0);
    QCOMPARE (amountBetween (start, 3, 6), 0.5);
    QCOMPARE (amountBetween (start, 3, 9), 3.0);
    // of the last three or six hours, as GFS does, the only ones there
    const std::vector<Total> parts { {0,3,1}, {0,6,1.5}, {6,9,2.5}, {6,12,3} };
    QCOMPARE (amountBetween (parts, 9, 12), 0.5);
    QCOMPARE (amountBetween (parts, 0, 12), 4.5);
    QCOMPARE (amountBetween (parts, 3, 9), 3.0);
    // rounded in the files: never less than nothing
    QCOMPARE (amountBetween ({ {0,3,1.01}, {0,6,1} }, 3, 6), 0.0);
    // the total written comes before a sum of rounded parts
    QCOMPARE (amountBetween ({ {0,3,1}, {3,6,1}, {0,6,2.1} }, 0, 6), 2.1);
}

void TestEnsemble::precipitationWithAHole ()
{
    // Without 6-9 what comes after it is not known...
    const std::vector<int> hours { 0, 3, 6, 9, 12, 15 };
    const std::vector<Total> parts { {0,3,1}, {3,6,1}, {9,12,1}, {12,15,2} };
    const std::vector<double> total = precipitation (parts, hours, SINCE_START);
    QCOMPARE (total [2], 2.0);
    for (size_t k = 3; k < 6; k++)
        QVERIFY (std::isnan (total [k]));
    const std::vector<double> each = precipitation (parts, hours, EACH_INTERVAL);
    QVERIFY (std::isnan (each [0]) && std::isnan (each [3]));
    QCOMPARE (each [4], 1.0);
    QCOMPARE (each [5], 2.0);
    // ...unless the model tells the total since the start
    const std::vector<Total> start { {0,3,1}, {0,6,2}, {0,12,5} };
    const std::vector<double> known = precipitation (start, hours, SINCE_START);
    QVERIFY (std::isnan (known [3]));
    QCOMPARE (known [4], 5.0);
}

void TestEnsemble::hourlyTotalsMakeTheOfThreeHours ()
{
    std::vector<Total> hourly, sinceStart;
    double sum = 0;
    for (int h = 0; h < 24; h++) {
        const double rain = 0.3 * (h % 5);
        hourly.push_back ({ h, h+1, rain });
        sinceStart.push_back ({ 0, h+1, sum += rain });
    }
    for (int h = 0; h < 24; h += 3)
        QVERIFY (near (amountBetween (hourly, h, h+3), amountBetween (sinceStart, h, h+3), 1e-9));
}

//---------------------------------------------------------------------------
void TestEnsemble::meanOnlyOfAllTheModels ()
{
    Chart chart;
    chart.hours = { 0, 3, 6 };
    chart.lines = { { M_ECMWF, 240, { 1, 2, 3 } }, { M_GFS, 240, { 2, NOTHING, 5 } },
                    { M_ICON, 120, { 3, 4, 7 } } };
    chart.computeMean ();
    QCOMPARE (chart.mean [0], 2.0);
    QVERIFY (std::isnan (chart.mean [1]));
    QCOMPARE (chart.mean [2], 5.0);
    QVERIFY (! chart.isMeanJoined (1) && ! chart.isMeanJoined (2));
    // of one model it would be the model
    chart.lines.resize (1);
    chart.computeMean ();
    QVERIFY (std::isnan (chart.mean [0]));
}

void TestEnsemble::meanStopsWithTheModels ()
{
    Chart chart;
    chart.hours = { 117, 120, 123, 126 };
    chart.lines = { { M_ECMWF, 240, { 1, 1, 1, 1 } }, { M_GFS, 240, { 2, 2, 2, 2 } },
                    { M_ICON, 120, { 9, 9, NOTHING, NOTHING } } };
    chart.computeMean ();
    QCOMPARE (chart.expected, (std::vector<int> { 3, 3, 2, 2 }));
    QCOMPARE (chart.mean [1], 4.0);
    QCOMPARE (chart.mean [2], 1.5);
    QVERIFY (chart.isMeanJoined (1));
    QVERIFY (! chart.isMeanJoined (2));         // three models before, two after
    QVERIFY (chart.isMeanJoined (3));
}

//---------------------------------------------------------------------------
// What the panel tells is what the map shows with the file of that model open.
void TestEnsemble::sameValuesAsTheFileOpen_data ()
{
    QTest::addColumn<int> ("model");
    for (const Model &model : models ())
        QTest::newRow (model.name) << indexOfModel (model.name);
}
void TestEnsemble::sameValuesAsTheFileOpen ()
{
    QFETCH (int, model);
    QTemporaryDir folder;
    QFile file (folder.filePath ("model.grb"));
    QVERIFY (file.open (QIODevice::WriteOnly));
    EnsembleStore store;
    store.setRun (RUN);
    const GeoArea area = EnsembleDownload::areaAround (LON, LAT);
    GribCropper cropper (area);
    for (int q = 0; q < QUANTITIES; q++)
        for (int hour : forecastHours (1)) {
            const QByteArray messages = messagesOf (model, q, hour);
            file.write (messages);
            QVERIFY (store.add (model, area, EnsembleStore::prepare (messages, cropper, RUN)));
        }
    file.close ();
    GribReader reader;
    reader.openFile (file.fileName (), 1);
    QVERIFY (reader.isOk ());

    std::vector<int> lastHours (models ().size (), 0);
    lastHours [size_t (model)] = 24;
    for (int q = 0; q < QUANTITIES; q++) {
        const Chart chart = store.chart (q, LON, LAT, 1, lastHours, EACH_INTERVAL);
        QCOMPARE (chart.lines.size (), size_t (1));
        for (size_t k = 0; k < chart.hours.size (); k++) {
            const int hour = chart.hours [k];
            const double value = chart.lines.front ().values [k];
            if (q == PRECIPITATION && k == 0) {
                QVERIFY (std::isnan (value));
                continue;
            }
            const double shown = reader.getDateInterpolatedValue (quantity (q).code, LON, LAT,
                                                RUN.addSecs (hour*3600).toSecsSinceEpoch ());
            QVERIFY (GribDataIsDef (shown));
            if (q == PRECIPITATION)         // the map shows mm/h
                QVERIFY2 (near (value, shown * 3, 2e-4), qPrintable (QString ("%1 %2 %3")
                                                    .arg (hour).arg (value).arg (shown*3)));
            else {
                QCOMPARE (value, quantity (q).fromRecord (shown));
                QVERIFY (near (value, quantity (q).fromRecord (weather (model, q, hour, hour,
                                                                        LON, LAT)), 0.01));
            }
        }
    }
}

// The two totals of GFS at the same hour do not get mixed up.
void TestEnsemble::totalsOfTheMessageAreRead ()
{
    EnsembleStore store;
    store.setRun (RUN);
    const GeoArea area = EnsembleDownload::areaAround (LON, LAT);
    GribCropper cropper (area);
    for (int hour : { 3, 6, 9, 12 })
        store.add (M_GFS, area, EnsembleStore::prepare (messagesOf (M_GFS, PRECIPITATION, hour),
                                                      cropper, RUN));
    const std::vector<Total> totals = store.totals (M_GFS, LON, LAT);
    QCOMPARE (totals.size (), size_t (6));      // (up to 6 the two are the same one)
    for (const Total &total : totals)
        QVERIFY (near (total.amount, weather (M_GFS, PRECIPITATION, total.from, total.to, LON, LAT),
                       1e-4));
    const Chart chart = store.chart (PRECIPITATION, LON, LAT, 1, { 0, 240, 0 }, SINCE_START);
    QVERIFY (near (chart.lines.front ().values [4],
                   weather (M_GFS, PRECIPITATION, 0, 12, LON, LAT), 1e-4));
}

//---------------------------------------------------------------------------
void TestEnsemble::onlyWhatIsMissingIsDownloaded ()
{
    FakeNetwork network;
    fill (network, 1, { PRESSURE, TEMPERATURE_850 });
    allHaveTheRun ({ "ECMWF", "GFS", "ICON-EU" });
    EnsembleDownload d (&network, nullptr);
    EnsembleDownload::Request request { { PRESSURE }, 1, EnsembleDownload::areaAround (LON, LAT) };
    for (qint64 b : d.missingBytes (request))
        QVERIFY (b > 0);
    QVERIFY (download (d, { PRESSURE }, 1));
    QVERIFY2 (d.problems ().isEmpty (), qPrintable (d.problems ().join (" ")));
    // 9 hours: an index and a part of file, an answer, a file; and the cells of ICON-EU
    QCOMPARE (network.asked.size (), qsizetype (9*4 + 2));
    QVERIFY (network.asked.filter ("85000").isEmpty ());
    QVERIFY (network.asked.filter ("var_TMP").isEmpty ());
    const Chart chart = d.store ().chart (PRESSURE, LON, LAT, 1, d.lastHours (request.area));
    QCOMPARE (chart.lines.size (), size_t (3));
    for (size_t k = 0; k < chart.hours.size (); k++) {
        double sum = 0;
        for (int model : { M_ECMWF, M_GFS, M_ICON })
            sum += quantity (PRESSURE).fromRecord (weather (model, PRESSURE, 0, chart.hours [k],
                                                            LON, LAT));
        QVERIFY (near (chart.mean [k], sum/3, 0.001));
    }

    // Another chart: only its fields. The cells are known already.
    network.asked.clear ();
    QVERIFY (download (d, { PRESSURE, TEMPERATURE_850 }, 1));
    // (GFS had sent it with the pressure: what comes is not thrown away)
    QCOMPARE (network.asked.size (), qsizetype (9*3));
    QVERIFY (network.asked.filter ("PMSL").isEmpty () && network.asked.filter ("PRMSL").isEmpty ());
    // Another point of Europe: nothing at all
    network.asked.clear ();
    request.quantities = { PRESSURE, TEMPERATURE_850 };
    request.area = EnsembleDownload::areaAround (-4, 48);
    for (qint64 b : d.missingBytes (request))
        QCOMPARE (b, qint64 (0));
    QVERIFY (download (d, { PRESSURE, TEMPERATURE_850 }, 1, -4, 48));
    QVERIFY (network.asked.isEmpty ());
    QVERIFY (! d.store ().chart (PRESSURE, -4, 48, 1, d.lastHours (request.area)).lines.empty ());
}

void TestEnsemble::farFromEuropeTwoModelsAreLeft ()
{
    const GeoArea ocean = EnsembleDownload::areaAround (-40, 30);
    QCOMPARE (EnsembleDownload::modelsFor (ocean), (std::vector<int> { M_ECMWF, M_GFS }));
    QCOMPARE (EnsembleDownload::modelsFor (EnsembleDownload::areaAround (LON, LAT)),
              (std::vector<int> { M_ECMWF, M_GFS, M_ICON }));
    // longitudes written in another way
    QVERIFY (EnsembleStore::contains (EnsembleDownload::areaAround (LON + 360, LAT),
                                      { LON, LAT, LON, LAT }));
}

void TestEnsemble::aSilentServerDoesNotStopTheOthers ()
{
    FakeNetwork network;
    fill (network, 1, { PRESSURE });
    network.silent << "nomads";
    allHaveTheRun ({ "ECMWF", "GFS", "ICON-EU" });
    EnsembleDownload d (&network, nullptr);
    QVERIFY (download (d, { PRESSURE }, 1));
    QCOMPARE (d.problems ().size (), qsizetype (1));
    QVERIFY (d.problems ().first ().contains ("GFS"));
    const Chart chart = d.store ().chart (PRESSURE, LON, LAT, 1,
                                d.lastHours (EnsembleDownload::areaAround (LON, LAT)));
    QCOMPARE (chart.lines.size (), size_t (2));
    QCOMPARE (chart.expected.front (), 2);
    QVERIFY (! std::isnan (chart.mean.front ()));
}

void TestEnsemble::aFieldThatIsNotThere ()
{
    FakeNetwork network;
    fill (network, 1, { PRESSURE });
    network.files.erase ("/p/PMSL/r/2026-12-30T00%3A00/s/PT006H");
    network.files.erase ("0000-12h-oper-fc.index");
    allHaveTheRun ({ "ECMWF", "GFS", "ICON-EU" });
    EnsembleDownload d (&network, nullptr);
    QVERIFY (download (d, { PRESSURE }, 1));
    QCOMPARE (d.problems ().size (), qsizetype (2));
    const Chart chart = d.store ().chart (PRESSURE, LON, LAT, 1,
                                d.lastHours (EnsembleDownload::areaAround (LON, LAT)));
    QCOMPARE (chart.lines.size (), size_t (3));
    QVERIFY (std::isnan (chart.lines [M_ICON].values [2]) && std::isnan (chart.mean [2]));
    QVERIFY (std::isnan (chart.lines [M_ECMWF].values [4]) && std::isnan (chart.mean [4]));
    QVERIFY (! std::isnan (chart.mean [3]) && ! chart.isMeanJoined (3));
    // The next time only what lacks is asked again
    network.asked.clear ();
    fill (network, 1, { PRESSURE });
    QVERIFY (download (d, { PRESSURE }, 1));
    QCOMPARE (network.asked.size (), qsizetype (3));
    QVERIFY (d.problems ().isEmpty ());
}

void TestEnsemble::downloadCancelled ()
{
    FakeNetwork network;
    fill (network, 1, { PRESSURE });
    allHaveTheRun ({ "ECMWF", "GFS", "ICON-EU" });
    EnsembleDownload d (&network, nullptr);
    QSignalSpy finished (&d, &EnsembleDownload::finished);
    const auto stopSoon = connect (&d, &EnsembleDownload::progress, &d, [&d] (int done) {
        if (done >= 5)
            d.cancel (); });
    d.setHurried (true);
    d.start ({ { PRESSURE }, 1, EnsembleDownload::areaAround (LON, LAT) });
    QVERIFY (! finished.isEmpty () || finished.wait (20000));
    QCOMPARE (finished.size (), qsizetype (1));
    QVERIFY (! finished.first ().first ().toBool () && ! d.isRunning ());
    // and then again, to the end
    disconnect (stopSoon);
    QVERIFY (download (d, { PRESSURE }, 1));
    QCOMPARE (d.store ().chart (PRESSURE, LON, LAT, 1, d.lastHours (EnsembleDownload::areaAround
                                                    (LON, LAT))).lines.size (), size_t (3));
}

// The last one of 00 or 12 UTC that all of them have.
void TestEnsemble::sameRunForAll ()
{
    const auto runs = [] (const QString &name, const QList<int> &hoursBefore) {
        QList<ModelRun> list;
        for (int h : hoursBefore) {
            ModelRun r;
            r.time = RUN.addSecs (-h*3600);
            r.state = ModelRun::Complete;
            list << r;
        }
        ModelRuns::store (name, list);
    };
    FakeNetwork network;
    EnsembleDownload d (&network, nullptr);
    const std::vector<int> all { M_ECMWF, M_GFS, M_ICON };
    QVERIFY (! d.commonRun (all).isValid ());
    runs ("ECMWF", { 12, 18, 24 });
    runs ("GFS", { -6, 0, 6, 12, 24 });
    runs ("ICON-EU", { -6, 0, 6, 12, 18, 24 });
    QCOMPARE (d.commonRun (all), RUN.addSecs (-12*3600));
    QCOMPARE (d.commonRun ({ M_GFS, M_ICON }), RUN);
    // One that does not answer does not count
    ModelRuns::clear ();
    runs ("GFS", { 0, 12 });
    runs ("ICON-EU", { 0, 12 });
    QCOMPARE (d.commonRun (all), RUN);
}

QTEST_MAIN (TestEnsemble)
