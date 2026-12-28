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

#include "IconProvider.h"
#include "NoaaNomadsProvider.h"

#include <QDate>
#include <QDateTime>
#include <QList>
#include <QTime>
#include <QTimeZone>

//---------------------------------------------------------------------------
IconProvider::IconProvider ()
{
}

QString IconProvider::name () const
{
    return QString ("DWD Open Data");
}

QString IconProvider::modelDir (const QString& model)
{
    if (model == "ICON-EU")
        return "icon-eu";
    if (model == "ICON-D2")
        return "icon-d2";
    return "icon";
}

//---------------------------------------------------------------------------
QStringList IconProvider::models () const
{
    return QStringList () << "ICON" << "ICON-EU" << "ICON-D2";
}

//---------------------------------------------------------------------------
// Hours needed by the runs of December 2026, from their start to the last file:
// ICON and ICON-EU 3 h 15 min (00/12Z of ICON, which go further, 3 h 25 min),
// ICON-D2 1 h 08 min.
//---------------------------------------------------------------------------
RunSchedule IconProvider::runSchedule (const QString& model) const
{
    if (model == "ICON-D2")
        return RunSchedule { { 0, 3, 6, 9, 12, 15, 18, 21 }, {}, 2 };
    if (model == "ICON-EU")
        return RunSchedule { { 0, 6, 12, 18 }, { 3, 9, 15, 21 }, 4 };
    return RunSchedule { { 0, 6, 12, 18 }, {}, 4 };
}

int IconProvider::lastForecastHour (const QString& model,
                                    const QDateTime& run) const
{
    const int hour = run.time ().hour ();
    if (model == "ICON-D2")
        return 48;
    if (model == "ICON-EU")
        return hour % 6 == 0 ? 120 : 51;
    return hour % 12 == 0 ? 180 : 120;
}

//---------------------------------------------------------------------------
static QString filesOfModel (const QString& modelDir)
{
    return "https://opendata.dwd.de/weather/nwp/v1/m/" + modelDir + "/p/";
}

static QString stepOfRun (const QDateTime& run, int hour)
{
    return "/r/" + run.toString ("yyyy-MM-dd'T'HH:mm").replace (":", "%3A")
            + QString ("/s/PT%1H00M.grib2").arg (hour, 3, 10, QChar ('0'));
}

QString IconProvider::fileOfRun (const QString& model, const QDateTime& run,
                                 int hour) const
{
    return filesOfModel (modelDir (model)) + "T_2M" + stepOfRun (run, hour);
}

//---------------------------------------------------------------------------
QStringList IconProvider::moreData (const QString& model) const
{
    if (model != "ICON-EU")
        return QStringList ();
    return QStringList () << "weather" << "cloudlayers" << "ceiling" << "dew"
                          << "tminmax" << "tground" << "snowlimit"
                          << "snowfall" << "lightning" << "vapour" << "sun";
}

//---------------------------------------------------------------------------
// Translate the parameters of the dialog (see GribRequestParams) to DWD v1
// names. Those with no v1 equivalent (categorical snow/freezing rain,
// reflectivity, ...) are deliberately dropped rather than producing 404s.
//---------------------------------------------------------------------------
QList<IconProvider::ParamSpec> IconProvider::paramsFor (const GribRequestParams& p)
{
    QList<ParamSpec> out;
    const QStringList& a = p.atmParams;
    const bool isEU = (p.model == "ICON-EU");

    const auto add = [&out] (const QString& name, int levelPa) {
        for (int i = 0; i < out.size (); i++) {
            if (out.at (i).name == name && out.at (i).levelPa == levelPa)
                return;
        }
        ParamSpec s;
        s.name = name;
        s.levelPa = levelPa;
        out << s;
    };

    if (a.contains ("W")) { add ("U_10M", 0); add ("V_10M", 0); }
    if (a.contains ("P"))   add ("PMSL", 0);
    if (a.contains ("R"))   add ("TOT_PREC", 0);
    if (a.contains ("C"))   add ("CLCT", 0);
    if (a.contains ("T"))   add ("T_2M", 0);
    if (a.contains ("H"))   add ("RELHUM_2M", 0);
    if (a.contains ("S"))   add ("H_SNOW", 0);
    if (a.contains ("c"))   add ("CAPE_ML", 0);
    if (a.contains ("G"))   add ("VMAX_10M", 0);
    if (a.contains ("I") && p.model != "ICON-D2")
        add ("HZEROCL", 0);

    if (isEU) {
        if (a.contains ("i"))         add ("CIN_ML", 0);
        if (a.contains ("weather"))   add ("WW", 0);
        if (a.contains ("cloudlayers")) {
            add ("CLCL", 0); add ("CLCM", 0); add ("CLCH", 0);
        }
        if (a.contains ("ceiling"))   add ("CEILING", 0);
        if (a.contains ("dew"))       add ("TD_2M", 0);
        if (a.contains ("tminmax")) { add ("TMAX_2M", 0); add ("TMIN_2M", 0); }
        if (a.contains ("tground"))   add ("T_G", 0);
        if (a.contains ("snowlimit")) add ("SNOWLMT", 0);
        if (a.contains ("snowfall")) { add ("SNOW_GSP", 0); add ("SNOW_CON", 0); }
        if (a.contains ("lightning")) add ("LPI_CON_MAX", 0);
        if (a.contains ("vapour"))    add ("TQV", 0);
        if (a.contains ("sun"))     { add ("ASWDIR_S", 0); add ("ASWDIFD_S", 0); }
    }

    static const struct { const char* code; int pa; } levels[] = {
        { "2", 20000 }, { "3", 30000 }, { "4", 40000 }, { "5", 50000 },
        { "6", 60000 }, { "7", 70000 }, { "8", 85000 }, { "9", 92500 },
    };

    QList<int> wantedLevels;
    for (size_t i = 0; i < sizeof (levels) / sizeof (levels[0]); i++) {
        if (a.contains (levels[i].code))
            wantedLevels << levels[i].pa;
    }
    if (isEU) {
        if (a.contains ("250"))  wantedLevels << 25000;
        if (a.contains ("1000")) wantedLevels << 100000;
    }

    if (a.contains ("skewt") && isEU) {
        // The sounding uses temperature and humidity on many levels, winds on
        // some, and the values near the ground.
        for (int hpa : { 1000, 950, 925, 900, 850, 800, 700, 600, 500, 400,
                         300, 250, 200 }) {
            add ("T", hpa * 100);
            add ("RELHUM", hpa * 100);
        }
        for (int hpa : { 1000, 925, 850, 700, 500, 300, 200 }) {
            add ("U", hpa * 100);
            add ("V", hpa * 100);
        }
        add ("PS", 0);
        add ("T_2M", 0);
        add ("TD_2M", 0);
    }
    else if (a.contains ("skewt") && wantedLevels.isEmpty ()) {
        for (size_t i = 0; i < sizeof (levels) / sizeof (levels[0]); i++)
            wantedLevels << levels[i].pa;
    }

    for (int i = 0; i < wantedLevels.size (); i++) {
        const int pa = wantedLevels.at (i);
        add ("T", pa);
        add ("U", pa);
        add ("V", pa);
        add ("RELHUM", pa);
        add ("FI", pa);
    }

    return out;
}

