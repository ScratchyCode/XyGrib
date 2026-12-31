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

#ifndef TST_GRIBONDEMAND_H
#define TST_GRIBONDEMAND_H

#include <QtTest>

//---------------------------------------------------------------------------
// The maps read from the file when they are needed: the same values as when the whole
// file was in memory, as many maps as the memory allows, and no harm from a file that
// changes in the meantime.
//---------------------------------------------------------------------------
class TestGribOnDemand : public QObject
{
    Q_OBJECT
    private slots:
        void sameValuesAsInMemory_data ();
        void sameValuesAsInMemory ();
        void nothingIsReadBeforeItIsNeeded ();
        void memoryHasALimit ();
        void valuesAroundAPoint_data ();
        void valuesAroundAPoint ();
        void placesFarFromEachOther ();
        void onlyWhatIsReady ();
        void otherThreadsLoadTheMaps ();
        void nextTimesAreLoadedAhead ();
        void placesReadManyMaps ();
        void mapsOfAClosedFile ();
        void fileMovedOrChanged_data ();
        void fileMovedOrChanged ();
        void damagedMapHasNoValues ();
        void messagesAreFoundAnywhere_data ();
        void messagesAreFoundAnywhere ();
        void everyOrderOfGrib1 ();
        void fewerPointsOfGrib1 ();
        void oneWrongByte_data ();
        void oneWrongByte ();
        void pointsThatAreNotThere ();
        void workInParallelCanBeStopped ();
};

#endif
