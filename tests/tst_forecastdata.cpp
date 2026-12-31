#include <QTemporaryDir>
#include <QTimeZone>
#include <QtTest>
#include <cmath>

#include "EcmwfProvider.h"
#include "FakeNetwork.h"
#include "FileLoaderGRIB.h"
#include "ForecastFields.h"
#include "GribCropper.h"
#include "GribReader.h"
#include "IconGrid.h"
#include "IconProvider.h"
#include "ItaliaMeteoProvider.h"
#include "Therm.h"
#include "Util.h"
#include "tst_forecastdata.h"

#include <zlib.h>

namespace {

const double LON_WEST = 7.2, LON_EAST = 10.7, LAT = 44.3;

QString dataFile (const QString &name)
{
    return QStringLiteral (XYGRIB_SOURCE_DIR "/tests/data/") + name;
}

QString sampleFile ()
{
    return dataFile ("icon2i.grb");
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

// The first field of the sample, presented as another one.
QByteArray sampleAs (int center, int process, int discipline, int category,
                     int number, int levelType, int level)
{
    QByteArray message = contents (sampleFile ());
    message.truncate (qFromBigEndian<quint64> (message.constData () + 8));
    message[6] = char (discipline);
    const auto section = [&message] (int wanted) {
        qsizetype pos = 16;
        while (message.at (pos + 4) != wanted)
            pos += qFromBigEndian<quint32> (message.constData () + pos);
        return pos;
    };
    qToBigEndian<quint16> (center, message.data () + section (1) + 5);
    char *product = message.data () + section (4);
    product[9]  = char (category);
    product[10] = char (number);
    product[13] = char (process);
    product[22] = char (levelType);
    product[23] = 0;
    qToBigEndian<quint32> (level, product + 24);
    return message;
}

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

    // Cropped to 6 x 4 degrees: 99 x 67 points of 0.0625 degrees out of a
    // million, and as many bytes for each as a cell of the whole file.
    GribRequestParams p = request ("ICON-EU", {"T"}, 1, 3);
    p.x0 = 6;  p.x1 = 12;  p.y0 = 43;  p.y1 = 47;
    QVERIFY (IconProvider ().estimateSize (p, size));
    QVERIFY (size.croppedFile > 0 && size.croppedFile < size.file / 50);
    p.model = "ICON-2I";
    QVERIFY (ItaliaMeteoProvider ().estimateSize (p, size));
    QVERIFY (size.croppedFile > 0 && size.croppedFile < size.file / 10);
    p.model = "ECMWF";
    QVERIFY (EcmwfProvider ().estimateSize (p, size));
    QVERIFY2 (std::fabs (size.download/MB - 9 * 0.3) < 0.3, qPrintable (QString::number (size.download)));
    p.model = "ICON-EU";
    p.x0 = 100;  p.x1 = 110;
    QVERIFY (IconProvider ().estimateSize (p, size));
    QCOMPARE (size.croppedFile, qint64 (0));        // out of its domain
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

// The numbers of the wave fields in the files of WW3, EWAM and CWAM. The two
// DWD models give the period of the peak.
void TestForecastData::readsWaves_data ()
{
    QTest::addColumn<int> ("number");
    QTest::addColumn<int> ("levelType");
    QTest::addColumn<int> ("type");

    QTest::newRow ("height")                  << 3  << 101 << int (GRB_WAV_SIG_HT);
    QTest::newRow ("wind wave height")        << 5  << 1   << int (GRB_WAV_WND_HT);
    QTest::newRow ("wind wave period")        << 6  << 1   << int (GRB_WAV_WND_PER);
    QTest::newRow ("wind wave period, DWD")   << 35 << 101 << int (GRB_WAV_WND_PER);
    QTest::newRow ("swell height, WW3")       << 8  << 241 << int (GRB_WAV_SWL_HT);
    QTest::newRow ("swell period, WW3")       << 9  << 241 << int (GRB_WAV_SWL_PER);
    QTest::newRow ("swell period, DWD")       << 36 << 101 << int (GRB_WAV_SWL_PER);
}

void TestForecastData::readsWaves ()
{
    QFETCH (int, number);
    QFETCH (int, levelType);
    QFETCH (int, type);

    QTemporaryFile file;
    QVERIFY (file.open ());
    file.write (sampleAs (78, 255, 10, 0, number, levelType, 1));
    file.close ();
    GribReader reader;
    reader.openFile (file.fileName (), 1);
    QVERIFY (reader.isOk ());
    QVERIFY (reader.getFirstGribRecord (DataCode (type, LV_GND_SURF, 0)) != nullptr);
}

// ECMWF gives the geopotential instead of the height of a level, and the dew
// point instead of the humidity.
void TestForecastData::readsEcmwf ()
{
    QTemporaryFile file;
    QVERIFY (file.open ());
    file.write (sampleAs (98, 161, 0, 0, 0, 103, 2));
    file.write (sampleAs (98, 161, 0, 0, 6, 103, 2));
    file.write (sampleAs (98, 161, 0, 3, 4, 100, 50000));
    file.close ();
    GribReader reader;
    reader.openFile (file.fileName (), 3);
    QVERIFY (reader.isOk ());
    const auto value = [&] (int type, int levelType, int level) {
        return reader.getDateInterpolatedValue (DataCode (type, levelType, level),
                                                LON_WEST, LAT, runDate ());
    };
    const double sample = value (GRB_TEMP, LV_ABOV_GND, 2);
    QVERIFY (GribDataIsDef (sample));
    QCOMPARE (float (value (GRB_GEOPOT_HGT, LV_ISOBARIC, 500)), float (sample / 9.80665));
    // as warm as its dew point
    QCOMPARE (float (value (GRB_HUMID_REL, LV_ABOV_GND, 2)), 100.0f);
    QVERIFY (std::fabs (Therm::relHumidFromDewpoint (293.15, 283.15) - 52.5) < 0.5);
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
// The first field of a GRIB1 file (temperature, 72 x 37, 12 bits) with some bytes
// changed: the values that are not there are missing, a grid that makes no sense
// is left out, and the other fields are read as usual.
//-------------------------------------------------------------------------------
void TestForecastData::damagedRecordsAreNotRead_data ()
{
    QTest::addColumn<int> ("position");         // in the grid (32) or data section
    QTest::addColumn<QByteArray> ("bytes");
    QTest::addColumn<bool> ("isRead");
    QTest::addColumn<bool> ("endIsThere");

    const int grid = 8 + 28, values = grid + 32;
    QTest::newRow ("whole") << grid << QByteArray () << true << true;
    QTest::newRow ("more columns than values") << grid+6 << QByteArray ("\x03\x00", 2) << true << false;
    QTest::newRow ("columns not given") << grid+6 << QByteArray ("\xff\xff", 2) << false << false;
    QTest::newRow ("a huge grid") << grid+6 << QByteArray ("\xff\x00\xff\x00", 4) << false << false;
    QTest::newRow ("255 bits each") << values+10 << QByteArray ("\xff", 1) << false << false;
    QTest::newRow ("no bits: all alike") << values+10 << QByteArray ("\x00", 1) << true << true;
}

void TestForecastData::damagedRecordsAreNotRead ()
{
    QFETCH (int, position);
    QFETCH (QByteArray, bytes);
    QFETCH (bool, isRead);
    QFETCH (bool, endIsThere);
    QByteArray body = contents (dataFile ("global.grb"));
    body.replace (position, bytes.size (), bytes);
    QTemporaryDir dir;
    const QString name = dir.filePath ("damaged.grb");
    QFile file (name);
    QVERIFY (file.open (QIODevice::WriteOnly) && file.write (body) == body.size ());
    file.close ();

    GribReader reader;
    reader.openFile (name, 8);
    QVERIFY (reader.isOk ());
    const std::set<time_t> dates = reader.getListDates ();
    QCOMPARE (dates.size (), size_t (2));
    const DataCode temperature (GRB_TEMP, LV_ABOV_GND, 2);
    QVERIFY (reader.getRecord (temperature, *dates.rbegin ()) != nullptr);
    QVERIFY (reader.getRecord (DataCode (GRB_PRESSURE_MSL, LV_MSL, 0), *dates.begin ()) != nullptr);
    const GribRecord *record = reader.getRecord (temperature, *dates.begin ());
    QCOMPARE (record != nullptr, isRead);
    if (isRead) {                               // (the first row is the northern one)
        QVERIFY (GribDataIsDef (record->getValue (0, record->getNj () - 1)));
        QCOMPARE (GribDataIsDef (record->getValue (record->getNi () - 1, 0)), endIsThere);
    }
}

//-------------------------------------------------------------------------------
// The program used to be closed by lengths and counts that make no sense.
//-------------------------------------------------------------------------------
void TestForecastData::damagedMessagesDoNoHarm ()
{
    const QByteArray body = contents (dataFile ("packings.grb"));
    QTemporaryDir dir;
    const QString name = dir.filePath ("damaged.grb");
    qsizetype start = 0;
    int files = 0;
    while (start >= 0 && start < body.size ()) {
        qsizetype end = body.indexOf ("7777GRIB", start);
        end = end < 0 ? body.size () : end + 4;
        const QByteArray message = body.mid (start, end - start);
        for (int i = 16; i < 240; i += 3)       // (the sections before the values)
            for (char value : {char (0), char (0xff)}) {
                QByteArray damaged = message;
                damaged[i] = value;
                QFile file (name);
                QVERIFY (file.open (QIODevice::WriteOnly | QIODevice::Truncate));
                file.write (damaged);
                file.close ();
                GribReader reader;
                reader.openFile (name, 1);
                files ++;
            }
        start = end;
    }
    QCOMPARE (files, 12 * 75 * 2);
}

//-------------------------------------------------------------------------------
// The field of make_packings_grib.py.
//-------------------------------------------------------------------------------
void TestForecastData::everyPackingIsRead ()
{
    GribReader reader;
    reader.openFile (dataFile ("packings.grb"), 12);
    QVERIFY (reader.isOk ());
    const std::set<time_t> dates = reader.getListDates ();
    QCOMPARE (dates.size (), size_t (12));
    int hour = 0;
    for (time_t date : dates) {
        const GribRecord *record = reader.getRecord (DataCode (GRB_TEMP, LV_ABOV_GND, 2), date);
        QVERIFY (record != nullptr);
        for (int j = 0; j < 19; j++)
            for (int i = 0; i < 36; i++) {
                const int point = (18 - j)*36 + i;          // from the north
                const double value = record->getValue (i, j);
                const double expected = 283.15 + 20 * std::cos (qDegreesToRadians (-90 + 10.0*j))
                                                    * std::cos (qDegreesToRadians (10.0*i));
                const bool isMissing = hour >= 6 && point >= 100 && point < 200;
                QVERIFY2 (isMissing ? ! GribDataIsDef (value) : std::fabs (value-expected) < 0.02,
                          qPrintable (QString ("hour %1, point %2: %3 instead of %4")
                                      .arg (hour).arg (point).arg (value).arg (expected)));
            }
        hour ++;
    }
}

//-------------------------------------------------------------------------------
// The eight orders in which the points of a GRIB2 grid can be written.
//-------------------------------------------------------------------------------
void TestForecastData::everyScanningOrderIsRead_data ()
{
    QTest::addColumn<bool> ("eastwards");
    QTest::addColumn<bool> ("northwards");
    QTest::addColumn<bool> ("byRows");
    for (bool eastwards : {true, false})
        for (bool northwards : {true, false})
            for (bool byRows : {true, false})
                QTest::addRow ("%s, %s, by %s", eastwards ? "eastwards" : "westwards",
                               northwards ? "northwards" : "southwards", byRows ? "rows" : "columns")
                    << eastwards << northwards << byRows;
}

void TestForecastData::everyScanningOrderIsRead ()
{
    QFETCH (bool, eastwards);
    QFETCH (bool, northwards);
    QFETCH (bool, byRows);
    const int ni = 5, nj = 3;                   // from 10° E and 40° N, every degree
    const auto value = [] (int i, int j) {return g2float (i + 100*j);};
    std::vector<g2float> values;
    for (int k = 0; k < ni*nj; k++) {
        const int i = byRows ? k % ni : k / nj, j = byRows ? k / ni : k % nj;
        values.push_back (value (eastwards ? i : ni-1-i, northwards ? j : nj-1-j));
    }
    const g2int west = 10000000, east = 14000000, south = 40000000, north = 42000000;
    std::vector<g2int> grid {
        6, 0, 0, 0, 0, 0, 0, ni, nj, 0, 0,
        northwards ? south : north, eastwards ? west : east, 0x30,
        northwards ? north : south, eastwards ? east : west, 1000000, 1000000,
        (eastwards ? 0 : 0x80) | (northwards ? 0x40 : 0) | (byRows ? 0 : 0x20)};
    std::vector<g2int> product {0, 0, 2, 0, 0, 0, 0, 1, 6, 103, 0, 2, 255, 0, 0};
    gribfield field {};
    field.version = 2;
    field.igdtlen = grid.size ();
    field.igdtmpl = grid.data ();
    field.ipdtlen = product.size ();
    field.ipdtmpl = product.data ();
    field.ngrdpts = field.ndpts = values.size ();
    field.ibmap = 255;
    field.unpacked = field.expanded = 1;
    field.fld = values.data ();

    const Grib2Record record (&field, 1, 98, runDate (), 0);
    QVERIFY (record.isOk ());
    QCOMPARE (record.getNi (), ni);
    QCOMPARE (record.getNj (), nj);
    for (int j = 0; j < nj; j++)
        for (int i = 0; i < ni; i++) {
            double lon, lat;
            record.getXY (i, j, &lon, &lat);
            QCOMPARE (lon, 10.0 + i);
            QCOMPARE (lat, 40.0 + j);
            QCOMPARE (double (record.getValue (i, j)), double (value (i, j)));
        }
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

// Only the compressed files stay in memory, all of them.
static QString compressed (const QString &fileName, const QTemporaryDir &folder)
{
    const QString target = folder.filePath (QFileInfo (fileName).fileName () + ".gz");
    const QByteArray data = contents (fileName);
    gzFile file = gzopen (qPrintable (target), "wb");
    const bool isWritten = file && gzwrite (file, data.constData (), data.size ()) == data.size ();
    return file && gzclose (file) == Z_OK && isWritten ? target : QString ();
}

// One point out of two of the 12 x 10, every one with its own value.
void TestForecastData::largeFilesFitInMemory ()
{
    QTemporaryDir folder;
    GribReader reader;
    reader.openFile (compressed (sampleFile (), folder), fieldsForGridOf (31));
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
    QTemporaryDir folder;
    const QString file = compressed (dataFile ("global2.grb"), folder);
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

void TestForecastData::dayStartsInTheChosenTimeZone_data ()
{
    QTest::addColumn<QString> ("zone");
    QTest::addColumn<QDateTime> ("start");

    // 31 December, 20:15 UTC: it is already the first of January five hours to the east.
    QTest::newRow ("UTC")   << "UTC"   << QDateTime (QDate (2026, 12, 31), QTime (0, 0), Qt::UTC);
    QTest::newRow ("UTC+5") << "UTC+5" << QDateTime (QDate (2026, 12, 31), QTime (19, 0), Qt::UTC);
    QTest::newRow ("UTC-8") << "UTC-8" << QDateTime (QDate (2026, 12, 31), QTime (8, 0), Qt::UTC);
}

void TestForecastData::dayStartsInTheChosenTimeZone ()
{
    QFETCH (QString, zone);
    QFETCH (QDateTime, start);
    const QDateTime evening (QDate (2026, 12, 31), QTime (20, 15), Qt::UTC);

    Util::setSetting ("timeZone", zone);
    const time_t t = Util::startOfDay (evening.toSecsSinceEpoch ());
    Util::setSetting ("timeZone", "UTC");
    QCOMPARE (QDateTime::fromSecsSinceEpoch (t, Qt::UTC), start);
}

void TestForecastData::writtenNumbersAreTheNearest ()
{
    QCOMPARE (Util::formatDirection (45, false), QString ("45"));
    QCOMPARE (Util::formatDirection (44.6f, false), QString ("45"));
    QCOMPARE (Util::formatDirection (45.4f, false), QString ("45"));

    // Decametres. Under a deep low the 1000 hPa surface is below the sea.
    QCOMPARE (Util::formatGeopotAltitude (5604, false), QString ("560"));
    QCOMPARE (Util::formatGeopotAltitude (-88, false), QString ("-9"));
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

// Cells all of the same area over the whole globe, about 0.47 degrees apart.
void TestForecastData::globalNativeGridKeepsItsDetail ()
{
    const int n = 186000;
    std::vector<float> lat, lon;
    for (int i = 0; i < n; i++) {
        lat.push_back (float (std::asin (2*(i + 0.5)/n - 1) * 180 / M_PI));
        lon.push_back (float (std::remainder (i * 137.50776405, 360.0)));
    }
    IconGrid grid;
    grid.setLatitudes (lat);
    grid.setLongitudes (lon);
    QVERIFY (grid.placeTarget ());
    QCOMPARE (grid.Di (), 0.5);
    QCOMPARE (grid.Ni (), 720);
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

//-------------------------------------------------------------------------------
// The map shows the same from the cropped file as from the whole one.
void TestForecastData::cropKeepsTheValues_data ()
{
    QTest::addColumn<QString> ("name");
    QTest::addColumn<double> ("west");
    QTest::addColumn<double> ("south");
    QTest::addColumn<double> ("east");
    QTest::addColumn<double> ("north");
    QTest::newRow ("regular") << "icon2i.grb" << 7.2 << 42.8 << 9.9 << 45.1;
    QTest::newRow ("half out of the domain") << "icon2i.grb" << 0. << 40. << 9.9 << 44.;
    QTest::newRow ("smaller than a cell") << "icon2i.grb" << 9.1 << 44.1 << 9.2 << 44.2;
    QTest::newRow ("all the longitudes") << "global2.grb" << -180. << 30. << 179.9 << 62.;
    QTest::newRow ("Greenwich") << "global2.grb" << -12. << 30. << 23. << 62.;
    QTest::newRow ("date line") << "global2.grb" << 172. << -31. << 201. << 12.;
    QTest::newRow ("pole") << "global2.grb" << -40. << 71. << 40. << 90.;
    QTest::newRow ("native") << "iconeu.grb" << 7.01 << 43.52 << 8.13 << 44.49;
}

void TestForecastData::cropKeepsTheValues ()
{
    QFETCH (QString, name);
    QFETCH (double, west);
    QFETCH (double, south);
    QFETCH (double, east);
    QFETCH (double, north);
    const QByteArray original = contents (dataFile (name));
    QTemporaryDir dir;
    const QString target = dir.filePath ("crop.grb");
    int percent = 0;
    GribCropper cropper (GeoArea { west, south, east, north });
    QCOMPARE (cropper.cropFile (dataFile (name), target,
                                [&percent] (int p) { percent = p; return true; }),
              GribCropper::CROPPED);
    QCOMPARE (percent, 100);
    QCOMPARE (cropper.unreadableFields (), 0);
    QCOMPARE (contents (dataFile (name)), original);
    QVERIFY (QFileInfo (target).size () > 0);
    QVERIFY (QFileInfo (target).size () < original.size ());

    GribReader whole, crop;
    whole.openFile (dataFile (name), 200);
    crop.openFile (target, 200);
    QVERIFY (whole.isOk () && crop.isOk ());
    QCOMPARE (crop.getTotalNumberOfGribRecords (), whole.getTotalNumberOfGribRecords ());
    QCOMPARE (crop.getListDates (), whole.getListDates ());
    QVERIFY (crop.getAllDataCode () == whole.getAllDataCode ());
    int compared = 0;
    for (const DataCode &code : whole.getAllDataCode ()) {
        for (time_t date : whole.getListDates ()) {
            GribRecord *a = whole.getRecord (code, date);
            GribRecord *b = crop.getRecord (code, date);
            QCOMPARE (b == nullptr, a == nullptr);
            if (! a)
                continue;
            QVERIFY (b->getTotalNumberOfPoints () < a->getTotalNumberOfPoints ());
            QCOMPARE (b->getRecordRefDate (), a->getRecordRefDate ());
            QVERIFY (b->getDataCenterModel () == a->getDataCenterModel ());
            for (int i = 0; i <= 20; i++) {
                for (int j = 0; j <= 20; j++) {
                    const double lon = west + (east - west) * i / 20;
                    const double lat = south + (north - south) * j / 20;
                    const double va = a->getInterpolatedValue (lon, lat);
                    const double vb = b->getInterpolatedValue (lon, lat);
                    QVERIFY2 (std::fabs (va - vb) <= 1e-6 * std::fabs (va),
                              qPrintable (QString ("%1 %2: %3 %4").arg (lon).arg (lat)
                                                    .arg (va).arg (vb)));
                    compared ++;
                }
            }
        }
    }
    QVERIFY (compared > 400);
}

// Values and missing values where make_iconeu_grib.py puts them.
void TestForecastData::cropOfANativeGridIsInItsPlace ()
{
    QTemporaryDir dir;
    const QString target = dir.filePath ("crop.grb");
    GribCropper cropper (GeoArea { 7.01, 43.52, 8.13, 44.49 });
    QCOMPARE (cropper.cropFile (dataFile ("iconeu.grb"), target), GribCropper::CROPPED);
    const QByteArray body = contents (target);
    QCOMPARE (body.count ("GRIB"), 7);          // no more CLAT and CLON

    GribReader reader;
    reader.openFile (target, 100);
    QVERIFY (reader.isOk ());
    double x0, y0, x1, y1;
    QVERIFY (reader.getZoneExtension (&x0, &y0, &x1, &y1));
    QCOMPARE (x0, 7.0);
    QCOMPARE (x1, 8.1875);
    QCOMPARE (std::min (y0, y1), 43.5);
    QCOMPARE (std::max (y0, y1), 44.5);

    const time_t date = runDate () + 3*3600;
    const auto value = [&] (int type, int levelType, int level, double lon, double lat) {
        return reader.getDateInterpolatedValue (DataCode (type, levelType, level),
                                                lon, lat, date);
    };
    for (double lon = 7.05; lon < 8.1; lon += 0.1) {
        for (double lat = 43.55; lat < 44.4; lat += 0.1) {
            const double t = value (GRB_TEMP, LV_ABOV_GND, 2, lon, lat);
            const double expected = 283 + (lat - 43) + 2 * (lon - 6);
            QVERIFY2 (std::fabs (t - expected) < 0.15, qPrintable (QString::number (t - expected)));
        }
    }
    QVERIFY (std::fabs (value (GRB_GEOPOT_HGT, LV_ISOTHERM0, 0, 7.1, 44) - 2000) < 0.1);
    QVERIFY (! GribDataIsDef (value (GRB_GEOPOT_HGT, LV_ISOTHERM0, 0, 8, 44)));
    QCOMPARE (value (GRB_SNOW_DEPTH, LV_GND_SURF, 0, 7.5, 44.3), 0.5);
    QVERIFY (! GribDataIsDef (value (GRB_SNOW_DEPTH, LV_GND_SURF, 0, 7.5, 43.7)));
}

//-------------------------------------------------------------------------------
void TestForecastData::cropMakesNoFileInVain_data ()
{
    QTest::addColumn<QByteArray> ("body");
    QTest::addColumn<int> ("expected");
    const auto row = [] (const char *name, const QByteArray &body, int expected) {
        QTest::newRow (name) << body << expected;
    };
    // the area is 7-8 E, 43.5-44.5 N
    row ("GRIB1", contents (dataFile ("global.grb")), GribCropper::NOTHING_TO_CROP);
    row ("empty", QByteArray (), GribCropper::CANT_READ);
    row ("not a GRIB file", QByteArray (100000, 'G'), GribCropper::CANT_READ);
    row ("truncated", contents (dataFile ("global2.grb")).chopped (100),
         GribCropper::CANT_READ);
    // without the two coordinates nothing is known about the fields
    const QByteArray native = contents (dataFile ("iconeu.grb"));
    qsizetype third = native.indexOf ("7777GRIB", native.indexOf ("7777GRIB") + 8) + 4;
    row ("no coordinates", native.mid (third), GribCropper::CANT_READ);
}

void TestForecastData::cropMakesNoFileInVain ()
{
    QFETCH (QByteArray, body);
    QFETCH (int, expected);
    QTemporaryDir dir;
    QFile file (dir.filePath ("whole.grb"));
    QVERIFY (file.open (QIODevice::WriteOnly));
    file.write (body);
    file.close ();
    GribCropper cropper (GeoArea { 7, 43.5, 8, 44.5 });
    QCOMPARE (int (cropper.cropFile (file.fileName (), dir.filePath ("crop.grb"))), expected);
    QCOMPARE (QDir (dir.path ()).entryList (QDir::Files), QStringList ("whole.grb"));
}

void TestForecastData::cropCanBeStopped ()
{
    QTemporaryDir dir;
    const auto crop = [&dir] (const GeoArea &area, const QString &name) {
        return GribCropper (area).cropFile (dataFile ("iconeu.grb"), dir.filePath (name),
                                            [] (int percent) { return percent < 50; });
    };
    const GeoArea inside { 7, 43.5, 8, 44.5 };
    QCOMPARE (crop (inside, "crop.grb"), GribCropper::CANCELLED);
    QCOMPARE (crop (inside, "no such directory/crop.grb"), GribCropper::CANT_WRITE);

    const auto whole = [&dir] (const GeoArea &area) {
        return GribCropper (area).cropFile (dataFile ("iconeu.grb"), dir.filePath ("crop.grb"));
    };
    QCOMPARE (whole (GeoArea { 20, 30, 25, 35 }), GribCropper::OUTSIDE);
    QCOMPARE (whole (GeoArea { 0, 30, 20, 50 }), GribCropper::NOTHING_TO_CROP);
    QVERIFY (QDir (dir.path ()).isEmpty ());
}

// The good messages around the damaged ones are cropped all the same.
void TestForecastData::cropSkipsWhatIsDamaged ()
{
    QByteArray body = contents (sampleFile ());
    const int all = int (body.count ("GRIB"));
    const qsizetype second = body.indexOf ("7777GRIB") + 4;
    body [second + 16 + 21 + 4] = 9;        // a section which doesn't exist
    body.insert (second, "<html>not found</html>");
    QTemporaryDir dir;
    QFile file (dir.filePath ("whole.grb"));
    QVERIFY (file.open (QIODevice::WriteOnly));
    file.write (body);
    file.close ();
    GribCropper cropper (GeoArea { 7, 43, 9, 45 });
    QCOMPARE (cropper.cropFile (file.fileName (), dir.filePath ("crop.grb")),
              GribCropper::CROPPED);
    QCOMPARE (cropper.unreadableFields (), 1);
    QCOMPARE (contents (dir.filePath ("crop.grb")).count ("GRIB"), all - 1);
}

QTEST_GUILESS_MAIN (TestForecastData)
