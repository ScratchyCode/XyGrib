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

#include "tst_gribondemand.h"

#include <cstring>

#include <zlib.h>

#include "DataPointInfo.h"
#include "GribFile.h"
#include "GribReader.h"
#include "MapsLoading.h"

namespace {

QString dataFile (const QString &name)
{
    return QStringLiteral (XYGRIB_SOURCE_DIR "/tests/data/") + name;
}
QByteArray contents (const QString &fileName)
{
    QFile file (fileName);
    return file.open (QIODevice::ReadOnly) ? file.readAll () : QByteArray ();
}
bool write (const QString &fileName, const QByteArray &data)
{
    QFile file (fileName);
    return file.open (QIODevice::WriteOnly) && file.write (data) == data.size ();
}
// The whole of a compressed file is in memory from the beginning.
QString compressed (const QString &fileName, const QTemporaryDir &folder)
{
    const QString target = folder.filePath ("all.gz");
    const QByteArray data = contents (fileName);
    gzFile file = gzopen (qPrintable (target), "wb");
    const bool isWritten = file && gzwrite (file, data.constData (), data.size ()) == data.size ();
    return file && gzclose (file) == Z_OK && isWritten ? target : QString ();
}

std::vector<GribRecord *> allRecords (GribReader &reader)
{
    std::vector<GribRecord *> records;
    for (const DataCode &code : reader.getAllDataCode ())
        for (time_t date : reader.getListDates ())
            if (GribRecord *record = reader.getRecord (code, date))
                records.push_back (record);
    return records;
}
bool sameValue (double a, double b)     // (not a number is not equal to itself)
{
    return std::memcmp (&a, &b, sizeof a) == 0;
}

} // namespace

//---------------------------------------------------------------------------
void TestGribOnDemand::sameValuesAsInMemory_data ()
{
    QTest::addColumn<QString> ("name");
    for (const char *name : { "icon2i.grb", "iconeu.grb", "global.grb", "global2.grb",
                              "packings.grb", "sailing.grb", "sailing_hole.grb", "storm.grb" })
        QTest::newRow (name) << name;
}
void TestGribOnDemand::sameValuesAsInMemory ()
{
    QFETCH (QString, name);
    QTemporaryDir folder;
    GribReader now, before;
    now.openFile (dataFile (name), 1);
    before.openFile (compressed (dataFile (name), folder), 1);
    QVERIFY (now.isOk () && before.isOk ());
    for (GribReader *reader : { &now, &before }) {
        reader->interpolateMissingRecords ();
        reader->copyMissingWaveRecords ();
        reader->copyFirstCumulativeRecord ();
    }
    QVERIFY (now.getListDates () == before.getListDates ());
    QVERIFY (now.getAllDataCode () == before.getAllDataCode ());
    const auto records = allRecords (now), expected = allRecords (before);
    QCOMPARE (records.size (), expected.size ());
    QVERIFY (! records.empty ());
    for (size_t k = 0; k < records.size (); k++) {
        const GribRecord &a = *records [k], &b = *expected [k];
        QCOMPARE (a.getNi (), b.getNi ());
        QCOMPARE (a.getNj (), b.getNj ());
        QCOMPARE (a.getXmin (), b.getXmin ());
        QCOMPARE (a.getYmax (), b.getYmax ());
        for (int j = 0; j < a.getNj (); j++)
            for (int i = 0; i < a.getNi (); i++)
                QVERIFY (sameValue (a.getValue (i, j), b.getValue (i, j)));
    }
}

//---------------------------------------------------------------------------
void TestGribOnDemand::nothingIsReadBeforeItIsNeeded ()
{
    GribReader reader;
    reader.openFile (dataFile ("icon2i.grb"), 1);
    reader.interpolateMissingRecords ();
    const auto records = allRecords (reader);
    for (const GribRecord *record : records)
        for (const auto &source : record->getSources ())
            QVERIFY (! source->isInMemory ());
    const auto values = records.front ()->getValues ();
    records.front ()->getValue (0, 0);
    QVERIFY (values->isInMemory ());
    QVERIFY (GribStore::ofThisThread ()->bytesInMemory () >= values->bytes ());
}

