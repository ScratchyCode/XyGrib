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


#ifndef ROUTEWEATHER_H
#define ROUTEWEATHER_H

#include <ctime>
#include <utility>
#include <vector>

#include "SailRoute.h"

class GriddedReader;

//---------------------------------------------------------------------------
// Wind, current and waves of the file open, whatever its model, for SailRoute: at a
// place, and at any time between the first and the last ones that the file has
// for them. Beyond, they are not known, and neither is the wind between two times
// that are more than maxWindGap apart: it would be made up.
//
// The samplers point to the records of the reader: use them at once, the menu
// can add and remove records.
//---------------------------------------------------------------------------
namespace RouteWeather
{
// Empty function: the file does not have it.
SailRoute::Sampler wind (GriddedReader *reader);
SailRoute::Sampler current (GriddedReader *reader);
// Significant height of the waves, with the same limit in time as the wind.
SailRoute::WaveSampler waves (GriddedReader *reader);

// Times of the first and of the last wind. False: no wind.
bool windPeriod (GriddedReader *reader, time_t *first, time_t *last);

// Where the wind of the file has a hole, because an hour was not on the server: two
// times farther apart than those before and after them, or than maxWindGap.
const int maxWindGap = 6;           // hours: that of ECMWF after the sixth day
struct Gap
{
    time_t from, to;                // the wind is known at these times, not between
    int  hours () const {return int ((to - from + 1800) / 3600);}
    bool isTooLong () const {return to - from > maxWindGap*3600 + 60;}
};
std::vector<Gap> windGaps (GriddedReader *reader);

// Hours between a time of the wind and the next one, the shortest and the longest between
// two times: the wind in between is interpolated. {0, 0}: only one time, or none.
std::pair<int, int> windSteps (GriddedReader *reader, double from, double to);
}

#endif
