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

#include <QDate>
#include <QDateTime>
#include <QStringList>
#include <QUrl>

#include "NoaaNomadsProvider.h"

//---------------------------------------------------------------------------
// Parameter mapping.
//
// Left  : the single-letter code the download dialog has always used
//         (FileLoaderGRIB::getGribFile builds these strings).
// Right : the NOMADS "var_" / "lev_" tokens, verified against a live
//         filter_gfs_0p25.pl request on 2026-09-29 (35 messages returned,
//         no unrecognised-variable warnings).
//---------------------------------------------------------------------------

NoaaNomadsProvider::NoaaNomadsProvider ()
{
}

QString NoaaNomadsProvider::name () const
{
    return QString ("NOAA NOMADS");
}

//---------------------------------------------------------------------------
// The NAM models were here too: NOAA stopped them on 3 November 2026 (service
// change notices 26-47 and 26-48).
//---------------------------------------------------------------------------
QStringList NoaaNomadsProvider::models () const
{
    return QStringList () << "GFS" << "WW3";
}

//---------------------------------------------------------------------------
// The forecast is published as the model goes on: the ten days of the dialog
// are there 4 h 35 min after the start of the run.
//---------------------------------------------------------------------------
RunSchedule NoaaNomadsProvider::runSchedule (const QString& /*model*/) const
{
    return RunSchedule { { 0, 6, 12, 18 }, {}, 5 };
}

// Both go to +384 h, more than what the dialog offers: ten days, and eight
// for the waves alone.
int NoaaNomadsProvider::lastForecastHour (const QString& /*model*/,
                                          const QDateTime& /*run*/) const
{
    return 240;
}

//---------------------------------------------------------------------------
static QString directoryOfRun (const QDateTime& run, const char *data)
{
    return run.toString ("'/gfs.'yyyyMMdd'/'HH'/'") + data;
}

static QString waveFileName (const QDateTime& run, int step)
{
    return QString ("gfswave.t%1z.global.0p25.f%2.grib2")
                .arg (run.toString ("HH")).arg (step, 3, 10, QChar('0'));
}

QString NoaaNomadsProvider::fileOfRun (const QString& model, const QDateTime& run,
                                       int hour) const
{
    const QString server = "https://nomads.ncep.noaa.gov/pub/data/nccf/com/gfs/prod";
    if (model == "WW3")
        return server + directoryOfRun (run, "wave/gridded/")
                + waveFileName (run, hour) + ".idx";
    return server + directoryOfRun (run, "atmos/")
            + QString ("gfs.t%1z.pgrb2.0p25.f%2.idx")
                .arg (run.toString ("HH")).arg (hour, 3, 10, QChar('0'));
}

//---------------------------------------------------------------------------
// The area asked and the directory of the run, the last part of the addresses.
//---------------------------------------------------------------------------
static QString areaAndDirectory (const GribRequestParams& p, const QString& dir)
{
    return QString ("&subregion=&leftlon=%1&rightlon=%2&toplat=%3&bottomlat=%4")
                .arg (p.x0).arg (p.x1).arg (p.y1).arg (p.y0)
            + "&dir=" + QString (QUrl::toPercentEncoding (dir));
}

//---------------------------------------------------------------------------
// GFS: /cgi-bin/filter_gfs_<res>.pl, file gfs.t<cyc>z.pgrb2.<res>.f<step>
//---------------------------------------------------------------------------
QString NoaaNomadsProvider::buildStepUrl (const GribRequestParams& p,
                                          const QDateTime& run, int step)
{
    QString res, gfsFile = "pgrb2";
    if (p.resolution == 0.25f)      res = "0p25";
    // The 0.50 deg GFS is published as pgrb2full, not pgrb2; NOMADS rejects
    // the short name with "Filename does not match legal pattern".
    else if (p.resolution == 0.50f) { res = "0p50"; gfsFile = "pgrb2full"; }
    else                            res = "1p00";
    return "https://nomads.ncep.noaa.gov/cgi-bin/filter_gfs_" + res + ".pl?"
            + QString ("file=gfs.t%1z.%2.%3.f%4").arg (run.toString ("HH"))
                .arg (gfsFile).arg (res).arg (step, 3, 10, QChar('0'))
            + atmVarsAndLevels (p).join (QString())
            + areaAndDirectory (p, directoryOfRun (run, "atmos"));
}

//---------------------------------------------------------------------------
// WW3: /cgi-bin/filter_gfswave.pl. (The GWAM filter script,
// filter_gwam.pl, was removed from NOMADS in 2026-12 - every GWAM URL 404s -
// so GWAM is no longer offered; WW3 covers the global wave need.)
// The wave data live in a separate directory and the product only exists at
// 0.25 deg.
//---------------------------------------------------------------------------
QString NoaaNomadsProvider::buildWaveStepUrl (const GribRequestParams& p,
                                              const QDateTime& run, int step)
{
    return "https://nomads.ncep.noaa.gov/cgi-bin/filter_gfswave.pl?file="
            + waveFileName (run, step)
            + waveVarsAndLevels (p).join (QString())
            + areaAndDirectory (p, directoryOfRun (run, "wave/gridded"));
}

