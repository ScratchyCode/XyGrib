#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QtTest>
#include <cmath>
#include <cstring>
#include <map>

#include "FileLoaderGRIB.h"
#include "ForecastFields.h"
#include "GribReader.h"
#include "IconGrid.h"
#include "IconProvider.h"
#include "ItaliaMeteoProvider.h"
#include "tst_forecastdata.h"

namespace {

const double LON_WEST = 7.2, LON_EAST = 10.7, LAT = 44.3;

QString sampleFile ()
{
    return QStringLiteral (XYGRIB_SOURCE_DIR "/tests/data/icon2i.grb");
}

time_t runDate ()
{
    return QDateTime (QDate (2026, 12, 24), QTime (0, 0),
                      QTimeZone::utc ()).toSecsSinceEpoch ();
}

GribRequestParams request (const QString &model, const QStringList &data,
                           int days, int interval)
{
    GribRequestParams p;
    p.model = model;
    p.waveModel = "None";
    p.cycle = "last";
    p.days = days;
    p.interval = interval;
    p.atmParams = data;
    return p;
}

// The parameter part of the addresses, each one once.
QStringList parameters (const QStringList &urls, const QRegularExpression &re)
{
    QStringList list;
    for (const QString &url : urls) {
        const QRegularExpressionMatch m = re.match (url);
        const QString name = m.hasMatch () ? m.captured (1) : "UNEXPECTED " + url;
        if (! list.contains (name))
            list << name;
    }
    return list;
}

QStringList iconParameters (const QStringList &urls)
{
    static const QRegularExpression re (
        "^https://opendata\\.dwd\\.de/weather/nwp/v1/m/icon-eu/p/"
        "([A-Z0-9_]+(?:/lvt1/100/lv1/\\d+)?)/"
        "r/\\d{4}-\\d\\d-\\d\\dT\\d\\d%3A00/s/PT\\d{3}H00M\\.grib2$");
    return parameters (urls, re);
}

QStringList icon2iParameters (const QStringList &urls)
{
    static const QRegularExpression re (
        "^https://meteohub\\.agenziaitaliameteo\\.it/nwp/"
        "ICON-2I_SURFACE_PRESSURE_LEVELS/(?<run>\\d{10})/([A-Z0-9_]+)/"
        "ICON_2I_SURFACE_PRESSURE_LEVELS_\\k<run>_([A-Za-z]+-\\d+)\\.grib$");
    QStringList list;
    for (const QString &url : urls) {
        const QRegularExpressionMatch m = re.match (url);
        list << (m.hasMatch () ? m.captured (2) + " " + m.captured (3)
                               : "UNEXPECTED " + url);
    }
    return list;
}

QList<int> hours (const QStringList &urls, const QString &parameter)
{
    static const QRegularExpression re ("/s/PT(\\d{3})H00M");
    QList<int> list;
    for (const QString &url : urls)
        if (url.contains ("/p/" + parameter + "/"))
            list << re.match (url).captured (1).toInt ();
    return list;
}

QByteArray contents (const QString &fileName)
{
    QFile file (fileName);
    return file.open (QIODevice::ReadOnly) ? file.readAll () : QByteArray ();
}

// A native grid: points on staggered rows, like the cells of ICON.
struct NativeGrid
{
    std::vector<float> lat, lon;

