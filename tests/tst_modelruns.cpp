#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QTimeZone>
#include <QtEndian>
#include <QtTest>

#include <cmath>
#include <cstring>

#include "EcmwfProvider.h"
#include "FakeNetwork.h"
#include "FileLoaderGRIB.h"
#include "GribReader.h"
#include "MeteoFranceProvider.h"
#include "ModelRuns.h"
#include "Settings.h"
#include "Util.h"
#include "tst_modelruns.h"

namespace {

// Of December 2026, UTC
QDateTime at (int day, int hour, int minute = 0)
{
    return QDateTime (QDate (2026, 12, day), QTime (hour, minute), QTimeZone::utc ());
}

ModelRun run (const QDateTime &time, ModelRun::State state,
              const QDateTime &published = QDateTime ())
{
    ModelRun r;
    r.time = time;
    r.state = state;
    r.published = published;
    return r;
}

QString fileOf (const QString &model, const QDateTime &run, int hour)
{
    return QUrl (GribProvider::forModel (model)->fileOfRun (model, run, hour)).toString ();
}

// The runs that started in the last day, newest first.
QList<QDateTime> startedRuns (const QString &model)
{
    return ModelRuns::startedRuns (
                GribProvider::forModel (model)->runSchedule (model).cycles, 30,
                QDateTime::currentDateTimeUtc ());
}

QByteArray sampleFile (const QString &name)
{
    QFile file (QStringLiteral (XYGRIB_SOURCE_DIR "/tests/data/") + name);
    return file.open (QIODevice::ReadOnly) ? file.readAll () : QByteArray ();
}

// All the runs, complete, but for the newest ones.
void publish (FakeNetwork &network, const QString &model, int missing)
{
    const GribProvider *provider = GribProvider::forModel (model);
    const QList<QDateTime> runs = startedRuns (model);
    for (int i = missing; i < runs.size (); i++)
        network.dates [fileOf (model, runs[i],
                               provider->lastForecastHour (model, runs[i]))]
                = runs[i].addSecs (3*3600);
}

GribRequestParams request (const QString &model, const QStringList &data)
{
    GribRequestParams p;
    p.model = model;
    p.waveModel = "None";
    p.cycle = "last";
    p.x0 = 5;  p.x1 = 20;
    p.y0 = 35; p.y1 = 48;
    p.days = 1;
    p.interval = 6;
    p.atmParams = data;
    return p;
}

} // namespace

Q_DECLARE_METATYPE (QList<ModelRun>)

//-------------------------------------------------------------------------------
void TestModelRuns::init ()
{
    ModelRuns::clear ();
    Util::setSetting ("mfApiKey", "");
}

//-------------------------------------------------------------------------------
void TestModelRuns::choosesTheRun_data ()
{
    QTest::addColumn<QDateTime> ("now");
    QTest::addColumn<QString> ("cycle");
    QTest::addColumn<int> ("checkedBefore");        // minutes, -1 never
    QTest::addColumn<QList<ModelRun>> ("seen");
    QTest::addColumn<QDateTime> ("expected");

    const QList<ModelRun> nothing;
    const auto complete = ModelRun::Complete;
    const auto arriving = ModelRun::Publishing;
    const auto missing = ModelRun::Missing;
    // Nobody asked: a run is there four hours after its start.
    QTest::newRow ("old enough") << at (28, 10) << "last" << -1 << nothing << at (28, 6);
    QTest::newRow ("too young") << at (28, 9, 59) << "last" << -1 << nothing << at (28, 0);
    QTest::newRow ("after midnight") << at (28, 1) << "last" << -1 << nothing << at (27, 18);
    QTest::newRow ("hour of today") << at (28, 11) << "00" << -1 << nothing << at (28, 0);
    QTest::newRow ("hour of yesterday") << at (28, 11) << "12" << -1 << nothing << at (27, 12);
    QTest::newRow ("short run") << at (28, 14) << "09" << -1 << nothing << at (28, 9);
    QTest::newRow ("the last is a long one") << at (28, 13, 30) << "last" << -1 << nothing
            << at (28, 6);
    QTest::newRow ("no such hour") << at (28, 10) << "05" << -1 << nothing << at (28, 6);

    // The server was asked.
    QTest::newRow ("sooner than usual") << at (28, 9, 20) << "last" << 1
            << QList<ModelRun> { run (at (28, 6), complete), run (at (28, 0), complete) }
            << at (28, 6);
    QTest::newRow ("later than usual") << at (28, 11) << "last" << 1
            << QList<ModelRun> { run (at (28, 6), arriving), run (at (28, 0), complete) }
            << at (28, 0);
    QTest::newRow ("a run was lost") << at (28, 11) << "last" << 1
            << QList<ModelRun> { run (at (28, 6), missing), run (at (28, 0), missing),
                                 run (at (27, 18), complete) } << at (27, 18);
    QTest::newRow ("hour that is arriving") << at (28, 11) << "06" << 1
            << QList<ModelRun> { run (at (28, 6), arriving), run (at (27, 6), complete) }
            << at (27, 6);
    QTest::newRow ("short run seen") << at (28, 12) << "last" << 1
            << QList<ModelRun> { run (at (28, 9), complete), run (at (28, 6), complete) }
            << at (28, 6);
    QTest::newRow ("nothing there") << at (28, 11) << "last" << 1
            << QList<ModelRun> { run (at (28, 6), missing), run (at (28, 0), missing) }
            << at (28, 6);
    // Some hours ago: the runs after that are old enough again.
    QTest::newRow ("asked long ago") << at (28, 16, 30) << "last" << 300
            << QList<ModelRun> { run (at (28, 6), complete) } << at (28, 12);
    QTest::newRow ("arriving long ago") << at (28, 11) << "last" << 60
            << QList<ModelRun> { run (at (28, 6), arriving), run (at (28, 0), complete) }
            << at (28, 6);
}