//---------------------------------------------------------------------------
QStringList NoaaNomadsProvider::atmVarsAndLevels (const GribRequestParams& p)
{
    QStringList out;
    const QStringList& a = p.atmParams;

    // Level selectors are emitted separately from variable selectors; both
    // must be present for a parameter to come back.
    QStringList levs;

    if (a.contains ("W")) {
        out << "&var_UGRD=on&var_VGRD=on";
        levs << "&lev_10_m_above_ground=on";
    }
    if (a.contains ("P") || a.contains ("p")) {
        out << "&var_PRMSL=on";
        levs << "&lev_mean_sea_level=on";
    }
    if (a.contains ("R")) {
        out << "&var_APCP=on";
        levs << "&lev_surface=on";
    }
    if (a.contains ("C")) {
        out << "&var_TCDC=on";
        levs << "&lev_entire_atmosphere=on";
    }
    if (a.contains ("T")) {
        out << "&var_TMP=on";
        levs << "&lev_2_m_above_ground=on";
    }
    if (a.contains ("H")) {
        out << "&var_RH=on";
        levs << "&lev_2_m_above_ground=on";
    }
    if (a.contains ("I")) {
        out << "&var_HGT=on";
        levs << "&lev_0C_isotherm=on";
    }
    if (a.contains ("S")) {
        out << "&var_SNOD=on";
        levs << "&lev_surface=on";
    }
    if (a.contains ("s")) {
        out << "&var_CSNOW=on";
        levs << "&lev_surface=on";
    }
    if (a.contains ("Z")) {
        out << "&var_CFRZR=on";
        levs << "&lev_surface=on";
    }
    if (a.contains ("c")) {
        out << "&var_CAPE=on";
        levs << "&lev_surface=on";
    }
    if (a.contains ("i")) {
        out << "&var_CIN=on";
        levs << "&lev_surface=on";
    }
    if (a.contains ("r")) {
        out << "&var_REFC=on";
        levs << "&lev_entire_atmosphere=on";
    }
    if (a.contains ("G")) {
        out << "&var_GUST=on";
        levs << "&lev_surface=on";
    }

    // Isobaric levels: 200/300/400/500/600/700/850/925 mb are coded 2..9.
    // Altitude data is temperature + geopotential + wind + humidity.
    static const struct { const char* code; int mb; } levels[] = {
        { "2", 200 }, { "3", 300 }, { "4", 400 }, { "5", 500 },
        { "6", 600 }, { "7", 700 }, { "8", 850 }, { "9", 925 },
    };
    bool anyLevel = false;
    for (size_t i = 0; i < sizeof(levels)/sizeof(levels[0]); i++) {
        if (a.contains (levels[i].code)) {
            anyLevel = true;
            levs << QString ("&lev_%1_mb=on").arg (levels[i].mb);
        }
    }
    if (anyLevel) {
        out << "&var_TMP=on&var_HGT=on&var_UGRD=on&var_VGRD=on&var_RH=on";
    }
    if (a.contains ("skewt")) {
        // Skew-T needs the same isobaric columns; make sure they are asked for
        // even if no individual level box was ticked.
        if (! anyLevel) {
            out << "&var_TMP=on&var_HGT=on&var_UGRD=on&var_VGRD=on&var_RH=on";
            levs << "&lev_925_mb=on&lev_850_mb=on&lev_700_mb=on&lev_600_mb=on"
                 << "&lev_500_mb=on&lev_400_mb=on&lev_300_mb=on&lev_200_mb=on";
        }
    }

    // (every variable comes on every level asked: with two of these, two more
    // fields, that are small after the crop of the server)
    for (const GribRequestParams::LevelField& field : p.levelFields ()) {
        out << (field.isTemperature ? "&var_TMP=on" : "&var_HGT=on");
        levs << QString ("&lev_%1_mb=on").arg (field.hPa);
    }

    out << levs;
    return out;
}

//---------------------------------------------------------------------------
// The whole sea with its primary direction and period, the wind waves, and
// the first of the three swells of the model (the reader shows one).
//---------------------------------------------------------------------------
QStringList NoaaNomadsProvider::waveVarsAndLevels (const GribRequestParams& p)
{
    QStringList out;
    const QStringList& w = p.waveParams;
    if (w.contains ("s"))
        out << "&var_HTSGW=on&var_DIRPW=on&var_PERPW=on";
    if (w.contains ("h")) out << "&var_WVHGT=on";
    if (w.contains ("d")) out << "&var_WVDIR=on";
    if (w.contains ("p")) out << "&var_WVPER=on";
    if (! out.isEmpty ())
        out << "&lev_surface=on";
    const qsizetype before = out.size ();
    if (w.contains ("H")) out << "&var_SWELL=on";
    if (w.contains ("D")) out << "&var_SWDIR=on";
    if (w.contains ("P")) out << "&var_SWPER=on";
    if (out.size () > before)
        out << "&lev_1_in_sequence=on";
    return out;
}

//---------------------------------------------------------------------------
QStringList NoaaNomadsProvider::buildUrls (const GribRequestParams& p) const
{
    QStringList urls;
    const bool waves = models ().contains (p.waveModel);
    const bool atmosphere = models ().contains (p.model);
    if (! waves && ! atmosphere)
        return urls;

    const QString model = atmosphere ? p.model : p.waveModel;
    const QDateTime runTime = runOf (p);
    const int maxHour = qMin (p.days * 24, lastForecastHour (model, runTime));
    const int step    = (p.interval > 0) ? p.interval : 3;
    QList<int> hours  = p.exactHours;
    for (int h = 0; h <= maxHour && p.exactHours.isEmpty (); h += step)
        hours << h;
    for (int h : hours)
        urls << (atmosphere ? buildStepUrl (p, runTime, h)
                            : buildWaveStepUrl (p, runTime, h));
    return urls;
}
