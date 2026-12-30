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

#include "ForecastFields.h"

#include <QCoreApplication>

#include "Util.h"

static QString trf (const char *text, const char *comment = nullptr)
{
    return QCoreApplication::translate ("ForecastFields", text, comment);
}

//---------------------------------------------------------------------
struct WeatherGroup
{
    int code;                                               // WMO 4677
    struct { const char *text, *comment; } label;           // colour scale
    const char *name;
};

static const WeatherGroup weatherGroups [] = {
    { 45, QT_TRANSLATE_NOOP3("ForecastFields", "fog", "colour scale: 5 letters at most"),
          QT_TRANSLATE_NOOP("ForecastFields", "Fog") },
    { 51, QT_TRANSLATE_NOOP3("ForecastFields", "drizz", "colour scale: 5 letters at most"),
          QT_TRANSLATE_NOOP("ForecastFields", "Drizzle") },
    { 61, QT_TRANSLATE_NOOP3("ForecastFields", "rain-", "colour scale: 5 letters at most"),
          QT_TRANSLATE_NOOP("ForecastFields", "Light rain") },
    { 63, QT_TRANSLATE_NOOP3("ForecastFields", "rain", "colour scale: 5 letters at most"),
          QT_TRANSLATE_NOOP("ForecastFields", "Rain") },
    { 65, QT_TRANSLATE_NOOP3("ForecastFields", "rain+", "colour scale: 5 letters at most"),
          QT_TRANSLATE_NOOP("ForecastFields", "Heavy rain") },
    { 66, QT_TRANSLATE_NOOP3("ForecastFields", "icing", "colour scale: 5 letters at most"),
          QT_TRANSLATE_NOOP("ForecastFields", "Freezing rain") },
    { 71, QT_TRANSLATE_NOOP3("ForecastFields", "snow-", "colour scale: 5 letters at most"),
          QT_TRANSLATE_NOOP("ForecastFields", "Light snow") },
    { 73, QT_TRANSLATE_NOOP3("ForecastFields", "snow", "colour scale: 5 letters at most"),
          QT_TRANSLATE_NOOP("ForecastFields", "Snow") },
    { 75, QT_TRANSLATE_NOOP3("ForecastFields", "snow+", "colour scale: 5 letters at most"),
          QT_TRANSLATE_NOOP("ForecastFields", "Heavy snow") },
    { 80, QT_TRANSLATE_NOOP3("ForecastFields", "showr", "colour scale: 5 letters at most"),
          QT_TRANSLATE_NOOP("ForecastFields", "Rain showers") },
    { 85, QT_TRANSLATE_NOOP3("ForecastFields", "sn.sh", "colour scale: 5 letters at most"),
          QT_TRANSLATE_NOOP("ForecastFields", "Snow showers") },
    { 95, QT_TRANSLATE_NOOP3("ForecastFields", "storm", "colour scale: 5 letters at most"),
          QT_TRANSLATE_NOOP("ForecastFields", "Thunderstorm") },
    { 96, QT_TRANSLATE_NOOP3("ForecastFields", "hail", "colour scale: 5 letters at most"),
          QT_TRANSLATE_NOOP("ForecastFields", "Hailstorm") },
};

static const WeatherGroup * weatherGroupInfo (int ww)
{
    const int code = ForecastFields::weatherGroup (ww);
    for (const WeatherGroup &group : weatherGroups)
        if (group.code == code)
            return &group;
    return nullptr;
}