void TestModelRuns::choosesTheRun ()
{
    QFETCH (QDateTime, now);
    QFETCH (QString, cycle);
    QFETCH (int, checkedBefore);
    QFETCH (QList<ModelRun>, seen);
    QFETCH (QDateTime, expected);
    const RunSchedule schedule { { 0, 6, 12, 18 }, { 3, 9, 15, 21 }, 4 };
    if (checkedBefore >= 0)
        ModelRuns::store ("ICON-EU", seen, now.addSecs (-60*checkedBefore));
    QCOMPARE (ModelRuns::resolve (schedule, "ICON-EU", cycle, now), expected);
    // what is known of a model says nothing about the others
    QCOMPARE (ModelRuns::resolve (schedule, "ICON", "last", at (28, 10)), at (28, 6));
}

//-------------------------------------------------------------------------------
void TestModelRuns::tellsWhenTheNextRunComes ()
{
    const RunSchedule schedule { { 0, 6, 12, 18 }, { 3, 9, 15, 21 }, 4 };
    ModelRun next;
    QVERIFY (! ModelRuns::nextRun (schedule, "ICON", next));

    // The run of the same hour, the day before, took 25 minutes more.
    ModelRuns::store ("ICON", { run (at (28, 12), ModelRun::Publishing),
            run (at (28, 9), ModelRun::Complete, at (28, 9, 50)),
            run (at (28, 6), ModelRun::Complete, at (28, 9, 10)),
            run (at (28, 0), ModelRun::Complete, at (28, 3, 20)),
            run (at (27, 12), ModelRun::Complete, at (27, 15, 35)) });
    QVERIFY (ModelRuns::nextRun (schedule, "ICON", next));
    QCOMPARE (next.time, at (28, 12));
    QCOMPARE (next.published, at (28, 15, 35));
    QCOMPARE (next.state, ModelRun::Publishing);

    // The server does not say when: as long as it usually takes.
    ModelRuns::store ("ICON", { run (at (28, 18), ModelRun::Complete) });
    QVERIFY (ModelRuns::nextRun (schedule, "ICON", next));
    QCOMPARE (next.time, at (29, 0));
    QCOMPARE (next.published, at (29, 4));
}

