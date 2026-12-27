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

#include "ItaliaMeteoProvider.h"
#include "NoaaNomadsProvider.h"

#include <QDate>
#include <QDateTime>
#include <QSet>
#include <QTime>
#include <QTimeZone>
#include <QtEndian>

#include <cstring>

// Last forecast hour of a run.
static const int LAST_HOUR = 72;

//---------------------------------------------------------------------------
ItaliaMeteoProvider::ItaliaMeteoProvider ()
{
}

QString ItaliaMeteoProvider::name () const
{
    return "ItaliaMeteo Open Data";
}

QStringList ItaliaMeteoProvider::supportedModels ()
{
    return QStringList () << "ICON-2I";
}

bool ItaliaMeteoProvider::supportsModel (const QString& model)
{
    return supportedModels ().contains (model);
}

//---------------------------------------------------------------------------
// ICON-2I runs 00/12 UTC and is normally published about 1 h 45 min to 2 h
// after the nominal run time. Keep a two-hour lag so "Last" never points at
// a run that the server has not finished publishing.
//---------------------------------------------------------------------------
QDateTime ItaliaMeteoProvider::resolveRun (const QString& requested)
{
    const QDateTime now = QDateTime::currentDateTimeUtc ();
    const QDateTime cutoff = now.addSecs (-2 * 3600);
    const QList<int> cycles = QList<int> () << 0 << 12;

    int want = -1;
    if (requested != "last" && requested != "" && requested != "0") {
        bool ok = false;
        const int v = requested.toInt (&ok);
        if (ok)
            want = v;
    }

    for (int back = 0; back < 3; back++) {
        const QDate day = cutoff.date ().addDays (-back);
        for (int k = cycles.size () - 1; k >= 0; k--) {
            const int h = cycles.at (k);
            if (want >= 0 && h != want)
                continue;
            const QDateTime run (day, QTime (h, 0), QTimeZone::utc ());
            if (run <= cutoff)
                return run;
        }
    }

    // Fallback: oldest cycle of the cutoff day.
    return QDateTime (cutoff.date (), QTime (cycles.first (), 0),
                      QTimeZone::utc ());
}

//---------------------------------------------------------------------------
QStringList ItaliaMeteoProvider::moreData (const QString& model) const
{
    if (! supportsModel (model))
        return QStringList ();
    return QStringList () << "weather" << "cloudlayers" << "dew" << "tground"
                          << "snowlimit" << "snowfall" << "graupel"
                          << "lightning" << "supercell" << "shear"
                          << "vapour" << "sun";
}

