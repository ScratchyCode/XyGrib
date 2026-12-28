/**********************************************************************
XyGrib: meteorological GRIB file viewer
Copyright (C) 2008-2012 - Jacques Zaninetti - http://www.zygrib.org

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

#include "EcmwfProvider.h"

#include <QDate>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTime>
#include <QTimeZone>

//---------------------------------------------------------------------------
EcmwfProvider::EcmwfProvider ()
{
}

//---------------------------------------------------------------------------
QString EcmwfProvider::name () const
{
    return "ECMWF Open Data";
}

//---------------------------------------------------------------------------
QStringList EcmwfProvider::models () const
{
    return QStringList () << "ECMWF";
}

//---------------------------------------------------------------------------
// The open data appear all together, in the runs of December 2026 about
// 7 h 35 min after the start of the 00/12Z runs and 6 h 30 min after 06/18Z.
//---------------------------------------------------------------------------
RunSchedule EcmwfProvider::runSchedule (const QString& /*model*/) const
{
    return RunSchedule { { 0, 6, 12, 18 }, {}, 8 };
}

// 00/12Z go to +360 h, more than the ten days of the dialog.
int EcmwfProvider::lastForecastHour (const QString& /*model*/,
                                     const QDateTime& run) const
{
    return run.time ().hour () % 12 == 0 ? 240 : 144;
}

//---------------------------------------------------------------------------
QString EcmwfProvider::filesOfRun (const QDateTime& run)
{
    return "https://data.ecmwf.int/forecasts/" + run.toString ("yyyyMMdd") + "/"
            + run.toString ("HH") + "z/ifs/0p25/oper/"
            + run.toString ("yyyyMMddHH") + "0000-";
}

QString EcmwfProvider::fileOfRun (const QString& /*model*/, const QDateTime& run,
                                  int hour) const
{
    return filesOfRun (run) + QString::number (hour) + "h-oper-fc.index";
}

//---------------------------------------------------------------------------
// 3-hourly steps to +144 h, then 6-hourly.
//---------------------------------------------------------------------------
QList<int> EcmwfProvider::forecastHours (const GribRequestParams& p) const
{
    const QDateTime start = run (p.model, p.cycle);
    const int runEnd = lastForecastHour (p.model, start);
    const int step = (p.interval > 0) ? p.interval : 3;
    // the first and the last hour wanted, counted from the start of the run
    const int first = p.from.isValid () ? int (start.secsTo (p.from) / 3600) : 0;
    const int last  = p.to.isValid () ? int (start.secsTo (p.to) / 3600)
                                      : p.days * 24;
    QList<int> hours;
    for (int h = first; h <= qMin (last, runEnd); h += step)
        if (h >= 0 && h % (h <= 144 ? 3 : 6) == 0)
            hours << h;
    return hours;
}

//---------------------------------------------------------------------------
// The dialog's single-letter alphabet to ECMWF open-data field names.
// Names verified against the live .index files (2026-12): surface
// 10u/10v/10fg/msl/tp/tcc/2t/2d/sd/mucape/sve/svn, pressure levels z/t/u/v/r.
// Letters without an open-data equivalent (0 degC isotherm, categorical
// snow/freezing rain, CIN, reflectivity) are dropped, not 404-ed.
// The 3-hourly min/max 2 m temperature fields are deliberately NOT mapped:
// they arrive as plain (0,0) temperature records and would collide with 2t.
//---------------------------------------------------------------------------
QList<EcmwfProvider::Field> EcmwfProvider::fieldsFor (const GribRequestParams& p)
{
    QList<Field> out;
    auto add = [&out] (const QString& param, const QString& levtype,
                       const QString& levelist = QString ()) {
        Field f; f.param = param; f.levtype = levtype; f.levelist = levelist;
        for (int i = 0; i < out.size (); i++) {
            if (out.at (i).param == f.param && out.at (i).levtype == f.levtype
                && out.at (i).levelist == f.levelist)
                return;
        }
        out << f;
    };

    const QStringList& a = p.atmParams;
    if (a.contains ("W")) { add ("10u", "sfc"); add ("10v", "sfc"); }
    if (a.contains ("G"))      add ("10fg",  "sfc");
    if (a.contains ("P"))      add ("msl",   "sfc");
    if (a.contains ("R"))      add ("tp",    "sfc");
    if (a.contains ("C"))      add ("tcc",   "sfc");
    if (a.contains ("T"))      add ("2t",    "sfc");
    // the humidity is not there, the reader computes it from these
    if (a.contains ("H")) { add ("2d", "sfc"); add ("2t", "sfc"); }
    if (a.contains ("S"))      add ("sd",    "sfc");
    if (a.contains ("c"))      add ("mucape","sfc");
    // currents at the surface of the sea
    if (a.contains ("current")) { add ("sve", "sfc"); add ("svn", "sfc"); }

    // Isobaric levels: the dialog letters 2..9 mean 200..925 hPa.
    // skew-T ("skewt") forces the full level set, like the other providers.
    static const char* const levelParams[] = { "z", "t", "u", "v", "r" };
    const QStringList levels = QStringList ()
            << "200" << "300" << "400" << "500" << "600" << "700" << "850" << "925";
    const QStringList letters = QStringList ()
            << "2" << "3" << "4" << "5" << "6" << "7" << "8" << "9";
    const bool allLevels = a.contains ("skewt");
    for (int i = 0; i < levels.size (); i++) {
        if (! allLevels && ! a.contains (letters.at (i)))
            continue;
        for (const char* prm : levelParams)
            add (QString::fromLatin1 (prm), "pl", levels.at (i));
    }
    return out;
}