//-------------------------------------------------------------------------------
void TestModelRuns::everyModelHasItsRuns ()
{
    const QStringList models = GribProvider::atmosphericModels ()
                               + GribProvider::waveModels ();
    for (const QString &model : models) {
        const GribProvider *provider = GribProvider::forModel (model);
        QVERIFY2 (provider, qPrintable (model));
        const RunSchedule schedule = provider->runSchedule (model);
        QVERIFY2 (! schedule.cycles.isEmpty (), qPrintable (model));
        QVERIFY2 (schedule.lagHours > 0, qPrintable (model));
        const bool listed = ! provider->runCatalogueUrl (model).isEmpty ();
        for (int hour : schedule.allCycles ()) {
            // different files at the start and at the end of a run
            const int last = provider->lastForecastHour (model, at (27, hour));
            const QString end = provider->fileOfRun (model, at (27, hour), last);
            QVERIFY2 (end.isEmpty () == listed, qPrintable (model));
            QVERIFY2 (listed || end != provider->fileOfRun (model, at (27, hour), 0),
                      qPrintable (model));
        }
    }
    QVERIFY (GribProvider::forModel ("None") == nullptr);
}

//-------------------------------------------------------------------------------
void TestModelRuns::asksTheServer ()
{
    // The newest run of ICON-2I is arriving, the others are complete.
    const QList<QDateTime> runs = startedRuns ("ICON-2I");
    FakeNetwork network;
    publish (network, "ICON-2I", 1);
    network.dates [fileOf ("ICON-2I", runs[0], 0)] = runs[0].addSecs (6000);
    publish (network, "EWAM", 0);

    RunChecker checker (&network, nullptr);
    QSignalSpy checked (&checker, &RunChecker::modelChecked);
    QSignalSpy finished (&checker, &RunChecker::finished);
    checker.check ({"ICON-2I", "EWAM", "None"});
    QVERIFY (checker.isRunning ());
    QTRY_COMPARE (finished.size (), 1);
    QCOMPARE (checked.size (), 2);
    QVERIFY (! checker.isRunning ());
    QVERIFY (network.asked.isEmpty ());             // only headers

    const QList<ModelRun> seen = ModelRuns::runs ("ICON-2I");
    QCOMPARE (seen.size (), runs.size ());
    QCOMPARE (seen[0].state, ModelRun::Publishing);
    for (int i = 1; i < seen.size (); i++) {
        QCOMPARE (seen[i].time, runs[i]);
        QCOMPARE (seen[i].state, ModelRun::Complete);
        QCOMPARE (seen[i].lastHour, 72);
        QCOMPARE (seen[i].published, runs[i].addSecs (3*3600));
    }
    QVERIFY (ModelRuns::isFresh ("ICON-2I"));
    QCOMPARE (GribProvider::forModel ("ICON-2I")->run ("ICON-2I", "last"), runs[1]);
    QCOMPARE (ModelRuns::runs ("EWAM")[0].state, ModelRun::Complete);
}

//-------------------------------------------------------------------------------
void TestModelRuns::asksAgainBeforeGivingUp ()
{
    FakeNetwork network;
    network.statusOfMissing = 503;
    const int nbruns = int (startedRuns ("ICON-2I").size ());
    RunChecker checker (&network, nullptr);
    QSignalSpy checked (&checker, &RunChecker::modelChecked);
    checker.check ({"ICON-2I"});
    QTRY_COMPARE (checked.size (), 1);
    QVERIFY (checked[0][1].toString ().contains ("503"));
    QCOMPARE (network.headersAsked.size (), 2*nbruns);
    // Nothing was learnt, so the usual times are good.
    QVERIFY (! ModelRuns::isFresh ("ICON-2I"));
    QVERIFY (ModelRuns::runs ("ICON-2I").isEmpty ());
}

//-------------------------------------------------------------------------------
// NOMADS answers 403 for a run that has not started to arrive.
void TestModelRuns::refusedMeansNotThereYet ()
{
    FakeNetwork network;
    network.statusOfMissing = 403;
    publish (network, "GFS", 1);
    RunChecker checker (&network, nullptr);
    QSignalSpy checked (&checker, &RunChecker::modelChecked);
    checker.check ({"GFS"});
    QTRY_COMPARE (checked.size (), 1);
    QCOMPARE (checked[0][1].toString (), QString ());
    QCOMPARE (ModelRuns::runs ("GFS")[0].state, ModelRun::Missing);
    QCOMPARE (ModelRuns::runs ("GFS")[1].state, ModelRun::Complete);

    // for every run: it is the computer that is refused
    network.dates.clear ();
    checker.check ({"GFS"});
    QTRY_COMPARE (checked.size (), 2);
    QVERIFY (checked[1][1].toString ().contains ("403"));
}

