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

#ifndef ITALIAMETEOPROVIDER_H
#define ITALIAMETEOPROVIDER_H

#include "GribProvider.h"

#include <QDateTime>
#include <QList>

//---------------------------------------------------------------------------
// Fetches ItaliaMeteo/ARPAE ICON-2I straight from the ItaliaMeteo meteohub.
//
// ICON-2I is a regular lat/lon 0.025 x 0.02 deg domain over Italy and the
// central Mediterranean (761 x 761), runs at 00 and 12 UTC and publishes
// hourly forecast steps out to +72 h with roughly a two-hour delay.
//
// The upstream layout puts one GRIB2 file per parameter and level, and each
// of those files already holds every hourly forecast step for the run:
//   https://meteohub.agenziaitaliameteo.it/nwp/ICON-2I_SURFACE_PRESSURE_LEVELS/
//       <YYYYMMDDHH>/<PARAM>/ICON_2I_SURFACE_PRESSURE_LEVELS_<YYYYMMDDHH>_<TAG>.grib
// There is no server-side crop or step selection, so a request fetches the
// whole domain and all published steps for each selected parameter/level.
// The provider deduplicates URLs when several dialog parameters map to the
// same upstream file.
//
// Available pressure levels are 250, 500, 700, 850, 925 and 1000 hPa.
// Parameters without an upstream equivalent are dropped rather than fetched
// as guaranteed 404s. A file always holds every hour to +72 h: the messages
// out of the requested days and interval are dropped after the download.
//---------------------------------------------------------------------------
class ItaliaMeteoProvider : public GribProvider
{
    public:
        ItaliaMeteoProvider ();

        QString name () const override;
        QStringList models () const override;
        RunSchedule runSchedule (const QString& model) const override;
        int lastForecastHour (const QString& model,
                              const QDateTime& run) const override;
        QString fileOfRun (const QString& model, const QDateTime& run,
                           int hour) const override;
        QStringList buildUrls (const GribRequestParams& p) const override;
        // Whole-domain parameter files: the upstream product cannot be
        // cropped server-side, so the requested zone is ignored.
        bool supportsCrop () const override {return false;}
        QStringList moreData (const QString& model) const override;
        bool estimateSize (const GribRequestParams& p,
                           GribSizeEstimate& size) const override;
        QByteArray selectMessages (const QByteArray& body,
                                   const GribRequestParams& p) const override;

    private:
        struct ParamSpec
        {
            QString name;       // parameter directory, e.g. "T_2M"
            int     levelHpa{};   // pressure level in hPa, 0 for surface fields
            QString fileTag;    // filename suffix after <run>_
        };

        static QList<ParamSpec> paramsFor (const GribRequestParams& p);
};

#endif // ITALIAMETEOPROVIDER_H