//---------------------------------------------------------------------------
void TestGribOnDemand::memoryHasALimit ()
{
    QTemporaryDir folder;
    GribReader reader, before;
    reader.openFile (dataFile ("icon2i.grb"), 1);
    before.openFile (compressed (dataFile ("icon2i.grb"), folder), 1);
    const auto records = allRecords (reader), expected = allRecords (before);
    const auto store = GribStore::ofThisThread ();
    const double one = records.front ()->getValues ()->bytes ();
    store->setLimit (6*one);
    for (int round = 0; round < 2; round++)
        for (size_t k = 0; k < records.size (); k++) {
            for (int i = 0; i < records [k]->getNi (); i++)
                QVERIFY (sameValue (records [k]->getValue (i, 3), expected [k]->getValue (i, 3)));
            QVERIFY (store->bytesInMemory () <= 6*one);
        }
    // The last ones used are still there, the first ones are not.
    QVERIFY (records.back ()->getValues ()->isInMemory ());
    QVERIFY (! records.front ()->getValues ()->isInMemory ());
    {
        // Other threads could be reading them.
        const GribStore::KeepAll keepAll;
        for (const GribRecord *record : records)
            record->getValue (0, 0);
        for (const GribRecord *record : records)
            QVERIFY (record->getValues ()->isInMemory ());
    }
    store->setLimit (0);
    reader.openFile (QString (), 0);
    before.openFile (QString (), 0);
    QCOMPARE (store->bytesInMemory (), 0.0);
}

//---------------------------------------------------------------------------
void TestGribOnDemand::valuesAroundAPoint_data ()
{
    QTest::addColumn<QString> ("name");
    QTest::addColumn<double> ("lon");
    QTest::addColumn<double> ("lat");
    QTest::newRow ("Mediterranean") << "sailing.grb" << 8.3 << 41.7;
    QTest::newRow ("world, middle") << "global2.grb" << 100.2 << 10.3;
    QTest::newRow ("world, seam")   << "global2.grb" << 359.9 << -20.3;
    QTest::newRow ("world, west")   << "global2.grb" << -0.2 << 89.7;
}
void TestGribOnDemand::valuesAroundAPoint ()
{
    QFETCH (QString, name);
    QFETCH (double, lon);
    QFETCH (double, lat);
    GribReader kept, whole;
    kept.openFile (dataFile (name), 1);
    whole.openFile (dataFile (name), 1);
    kept.interpolateMissingRecords ();
    whole.interpolateMissingRecords ();
    const auto records = allRecords (kept), expected = allRecords (whole);
    QVERIFY (! records.empty ());
    // A trip, with its points farther and farther
    for (int step = 0; step < 60; step++) {
        const double x = lon + 0.21*step, y = std::max (-88.0, lat - 0.13*step);
        for (size_t k = 0; k < records.size (); k++) {
            records [k]->keepAround (x, y);
            QVERIFY (records [k]->isKeptAround (x, y));
            for (const auto &source : records [k]->getSources ())
                QVERIFY (! source->isInMemory ());
            for (bool interpolate : { true, false }) {
                const double a = records [k]->getInterpolatedValue (x, y, interpolate);
                QVERIFY (sameValue (a, expected [k]->getInterpolatedValue (x, y, interpolate)));
            }
            for (const auto &source : records [k]->getSources ())
                QVERIFY (! source->isInMemory ());
        }
    }
}

//---------------------------------------------------------------------------
void TestGribOnDemand::onlyWhatIsReady ()
{
    GribReader reader;
    reader.openFile (dataFile ("icon2i.grb"), 1);
    const auto records = allRecords (reader);
    records [0]->getValue (0, 0);
    GribStore::OnlyReady ready;
    QVERIFY (sameValue (records [0]->getValue (1, 1), records [0]->getValue (1, 1)));
    QVERIFY (ready.missing.empty ());
    QCOMPARE (records [1]->getValue (1, 1), data_t (GRIB_NOTDEF));
    QCOMPARE (records [1]->getValue (2, 1), data_t (GRIB_NOTDEF));
    QCOMPARE (ready.missing.size (), size_t (1));
    QVERIFY (ready.missing.front ().values == records [1]->getValues ());
    QVERIFY (! records [1]->getValues ()->isInMemory ());
}

