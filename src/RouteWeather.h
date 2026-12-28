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


#ifndef ROUTEWEATHER_H
#define ROUTEWEATHER_H

#include <ctime>

#include "SailRoute.h"

class GriddedReader;

//---------------------------------------------------------------------------
// Wind and current of the file open, whatever its model, for SailRoute: at a
// place, and at any time between the first and the last ones that the file has
// for them. Beyond, they are not known.
//
// The samplers point to the records of the reader: use them at once, the menu
// can add and remove records.
//---------------------------------------------------------------------------
namespace RouteWeather
{
// Empty function: the file does not have it.
SailRoute::Sampler wind (GriddedReader *reader);
SailRoute::Sampler current (GriddedReader *reader);

// Times of the first and of the last wind. False: no wind.
bool windPeriod (GriddedReader *reader, time_t *first, time_t *last);
}

#endif