    NativeGrid (double west, double east, double south, double north, double step)
    {
        bool odd = false;
        for (double y = south; y <= north; y += step, odd = ! odd)
            for (double x = west + (odd ? step/2 : 0); x <= east; x += step) {
                lat.push_back (float (y));
                lon.push_back (float (x));
            }
    }
    void giveTo (IconGrid &grid) const
    {
        grid.setLatitudes (lat);
        grid.setLongitudes (lon);
    }
};

// Answers like a web server, without a network.
class FakeReply : public QNetworkReply
{
    public:
        // cut: the connection is lost before the end of the body
        FakeReply (const QNetworkRequest &request, int status,
                   const QByteArray &body, QObject *parent, bool cut = false)
            : QNetworkReply (parent), body (body)
        {
            setRequest (request);
            setUrl (request.url ());
            setAttribute (QNetworkRequest::HttpStatusCodeAttribute, status);
            open (QIODevice::ReadOnly | QIODevice::Unbuffered);
            QTimer::singleShot (0, this, [this, status, cut] {
                if (status == 404) {
                    setError (ContentNotFoundError, "not found");
                    emit errorOccurred (ContentNotFoundError);
                }
                if (cut) {
                    setError (RemoteHostClosedError, "connection closed");
                    emit errorOccurred (RemoteHostClosedError);
                }
                setFinished (true);
                emit finished ();
            });
        }
        void abort () override {}
        qint64 bytesAvailable () const override
        { return body.size () - pos + QNetworkReply::bytesAvailable (); }

    protected:
        qint64 readData (char *data, qint64 maxSize) override
        {
            const qint64 n = qMin (maxSize, body.size () - pos);
            memcpy (data, body.constData () + pos, size_t (n));
            pos += n;
            return n;
        }

    private:
        QByteArray body;
        qint64 pos = 0;
};

class FakeNetwork : public QNetworkAccessManager
{
    public:
        std::map<QString, QByteArray> files;    // part of the address, contents
        QStringList asked;
        int cuts = 0;       // how many of the next files are incomplete

    protected:
        QNetworkReply * createRequest (Operation, const QNetworkRequest &request,
                                       QIODevice *) override
        {
            const QString url = request.url ().toString ();
            asked << url;
            for (const auto &file : files)
                if (url.contains (file.first)) {
                    if (cuts > 0) {
                        cuts --;
                        return new FakeReply (request, 200, file.second.chopped (1000),
                                              this, true);
                    }
                    return new FakeReply (request, 200, file.second, this);
                }
            return new FakeReply (request, 404, "<html>not found</html>", this);
        }
};

} // namespace

//-------------------------------------------------------------------------------
void TestForecastData::initTestCase ()
{
    QVERIFY2 (QFileInfo::exists (sampleFile ()), qPrintable (sampleFile ()));
}

//-------------------------------------------------------------------------------
// Names and levels as in the list of the server (December 2026).
void TestForecastData::iconEuUrls_data ()
{
    QTest::addColumn<QString> ("data");
    QTest::addColumn<QStringList> ("expected");
    const auto levels = [] (const QStringList &names, const QList<int> &hpa) {
        QStringList list;
        for (int p : hpa)
            for (const QString &name : names)
                list << name + "/lvt1/100/lv1/" + QString::number (100*p);
        return list;
    };
    const QStringList all {"T", "U", "V", "RELHUM", "FI"};

    QTest::newRow ("weather") << "weather" << QStringList {"WW"};
    QTest::newRow ("clouds")  << "cloudlayers" << QStringList {"CLCL", "CLCM", "CLCH"};
    QTest::newRow ("ceiling") << "ceiling" << QStringList {"CEILING"};
    QTest::newRow ("dew")     << "dew" << QStringList {"TD_2M"};
    QTest::newRow ("tminmax") << "tminmax" << QStringList {"TMAX_2M", "TMIN_2M"};
    QTest::newRow ("tground") << "tground" << QStringList {"T_G"};
    QTest::newRow ("snow limit") << "snowlimit" << QStringList {"SNOWLMT"};
    QTest::newRow ("snowfall") << "snowfall" << QStringList {"SNOW_GSP", "SNOW_CON"};
    QTest::newRow ("lightning") << "lightning" << QStringList {"LPI_CON_MAX"};
    QTest::newRow ("vapour")  << "vapour" << QStringList {"TQV"};
    QTest::newRow ("sun")     << "sun" << QStringList {"ASWDIR_S", "ASWDIFD_S"};
    QTest::newRow ("0 degrees") << "I" << QStringList {"HZEROCL"};
    QTest::newRow ("CIN")     << "i" << QStringList {"CIN_ML"};
    QTest::newRow ("1000")    << "1000" << levels (all, {1000});
    QTest::newRow ("925")     << "9" << levels (all, {925});
    QTest::newRow ("250")     << "250" << levels (all, {250});
    QTest::newRow ("sounding") << "skewt"
            << levels ({"T", "RELHUM"}, {1000, 950, 925, 900, 850, 800, 700,
                                         600, 500, 400, 300, 250, 200})
               + levels ({"U", "V"}, {1000, 925, 850, 700, 500, 300, 200})
               + QStringList {"PS", "T_2M", "TD_2M"};
}