//-------------------------------------------------------------------------------
void TestModelRuns::saysWhyNothingIsKnown ()
{
    FakeNetwork network;
    RunChecker checker (&network, nullptr);
    QSignalSpy checked (&checker, &RunChecker::modelChecked);
    QSignalSpy finished (&checker, &RunChecker::finished);
    checker.check ({"Arpege", "Arpege-EU"});
    QCOMPARE (finished.size (), 1);
    QVERIFY (checked[0][1].toString ().contains ("API key"));

    // The key is never in the text of an error.
    Util::setSetting ("mfApiKey", "SECRET");
    checker.check ({"Arpege"});
    QTRY_COMPARE (finished.size (), 2);
    QVERIFY (network.asked[0].contains ("SECRET"));
    QVERIFY (checked[2][1].toString ().contains ("404"));
    QVERIFY (! checked[2][1].toString ().contains ("SECRET"));
}

//-------------------------------------------------------------------------------
void TestModelRuns::readsTheCatalogue ()
{
    Util::setSetting ("mfApiKey", "SECRET");
    const QList<QDateTime> runs = startedRuns ("Arome 0.025°");
    QByteArray catalogue = "<wcs:Capabilities>";
    for (const QDateTime &time : { runs[1], runs[2] })
        for (const char *data : { "TEMPERATURE__SPECIFIC_HEIGHT_LEVEL_ABOVE_GROUND",
                                  "TOTAL_PRECIPITATION__GROUND_OR_WATER_SURFACE" })
            catalogue += QByteArray ("<wcs:CoverageId>") + data
                    + time.toString ("'___'yyyy-MM-dd'T'HH.mm.ss'Z'").toLatin1 ()
                    + "</wcs:CoverageId>\n";
    FakeNetwork network;
    network.files ["GetCapabilities"] = catalogue;
    RunChecker checker (&network, nullptr);
    QSignalSpy checked (&checker, &RunChecker::modelChecked);
    checker.check ({"Arome 0.025°"});
    QTRY_COMPARE (checked.size (), 1);
    QCOMPARE (checked[0][1].toString (), QString ());
    const QList<ModelRun> seen = ModelRuns::runs ("Arome 0.025°");
    QCOMPARE (seen[0].state, ModelRun::Missing);
    QCOMPARE (seen[1].state, ModelRun::Complete);

    // The download reads the same catalogue and takes that run.
    const GribRequestParams p = request ("Arome 0.025°", {"T"});
    const QList<GribRangeTask> tasks = MeteoFranceProvider ().expandIndex (
                "", catalogue, p);
    QCOMPARE (tasks.size (), 5);
    for (const GribRangeTask &task : tasks)
        QVERIFY (task.url.contains ("coverageid=TEMPERATURE__SPECIFIC_HEIGHT_LEVEL_"
                    "ABOVE_GROUND" + runs[1].toString ("'___'yyyy-MM-dd'T'HH.mm.ss'Z'")));
}

//-------------------------------------------------------------------------------
void TestModelRuns::stopsInTheMiddle ()
{
    FakeNetwork network;
    publish (network, "ICON-2I", 0);
    RunChecker checker (&network, nullptr);
    QSignalSpy checked (&checker, &RunChecker::modelChecked);
    checker.check ({"ICON-2I"});
    checker.stop ();
    QVERIFY (! checker.isRunning ());
    checker.check ({"ICON-2I"});
    QTRY_COMPARE (checked.size (), 1);
    QTest::qWait (50);
    QCOMPARE (checked.size (), 1);

    RunChecker *deleted = new RunChecker (&network, nullptr);
    deleted->check ({"ICON-2I", "Arpege"});
    delete deleted;
    QTest::qWait (50);
}

