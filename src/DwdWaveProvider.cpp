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

#include "DwdWaveProvider.h"

#include <QDate>
#include <QTime>
#include <QTimeZone>

//---------------------------------------------------------------------------
DwdWaveProvider::DwdWaveProvider ()
{
}

//---------------------------------------------------------------------------
QString DwdWaveProvider::name () const
{
    return "DWD Open Data (waves)";
}

//---------------------------------------------------------------------------
QStringList DwdWaveProvider::models () const
{
    return QStringList () << "EWAM" << "CWAM";
}

//---------------------------------------------------------------------------
// DWD's wave models run twice a day (00/12Z); EWAM is complete 3 h 50 min
// after that, CWAM 4 h 10 min.
//---------------------------------------------------------------------------
RunSchedule DwdWaveProvider::runSchedule (const QString& /*model*/) const
{
    return RunSchedule { { 0, 12 }, {}, 5 };
}

int DwdWaveProvider::lastForecastHour (const QString& /*model*/,
                                       const QDateTime& /*run*/) const
{
    return 78;
}

//---------------------------------------------------------------------------
QString DwdWaveProvider::modelDir (const QString& waveModel)
{
    return (waveModel == "CWAM") ? "cwam" : "ewam";
}

//---------------------------------------------------------------------------
QString DwdWaveProvider::fileUrl (const QString& waveModel, const QDateTime& run,
                                  const QString& param, int hour)
{
    const QString dir = modelDir (waveModel);
    return "https://opendata.dwd.de/weather/maritime/wave_models/"
            + dir + "/grib/" + run.toString ("HH") + "/" + param.toLower () + "/"
            + dir.toUpper () + "_" + param + "_" + run.toString ("yyyyMMddHH")
            + QString ("_%1.grib2.bz2").arg (hour, 3, 10, QChar ('0'));
}

QString DwdWaveProvider::fileOfRun (const QString& model, const QDateTime& run,
                                    int hour) const
{
    return fileUrl (model, run, "SWH", hour);
}

//---------------------------------------------------------------------------
// Translate the dialog's wave-parameter alphabet to DWD short names:
//   s        significant wave height of the total sea state
//   H / D / P   swell: height / mean direction / peak period
//   h / d / p   wind sea: height / mean direction / peak period
// DWD splits the total spectrum into wind-sea and swell partitions, so the
// plain "s" request maps to SWH plus the total-spectrum mean direction and
// energy period (MWD / TM10) to give the board panel something to show.
//---------------------------------------------------------------------------
QStringList DwdWaveProvider::waveParamsFor (const GribRequestParams& p)
{
    QStringList out;
    const QStringList& w = p.waveParams;
    auto add = [&out] (const QString& name) {
        if (! out.contains (name))
            out << name;
    };

    if (w.contains ("s")) {
        add ("SWH");
        add ("MWD");
        add ("TM10");
    }
    if (w.contains ("H")) add ("SHTS");
    if (w.contains ("D")) add ("MDTS");
    if (w.contains ("P")) add ("PPTS");
    if (w.contains ("h")) add ("SHWW");
    if (w.contains ("d")) add ("MDWW");
    if (w.contains ("p")) add ("PPWW");
    return out;
}

//---------------------------------------------------------------------------
QList<int> DwdWaveProvider::forecastHours (const GribRequestParams& p) const
{
    const int maxHour = qMin (p.days * 24, lastForecastHour (p.waveModel,
                                            run (p.waveModel, p.cycle)));
    const int step = (p.interval > 0) ? p.interval : 1;
    QList<int> hours;
    for (int h = 0; h <= maxHour; h += step)
        hours << h;
    return hours;
}

//---------------------------------------------------------------------------
// Measured on the files of a run of December 2026: heights, directions and
// periods do not compress in the same way.
//---------------------------------------------------------------------------
bool DwdWaveProvider::estimateSize (const GribRequestParams& p,
                                    GribSizeEstimate& size) const
{
    const bool ewam = (p.waveModel == "EWAM");
    const RegularGrid grid = ewam
                ? RegularGrid { -10.5, 30, 0.1, 0.05, 526, 721 }
                : RegularGrid { 6.1667, 53.2292, 1/72.0, 1/120.0, 630, 387 };
    const double inArea = double (grid.pointsIn (p.area ())) / grid.points ();
    const qint64 nbSteps = forecastHours (p).size ();
    size = GribSizeEstimate ();
    for (const QString& param : waveParamsFor (p)) {
        qint64 compressed = ewam ? 113000 : 78000;              // heights
        qint64 plain = ewam ? 221000 : 170000;
        if (param.startsWith ("M")) {
            compressed = ewam ? 217000 : 178000;
            plain = ewam ? 324000 : 270000;
        }
        else if (param.startsWith ("PP")) {
            compressed = ewam ? 37000 : 24000;
            plain = ewam ? 246000 : 200000;
        }
        else if (param == "TM10") {
            compressed = ewam ? 145000 : 86000;
            plain = ewam ? 238000 : 186000;
        }
        size.download      += nbSteps * compressed;
        size.file          += nbSteps * plain;
        size.memory        += nbSteps * grid.points () * qint64 (sizeof (float));
        size.croppedFile   += qint64 (nbSteps * plain * inArea);
        size.croppedMemory += qint64 (nbSteps * grid.points ()
                                        * inArea * sizeof (float));
    }
    return true;
}

//---------------------------------------------------------------------------
QStringList DwdWaveProvider::buildUrls (const GribRequestParams& p) const
{
    QStringList urls;
    if (! models ().contains (p.waveModel))
        return urls;

    const QDateTime runTime = run (p.waveModel, p.cycle);
    const QStringList params = waveParamsFor (p);
    for (int h : forecastHours (p))
        for (const QString& param : params)
            urls << fileUrl (p.waveModel, runTime, param, h);

    return urls;
}