void TestForecastData::iconEuUrls ()
{
    QFETCH (QString, data);
    QFETCH (QStringList, expected);
    const QStringList urls = IconProvider ().buildUrls (request ("ICON-EU", {data}, 1, 3));
    QCOMPARE (iconParameters (urls), QStringList ({"CLAT", "CLON"}) + expected);
    for (const QString &name : expected) {
        const QList<int> list = hours (urls, name);
        QVERIFY2 (list == QList<int> ({0, 3, 6, 9, 12, 15, 18, 21, 24})
                  || list == QList<int> ({3, 6, 9, 12, 15, 18, 21, 24}),
                  qPrintable (name));
    }
}

// Hourly to +78 h, then every three hours to +120 h.
void TestForecastData::iconEuHours ()
{
    const QStringList urls = IconProvider ().buildUrls (request ("ICON-EU", {"T"}, 10, 1));
    QList<int> expected;
    for (int h = 0; h <= 120; h += (h < 78 ? 1 : 3))
        expected << h;
    QCOMPARE (hours (urls, "T_2M"), expected);
}

//-------------------------------------------------------------------------------
void TestForecastData::icon2iUrls_data ()
{
    QTest::addColumn<QString> ("data");
    QTest::addColumn<QStringList> ("expected");
    const auto level = [] (const QStringList &names, int hpa) {
        QStringList list;
        for (const QString &name : names)
            list << name + " isobaricInhPa-" + QString::number (hpa);
        return list;
    };

    QTest::newRow ("weather") << "weather" << QStringList {"WW surface-0"};
    QTest::newRow ("clouds") << "cloudlayers" << QStringList {
            "CLCL isobaricLayer-800", "CLCM isobaricLayer-400", "CLCH isobaricLayer-0"};
    QTest::newRow ("dew") << "dew" << QStringList {"TD_2M heightAboveGround-2"};
    QTest::newRow ("tground") << "tground" << QStringList {"T_G surface-0"};
    QTest::newRow ("snow limit") << "snowlimit" << QStringList {"SNOWLMT isothermZero-0"};
    QTest::newRow ("snowfall") << "snowfall" << QStringList {
            "SNOW_GSP surface-0", "SNOW_CON surface-0"};
    QTest::newRow ("graupel") << "graupel" << QStringList {"GRAU_GSP surface-0"};
    QTest::newRow ("lightning") << "lightning" << QStringList {"LPI surface-0"};
    QTest::newRow ("supercell") << "supercell" << QStringList {
            "SDI_2 surface-0", "UH_MAX heightAboveSeaLayer-2000"};
    QTest::newRow ("shear") << "shear" << QStringList {
            "WSHEAR_U heightAboveGroundLayer-6000", "WSHEAR_V heightAboveGroundLayer-6000"};
    QTest::newRow ("vapour") << "vapour" << QStringList {"TQV surface-0"};
    QTest::newRow ("sun") << "sun" << QStringList {
            "ASWDIR_S surface-0", "ASWDIFD_S surface-0"};
    QTest::newRow ("1000") << "1000" << level ({"T", "U", "V", "RELHUM", "FI"}, 1000);
    QTest::newRow ("250") << "250" << level ({"T", "U", "V", "RELHUM", "FI"}, 250);
    QTest::newRow ("sounding") << "skewt"
            << level ({"T", "RELHUM", "U", "V"}, 1000) + level ({"T", "RELHUM", "U", "V"}, 925)
               + level ({"T", "RELHUM", "U", "V"}, 850) + level ({"T", "RELHUM", "U", "V"}, 700)
               + level ({"T", "RELHUM", "U", "V"}, 500) + level ({"T", "RELHUM", "U", "V"}, 250)
               + QStringList {"PS surface-0", "T_2M heightAboveGround-2",
                              "TD_2M heightAboveGround-2"};
}