//-------------------------------------------------------------------------------
void TestModelRuns::downloadsTheRunTheServerHas ()
{
    // The last two runs did not come, and it is far too late for one of them.
    FakeNetwork network;
    publish (network, "ICON-D2", 2);
    network.files ["/icon-d2/"] = sampleFile ("iconeu.grb");

    FileLoaderGRIB loader (&network, nullptr);
    QSignalSpy data (&loader, &FileLoaderGRIB::signalGribDataReceived);
    QSignalSpy error (&loader, &FileLoaderGRIB::signalGribLoadError);
    loader.getGribFile (request ("ICON-D2", {"T"}));
    QTRY_VERIFY (! data.isEmpty () || ! error.isEmpty ());
    QVERIFY (error.isEmpty ());
    const QDateTime expected = startedRuns ("ICON-D2")[2];
    QCOMPARE (network.asked.size (), 7);            // the grid and five steps
    for (const QString &url : network.asked)
        QVERIFY (QUrl::fromPercentEncoding (url.toLatin1 ())
                    .contains (expected.toString ("'/r/'yyyy-MM-dd'T'HH:mm'/s/'")));
    QCOMPARE (data[0][1].toString (),
              "ICON-D2_" + expected.toString ("yyyyMMdd_HH") + "_1d.grb");

    // What is known is enough for the next download.
    const qsizetype before = network.headersAsked.size ();
    loader.getGribFile (request ("ICON-D2", {"T"}));
    QTRY_COMPARE (data.size (), 2);
    QCOMPARE (network.headersAsked.size (), before);
}

void TestModelRuns::downloadsEvenWithoutAnAnswer ()
{
    FakeNetwork network;
    network.statusOfMissing = 503;
    network.files ["/T_2M/"] = sampleFile ("icon2i.grb");
    FileLoaderGRIB loader (&network, nullptr);
    QSignalSpy data (&loader, &FileLoaderGRIB::signalGribDataReceived);
    loader.getGribFile (request ("ICON-2I", {"T"}));
    QTRY_COMPARE (data.size (), 1);

    // Stopped while it asks: nothing is downloaded.
    const qsizetype before = network.asked.size ();
    loader.getGribFile (request ("ICON-2I", {"T"}));
    loader.abort ();
    QTest::qWait (100);
    QCOMPARE (network.asked.size (), before);
    QCOMPARE (data.size (), 1);
}
//-------------------------------------------------------------------------------
// The currents come from ECMWF, whose last run may have started at another hour.
//-------------------------------------------------------------------------------
void TestModelRuns::currentsAreForTheSameHours_data ()
{
    QTest::addColumn<QString> ("model");
    QTest::addColumn<int> ("days");
    QTest::addColumn<int> ("interval");
    QTest::addColumn<QDateTime> ("start");          // of the run of the model
    QTest::addColumn<QDateTime> ("ecmwf");
    QTest::addColumn<int> ("first");                // hours of the run of ECMWF
    QTest::addColumn<int> ("last");
    QTest::addColumn<int> ("steps");
    // Runs are looked for in the last three days.
    const auto at = [] (int hour) {
        return QDateTime (QDateTime::currentDateTimeUtc ().date ().addDays (-1), QTime (hour, 0),
                          QTimeZone::utc ());
    };
    QTest::newRow ("older run") << "ICON-EU" << 3 << 3 << at (12) << at (6)
                                << 6 << 78 << 25;
    QTest::newRow ("every hour") << "ICON-EU" << 1 << 1 << at (12) << at (6)
                                << 6 << 30 << 9;
    QTest::newRow ("every 12 h") << "GFS" << 4 << 12 << at (12) << at (6)
                                << 6 << 102 << 9;
    QTest::newRow ("newer run") << "GFS" << 1 << 3 << at (0) << at (6)
                                << 0 << 18 << 7;
    QTest::newRow ("short run") << "ICON-D2" << 2 << 3 << at (9) << at (6)
                                << 3 << 51 << 17;
    QTest::newRow ("beyond the end") << "GFS" << 10 << 6 << at (6) << at (6)
                                << 0 << 144 << 25;
}

