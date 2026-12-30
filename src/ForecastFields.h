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

/***********************************************************************
 * Fields described once and shown everywhere from that description:
 * "More data" menu of the weather map, data panel, weather table.
 * To add one: a code in DataDefines.h, a line in the table of
 * ForecastFields.cpp, its colours in DataColors, and its decoding in
 * Grib2Record::decodeIconField().
 ***********************************************************************/

#ifndef FORECASTFIELDS_H
#define FORECASTFIELDS_H

#include <QString>

#include <vector>

#include "DataDefines.h"

struct ForecastField
{
    enum Place {
        MAP   = 1,      // entry in the "More data" menu
        PANEL = 2,      // row in the data panel
        TABLE = 4       // row in the weather table
    };

    int  dataType;
    int  levelType;
    int  levelValue;
    int  places;            // where nothing else shows this field already
    bool startsGroup;       // separator before it in the menu
    const char *id;         // for the settings, never translated
    const char *name;       // complete: no altitude to add

    DataCode code () const  { return DataCode (dataType, levelType, levelValue); }
    QString  title () const;
    bool     isIn (Place place) const  { return (places & place) != 0; }
};

namespace ForecastFields
{
    const std::vector<ForecastField> & all ();

    // Position in all(), -1 when the data is not one of these fields.
    int indexOf (const DataCode &dtc);
    const ForecastField * find (const DataCode &dtc);

    // Value and unit as shown to the user.
    QString format (const DataCode &dtc, double v, bool withUnit=true);
    // The same in very few characters, for the colour scale.
    QString formatShort (const DataCode &dtc, double v);

    // Codes, not quantities: the mean of two of them means nothing.
    inline bool isCategorical (int dataType)  { return dataType == GRB_WEATHER; }

    // Weather codes (WMO 4677) with the same meaning and colour on the map.
    // Returns the code standing for the group, 0 for no weather to show.
    int     weatherGroup (int ww);
    QString weatherText  (int ww);
}

#endif