void TestForecastData::icon2iUrls ()
{
    QFETCH (QString, data);
    QFETCH (QStringList, expected);
    QCOMPARE (icon2iParameters (ItaliaMeteoProvider ().buildUrls (
                    request ("ICON-2I", {data}, 1, 3))), expected);
}

//-------------------------------------------------------------------------------
// What the "More data" tab enables for a model gives something to download.
void TestForecastData::nothingUnknownIsOffered ()
{
    const IconProvider icon;
    const ItaliaMeteoProvider icon2i;
    QCOMPARE (icon.moreData ("ICON-EU").size (), 11);
    QCOMPARE (icon2i.moreData ("ICON-2I").size (), 12);
    for (const QString &data : icon.moreData ("ICON-EU"))
        QVERIFY2 (! icon.buildUrls (request ("ICON-EU", {data}, 1, 3)).isEmpty (),
                  qPrintable (data));
    for (const QString &data : icon2i.moreData ("ICON-2I"))
        QVERIFY2 (! icon2i.buildUrls (request ("ICON-2I", {data}, 1, 3)).isEmpty (),
                  qPrintable (data));
    // ...and is not asked to the models it is not offered for.
    QVERIFY (icon.moreData ("ICON").isEmpty ());
    for (const QString &data : icon.moreData ("ICON-EU") + icon2i.moreData ("ICON-2I"))
        QVERIFY2 (icon.buildUrls (request ("ICON", {data}, 1, 3)).isEmpty (),
                  qPrintable (data));
}

//-------------------------------------------------------------------------------
void TestForecastData::sizeEstimates ()
{
    const double MB = 1024*1024;
    GribSizeEstimate size;
    // Nine files of T_2M: 0.99 million bytes each.
    QVERIFY (IconProvider ().estimateSize (request ("ICON-EU", {"T"}, 1, 3), size));
    QVERIFY2 (std::fabs (size.download/MB - 8.5) < 1, qPrintable (QString::number (size.download)));
    QCOMPARE (size.file, size.download);

    // The size of the files on the server, and of nine of their 73 hours.
    QVERIFY (ItaliaMeteoProvider ().estimateSize (request ("ICON-2I", {"T"}, 1, 3), size));
    QCOMPARE (size.download, qint64 (84566777));
    QCOMPARE (size.file, qint64 (84566777 / 73 * 9));

    QVERIFY (IconProvider ().estimateSize (request ("ICON-EU", {}, 1, 3), size));
    QCOMPARE (size.download, qint64 (0));
}

