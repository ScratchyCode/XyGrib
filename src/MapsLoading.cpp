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

#include "MapsLoading.h"

#include <QCoreApplication>
#include <QProgressDialog>

#include "GribValues.h"
#include "GriddedPlotter.h"

static bool loading = false;
bool MapsLoading::isLoadingPlace ()
{
    return loading;
}
//---------------------------------------------------------------------------
bool MapsLoading::loadPlace (const std::function<void ()> &readValues, QWidget *parent)
{
    // Some values are asked only when others are known: a few rounds.
    for (int round = 0; round < 8; round++) {
        std::vector<GribStore::OnlyReady::Missing> missing;
        {
            GribStore::OnlyReady ready;
            readValues ();
            missing = std::move (ready.missing);
        }
        if (missing.empty ())
            break;
        const int count = int (missing.size ());
        QProgressDialog progress (QCoreApplication::translate ("MapsLoading",
                                        "Reading the data of this place..."),
                                  QCoreApplication::translate ("MapsLoading", "Cancel"),
                                  0, count, parent);
        progress.setWindowModality (Qt::ApplicationModal);
        progress.setMinimumDuration (500);
        loading = true;
        const bool isComplete = GribStore::inParallel (count,
            [&] (int k) {missing [k].values->keepAround (missing [k].index);},
            [&] (int done) {
                progress.setValue (done);       // (the window answers in the meantime)
                return ! progress.wasCanceled ();
            });
        loading = false;
        if (! isComplete)
            return false;
    }
    return true;
}

//---------------------------------------------------------------------------
MapsLoading::Drawing::Drawing (GriddedPlotter *plotter_)
    : plotter (plotter_), moment (GribValues::nextMoment ())
{
}
MapsLoading::Drawing::~Drawing ()
{
    if (plotter && plotter->isReaderOk ())
        plotter->getReader ()->loadAhead (plotter->getCurrentDate (), moment);
}