//---------------------------------------------------------------------------
// Measured on the 0.25 degree files of a run of December 2026.
//---------------------------------------------------------------------------
double EcmwfProvider::bytesPerPoint (const Field& field)
{
    const bool level = (field.levtype == "pl");
    if (level && field.param == "z")
        return 0.9;
    if (level && (field.param == "u" || field.param == "v"))
        return 0.53;
    if (field.param == "10u" || field.param == "10v")
        return 0.71;
    if (field.param == "msl")
        return 0.5;
    if (field.param == "sve" || field.param == "svn")
        return 0.54;
    if (field.param == "tcc")
        return 0.44;
    if (field.param == "tp")
        return 0.15;
    if (field.param == "sd")
        return 0.1;
    return 0.3;
}

bool EcmwfProvider::estimateSize (const GribRequestParams& p,
                                  GribSizeEstimate& size) const
{
    const qint64 nbSteps = forecastHours (p).size ();
    const RegularGrid grid { -180, -90, 0.25, 0.25, 1440, 721 };
    const qint64 pointsInArea = grid.pointsIn (p.area ());
    size = GribSizeEstimate ();
    for (const Field& f : fieldsFor (p)) {
        size.download      += nbSteps * qint64 (bytesPerPoint (f) * grid.points ());
        size.memory        += nbSteps * grid.points () * qint64 (sizeof (float));
        size.croppedFile   += nbSteps * qint64 (bytesPerPoint (f) * pointsInArea);
        size.croppedMemory += nbSteps * pointsInArea * qint64 (sizeof (float));
    }
    size.file = size.download;
    if (p.cropToArea) {
        size.file   = size.croppedFile;
        size.memory = size.croppedMemory;
    }
    return true;
}

//---------------------------------------------------------------------------
QStringList EcmwfProvider::buildUrls (const GribRequestParams& p) const
{
    // This provider never downloads whole step files; everything goes
    // through the index/range path below.
    Q_UNUSED (p);
    return QStringList ();
}

QStringList EcmwfProvider::buildIndexUrls (const GribRequestParams& p) const
{
    QStringList urls;
    if (! models ().contains (p.model))
        return urls;
    if (fieldsFor (p).isEmpty ())
        return urls;

    const QString files = filesOfRun (run (p.model, p.cycle));
    for (int h : forecastHours (p))
        urls << files + QString::number (h) + "h-oper-fc.index";
    return urls;
}

//---------------------------------------------------------------------------
// Parse one .index body (JSON lines, one GRIB field per record) and emit a
// byte-range task for every requested field it contains. The .grib2 URL is
// the index URL with the extension swapped; offsets are stable for the
// lifetime of the published file.
//---------------------------------------------------------------------------
QList<GribRangeTask> EcmwfProvider::expandIndex (const QString& indexUrl,
        const QByteArray& indexBody,
        const GribRequestParams& p) const
{
    QList<GribRangeTask> tasks;
    if (! indexUrl.endsWith (".index"))
        return tasks;

    QString gribUrl = indexUrl;
    gribUrl.chop (QStringLiteral (".index").size ());
    gribUrl += ".grib2";

    const QList<Field> want = fieldsFor (p);
    if (want.isEmpty ())
        return tasks;

    const QList<QByteArray> lines = indexBody.split ('\n');
    for (const QByteArray& line : lines) {
        if (line.trimmed ().isEmpty ())
            continue;
        const QJsonDocument doc = QJsonDocument::fromJson (line);
        if (! doc.isObject ())
            continue;
        const QJsonObject o = doc.object ();
        const QString param   = o["param"].toString ();
        const QString levtype = o["levtype"].toString ();
        // surface records carry no levelist; QString() keeps them equal
        const QString levelist = o["levelist"].toString ();
        for (const Field& f : want) {
            if (f.param == param && f.levtype == levtype
                && f.levelist == levelist) {
                GribRangeTask t;
                t.url   = gribUrl;
                t.begin = static_cast<qint64> (o["_offset"].toDouble ());
                t.end   = t.begin + static_cast<qint64> (o["_length"].toDouble ()) - 1;
                t.cropToArea = p.cropToArea;
                tasks << t;
                break;   // one record per field; stop at the first match
            }
        }
    }
    return tasks;
}
