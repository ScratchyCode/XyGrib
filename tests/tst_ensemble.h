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


#ifndef TST_ENSEMBLE_H
#define TST_ENSEMBLE_H

#include <QtTest>

//---------------------------------------------------------------------------
// The comparison of the models at a point: the hours, the precipitation of different
// periods, the mean, and the download of what is missing.
//---------------------------------------------------------------------------
class TestEnsemble : public QObject
{
    Q_OBJECT

    private slots:
        void cleanup ();

        void hoursOfTheComparison ();
        void precipitationOfAnyPeriod ();
        void precipitationWithAHole ();
        void hourlyTotalsMakeTheOfThreeHours ();
        void meanOnlyOfAllTheModels ();
        void meanStopsWithTheModels ();

        void sameValuesAsTheFileOpen_data ();
        void sameValuesAsTheFileOpen ();
        void totalsOfTheMessageAreRead ();

        void onlyWhatIsMissingIsDownloaded ();
        void farFromEuropeTwoModelsAreLeft ();
        void aSilentServerDoesNotStopTheOthers ();
        void aFieldThatIsNotThere ();
        void downloadCancelled ();
        void sameRunForAll ();
};

#endif