//---------------------------------------------------------------------------
// Translate the parameters of the dialog (see GribRequestParams) to ICON-2I's
// upstream parameter directories. Those with no upstream equivalent
// (snow/freezing-rain categories, reflectivity, ...) are dropped.
//---------------------------------------------------------------------------
QList<ItaliaMeteoProvider::ParamSpec> ItaliaMeteoProvider::paramsFor (
        const GribRequestParams& p)
{
    QList<ParamSpec> out;
    const QStringList& a = p.atmParams;

    const auto add = [&out] (const QString& name, int levelHpa,
                             const QString& fileTag) {
        for (int i = 0; i < out.size (); i++) {
            if (out.at (i).name == name && out.at (i).levelHpa == levelHpa)
                return;
        }
        ParamSpec s;
        s.name = name;
        s.levelHpa = levelHpa;
        s.fileTag = fileTag;
        out << s;
    };

    // Surface / single-level fields.
    if (a.contains ("W")) {
        add ("U_10M", 0, "heightAboveGround-10");
        add ("V_10M", 0, "heightAboveGround-10");
    }
    if (a.contains ("P"))   add ("PMSL", 0, "meanSea-0");
    if (a.contains ("R"))   add ("TOT_PREC", 0, "surface-0");
    if (a.contains ("C"))   add ("CLCT", 0, "surface-0");
    if (a.contains ("T"))   add ("T_2M", 0, "heightAboveGround-2");
    if (a.contains ("H")) {
        add ("QV_2M", 0, "heightAboveGround-2");
        // ICON-2I only publishes specific humidity at 2 m, not relative
        // humidity; GribReader derives RH from T_2M + QV_2M, so the
        // temperature field is needed too (deduplicated if T is selected).
        add ("T_2M", 0, "heightAboveGround-2");
    }
    if (a.contains ("I"))   add ("HZEROCL", 0, "isothermZero-0");
    if (a.contains ("S"))   add ("H_SNOW", 0, "surface-0");
    if (a.contains ("c"))   add ("CAPE_ML", 0, "atmML-0");
    if (a.contains ("i"))   add ("CIN_ML", 0, "atmML-0");
    if (a.contains ("G"))   add ("VMAX_10M", 0, "heightAboveGround-10");

    if (a.contains ("weather"))   add ("WW", 0, "surface-0");
    if (a.contains ("cloudlayers")) {
        add ("CLCL", 0, "isobaricLayer-800");
        add ("CLCM", 0, "isobaricLayer-400");
        add ("CLCH", 0, "isobaricLayer-0");
    }
    if (a.contains ("dew"))       add ("TD_2M", 0, "heightAboveGround-2");
    if (a.contains ("tground"))   add ("T_G", 0, "surface-0");
    if (a.contains ("snowlimit")) add ("SNOWLMT", 0, "isothermZero-0");
    if (a.contains ("snowfall")) {
        add ("SNOW_GSP", 0, "surface-0");
        add ("SNOW_CON", 0, "surface-0");
    }
    if (a.contains ("graupel"))   add ("GRAU_GSP", 0, "surface-0");
    if (a.contains ("lightning")) add ("LPI", 0, "surface-0");
    if (a.contains ("supercell")) {
        add ("SDI_2", 0, "surface-0");
        add ("UH_MAX", 0, "heightAboveSeaLayer-2000");
    }
    if (a.contains ("shear")) {
        add ("WSHEAR_U", 0, "heightAboveGroundLayer-6000");
        add ("WSHEAR_V", 0, "heightAboveGroundLayer-6000");
    }
    if (a.contains ("vapour"))    add ("TQV", 0, "surface-0");
    if (a.contains ("sun")) {
        add ("ASWDIR_S", 0, "surface-0");
        add ("ASWDIFD_S", 0, "surface-0");
    }

    // Pressure levels exposed by the dialog that ICON-2I actually publishes.
    QList<int> fullLevels;
    if (a.contains ("250")) fullLevels << 250;
    if (a.contains ("5")) fullLevels << 500;
    if (a.contains ("7")) fullLevels << 700;
    if (a.contains ("8")) fullLevels << 850;
    if (a.contains ("9")) fullLevels << 925;
    if (a.contains ("1000")) fullLevels << 1000;

    for (int i = 0; i < fullLevels.size (); i++) {
        const int hpa = fullLevels.at (i);
        const QString tag = QString ("isobaricInhPa-%1").arg (hpa);
        add ("T", hpa, tag);
        add ("U", hpa, tag);
        add ("V", hpa, tag);
        add ("RELHUM", hpa, tag);
        add ("FI", hpa, tag);
    }

    // The sounding uses temperature, humidity and wind on every level, and the
    // values near the ground.
    if (a.contains ("skewt")) {
        for (int hpa : { 1000, 925, 850, 700, 500, 250 }) {
            const QString tag = QString ("isobaricInhPa-%1").arg (hpa);
            add ("T", hpa, tag);
            add ("RELHUM", hpa, tag);
            add ("U", hpa, tag);
            add ("V", hpa, tag);
        }
        add ("PS", 0, "surface-0");
        add ("T_2M", 0, "heightAboveGround-2");
        add ("TD_2M", 0, "heightAboveGround-2");
    }

    return out;
}

//---------------------------------------------------------------------------
// One uncompressed message per hour, all of the same size.
//---------------------------------------------------------------------------
bool ItaliaMeteoProvider::estimateSize (const GribRequestParams& p,
                                        GribSizeEstimate& size) const
{
    const RegularGrid grid { 3.0, 33.7, 0.025, 0.02, 761, 761 };
    const qint64 points = grid.points ();
    const qint64 pointsInArea = grid.pointsIn (p.area ());
    const qint64 messageSize = points * 2 + 207;
    const qint64 nbFiles = paramsFor (p).size ();
    const qint64 nbKept  = qMin (p.days * 24, LAST_HOUR) / qMax (p.interval, 1) + 1;
    size = GribSizeEstimate ();
    size.adaptsToMemory = true;
    size.download = nbFiles * (LAST_HOUR + 1) * messageSize;
    size.file     = nbFiles * nbKept * messageSize;
    size.memory   = nbFiles * nbKept * points * qint64 (sizeof (float));
    size.croppedFile   = nbFiles * nbKept * (pointsInArea * 2 + 207);
    size.croppedMemory = nbFiles * nbKept * pointsInArea * qint64 (sizeof (float));
    return true;
}

