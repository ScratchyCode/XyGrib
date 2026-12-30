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

#include "GribProvider.h"

#include "DwdWaveProvider.h"
#include "EcmwfProvider.h"
#include "IconProvider.h"
#include "ItaliaMeteoProvider.h"
#include "MeteoFranceProvider.h"
#include "NoaaNomadsProvider.h"

//---------------------------------------------------------------------------
// In the order of the dialog.
//---------------------------------------------------------------------------
QStringList GribProvider::atmosphericModels ()
{
    return QStringList () << "GFS" << "ICON" << "Arpege" << "ECMWF" << "ICON-EU"
                << "Arpege-EU" << "Arome 0.025°" << "ICON-D2" << "ICON-2I";
}

QStringList GribProvider::waveModels ()
{
    return QStringList () << "WW3" << "EWAM" << "CWAM";
}

//---------------------------------------------------------------------------
const GribProvider * GribProvider::forModel (const QString& model)
{
    // Providers are stateless; function-local singletons keep pointers stable.
    static const IconProvider icon;
    static const ItaliaMeteoProvider italiameteo;
    static const NoaaNomadsProvider noaa;
    static const EcmwfProvider ecmwf;
    static const MeteoFranceProvider meteofrance;
    static const DwdWaveProvider dwdWaves;
    static const QList<const GribProvider *> providers = {
        &icon, &italiameteo, &noaa, &ecmwf, &meteofrance, &dwdWaves };
    for (const GribProvider *provider : providers)
        if (provider->models ().contains (model))
            return provider;
    return nullptr;
}

//---------------------------------------------------------------------------
QList<GribRequestParams> GribRequestParams::parts () const
{
    const auto isModel = [] (const QString& name) {
        return name != "None" && ! name.isEmpty ();
    };
    QList<GribRequestParams> list;
    const auto add = [&] (const QString& atmosphere, const QStringList& atmosphereData,
                          const QString& waves, const QStringList& wavesData) {
        GribRequestParams part = *this;
        part.model      = atmosphere;
        part.atmParams  = atmosphereData;
        part.waveModel  = waves;
        part.waveParams = wavesData;
        part.currents   = false;
        list << part;
    };
    const QString source = GribProvider::currentsModel ();
    const bool together = currents && model == source;
    const QStringList data = together ? atmParams + QStringList {"current"} : atmParams;
    if (isModel (model) && ! data.isEmpty ())
        add (model, data, "None", {});
    if (isModel (waveModel) && ! waveParams.isEmpty ())
        add ("None", {}, waveModel, waveParams);

    const QString main = isModel (model) ? model : waveModel;
    if (currents && ! together && isModel (main)) {
        // From the last run there is, for the same days as the other data.
        const GribProvider *provider = GribProvider::forModel (main);
        const QDateTime start = provider->run (main, cycle);
        const int last = provider->lastForecastHour (main, start);
        const int hours = last > 0 ? qMin (last, days*24) : days*24;
        add (source, {"current"}, "None", {});
        list.last ().cycle = "last";
        list.last ().from  = start;
        list.last ().to    = start.addSecs (hours * 3600);
        list.last ().cropToArea = true;
    }
    return list;
}

//---------------------------------------------------------------------------
QList<GribRequestParams::LevelField> GribRequestParams::levelFields () const
{
    QList<LevelField> fields;
    for (const QString& word : atmParams) {
        bool isNumber = false;
        const int hPa = QStringView (word).mid (1).toInt (&isNumber);
        if (isNumber && hPa > 0 && (word.at (0) == 'T' || word.at (0) == 'Z'))
            fields << LevelField { word.at (0) == 'T', hPa };
    }
    return fields;
}

//---------------------------------------------------------------------------
QString GribProvider::suggestedFileName (const GribRequestParams& p) const
{
    const QString model = models ().contains (p.model) ? p.model : p.waveModel;
    QString tag = model;
    tag.replace (" ", "_");
    tag.remove (QChar (0xB0));      // the degree sign is unfriendly in file names
    return QString ("%1_%2_%3d.grb").arg (tag)
                .arg (run (model, p.cycle).toString ("yyyyMMdd_HH"))
                .arg (p.days);
}