void TestModelRuns::currentsAreForTheSameHours ()
{
    QFETCH (QString, model);
    QFETCH (int, days);
    QFETCH (int, interval);
    QFETCH (QDateTime, start);
    QFETCH (QDateTime, ecmwf);
    QFETCH (int, first);
    QFETCH (int, last);
    QFETCH (int, steps);
    ModelRuns::store (model, { run (start, ModelRun::Complete) });
    ModelRuns::store ("ECMWF", { run (ecmwf, ModelRun::Complete) });

    GribRequestParams p = request (model, {"W"});
    p.days = days;
    p.interval = interval;
    QCOMPARE (p.parts ().size (), 1);
    p.currents = true;
    const QList<GribRequestParams> parts = p.parts ();
    QCOMPARE (parts.size (), 2);
    QCOMPARE (parts[0].modelOfPart (), model);
    QCOMPARE (parts[0].atmParams, QStringList {"W"});
    QCOMPARE (parts[1].modelOfPart (), "ECMWF");
    QCOMPARE (parts[1].atmParams, QStringList {"current"});

    const QStringList urls = EcmwfProvider ().buildIndexUrls (parts[1]);
    QCOMPARE (urls.size (), steps);
    const QString files = ecmwf.toString ("yyyyMMddHH") + "0000-%1h-oper-fc.index";
    QVERIFY2 (urls.first ().endsWith (files.arg (first)), qPrintable (urls.first ()));
    QVERIFY2 (urls.last ().endsWith (files.arg (last)), qPrintable (urls.last ()));

    // Only the area is kept of them.
    GribSizeEstimate size;
    QVERIFY (EcmwfProvider ().estimateSize (parts[1], size));
    QVERIFY (size.download > 1000000LL * steps);
    QVERIFY (size.file < size.download / 50);
}

void TestModelRuns::addsTheCurrentsToAnyModel ()
{
    // Not a request by themselves; with ECMWF they are two more fields.
    GribRequestParams p = request ("None", {});
    p.currents = true;
    QVERIFY (p.parts ().isEmpty ());
    p = request ("ECMWF", {"W"});
    p.currents = true;
    QCOMPARE (p.parts ().size (), 1);
    QCOMPARE (p.parts ()[0].atmParams, QStringList ({"W", "current"}));
    p.waveModel = "WW3";
    p.waveParams = QStringList {"s"};
    QCOMPARE (p.parts ().size (), 2);
    p.model = "None";
    QCOMPARE (p.parts ().size (), 2);
    QCOMPARE (p.parts ()[1].modelOfPart (), "ECMWF");

    // Wind of ICON-2I and currents, in one file.
    const QByteArray sailing = sampleFile ("sailing.grb");
    QByteArray current;                             // the last message but one
    for (qsizetype pos = 0, i = 0; pos < sailing.size (); i++) {
        const qsizetype end = sailing.indexOf ("7777", pos) + 4;
        if (i == 10)
            current = sailing.mid (pos, end - pos);
        pos = end;
    }
    FakeNetwork network;
    network.statusOfMissing = 503;                  // the runs are not known
    network.files = { { "/T_2M/", sampleFile ("icon2i.grb") },
                      { "-oper-fc.index",
                        "{\"param\": \"sve\", \"levtype\": \"sfc\", \"_offset\": 0, \"_length\": 500}\n"
                        "{\"param\": \"zos\", \"levtype\": \"sfc\", \"_offset\": 500, \"_length\": 500}\n" },
                      { "-oper-fc.grib2", current } };
    FileLoaderGRIB loader (&network, nullptr);
    QSignalSpy data (&loader, &FileLoaderGRIB::signalGribDataReceived);
    QSignalSpy error (&loader, &FileLoaderGRIB::signalGribLoadError);
    p = request ("ICON-2I", {"T"});
    p.x0 = 8.2;  p.x1 = 9.5;
    p.y0 = 41.2; p.y1 = 42.5;
    p.currents = true;
    loader.getGribFile (p);
    QTRY_VERIFY (! data.isEmpty () || ! error.isEmpty ());
    QVERIFY (error.isEmpty ());
    QVERIFY (data[0][1].toString ().startsWith ("ICON-2I_"));

    GribReader reader;
    reader.openFile (data[0][0].toString (), 1000);
    QVERIFY (reader.isOk ());
    QVERIFY (reader.getFirstGribRecord (DataCode (GRB_TEMP, LV_ABOV_GND, 2)) != nullptr);
    const GribRecord *cropped = reader.getFirstGribRecord (
                                        DataCode (GRB_CUR_VX, LV_GND_SURF, 0));
    QVERIFY (cropped != nullptr);
    QCOMPARE (cropped->getNi (), 3);                // 8, 9 and 10 E
    QCOMPARE (cropped->getNj (), 3);
    QVERIFY (std::fabs (cropped->getInterpolatedValue (8.7, 41.9) - 1) < 0.001);
}