//---------------------------------------------------------------------------
// Forecast hour of a GRIB2 message: end of the period for an accumulation, a
// mean or an extreme. -1 when it can't be read.
//---------------------------------------------------------------------------
static qint64 forecastHour (const uchar* msg, qint64 length)
{
    // Octets first..first+6 of a section: year (2), month, day, h, min, s.
    const auto dateAt = [] (const uchar* s) {
        return QDateTime (QDate (qFromBigEndian<quint16> (s), s[2], s[3]),
                          QTime (s[4], s[5], s[6]), QTimeZone::utc ());
    };

    QDateTime reference;
    qint64 pos = 16;                                // after section 0
    while (pos + 5 <= length - 4) {
        const uchar* s = msg + pos;
        const qint64 size = qFromBigEndian<quint32> (s);
        if (size < 5 || size > length - 4 - pos)
            return -1;
        if (s[4] == 1 && size >= 19) {
            reference = dateAt (s + 12);
        }
        else if (s[4] == 4 && size >= 22) {
            const int product = qFromBigEndian<quint16> (s + 7);
            if (product == 8 || product == 11) {    // over a period
                const qint64 end = (product == 8) ? 34 : 37;
                if (size < end + 7)
                    return -1;
                const QDateTime endTime = dateAt (s + end);
                if (! reference.isValid () || ! endTime.isValid ())
                    return -1;
                return reference.secsTo (endTime) / 3600;
            }
            if (product != 0 && product != 1)
                return -1;
            const quint32 time = qFromBigEndian<quint32> (s + 18);
            switch (s[17]) {
                case 0:  return time / 60;
                case 1:  return time;
                default: return -1;
            }
        }
        pos += size;
    }
    return -1;
}

//---------------------------------------------------------------------------
QByteArray ItaliaMeteoProvider::selectMessages (const QByteArray& body,
                                                const GribRequestParams& p) const
{
    const int lastHour = p.days * 24;
    if (lastHour >= LAST_HOUR && p.interval <= 1)
        return body;

    QByteArray kept;
    const uchar* data = reinterpret_cast<const uchar*> (body.constData ());
    qint64 pos = 0;
    while (pos + 16 <= body.size ()) {
        const qint64 length = qint64 (qFromBigEndian<quint64> (data + pos + 8));
        if (memcmp (data + pos, "GRIB", 4) != 0 || data[pos + 7] != 2
            || length < 16 || length > body.size () - pos)
            return body;                            // not as expected: keep all
        const qint64 hour = forecastHour (data + pos, length);
        if (hour < 0 || (hour <= lastHour && hour % qMax (p.interval, 1) == 0))
            kept.append (body.constData () + pos, length);
        pos += length;
    }
    return kept;
}

//---------------------------------------------------------------------------
QStringList ItaliaMeteoProvider::buildUrls (const GribRequestParams& p) const
{
    QStringList urls;
    if (! supportsModel (p.model))
        return urls;

    const QList<ParamSpec> params = paramsFor (p);
    if (params.isEmpty ())
        return urls;

    const QString stamp = resolveRun (p.cycle).toString ("yyyyMMddHH");
    const QString base = "https://meteohub.agenziaitaliameteo.it/nwp/"
                         "ICON-2I_SURFACE_PRESSURE_LEVELS/" + stamp + "/";

    QSet<QString> seen;
    for (int i = 0; i < params.size (); i++) {
        const ParamSpec& s = params.at (i);
        const QString url = base + s.name + "/"
                "ICON_2I_SURFACE_PRESSURE_LEVELS_" + stamp + "_"
                + s.fileTag + ".grib";
        if (seen.contains (url))
            continue;
        seen.insert (url);
        urls << url;
    }
    return urls;
}

//---------------------------------------------------------------------------
QString ItaliaMeteoProvider::suggestedFileName (const GribRequestParams& p) const
{
    const QString stamp = QDateTime::currentDateTimeUtc ().toString ("yyyyMMdd_hh");
    QString tag = p.model;
    if (p.waveModel != "None" && p.waveModel != "")
        tag += "_" + p.waveModel;
    tag.replace (" ", "_");
    return QString ("%1_%2_%3d.grb").arg (tag).arg (stamp).arg (p.days);
}

//---------------------------------------------------------------------------
QString ItaliaMeteoProvider::waveModelFor (const GribRequestParams& p) const
{
    if (p.waveModel != "None" && p.waveModel != ""
        && NoaaNomadsProvider::supportedWaveModels ().contains (p.waveModel))
        return p.waveModel;
    return QString ();
}