//---------------------------------------------------------------------------
QList<int> IconProvider::forecastHours (const GribRequestParams& p) const
{
    const int maxHour = qMin (p.days * 24,
                    lastForecastHour (p.model, run (p.model, p.cycle)));
    const int step = (p.interval > 0) ? p.interval : 3;
    const int lastHourly = (p.model == "ICON-D2") ? maxHour : 78;

    QList<int> hours;
    for (int h = 0; h <= maxHour; h += step) {
        if (h <= lastHourly || h % 3 == 0)
            hours << h;
    }
    return hours;
}

bool IconProvider::existsAt (const QString& model, const QString& name, int hour)
{
    if (hour > 0)
        return true;
    // The gust series of the global model starts at +1 h. Extremes and means
    // since the start of the run have no value to show at the start.
    if (name == "VMAX_10M")
        return model != "ICON";
    return name != "TMAX_2M" && name != "TMIN_2M" && name != "LPI_CON_MAX"
           && name != "ASWDIR_S" && name != "ASWDIFD_S";
}

//---------------------------------------------------------------------------
IconProvider::ModelGrid IconProvider::modelGrid (const QString& model)
{
    if (model == "ICON-EU")
        return ModelGrid { 768608, { -25.5, 24.8125, 0.0625, 0.0625, 1433, 751 } };
    if (model == "ICON-D2")
        return ModelGrid { 542040, { -4.18, 43.04, 0.02, 0.02, 1238, 758 } };
    return ModelGrid { 2949120, { -179.9375, -90, 0.125, 0.125, 2880, 1441 } };
}

// Averages measured on files of ICON-EU (December 2026).
double IconProvider::bytesPerCell (const QString& name)
{
    if (name == "H_SNOW" || name == "SNOW_GSP" || name == "SNOW_CON"
        || name == "LPI_CON_MAX")
        return 0.16;
    if (name == "TOT_PREC")
        return 0.6;
    if (name == "CAPE_ML" || name == "CIN_ML" || name == "CLCH" || name == "WW")
        return 0.83;
    return 1.25;
}

bool IconProvider::estimateSize (const GribRequestParams& p,
                                 GribSizeEstimate& size) const
{
    size = GribSizeEstimate ();
    size.adaptsToMemory = true;
    const ModelGrid grid = modelGrid (p.model);
    const qint64 pointsInArea = grid.drawn.pointsIn (p.area ());
    const QList<ParamSpec> params = paramsFor (p);
    for (int h : forecastHours (p)) {
        for (const ParamSpec& s : params) {
            if (existsAt (p.model, s.name, h)) {
                size.download += qint64 (bytesPerCell (s.name) * grid.cells);
                size.memory   += grid.drawn.points () * sizeof (float);
                // on the regular grid, with about as many bytes for a point
                size.croppedFile   += qint64 (bytesPerCell (s.name) * pointsInArea);
                size.croppedMemory += pointsInArea * sizeof (float);
            }
        }
    }
    size.file = size.download;
    return true;
}

//---------------------------------------------------------------------------
QStringList IconProvider::buildUrls (const GribRequestParams& p) const
{
    QStringList urls;
    if (! models ().contains (p.model))
        return urls;

    const QList<ParamSpec> params = paramsFor (p);
    if (params.isEmpty ())
        return urls;

    const QDateTime runTime = run (p.model, p.cycle);
    const QString base = filesOfModel (modelDir (p.model));

    // The coordinate fields describe the native grid for every step, so one
    // pair at PT000 is enough and is prepended for the reader.
    urls << base + "CLAT" + stepOfRun (runTime, 0);
    urls << base + "CLON" + stepOfRun (runTime, 0);

    for (int h : forecastHours (p)) {
        for (int k = 0; k < params.size (); k++) {
            const ParamSpec& s = params.at (k);
            if (! existsAt (p.model, s.name, h))
                continue;
            QString u = base + s.name;
            if (s.levelPa > 0)
                u += QString ("/lvt1/100/lv1/%1").arg (s.levelPa);
            urls << u + stepOfRun (runTime, h);
        }
    }

    return urls;
}