//---------------------------------------------------------------------------
void TestGribOnDemand::otherThreadsLoadTheMaps ()
{
    GribReader reader;
    reader.openFile (dataFile ("icon2i.grb"), 1);
    std::vector<GribStore::Values> maps;
    for (const GribRecord *record : allRecords (reader))
        maps.push_back (record->getValues ());
    const auto store = GribStore::ofThisThread ();
    QSignalSpy loaded (store.get (), &GribStore::signalLoaded);
    store->load (GribStore::WANTED, maps);
    QTRY_COMPARE (loaded.size (), int (maps.size ()));
    for (const auto &map : maps)
        QVERIFY (map->isInMemory ());
}

//---------------------------------------------------------------------------
void TestGribOnDemand::nextTimesAreLoadedAhead ()
{
    GribReader reader;
    reader.openFile (dataFile ("storm.grb"), 1);
    const std::set<time_t> all = reader.getListDates ();
    const std::vector<time_t> dates (all.begin (), all.end ());
    QVERIFY (dates.size () >= 8);
    const DataCode east (GRB_WIND_VX, LV_ABOV_GND, 10), north (GRB_WIND_VY, LV_ABOV_GND, 10);
    const auto isInMemory = [&] (const DataCode &code, size_t k) {
        const GribRecord *record = reader.getRecord (code, dates [k]);
        return record && record->getValues ()->isInMemory ();
    };
    // Only what is drawn
    uint32_t moment = GribValues::nextMoment ();
    reader.getRecord (east, dates [2])->getValue (0, 0);
    reader.getRecord (east, dates [2])->getValue (0, 1);
    reader.loadAhead (dates [2], moment);
    QTRY_VERIFY (isInMemory (east, 3) && isInMemory (east, 4) && isInMemory (east, 5));
    QVERIFY (! isInMemory (east, 6) && ! isInMemory (east, 1) && ! isInMemory (north, 3));
    // Backwards
    moment = GribValues::nextMoment ();
    for (int i : { 0, 1 }) {
        reader.getRecord (east, dates [1])->getValue (0, i);
        reader.getRecord (north, dates [1])->getValue (0, i);
    }
    reader.loadAhead (dates [1], moment);
    QTRY_VERIFY (isInMemory (east, 0) && isInMemory (north, 0));
    QVERIFY (! isInMemory (north, 2));
}

//---------------------------------------------------------------------------
void TestGribOnDemand::placesReadManyMaps ()
{
    GribReader reader, whole;
    reader.openFile (dataFile ("storm.grb"), 1);
    whole.openFile (dataFile ("storm.grb"), 1);
    const double lon = (reader.getXmin () + reader.getXmax ()) / 2;
    const double lat = (reader.getYmin () + reader.getYmax ()) / 2;
    int rounds = 0;
    const auto read = [&] {
        rounds ++;
        for (time_t date : reader.getListDates ())
            DataPointInfo (&reader, lon, lat, date);
    };
    QVERIFY (MapsLoading::loadPlace (read, nullptr));
    QVERIFY (rounds >= 2);
    GribStore::OnlyReady ready;
    read ();
    QVERIFY (ready.missing.empty ());
    for (const GribRecord *record : allRecords (reader))
        QVERIFY (! record->getValues ()->isInMemory ());
}
void TestGribOnDemand::mapsOfAClosedFile ()
{
    const auto store = GribStore::ofThisThread ();
    for (int round = 0; round < 20; round++) {
        GribReader reader;
        reader.openFile (dataFile ("icon2i.grb"), 1);
        std::vector<GribStore::Values> maps;
        for (const GribRecord *record : allRecords (reader))
            maps.push_back (record->getValues ());
        store->load (GribStore::AHEAD, maps);
    }
    QTRY_COMPARE (store->bytesInMemory (), 0.0);
}

//---------------------------------------------------------------------------
void TestGribOnDemand::fileMovedOrChanged_data ()
{
    QTest::addColumn<int> ("problem");
    QTest::newRow ("deleted") << int (GribFile::MISSING);
    QTest::newRow ("changed") << int (GribFile::CHANGED);
    QTest::newRow ("shorter") << int (GribFile::CHANGED) + 10;
}
void TestGribOnDemand::fileMovedOrChanged ()
{
    QFETCH (int, problem);
    QTemporaryDir folder;
    const QString name = folder.filePath ("file.grb");
    const QByteArray data = contents (dataFile ("icon2i.grb"));
    QVERIFY (write (name, data));
    GribReader reader;
    reader.openFile (name, 1);
    QVERIFY (reader.isOk ());
    QSignalSpy spy (reader.getFile (), &GribFile::signalProblem);
    const auto records = allRecords (reader);
    const data_t value = records [0]->getValue (3, 3);
    QVERIFY (GribDataIsDef (value));
    if (problem == GribFile::MISSING)
        QVERIFY (QFile::remove (name));
    else
        QVERIFY (write (name, problem == GribFile::CHANGED ? data + "x" : data.left (5000)));
    // What is in memory stays, the rest has no values: once is enough to say it.
    QCOMPARE (records [0]->getValue (3, 3), value);
    for (size_t k = 1; k < records.size (); k++)
        QCOMPARE (records [k]->getValue (3, 3), data_t (GRIB_NOTDEF));
    QCOMPARE (spy.size (), 1);
    QCOMPARE (spy [0][0].toInt (), problem % 10);
}

