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

#ifndef GRIBVALUES_H
#define GRIBVALUES_H

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include <QObject>
#include <QThreadPool>

#include "DataDefines.h"

class GribStore;

//---------------------------------------------------------------------------
// The values of one map. They are either always in memory (fixed), or made when somebody
// needs them (read from the file, calculated from other maps) and forgotten when the maps
// in memory are too many: see GribStore.
//
// at () is for the thread that made the store, and for others that work while it waits
// for them (GribStore::KeepAll). Any other thread takes the whole block with get ().
//---------------------------------------------------------------------------
class GribValues : public std::enable_shared_from_this<GribValues>
{
    public:
        using Block = std::shared_ptr<data_t[]>;        // ni*nj values, row by row
        using Maker = std::function<Block ()>;          // empty block: impossible

        static std::shared_ptr<GribValues> fixed (Block block, int ni, int nj);
        static std::shared_ptr<GribValues> onDemand (Maker make, int ni, int nj);
        // These values changed in some way: false if it cannot be done.
        std::shared_ptr<GribValues> changedBy (std::function<bool (data_t *)> change);

        ~GribValues ();

        data_t at (int index) const
        {
            const data_t *values = ready.load (std::memory_order_acquire);
            if (values == nullptr)
                return valueNotReady (index);
            const uint32_t now = clock.load (std::memory_order_relaxed);
            if (used.load (std::memory_order_relaxed) != now)
                used.store (now, std::memory_order_relaxed);
            return values [index];
        }

        Block get ();               // the values, made if they are not there
        Block copy ();              // the same, to be changed
        bool  isInMemory () const   {return ready.load (std::memory_order_acquire) != nullptr;}
        bool  isFixed () const      {return ! make;}
        data_t *fixedData () const  {return isFixed () ? block.get () : nullptr;}
        // They cannot be read any more: no value anywhere.
        bool  isLost () const       {return lost;}
        double bytes () const       {return double (ni) * nj * sizeof (data_t);}

        // Keeps the values around a point when the map is forgotten: for those who ask for a
        // few points of many maps. From any thread. Around: how many points on each side, and
        // more when the next ones are near, as those of a route.
        void  keepAround (int i, int j, int margin = 40);
        void  keepAround (int index)        {keepAround (index % ni, index / ni, 10);}
        bool  isKeptAround (int i, int j) const;        // or the whole map is in memory

        // Moments of use, to know the maps that a drawing needed: see GribReader::loadAhead.
        static uint32_t nextMoment ()               {return ++ clock;}
        bool  isUsedSince (uint32_t moment) const   {return used.load () >= moment;}

    private:
        friend class GribStore;
        GribValues (Block block, Maker make, int ni, int nj);
        void   forget ();
        void   forgetWindows ();
        double bytesOfWindows () const;             // mutex locked
        data_t valueNotReady (int index) const;

        struct Window
        {
            int i0 = 0, j0 = 0;
            int ni = 0, nj = 0;         // i0+ni can go beyond the last column: it wraps
            std::vector<data_t> values;
        };
        // Of one window and of one map: 256 kB, the places of the last requests
        static constexpr int MAX_VALUES = 65536, MAX_WINDOWS = 8;
        // Position in the window, -1: outside.
        static int  placeIn (const Window &window, int i, int j, int columns);
        bool  isKept (int i, int j) const;

        static std::atomic<uint32_t> clock;

        const int   ni, nj;
        const Maker make;
        std::shared_ptr<GribStore> store;
        std::atomic<const data_t *>   ready {nullptr};
        mutable std::atomic<uint32_t> used {0};
        std::atomic<uint32_t> made {0};
        std::atomic<bool> lost {false};
        bool isStep = false;                        // made for changedBy: its copy is not kept
        mutable std::mutex mutex;                   // for what follows
        Block block;
        std::vector<Window> windows;                // the last used is the last
        mutable std::atomic<uint32_t> windowsUsed {0};
};

//---------------------------------------------------------------------------
// The maps in memory of the readers of one thread, within a limit: beyond it the ones that
// nobody has used for the longest time are forgotten. Only that thread forgets them.
// The values around the places asked (GribValues::keepAround) are within the same limit, and
// never more than a quarter of it.
//---------------------------------------------------------------------------
class GribStore : public QObject
{
    Q_OBJECT
    public:
        using Values = std::shared_ptr<GribValues>;

        static std::shared_ptr<GribStore> ofThisThread ();
        ~GribStore () override;

        double getLimit () const    {return limit;}
        void   setLimit (double bytes);         // 0: the usual one
        double bytesInMemory () const;

        // While one lives, no map is forgotten: other threads read them.
        class KeepAll
        {
            public:
                KeepAll ()  {keepAll ++;}
                ~KeepAll () {keepAll --;}
                KeepAll (const KeepAll &) = delete;
        };

        // While one lives, a map that is not in memory is not made: its values are missing,
        // and it is added to the list.
        class OnlyReady
        {
            public:
                OnlyReady ();
                ~OnlyReady ();
                OnlyReady (const OnlyReady &) = delete;
                struct Missing
                {
                    Values values;
                    int    index;           // the first value asked
                };
                std::vector<Missing> missing;
        };

        // Makes these maps in other threads, in this order; signalLoaded () says when.
        // The previous list of the same kind is forgotten.
        enum Kind {WANTED, AHEAD};
        void load (Kind kind, const std::vector<Values> &maps);

        // Calls work (0) ... work (count-1) from several threads and waits. In the meantime
        // progress (done) is called here, now and then: false stops. Returns false if stopped.
        static bool inParallel (int count, const std::function<void (int)> &work,
                                const std::function<bool (int)> &progress = {});

    signals:
        void signalLoaded ();           // the maps WANTED, some or all

    private:
        friend class GribValues;
        GribStore ();
        void added (GribValues *values);        // from any thread
        void removed (GribValues *values);
        void windowsChanged (GribValues *values, double bytesNow);  // from any thread
        void forgetWindows (const GribValues *except);              // from any thread
        void forgetOldest ();                   // from the thread of the store
        void startTasks ();                     // mutex locked
        void runTasks ();
        bool isMyThread () const;

        static std::atomic<int> keepAll;
        static OnlyReady *onlyReady;

        double limit;
        mutable std::mutex mutex;               // for what follows
        double bytes = 0;
        std::vector<GribValues *> inMemory;     // the ones that can be forgotten
        double windowBytes = 0;
        std::unordered_map<GribValues *, double> withWindows;
        std::vector<std::weak_ptr<GribValues>> queue [2];   // the last is the first to load
        int  running = 0;
        QThreadPool pool;                       // (last: it waits for the tasks)
};

#endif