//-------------------------------------------------------------------------------
// Values of make_icon2i_grib.py, in the units of the program.
void TestForecastData::readsIcon2iFields_data ()
{
    QTest::addColumn<int> ("type");
    QTest::addColumn<int> ("levelType");
    QTest::addColumn<int> ("level");
    QTest::addColumn<double> ("atHour3");
    QTest::addColumn<double> ("atHour6");

    const auto row = [] (const char *name, int type, int levelType, int level,
                         double v3, double v6) {
        QTest::newRow (name) << type << levelType << level << v3 << v6;
    };
    row ("temperature",  GRB_TEMP, LV_ABOV_GND, 2,          286.15, 289.15);
    row ("surface temperature", GRB_TEMP, LV_GND_SURF, 0,   285, 285);
    row ("weather",      GRB_WEATHER, LV_GND_SURF, 0,       95, 95);
    row ("low clouds",   GRB_CLOUD_TOT, LV_CLOUD_LOW_LAYER, 0, 10, 10);
    row ("middle clouds", GRB_CLOUD_TOT, LV_CLOUD_MID_LAYER, 0, 20, 20);
    row ("high clouds",  GRB_CLOUD_TOT, LV_CLOUD_HIG_LAYER, 0, 30, 30);
    row ("snow limit",   GRB_SNOW_LIMIT, LV_GND_SURF, 0,    1200, 1200);
    // both kinds of snow together, during the last hour
    row ("snowfall",     GRB_SNOWFALL, LV_GND_SURF, 0,      0.75, 0.75);
    row ("graupel",      GRB_GRAUPEL, LV_GND_SURF, 0,       0.125, 0.125);
    row ("lightning",    GRB_LIGHTNING, LV_GND_SURF, 0,     7, 7);
    row ("supercells",   GRB_SUPERCELL, LV_GND_SURF, 0,     3, 3);
    row ("updraft helicity", GRB_HELICITY, LV_GND_SURF, 0,  80, 80);
    row ("wind shear",   GRB_SHEAR, LV_GND_SURF, 0,         5, 5);
    row ("water vapour", GRB_WATER_VAPOUR, LV_ATMOS_ALL, 0, 25, 25);
    // direct and diffuse together, mean of the last hour
    row ("radiation",    GRB_RADIATION, LV_GND_SURF, 0,     320, 620);
    row ("250 hPa temperature", GRB_TEMP, LV_ISOBARIC, 250, 220, 220);
    row ("1000 hPa height", GRB_GEOPOT_HGT, LV_ISOBARIC, 1000, 100, 100);
}

void TestForecastData::readsIcon2iFields ()
{
    QFETCH (int, type);
    QFETCH (int, levelType);
    QFETCH (int, level);
    QFETCH (double, atHour3);
    QFETCH (double, atHour6);

    GribReader reader;
    reader.openFile (sampleFile (), 1000);
    QVERIFY (reader.isOk ());
    const DataCode code (type, levelType, level);
    const time_t start = runDate ();
    const auto value = [&] (int hour) {
        return reader.getDateInterpolatedValue (code, LON_WEST, LAT, start + 3600*hour);
    };
    const double tolerance = 1e-3 * std::fabs (atHour6);
    QVERIFY2 (std::fabs (value (3) - atHour3) <= tolerance, qPrintable (QString::number (value (3))));
    QVERIFY2 (std::fabs (value (6) - atHour6) <= tolerance, qPrintable (QString::number (value (6))));
}

void TestForecastData::missingValuesStayMissing ()
{
    GribReader reader;
    reader.openFile (sampleFile (), 1000);
    const DataCode code (GRB_SNOW_LIMIT, LV_GND_SURF, 0);
    const double v = reader.getDateInterpolatedValue (code, LON_EAST, LAT,
                                                      runDate ());
    QVERIFY2 (! GribDataIsDef (v), qPrintable (QString::number (v)));
}

// Half way between a storm (95) and no weather there is no snow.
void TestForecastData::weatherCodesAreNotMixed ()
{
    GribReader reader;
    reader.openFile (sampleFile (), 1000);
    const DataCode code (GRB_WEATHER, LV_GND_SURF, 0);
    for (double lon = 8; lon < 10; lon += 0.05) {
        const double v = reader.getDateInterpolatedValue (code, lon, LAT,
                                                          runDate ());
        QVERIFY2 (v == 0 || v == 95, qPrintable (QString::number (v)));
    }
}

void TestForecastData::everyWeatherCodeHasAName ()
{
    const DataCode code (GRB_WEATHER, LV_GND_SURF, 0);
    for (int ww = 45; ww < 100; ww++) {
        QVERIFY2 (! ForecastFields::weatherText (ww).isEmpty (), qPrintable (QString::number (ww)));
        QVERIFY (ForecastFields::formatShort (code, ww) != "-");
    }
    for (int ww : {0, 1, 2, 3})
        QVERIFY (! ForecastFields::weatherText (ww).isEmpty ());
    QCOMPARE (ForecastFields::weatherGroup (66), 66);
    QCOMPARE (ForecastFields::weatherGroup (75), 75);
    QCOMPARE (ForecastFields::weatherGroup (77), 71);
    QCOMPARE (ForecastFields::weatherGroup (86), 85);
    QCOMPARE (ForecastFields::weatherGroup (96), 96);
}