//---------------------------------------------------------------------
const std::vector<ForecastField> & ForecastFields::all ()
{
    constexpr int MAP = ForecastField::MAP;
    constexpr int NEW = ForecastField::MAP | ForecastField::PANEL | ForecastField::TABLE;
    constexpr int MAP_TABLE = ForecastField::MAP | ForecastField::TABLE;

    static const std::vector<ForecastField> fields = {
        { GRB_WEATHER, LV_GND_SURF, 0, NEW, false, "weather",
          QT_TRANSLATE_NOOP("ForecastFields", "Weather type") },

        // The three cloud layers share one row in the panel.
        { GRB_CLOUD_TOT, LV_CLOUD_LOW_LAYER, 0, MAP_TABLE, true, "cloudLow",
          QT_TRANSLATE_NOOP("ForecastFields", "Low clouds") },
        { GRB_CLOUD_TOT, LV_CLOUD_MID_LAYER, 0, MAP_TABLE, false, "cloudMid",
          QT_TRANSLATE_NOOP("ForecastFields", "Middle clouds") },
        { GRB_CLOUD_TOT, LV_CLOUD_HIG_LAYER, 0, MAP_TABLE, false, "cloudHigh",
          QT_TRANSLATE_NOOP("ForecastFields", "High clouds") },
        { GRB_CEILING, LV_GND_SURF, 0, NEW, false, "ceiling",
          QT_TRANSLATE_NOOP("ForecastFields", "Cloud ceiling (MSL)") },

        { GRB_TMAX, LV_ABOV_GND, 2, MAP, true, "tmax",
          QT_TRANSLATE_NOOP("ForecastFields", "Maximum temperature (2 m)") },
        { GRB_TMIN, LV_ABOV_GND, 2, MAP, false, "tmin",
          QT_TRANSLATE_NOOP("ForecastFields", "Minimum temperature (2 m)") },
        { GRB_DEWPOINT, LV_ABOV_GND, 2, MAP, false, "dewpoint",
          QT_TRANSLATE_NOOP("ForecastFields", "Dew point (2 m)") },
        { GRB_TEMP, LV_GND_SURF, 0, NEW, false, "ground",
          QT_TRANSLATE_NOOP("ForecastFields", "Surface temperature") },
        { GRB_GEOPOT_HGT, LV_ISOTHERM0, 0, MAP, false, "isotherm0",
          QT_TRANSLATE_NOOP("ForecastFields", "Height of 0°C") },

        { GRB_SNOW_LIMIT, LV_GND_SURF, 0, NEW, true, "snowLimit",
          QT_TRANSLATE_NOOP("ForecastFields", "Snow limit") },
        { GRB_SNOWFALL, LV_GND_SURF, 0, NEW, false, "snowfall",
          QT_TRANSLATE_NOOP("ForecastFields", "Snowfall (water)") },
        { GRB_GRAUPEL, LV_GND_SURF, 0, NEW, false, "graupel",
          QT_TRANSLATE_NOOP("ForecastFields", "Snow pellets (water)") },

        { GRB_LIGHTNING, LV_GND_SURF, 0, NEW, true, "lightning",
          QT_TRANSLATE_NOOP("ForecastFields", "Lightning potential") },
        { GRB_SUPERCELL, LV_GND_SURF, 0, NEW, false, "supercell",
          QT_TRANSLATE_NOOP("ForecastFields", "Supercells (SDI)") },
        { GRB_HELICITY, LV_GND_SURF, 0, NEW, false, "helicity",
          QT_TRANSLATE_NOOP("ForecastFields", "Updraft helicity") },
        { GRB_SHEAR, LV_GND_SURF, 0, NEW, false, "shear",
          QT_TRANSLATE_NOOP("ForecastFields", "Wind shear (0-6 km)") },

        { GRB_WATER_VAPOUR, LV_ATMOS_ALL, 0, NEW, true, "waterVapour",
          QT_TRANSLATE_NOOP("ForecastFields", "Water vapour (column)") },
        { GRB_RADIATION, LV_GND_SURF, 0, NEW, false, "radiation",
          QT_TRANSLATE_NOOP("ForecastFields", "Solar radiation") },
    };
    return fields;
}

//---------------------------------------------------------------------
QString ForecastField::title () const
{
    return trf (name);
}

//---------------------------------------------------------------------
int ForecastFields::indexOf (const DataCode &dtc)
{
    const std::vector<ForecastField> &fields = all ();
    for (size_t i=0; i<fields.size(); i++)
        if (fields[i].code() == dtc)
            return (int) i;
    return -1;
}
//---------------------------------------------------------------------
const ForecastField * ForecastFields::find (const DataCode &dtc)
{
    const int i = indexOf (dtc);
    return i >= 0 ? &all()[i] : nullptr;
}