//-------------------------------------------------------------------------------
void TestModelRuns::asksNoaaForTheRightData ()
{
    // The altitude of the 0 degree isotherm, not its temperature
    const GribProvider *noaa = GribProvider::forModel ("GFS");
    ModelRuns::store ("GFS", { run (startedRuns ("GFS").last (), ModelRun::Complete) });
    QStringList urls = noaa->buildUrls (request ("GFS", {"I"}));
    QCOMPARE (urls.size (), 5);
    QVERIFY (urls[0].contains ("&var_HGT=on&lev_0C_isotherm=on"));
    QVERIFY (! urls[0].contains ("var_TMP"));
    // One run for all the steps, with its own date
    const QDateTime time = startedRuns ("GFS").last ();
    for (const QString &url : urls)
        QVERIFY (url.endsWith (time.toString ("'&dir=%2Fgfs.'yyyyMMdd'%2F'HH'%2Fatmos'"))
                 && url.contains (time.toString ("'gfs.t'HH'z.pgrb2'")));

    GribRequestParams p = request ("None", {});
    p.waveModel = "WW3";
    p.waveParams = QStringList {"H", "D", "P"};
    urls = noaa->buildUrls (p);
    QCOMPARE (urls.size (), 5);
    QVERIFY (urls[0].contains ("&var_SWELL=on&var_SWDIR=on&var_SWPER=on&lev_1_in_sequence=on"));
    QVERIFY (! urls[0].contains ("lev_surface"));
    p.waveParams = QStringList {"s", "h", "d", "p"};
    urls = noaa->buildUrls (p);
    QVERIFY (urls[0].contains ("&var_HTSGW=on&var_DIRPW=on&var_PERPW=on"
                               "&var_WVHGT=on&var_WVDIR=on&var_WVPER=on&lev_surface=on"));
    QVERIFY (! urls[0].contains ("in_sequence"));
}

//-------------------------------------------------------------------------------
// WW3 has three swells, on the levels 1, 2 and 3 "in sequence".
//-------------------------------------------------------------------------------
void TestModelRuns::showsTheFirstSwell ()
{
    QByteArray message = sampleFile ("icon2i.grb");
    message.truncate (message.indexOf ("7777") + 4);
    message [6] = 10;                               // discipline: oceans
    int section4 = 16;
    while (section4 < message.size () && message [section4 + 4] != 4)
        section4 += qFromBigEndian<qint32> (message.constData () + section4);
    QVERIFY (section4 < message.size ());
    message [section4 + 9]  = 0;                    // waves...
    message [section4 + 10] = 8;                    // ...swell, height
    message [section4 + 22] = char (241);           // ordered sequence
    message [section4 + 23] = 0;
    QByteArray file;
    for (int level : { 3, 1, 2 }) {
        qToBigEndian<qint32> (level, message.data () + section4 + 24);
        int section5 = section4;
        while (message [section5 + 4] != 5)
            section5 += qFromBigEndian<qint32> (message.constData () + section5);
        const float reference = 10 * level;         // the smallest value
        quint32 bits;
        memcpy (&bits, &reference, 4);
        qToBigEndian (bits, message.data () + section5 + 11);
        file += message;
    }
    QTemporaryFile saved;
    QVERIFY (saved.open () && saved.write (file) == file.size () && saved.flush ());

    GribReader reader;
    reader.openFile (saved.fileName (), 10);
    QVERIFY (reader.isOk ());
    QCOMPARE (reader.getTotalNumberOfGribRecords (), 1);
    GribRecord *swell = reader.getFirstGribRecord (
                                DataCode (GRB_WAV_SWL_HT, LV_GND_SURF, 0));
    QVERIFY (swell);
    double lowest = 1e9;
    for (int j = 0; j < swell->getNj (); j++)
        for (int i = 0; i < swell->getNi (); i++)
            lowest = qMin (lowest, double (swell->getValue (i, j)));
    QVERIFY2 (lowest >= 10 && lowest < 20, qPrintable (QString::number (lowest)));
}

//-------------------------------------------------------------------------------
int main (int argc, char **argv)
{
    // An empty home for the settings, before anything reads them.
    QTemporaryDir home;
    for (const char *dir : {"XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME"})
        qputenv (dir, home.path ().toUtf8 ());
    QApplication app (argc, argv);
    Settings::initializeSettingsDir ();
    TestModelRuns test;
    return QTest::qExec (&test, argc, argv);
}