//---------------------------------------------------------------------------
void TestGribOnDemand::damagedMapHasNoValues ()
{
    // The last message says more bits than its values have: header and end are right.
    QByteArray data = contents (dataFile ("iconeu.grb"));
    const auto lengthAt = [&] (qsizetype p) {
        return qsizetype (uchar (data [p+12])) << 24 | uchar (data [p+13]) << 16
                | uchar (data [p+14]) << 8 | uchar (data [p+15]);
    };
    GribReader whole;
    whole.openFile (dataFile ("iconeu.grb"), 1);
    const size_t nbRecords = allRecords (whole).size ();
    qsizetype last = 0;
    for (qsizetype p = 0; p + lengthAt (p) < data.size (); )
        last = p += lengthAt (p);
    QVERIFY (last > 0);
    for (qsizetype p = last + 16; p < data.size () - 4; ) {
        const qsizetype size = qsizetype (uchar (data [p])) << 24 | uchar (data [p+1]) << 16
                                | uchar (data [p+2]) << 8 | uchar (data [p+3]);
        if (data [p+4] == 5)
            data [p+19] = char (31);
        p += size;
    }
    QTemporaryDir folder;
    const QString name = folder.filePath ("damaged.grb");
    QVERIFY (write (name, data));
    GribReader reader;
    reader.openFile (name, 1);
    QVERIFY (reader.isOk ());
    QSignalSpy spy (reader.getFile (), &GribFile::signalProblem);
    int nbEmpty = 0;
    for (const GribRecord *record : allRecords (reader)) {
        bool hasValues = false;
        for (int j = 0; j < record->getNj (); j++)
            for (int i = 0; i < record->getNi (); i++)
                hasValues = hasValues || GribDataIsDef (record->getValue (i, j));
        nbEmpty += ! hasValues;
    }
    QCOMPARE (allRecords (reader).size (), nbRecords);
    QVERIFY (nbEmpty > 0 && nbEmpty < int (nbRecords));
    QCOMPARE (spy.size (), 1);
    QCOMPARE (spy [0][0].toInt (), int (GribFile::DAMAGED));
}

//---------------------------------------------------------------------------
void TestGribOnDemand::messagesAreFoundAnywhere ()
{
    // Something before, between and after the messages
    const QByteArray a = contents (dataFile ("icon2i.grb")), b = contents (dataFile ("storm.grb"));
    QTemporaryDir folder;
    const QString name = folder.filePath ("joined.grb");
    QVERIFY (write (name, "HEADER GRIB\r\n" + a + QByteArray (70000, 'G') + b + "GRIB 7777"));
    GribReader one, two, both;
    one.openFile (dataFile ("icon2i.grb"), 1);
    two.openFile (dataFile ("storm.grb"), 1);
    both.openFile (name, 1);
    QVERIFY (both.isOk ());
    for (GribReader *reader : { &one, &two })
        for (const GribRecord *record : allRecords (*reader))
            QVERIFY (both.hasData (record->getDataCode ()));
}

//---------------------------------------------------------------------------
void TestGribOnDemand::workInParallelCanBeStopped ()
{
    std::vector<std::atomic<int>> calls (500);
    QVERIFY (GribStore::inParallel (500, [&] (int k) {calls [k] ++;}));
    for (const auto &n : calls)
        QCOMPARE (n.load (), 1);
    std::atomic<int> done {0};
    const bool isComplete = GribStore::inParallel (100000,
        [&] (int) {done ++; QThread::usleep (100);},
        [&] (int n) {return n < 20;});
    QVERIFY (! isComplete);
    QVERIFY (done < 100000);
}

QTEST_MAIN (TestGribOnDemand)
