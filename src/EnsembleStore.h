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


#ifndef ENSEMBLESTORE_H
#define ENSEMBLESTORE_H

#include <QByteArray>
#include <QDateTime>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

#include "Ensemble.h"
#include "GribCropper.h"

class GribRecord;
class QTemporaryFile;

//---------------------------------------------------------------------------
// The fields of the models compared: one run, each model apart from the others, only the
// area needed. They stay in a file, deleted with the program, and are read when needed.
// They have nothing to do with the file open on the map.
// Reading is for any thread, also while new fields arrive; the run is for the main one.
//---------------------------------------------------------------------------
class EnsembleStore
{
    public:
        EnsembleStore ();
        ~EnsembleStore ();

        // The run of all the fields: with another one those known are forgotten.
        void setRun (const QDateTime &newRun);
        const QDateTime &run () const {return runTime;}
        void clear ();

        //-------------------------------------------------------------------
        // The fields in what a server sent, cut to an area. The cropper is the one of the
        // model: it remembers the cells of ICON-EU. From any thread, one at a time.
        struct Entry
        {
            int quantity;
            int from, to;           // hours of the forecast: the same, or a period
            int field;              // in its message, from 0
            qint64 position, length;
        };
        struct Fields
        {
            QByteArray messages;
            std::vector<Entry> entries;
        };
        static Fields prepare (const QByteArray &received, GribCropper &cropper,
                               const QDateTime &run);
        // False: they cannot be written.
        bool add (int model, const GeoArea &area, const Fields &fields);

        // Is the field that ends at this hour there for this area?
        bool has (int model, int quantity, int hour, const GeoArea &area) const;
        bool hasAny (int model, int quantity) const;
        // Its record, whose values are those the map would show; nullptr: none. The point or
        // the area must be in it. From any thread.
        std::shared_ptr<GribRecord> record (int model, int quantity, int hour,
                                            const GeoArea &area) const;
        // What the model tells about the precipitation at a point.
        std::vector<Ensemble::Total> totals (int model, double lon, double lat) const;

        // The chart of a point. lastHours: of the forecast of each model, 0 for those that
        // must not be there.
        Ensemble::Chart chart (int quantity, double lon, double lat, int days,
                               const std::vector<int> &lastHours,
                               Ensemble::Precipitation kind = Ensemble::SINCE_START) const;

        static bool contains (const GeoArea &area, const GeoArea &part);
        // The value of a field at a point, in the unit shown.
        static double valueAt (const GribRecord *record, int quantity, double lon, double lat);

    private:
        struct Stored
        {
            GeoArea area;
            Entry   entry;
        };
        using Key = std::pair<int, int>;            // model, quantity

        QDateTime runTime;
        std::map<Key, std::vector<Stored>> stored;
        std::unique_ptr<QTemporaryFile> file;
        int generation = 0;                         // changes when they are forgotten
        mutable std::mutex mutex;                   // of these three

        const Stored *find (int model, int quantity, int hour, const GeoArea &area) const;
        // knownAt: the generation when the entry was found; nullptr if it is not there any more.
        std::shared_ptr<GribRecord> read (const Entry &entry, int knownAt) const;
};

#endif