//-------------------------------------------------------------------------------
void TestForecastData::keepsTheHoursSelected_data ()
{
    QTest::addColumn<int> ("days");
    QTest::addColumn<int> ("interval");
    QTest::addColumn<QList<int>> ("expected");
    QTest::newRow ("everything")    << 3 << 1 << QList<int> {0, 1, 2, 3, 4, 5, 6};
    QTest::newRow ("one day")       << 1 << 1 << QList<int> {0, 1, 2, 3, 4, 5, 6};
    QTest::newRow ("every 3 hours") << 1 << 3 << QList<int> {0, 3, 6};
    QTest::newRow ("every 6 hours") << 3 << 6 << QList<int> {0, 6};
}

void TestForecastData::keepsTheHoursSelected ()
{
    QFETCH (int, days);
    QFETCH (int, interval);
    QFETCH (QList<int>, expected);
    const QByteArray body = contents (sampleFile ());
    const QByteArray kept = ItaliaMeteoProvider ().selectMessages (
                                body, request ("ICON-2I", {"T"}, days, interval));
    // 20 fields, 6 of them without the first hour
    QCOMPARE (kept.count ("GRIB"), 20 * expected.size () - 6);
    QVERIFY (kept.endsWith ("7777"));

    QTemporaryDir dir;
    QFile file (dir.filePath ("kept.grb"));
    QVERIFY (file.open (QIODevice::WriteOnly));
    file.write (kept);
    file.close ();
    GribReader reader;
    reader.openFile (file.fileName (), 1000);
    QVERIFY (reader.isOk ());

    QList<int> found;
    for (time_t date : reader.getListDates ())
        found << int ((date - runDate ()) / 3600);
    QCOMPARE (found, expected);
    // The accumulations are right with any interval.
    const double snow = reader.getDateInterpolatedValue (
                DataCode (GRB_SNOWFALL, LV_GND_SURF, 0), LON_WEST, LAT,
                runDate () + 6*3600);
    QVERIFY2 (std::fabs (snow - 0.75) < 1e-3, qPrintable (QString::number (snow)));
}

void TestForecastData::damagedFilesAreLeftAlone ()
{
    const GribRequestParams p = request ("ICON-2I", {"T"}, 1, 3);
    const QByteArray body = contents (sampleFile ());
    const ItaliaMeteoProvider provider;
    QCOMPARE (provider.selectMessages (body.chopped (100), p), body.chopped (100));
    QCOMPARE (provider.selectMessages (body.mid (3), p), body.mid (3));
    QCOMPARE (provider.selectMessages (QByteArray (), p), QByteArray ());

    // Section lengths that make no sense: no crash, and nothing is lost.
    QByteArray broken = body;
    for (int i = 16; i < 20; i++)
        broken[i] = char (0xff);
    const QByteArray kept = provider.selectMessages (broken, p);
    QVERIFY (kept.startsWith (broken.left (100)));
}

//-------------------------------------------------------------------------------
void TestForecastData::downloadsAndJoinsTheFiles ()
{
    const QByteArray body = contents (sampleFile ());
    const GribRequestParams p = request ("ICON-2I", {"supercell", "shear"}, 1, 6);
    FakeNetwork network;
    network.files ["/SDI_2/"] = body;
    network.files ["/WSHEAR_V/"] = body;        // the other two are missing

    FileLoaderGRIB loader (&network, nullptr);
    QByteArray received;
    connect (&loader, &FileLoaderGRIB::signalGribDataReceived, this,
             [&received] (const QString &file, const QString &) { received = contents (file); });
    QSignalSpy error (&loader, &FileLoaderGRIB::signalGribLoadError);
    loader.getGribFile (p);
    QTRY_VERIFY (! received.isEmpty () || ! error.isEmpty ());
    QVERIFY (error.isEmpty ());
    QCOMPARE (network.asked.size (), 4);
    const QByteArray kept = ItaliaMeteoProvider ().selectMessages (body, p);
    QVERIFY (kept.size () < body.size () / 2);
    QVERIFY (received == kept + kept);
}

