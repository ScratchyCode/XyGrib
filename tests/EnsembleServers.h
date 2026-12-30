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

#ifndef ENSEMBLESERVERS_H
#define ENSEMBLESERVERS_H

#include <QSignalSpy>
#include <QTimeZone>
#include <cmath>

#include "EnsembleDownload.h"
#include "FakeNetwork.h"
#include "MakeGrib.h"

//---------------------------------------------------------------------------
// The servers of the three models, in memory, with a weather that is known everywhere.
//---------------------------------------------------------------------------
namespace EnsembleServers
{
using namespace Ensemble;

const QDateTime RUN (QDate (2026, 12, 30), QTime (0, 0), QTimeZone::utc ());
// Inside the domain of ICON-EU, in the middle of four points
const double LON = 9.5, LAT = 41.5;
enum { M_ECMWF, M_GFS, M_ICON };

// Weather that tells the models, the hours and the places from one another.
inline double weather (int model, int quantity, int from, int to, double lon, double lat)
{
    switch (quantity) {
        case PRESSURE :         return 101300 + 100*model + 10*to + 3*lon - 7*lat;
        case TEMPERATURE_850 :  return 273 + model + 0.1*to - 0.2*lat + 0.05*lon;
        case GEOPOTENTIAL_500 : return 5500 + 5*model + to - 4*lat;
        default :               return (to - from) * (0.1 + 0.05*model) * (1 + (lon + 30) / 100);
    }
}

inline GribField fieldOf (int model, int quantity, int from, int to)
{
    GribField f;
    f.center = model == M_ECMWF ? 98 : model == M_GFS ? 7 : 78;
    f.process = model == M_ECMWF ? 161 : model == M_GFS ? 96 : 2;
    f.run = RUN;
    f.from = from;
    f.to = to;
    f.step = 1;
    f.ni = 100;
    f.nj = 50;
    double factor = 1;
    switch (quantity) {
        case PRESSURE :
            f.number = model == M_GFS || model == M_ICON ? 1 : 0;
            break;
        case TEMPERATURE_850 :
            f.category = 0; f.number = 0; f.levelType = 100; f.level = 85000;
            break;
        case GEOPOTENTIAL_500 :
            f.number = model == M_GFS ? 5 : 4; f.levelType = 100; f.level = 50000;
            factor = model == M_GFS ? 1 : 9.80665;        // the others publish m2/s2
            break;
        case PRECIPITATION :
            f.category = 1; f.levelType = 1; f.isTotal = true;
            f.number = model == M_ECMWF ? 193 : model == M_GFS ? 8 : 52;
            factor = model == M_ECMWF ? 0.001 : 1;          // metres of water
            break;
    }
    f.value = [=] (double lon, double lat)
        { return factor * weather (model, quantity, from, to, lon, lat); };
    return f;
}

// The periods whose total a model gives at an hour
inline std::vector<int> startsOfTotals (int model, int hour)
{
    if (model != M_GFS)
        return { 0 };
    return { (hour - 1) / 6 * 6, 0 };       // of three or six hours, and since the start
}
inline QByteArray messagesOf (int model, int quantity, int hour)
{
    if (quantity != PRECIPITATION)
        return fieldOf (model, quantity, hour, hour).message ();
    QByteArray all;
    if (hour > 0)
        for (int from : startsOfTotals (model, hour))
            all += fieldOf (model, quantity, from, hour).message ();
    return all;
}

// The three servers, with everything that they could be asked for
inline void fill (FakeNetwork &network, int days, const std::vector<int> &quantities)
{
    network.honoursRanges = true;
    for (int hour : forecastHours (days)) {
        // ECMWF: a file with all, and its index
        const QString name = QString ("0000-%1h-oper-fc").arg (hour);
        static const char * const params [] = { "\"msl\",\"levtype\":\"sfc\"",
                        "\"t\",\"levtype\":\"pl\",\"levelist\":\"850\"",
                        "\"z\",\"levtype\":\"pl\",\"levelist\":\"500\"", "\"tp\",\"levtype\":\"sfc\"" };
        QByteArray file, index;
        for (int q : quantities) {
            const QByteArray message = messagesOf (M_ECMWF, q, hour);
            index += "{\"param\":" + QByteArray (params [q])
                    + ",\"_offset\":" + QByteArray::number (file.size ())
                    + ",\"_length\":" + QByteArray::number (message.size ()) + "}\n";
            file += message;
        }
        network.files [name + ".index"] = index;
        network.files [name + ".grib2"] = file;
        // GFS: one answer for each hour
        QByteArray all;
        for (int q : quantities)
            all += messagesOf (M_GFS, q, hour);
        network.files [QString ("pgrb2.0p25.f%1").arg (hour, 3, 10, QChar ('0'))] = all;
        // ICON-EU: one file for each field
        static const char * const names [] = { "PMSL", "T/lvt1/100/lv1/85000",
                                               "FI/lvt1/100/lv1/50000", "TOT_PREC" };
        for (int q : quantities)
            if (hour <= 120)
                network.files [QString ("/p/%1/r/2026-12-30T00%3A00/s/PT%2H").arg (names [q])
                                    .arg (hour, 3, 10, QChar ('0'))] = messagesOf (M_ICON, q, hour);
    }
    QFile icon (XYGRIB_SOURCE_DIR "/tests/data/iconeu.grb");
    if (icon.open (QIODevice::ReadOnly)) {
        const QByteArray contents = icon.readAll ();
        const qsizetype second = contents.indexOf ("7777GRIB") + 4;
        const qsizetype third = contents.indexOf ("7777GRIB", second) + 4;
        network.files ["/p/CLAT/"] = contents.left (second);
        network.files ["/p/CLON/"] = contents.mid (second, third - second);
    }
}

inline void allHaveTheRun (const QStringList &names, const QDateTime &run = RUN)
{
    for (const QString &name : names) {
        ModelRun r;
        r.time = run;
        r.state = ModelRun::Complete;
        ModelRuns::store (name, { r });
    }
}

inline bool download (EnsembleDownload &d, const std::vector<int> &quantities, int days,
               double lon = LON, double lat = LAT)
{
    d.setHurried (true);
    QSignalSpy finished (&d, &EnsembleDownload::finished);
    EnsembleDownload::Request request;
    request.quantities = quantities;
    request.days = days;
    request.area = EnsembleDownload::areaAround (lon, lat);
    d.start (request);
    return (! finished.isEmpty () || finished.wait (20000)) && finished.first ().first ().toBool ();
}

inline bool near (double a, double b, double tolerance)
{
    return std::fabs (a - b) <= tolerance;
}
}

#endif