//---------------------------------------------------------------------
QString ForecastFields::format (const DataCode &dtc, double v, bool withUnit)
{
    if (! GribDataIsDef (v))
        return "";

    int decimals = 0;
    switch (dtc.dataType) {
        case GRB_WEATHER :
            return weatherText (qRound (v));
        case GRB_CLOUD_TOT :
            return Util::formatPercentValue (Util::inRange (v, 0., 100.), withUnit);
        case GRB_TEMP :
        case GRB_TMAX :
        case GRB_TMIN :
        case GRB_DEWPOINT :
            return Util::formatTemperature (v, withUnit);
        case GRB_GEOPOT_HGT :
        case GRB_SNOW_LIMIT :
        case GRB_CEILING :
            return Util::formatIsotherm0HGT (qMax (v, 0.), withUnit);
        case GRB_SNOWFALL :
        case GRB_GRAUPEL :
            return Util::formatRain (v, withUnit);
        case GRB_SHEAR :
            return Util::formatSpeed_Wind (v, withUnit);
        case GRB_LIGHTNING :
        case GRB_SUPERCELL :
        case GRB_WATER_VAPOUR :
            decimals = 1;
            break;
    }
    const QString r = QString::number (v, 'f', decimals);
    return withUnit ? r + " " + Util::getDataUnit (dtc) : r;
}

//---------------------------------------------------------------------
QString ForecastFields::formatShort (const DataCode &dtc, double v)
{
    if (dtc.dataType == GRB_TEMP || dtc.dataType == GRB_TMAX
            || dtc.dataType == GRB_TMIN || dtc.dataType == GRB_DEWPOINT)
        return Util::formatTemperature_short (v, false);
    if (dtc.dataType == GRB_SNOWFALL || dtc.dataType == GRB_GRAUPEL
            || dtc.dataType == GRB_SUPERCELL || dtc.dataType == GRB_LIGHTNING)
        return v < 1 ? QString::number (v, 'g', 2) : QString::number (v, 'f', 0);
    if (dtc.dataType == GRB_WATER_VAPOUR)
        return QString::number (v, 'f', 0);
    if (dtc.dataType != GRB_WEATHER)
        return format (dtc, v, false);

    const WeatherGroup *group = weatherGroupInfo (qRound (v));
    return group ? trf (group->label.text, group->label.comment) : QString ("-");
}

//---------------------------------------------------------------------
int ForecastFields::weatherGroup (int ww)
{
    // The weather "in sight" or "during the last hour" (4-44) is not the
    // weather at the place and time of the forecast.
    if (ww < 45 || ww > 99)  return 0;
    if (ww < 50)             return 45;     // fog
    if (ww==56 || ww==57 || ww==66 || ww==67)
                             return 66;     // freezing drizzle or rain
    if (ww < 60)             return 51;     // drizzle
    if (ww < 62)             return 61;     // light rain
    if (ww < 64)             return 63;     // rain
    if (ww < 66)             return 65;     // heavy rain
    if (ww < 72 || ww > 75) {
        if (ww < 80)         return 71;     // light snow, sleet, snow grains
        if (ww < 85)         return 80;     // showers
        if (ww < 91)         return 85;     // snow showers
        if (ww < 96)         return 95;     // thunderstorm
        return 96;                          // thunderstorm with hail
    }
    return ww < 74 ? 73 : 75;               // snow, heavy snow
}

//---------------------------------------------------------------------
QString ForecastFields::weatherText (int ww)
{
    switch (ww) {       // ICON uses the first codes for the cloud cover
        case 0 : return trf (QT_TRANSLATE_NOOP("ForecastFields", "Clear"));
        case 1 : return trf (QT_TRANSLATE_NOOP("ForecastFields", "Mostly clear"));
        case 2 : return trf (QT_TRANSLATE_NOOP("ForecastFields", "Partly cloudy"));
        case 3 : return trf (QT_TRANSLATE_NOOP("ForecastFields", "Overcast"));
        case 48: return trf (QT_TRANSLATE_NOOP("ForecastFields", "Rime fog"));
        case 77: return trf (QT_TRANSLATE_NOOP("ForecastFields", "Snow grains"));
    }
    const WeatherGroup *group = weatherGroupInfo (ww);
    return group ? trf (group->name) : QString ();
}