void TestForecastData::downloadSaysWhenThereIsNothing ()
{
    FakeNetwork network;
    FileLoaderGRIB loader (&network, nullptr);
    QSignalSpy data (&loader, &FileLoaderGRIB::signalGribDataReceived);
    QSignalSpy error (&loader, &FileLoaderGRIB::signalGribLoadError);
    loader.getGribFile (request ("ICON-2I", {"weather"}, 1, 1));
    QTRY_COMPARE (error.size (), 1);
    loader.getGribFile (request ("ICON-EU", {}, 1, 1));
    QCOMPARE (error.size (), 2);
    QVERIFY (data.isEmpty ());
}

// Half a file has the same status as a whole one, 200.
void TestForecastData::incompleteFilesAreAskedAgain ()
{
    const QByteArray body = contents (sampleFile ());
    const GribRequestParams p = request ("ICON-2I", {"weather"}, 3, 1);
    FakeNetwork network;
    network.files ["/WW/"] = body;
    network.cuts = 1;

    QString fileName;
    {
        FileLoaderGRIB loader (&network, nullptr);
        connect (&loader, &FileLoaderGRIB::signalGribDataReceived, this,
                 [&fileName] (const QString &file, const QString &) { fileName = file; });
        QSignalSpy error (&loader, &FileLoaderGRIB::signalGribLoadError);
        loader.getGribFile (p);
        QTRY_VERIFY (! fileName.isEmpty () || ! error.isEmpty ());
        QVERIFY (error.isEmpty ());
        QCOMPARE (network.asked.size (), 2);
        QVERIFY (contents (fileName) == body);
    }
    // Nobody took it: nothing stays on the disk.
    QVERIFY (! QFileInfo::exists (fileName));
}

//-------------------------------------------------------------------------------
// The number of fields for which there is memory for so many points each.
static int fieldsForGridOf (int points)
{
    return int (std::min (2e9, Util::memoryForData () / sizeof (data_t) / points));
}

// One point out of two of the 12 x 10, every one with its own value.
void TestForecastData::largeFilesFitInMemory ()
{
    GribReader reader;
    reader.openFile (sampleFile (), fieldsForGridOf (31));
    QVERIFY (reader.isOk ());
    const GribRecord *rec = reader.getRecord (DataCode (GRB_WEATHER, LV_GND_SURF, 0),
                                              runDate ());
    QVERIFY (rec != nullptr);
    QCOMPARE (rec->getNi (), 6);
    QCOMPARE (rec->getNj (), 5);
    double lon, lat;
    for (int i = 0; i < 6; i++) {
        rec->getXY (i, 4, &lon, &lat);
        QVERIFY2 (std::fabs (lon - (6 + i)) < 1e-6, qPrintable (QString::number (lon)));
        QVERIFY2 (std::fabs (lat - 46) < 1e-6, qPrintable (QString::number (lat)));
        QCOMPARE (rec->getValue (i, 4), lon < 9 ? 95.0 : 0.0);
    }
    // the points with no value too
    rec = reader.getRecord (DataCode (GRB_SNOW_LIMIT, LV_GND_SURF, 0), runDate ());
    QVERIFY (rec != nullptr);
    QVERIFY (GribDataIsDef (rec->getValue (2, 4)));
    QVERIFY (! GribDataIsDef (rec->getValue (3, 4)));
}

