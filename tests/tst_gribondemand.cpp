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

#include <cmath>
#include <cstring>

#include <bzlib.h>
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
    for (const char *name : { "icon2i.grb", "iconeu.grb", "global.grb", "global2.grb", "grib1.grb",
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
// The values around many places are in memory together, within a part of the limit.
//---------------------------------------------------------------------------
void TestGribOnDemand::placesFarFromEachOther ()
{
    GribReader kept, whole;
    kept.openFile (dataFile ("icon2i.grb"), 1);
    whole.openFile (dataFile ("icon2i.grb"), 1);
    const auto records = allRecords (kept), expected = allRecords (whole);
    const auto store = GribStore::ofThisThread ();
    const GribRecord &first = *records.front ();
    std::vector<std::pair<double, double>> places;
    for (int k = 0; k < 4; k++)
        places.push_back ({ first.getXmin () + (first.getXmax () - first.getXmin ())*(0.1 + 0.25*k),
                            first.getYmin () + (first.getYmax () - first.getYmin ())*(k%2 ? 0.9 : 0.1) });
    const auto check = [&] {
        for (const auto &[x, y] : places)
            for (size_t k = 0; k < records.size (); k++) {
                records [k]->keepAround (x, y);
                QVERIFY (sameValue (records [k]->getInterpolatedValue (x, y, true),
                                    expected [k]->getInterpolatedValue (x, y, true)));
            }
    };
    check ();
    QVERIFY (store->bytesInMemory () > 0);
    for (const auto &[x, y] : places)
        for (const GribRecord *record : records)
            QVERIFY (record->isKeptAround (x, y));

    // With little memory the ones of some maps are forgotten, and read again when needed.
    whole.openFile (QString (), 0);
    whole.openFile (dataFile ("icon2i.grb"), 1);
    const double limit = 20*first.getValues ()->bytes ();
    store->setLimit (limit);
    for (const auto &[x, y] : places)
        for (GribRecord *record : records)
            record->keepAround (x, y);
    QVERIFY (store->bytesInMemory () <= limit);
    store->setLimit (0);
    const auto again = allRecords (whole);
    for (const auto &[x, y] : places)
        for (size_t k = 0; k < records.size (); k++)
            QVERIFY (sameValue (records [k]->getInterpolatedValue (x, y, true),
                                again [k]->getInterpolatedValue (x, y, true)));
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
void TestGribOnDemand::messagesAreFoundAnywhere_data ()
{
    QTest::addColumn<QString> ("kind");
    for (const char *kind : { "as it is", "gzip", "gzip, two streams", "bzip2", "bzip2, two streams" })
        QTest::newRow (kind) << kind;
}
void TestGribOnDemand::messagesAreFoundAnywhere ()
{
    QFETCH (QString, kind);
    const QByteArray a = contents (dataFile ("icon2i.grb")), b = contents (dataFile ("storm.grb")),
                     c = contents (dataFile ("global.grb"));
    // A message that says to be longer than the file, one without its end and the others
    QByteArray tooLong = b.left (2000), noEnd = c.left (500);
    tooLong [11] = 0;
    tooLong [12] = 0x60;
    const QByteArray data = "HEADER GRIB\r\n" + a + QByteArray (70000, 'G') + tooLong + b + noEnd
                            + c + "GRIB 7777";
    QTemporaryDir folder;
    const QString name = folder.filePath ("joined.grb");
    const qsizetype half = kind.endsWith ("streams") ? data.size () / 2 : data.size ();
    QByteArray packed;
    for (const QByteArray &part : { data.left (half), data.mid (half) }) {
        if (part.isEmpty ())
            continue;
        if (kind.startsWith ("gzip")) {
            const QString other = folder.filePath ("part.gz");
            gzFile file = gzopen (qPrintable (other), "wb");
            QCOMPARE (gzwrite (file, part.constData (), part.size ()), int (part.size ()));
            QCOMPARE (gzclose (file), Z_OK);
            packed += contents (other);
        }
        else if (kind.startsWith ("bzip2")) {
            unsigned int size = part.size () + part.size () / 100 + 600;
            QByteArray bytes (size, 0);
            QCOMPARE (BZ2_bzBuffToBuffCompress (bytes.data (), &size, const_cast<char *> (part.constData ()),
                                                part.size (), 9, 0, 0), BZ_OK);
            packed += bytes.left (size);
        }
        else {
            packed += part;
        }
    }
    QVERIFY (write (name, packed));
    GribReader one, two, three, all;
    one.openFile (dataFile ("icon2i.grb"), 1);
    two.openFile (dataFile ("storm.grb"), 1);
    three.openFile (dataFile ("global.grb"), 1);
    all.openFile (name, 300);
    QVERIFY (all.isOk ());
    for (GribReader *reader : { &one, &two, &three })
        for (const GribRecord *record : allRecords (*reader))
            QVERIFY (all.hasData (record->getDataCode ()));
}

//---------------------------------------------------------------------------
void TestGribOnDemand::everyOrderOfGrib1 ()
{
    GribReader reader;
    reader.openFile (dataFile ("grib1.grb"), 1);
    QCOMPARE (reader.getListDates ().size (), size_t (12));
    int hour = 0;
    for (time_t date : reader.getListDates ()) {
        hour ++;
        const GribRecord *record = reader.getRecord (DataCode (GRB_TEMP, LV_ABOV_GND, 2), date);
        QVERIFY (record != nullptr);
        QVERIFY (! record->getValues ()->isInMemory ());
        QCOMPARE (record->getNi (), 9);
        QCOMPARE (record->getNj (), 6);
        for (int j = 0; j < 6; j++)
            for (int i = 0; i < 9; i++) {
                double lon, lat;
                record->getXY (i, j, &lon, &lat);
                const bool isMissing = hour%2 == 0 && std::lround (lon + lat) % 5 == 0;
                QCOMPARE (record->hasValue (i, j), ! isMissing);
                const double value = record->getValue (i, j);
                if (isMissing)
                    QCOMPARE (value, double (GRIB_NOTDEF));
                else
                    QVERIFY (std::fabs (value - (280 + lon + lat/10 + hour/100.0)) < 0.001);
            }
    }
}

//---------------------------------------------------------------------------
// When a compressed file does not fit in memory
//---------------------------------------------------------------------------
void TestGribOnDemand::fewerPointsOfGrib1 ()
{
    const QByteArray data = contents (dataFile ("global.grb"));
    const auto *bytes = reinterpret_cast<const unsigned char *> (data.constData ());
    ZUFILE *file = zu_openMemory (bytes, data.size ());
    const GribRecord whole (file, 1);
    zu_rewind (file);
    GribRecord few (file, 1);
    zu_close (file);
    QVERIFY (whole.isOk () && few.isOk ());
    few.thin (whole.getNi () * whole.getNj ());
    QCOMPARE (few.getNi (), whole.getNi ());
    few.thin (400);
    QVERIFY (few.getNi () * few.getNj () <= 400);
    QCOMPARE (whole.getNi () % few.getNi (), 0);
    QVERIFY (few.isEntireWorldInLongitude ());
    for (int j = 0; j < few.getNj (); j++)
        for (int i = 0; i < few.getNi (); i++) {
            double lon, lat;
            few.getXY (i, j, &lon, &lat);
            QVERIFY (std::fabs (few.getValue (i, j) - whole.getInterpolatedValue (lon, lat, false)) < 1e-6);
        }
}

//---------------------------------------------------------------------------
// A file damaged while it was downloaded: its other maps have to be there.
//---------------------------------------------------------------------------
void TestGribOnDemand::oneWrongByte_data ()
{
    QTest::addColumn<QString> ("name");
    for (const char *name : { "packings.grb", "sailing.grb", "grib1.grb" })
        QTest::newRow (name) << name;
}
void TestGribOnDemand::oneWrongByte ()
{
    QFETCH (QString, name);
    const QByteArray data = contents (dataFile (name));
    const int length = uchar (data [7]) == 1
                ? uchar (data [4]) << 16 | uchar (data [5]) << 8 | uchar (data [6])
                : uchar (data [13]) << 16 | uchar (data [14]) << 8 | uchar (data [15]);
    GribReader whole;
    whole.openFile (dataFile (name), 1);
    const int nbRecords = whole.getTotalNumberOfGribRecords ();
    QTemporaryDir folder;
    const QString damaged = folder.filePath ("damaged.grb");
    for (int p = 0; p < std::min (length, 220); p++) {
        for (int value : { 0, 1, 2, 5, 7, 40, 128, 255, int (uchar (data [p])) ^ 0x80 }) {
            QByteArray bad = data;
            bad [p] = char (value);
            QVERIFY (write (damaged, bad));
            GribReader reader;
            reader.openFile (damaged, 1);
            QVERIFY (reader.isOk ());
            // (one message can be two maps at most, and a map can be another one)
            QVERIFY (reader.getTotalNumberOfGribRecords () >= nbRecords - 3);
            for (const GribRecord *record : allRecords (reader))
                record->getValue (record->getNi () / 2, record->getNj () / 2);
        }
    }
}

//---------------------------------------------------------------------------
// A number of points that the message does not have: it must not become memory.
//---------------------------------------------------------------------------
void TestGribOnDemand::pointsThatAreNotThere ()
{
    const QByteArray data = contents (dataFile ("sailing.grb"));
    const std::vector<unsigned char> all (data.begin (), data.end ());
    const size_t length = size_t (all [13]) << 16 | all [14] << 8 | all [15];
    const std::vector<unsigned char> message (all.begin (), all.begin () + length);
    QCOMPARE (GribReader::recordsOfMessage (message).size (), size_t (1));
    const auto find = [&] (int number) {
        size_t p = 16;
        while (message [p+4] != number)
            p += size_t (message [p]) << 24 | message [p+1] << 16 | message [p+2] << 8 | message [p+3];
        return p;
    };
    const size_t grid = find (3), values = find (5);
    // Points of the grid, columns, values
    for (size_t p : { grid + 6, grid + 7, grid + 30, grid + 31, values + 5, values + 6 }) {
        std::vector<unsigned char> bad = message;
        bad [p] = 5;
        QVERIFY (GribReader::recordsOfMessage (bad).empty ());
    }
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
