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

#ifndef MAPSLOADING_H
#define MAPSLOADING_H

#include <cstdint>
#include <functional>

class GriddedPlotter;
class QWidget;

//---------------------------------------------------------------------------
// Maps to be read from the file while the user waits, or before they are asked.
//---------------------------------------------------------------------------
namespace MapsLoading
{
// For the values of one place in many maps: a table, a vertical profile. readValues ()
// asks for them, in any way, and is called more than once. Afterwards they are all in
// memory, also for the next time. A window with the progress appears if it takes long:
// false if the user stops it.
bool loadPlace (const std::function<void ()> &readValues, QWidget *parent);
// In the meantime the file cannot be closed: its maps are being read.
bool isLoadingPlace ();

// While it draws a date: then the same maps are loaded for the next ones.
class Drawing
{
    public:
        explicit Drawing (GriddedPlotter *plotter);
        ~Drawing ();
        Drawing (const Drawing &) = delete;
    private:
        GriddedPlotter *plotter;
        uint32_t moment;
};
}

#endif