// No gap where the last column meets the first.
void TestForecastData::worldStaysClosedWhenThinned ()
{
    const QString file = XYGRIB_SOURCE_DIR "/tests/data/global2.grb";
    GribReader whole, thinned;
    whole.openFile (file, 1000);
    QVERIFY (whole.isOk ());
    const GribRecord *w = whole.getFirstGribRecord ();
    thinned.openFile (file, fieldsForGridOf (w->getNi () * w->getNj () / 5));
    QVERIFY (thinned.isOk ());
    const GribRecord *t = thinned.getFirstGribRecord ();
    QVERIFY (t->getNi () < w->getNi ());
    QCOMPARE (w->getNi () % t->getNi (), 0);
    double w0, t0, t1, lat;
    w->getXY (0, 0, &w0, &lat);
    t->getXY (0, 0, &t0, &lat);
    t->getXY (t->getNi () - 1, 0, &t1, &lat);
    QVERIFY (std::fabs (w0 - t0) < 1e-6);
    QVERIFY (std::fabs (t1 - t0 + 360.0 / t->getNi () - 360) < 1e-3);
}

void TestForecastData::dryAirHasADewPoint ()
{
    const double tempK = 250;
    for (double humidity : { 0.0, 0.001, 5.0, 100.0 }) {
        const double dewpoint = DataRecordAbstract::dewpointHardy (tempK, humidity);
        QVERIFY2 (std::isfinite (dewpoint), qPrintable (QString::number (humidity)));
        QVERIFY (dewpoint > 0 && dewpoint <= tempK);
    }
}

//-------------------------------------------------------------------------------
// The regular grid used to have cells of one degree whatever the model.
void TestForecastData::nativeGridKeepsItsDetail ()
{
    IconGrid grid;
    const NativeGrid native (6, 14, 40, 46, 0.05);
    native.giveTo (grid);
    QVERIFY (grid.buildTarget ());
    QVERIFY2 (grid.Di () > 0.03 && grid.Di () < 0.07, qPrintable (QString::number (grid.Di ())));

    // Every value is found again at its place.
    std::vector<g2float> values, out;
    for (size_t i = 0; i < native.lat.size (); i++)
        values.push_back (native.lon[i] + 10*native.lat[i]);
    grid.resample (values.data (), nullptr, int (values.size ()), out);
    QCOMPARE (out.size (), size_t (grid.Ni ()) * grid.Nj ());
    for (int j = 1; j < grid.Nj ()-1; j++)
        for (int i = 1; i < grid.Ni ()-1; i++) {
            const double expected = grid.xMin () + i*grid.Di ()
                                    + 10*(grid.yMin () + j*grid.Dj ());
            QVERIFY (std::fabs (out[j*grid.Ni () + i] - expected) < 0.4);
        }
}

void TestForecastData::nativeGridFitsInMemory ()
{
    IconGrid grid;
    NativeGrid (6, 14, 40, 46, 0.05).giveTo (grid);
    QVERIFY (grid.buildTarget (2000));
    // the borders are rounded outwards
    QVERIFY2 (grid.Ni () * grid.Nj () < 2400 && grid.Ni () * grid.Nj () > 1000,
              qPrintable (QString::number (grid.Ni () * grid.Nj ())));
}

// No value is invented where the model has no cells.
void TestForecastData::nativeGridEndsWithTheData ()
{
    NativeGrid native (6, 14, 40, 46, 0.05);
    std::vector<float> lat, lon;
    for (size_t i = 0; i < native.lat.size (); i++) {
        if (native.lon[i] > 10 && native.lat[i] > 43)
            continue;           // a corner is missing
        lat.push_back (native.lat[i]);
        lon.push_back (native.lon[i]);
    }
    native.lat = lat;
    native.lon = lon;
    IconGrid grid;
    native.giveTo (grid);
    QVERIFY (grid.buildTarget ());
    const std::vector<g2float> values (lat.size (), 5.f);
    std::vector<g2float> out;
    grid.resample (values.data (), nullptr, int (values.size ()), out);
    const auto at = [&] (double x, double y) {
        return out[std::lround ((y - grid.yMin ())/grid.Dj ()) * grid.Ni ()
                   + std::lround ((x - grid.xMin ())/grid.Di ())];
    };
    QCOMPARE (at (8, 45), 5.f);
    QCOMPARE (at (12, 41), 5.f);
    QVERIFY (! GribDataIsDef (at (12, 45)));
}

QTEST_GUILESS_MAIN (TestForecastData)
