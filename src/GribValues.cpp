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

#include "GribValues.h"

#include <algorithm>
#ifdef __GLIBC__
#include <malloc.h>
#endif

#include <QSemaphore>
#include <QThread>

#include "Util.h"

std::atomic<uint32_t>  GribValues::clock {1};
std::atomic<int>       GribStore::keepAll {0};
GribStore::OnlyReady  *GribStore::onlyReady = nullptr;

//---------------------------------------------------------------------------
GribValues::GribValues (Block block_, Maker make_, int ni_, int nj_)
    : ni (ni_), nj (nj_), make (std::move (make_)), block (std::move (block_))
{
    ready = block.get ();
    if (make)
        store = GribStore::ofThisThread ();
}
//---------------------------------------------------------------------------
GribValues::~GribValues ()
{
    if (store && block)
        store->removed (this);
}
//---------------------------------------------------------------------------
std::shared_ptr<GribValues> GribValues::fixed (Block block, int ni, int nj)
{
    return std::shared_ptr<GribValues> (new GribValues (std::move (block), {}, ni, nj));
}
std::shared_ptr<GribValues> GribValues::onDemand (Maker make, int ni, int nj)
{
    return std::shared_ptr<GribValues> (new GribValues ({}, std::move (make), ni, nj));
}
//---------------------------------------------------------------------------
std::shared_ptr<GribValues> GribValues::changedBy (std::function<bool (data_t *)> change)
{
    const auto after = onDemand ([before = shared_from_this (), change = std::move (change)] {
        Block values = before->copy ();
        return values && change (values.get ()) ? values : Block ();
    }, ni, nj);
    after->isStep = true;
    return after;
}
//---------------------------------------------------------------------------
GribValues::Block GribValues::get ()
{
    Block result;
    bool isNew = false;
    {
        std::lock_guard<std::mutex> lock (mutex);
        if (! block && ! lost) {
            block = make ();
            isNew = block != nullptr;
            lost = ! isNew;
            made = nextMoment ();
            ready.store (block.get (), std::memory_order_release);
        }
        result = block;
    }
    if (isNew)
        store->added (this);
    return result;
}
//---------------------------------------------------------------------------
GribValues::Block GribValues::copy ()
{
    if (isStep) {
        std::lock_guard<std::mutex> lock (mutex);
        if (! block)
            return lost ? Block () : make ();
    }
    const Block values = get ();
    if (! values)
        return Block ();
    const size_t size = size_t (ni) * nj;
    Block result (new data_t [size]);
    std::copy (values.get (), values.get () + size, result.get ());
    return result;
}
//---------------------------------------------------------------------------
void GribValues::forget ()
{
    std::lock_guard<std::mutex> lock (mutex);
    ready.store (nullptr, std::memory_order_release);
    block.reset ();
}
//---------------------------------------------------------------------------
data_t GribValues::valueNotReady (int index) const
{
    if (lost)
        return GRIB_NOTDEF;
    {
        std::lock_guard<std::mutex> lock (mutex);
        if (block)                          // made by another thread just now
            return block [index];
        if (window) {
            const int place = placeIn (*window, index % ni, index / ni, ni);
            if (place >= 0)
                return window->values [place];
        }
    }
    const auto self = const_cast<GribValues *> (this)->shared_from_this ();
    if (store && store->isMyThread () && GribStore::onlyReady != nullptr) {
        auto &missing = GribStore::onlyReady->missing;
        if (std::none_of (missing.rbegin (), missing.rend (),
                          [&] (const auto &other) {return other.values == self;}))
            missing.push_back ({ self, index });
        return GRIB_NOTDEF;
    }
    const Block values = self->get ();
    return values ? values [index] : GRIB_NOTDEF;
}

//---------------------------------------------------------------------------
// Values around a point
//---------------------------------------------------------------------------
int GribValues::placeIn (const Window &window, int i, int j, int columns)
{
    const int di = i >= window.i0 ? i - window.i0 : i - window.i0 + columns;
    const int dj = j - window.j0;
    return di < window.ni && dj >= 0 && dj < window.nj ? dj*window.ni + di : -1;
}
//---------------------------------------------------------------------------
// The interpolation needs the nearest points on every side.
bool GribValues::isKept (int i, int j) const
{
    if (! window)
        return false;
    for (int row : { std::clamp (j-1, 0, nj-1), std::clamp (j+2, 0, nj-1) })
        for (int column : { i-1, i+2 })
            if (placeIn (*window, ((column % ni) + ni) % ni, row, ni) < 0)
                return false;
    return true;
}
bool GribValues::isKeptAround (int i, int j) const
{
    if (isInMemory () || lost)
        return true;
    std::lock_guard<std::mutex> lock (mutex);
    return isKept (i, j);
}
//---------------------------------------------------------------------------
void GribValues::keepAround (int i, int j)
{
    if (isFixed () || lost)
        return;
    std::lock_guard<std::mutex> lock (mutex);
    if (isKept (i, j))
        return;
    // Not put among the maps in memory: it would take the place of others.
    const Block values = block ? block : make ();
    if (! values) {
        lost = true;
        return;
    }
    i = ((i % ni) + ni) % ni;
    j = std::clamp (j, 0, nj-1);
    // A wide area, wider when it was not enough: a route asks for points farther and farther.
    int margin = 40;
    int west = i, east = i, south = j, north = j;
    if (window) {
        margin = std::max (margin, std::max (window->ni, window->nj) / 2);
        const int last = window->i0 + window->ni - 1;
        const int distance = i < window->i0 ? std::min (window->i0 - i, i + ni - last)
                                            : std::min (i - window->i0, std::abs (i - last));
        if (distance < ni/4) {              // (otherwise it is another place)
            const int shift = i < window->i0 && i + ni - last < window->i0 - i ? ni : 0;
            west  = std::min (window->i0, i + shift);
            east  = std::max (last, i + shift);
            south = std::min (window->j0, j);
            north = std::max (window->j0 + window->nj - 1, j);
        }
    }
    west -= margin;
    east += margin + 1;
    if (east - west + 1 >= ni) {
        west = 0;
        east = ni - 1;
    }
    south = std::max (0, south - margin);
    north = std::min (nj - 1, north + margin + 1);
    auto wider = std::make_unique<Window> ();
    wider->i0 = ((west % ni) + ni) % ni;
    wider->ni = east - west + 1;
    wider->j0 = south;
    wider->nj = north - south + 1;
    wider->values.reserve (size_t (wider->ni) * wider->nj);
    for (int row = south; row <= north; row++)
        for (int k = 0; k < wider->ni; k++)
            wider->values.push_back (values [size_t (row)*ni + (wider->i0 + k) % ni]);
    window = std::move (wider);
}

//===========================================================================
// GribStore
//===========================================================================
static double usualLimit ()
{
    // (less on a small computer: the maps are read again more often)
    return std::max (100e6, std::min (1e9, Util::memoryForData () / 2));
}
//---------------------------------------------------------------------------
GribStore::GribStore ()
    : limit (usualLimit ())
{
#ifdef __GLIBC__
    // The maps go back to the system when they are forgotten.
    mallopt (M_MMAP_THRESHOLD, 1024*1024);
#endif
    // One processor is for the window.
    pool.setMaxThreadCount (std::clamp (QThread::idealThreadCount () - 1, 1, 4));
    pool.setThreadPriority (QThread::LowPriority);
}
GribStore::~GribStore ()
{
    {
        std::lock_guard<std::mutex> lock (mutex);
        for (auto &list : queue)
            list.clear ();
    }
    pool.waitForDone ();
}
//---------------------------------------------------------------------------
std::shared_ptr<GribStore> GribStore::ofThisThread ()
{
    static thread_local std::weak_ptr<GribStore> current;
    std::shared_ptr<GribStore> store = current.lock ();
    if (! store) {
        // Its last owner can be a task in another thread: it dies where it was born.
        store.reset (new GribStore, [] (GribStore *old) {
            if (old->isMyThread ())
                delete old;
            else
                old->deleteLater ();
        });
        current = store;
    }
    return store;
}
//---------------------------------------------------------------------------
bool GribStore::isMyThread () const
{
    return QThread::currentThread () == thread ();
}
//---------------------------------------------------------------------------
void GribStore::setLimit (double bytes_)
{
    limit = bytes_ > 0 ? bytes_ : usualLimit ();
    forgetOldest ();
}
double GribStore::bytesInMemory () const
{
    std::lock_guard<std::mutex> lock (mutex);
    return bytes;
}
//---------------------------------------------------------------------------
void GribStore::added (GribValues *values)
{
    {
        std::lock_guard<std::mutex> lock (mutex);
        inMemory.push_back (values);
        bytes += values->bytes ();
    }
    if (isMyThread ())
        forgetOldest ();
}
void GribStore::removed (GribValues *values)
{
    std::lock_guard<std::mutex> lock (mutex);
    const auto it = std::find (inMemory.begin (), inMemory.end (), values);
    if (it != inMemory.end ()) {
        inMemory.erase (it);
        bytes -= values->bytes ();
    }
}
//---------------------------------------------------------------------------
void GribStore::forgetOldest ()
{
    if (keepAll > 0)
        return;
    std::vector<std::shared_ptr<GribValues>> old;
    {
        std::lock_guard<std::mutex> lock (mutex);
        if (bytes <= limit)
            return;
        // (some more than what is needed, not to be here again for every map)
        const auto lastTime = [] (const GribValues *values) {
            return std::max (values->used.load (), values->made.load ());
        };
        std::sort (inMemory.begin (), inMemory.end (), [&] (GribValues *a, GribValues *b) {
            return lastTime (a) > lastTime (b);
        });
        // The last one is what somebody is asking for now.
        while (bytes > 0.95*limit && inMemory.size () > 1) {
            GribValues *last = inMemory.back ();
            inMemory.pop_back ();
            bytes -= last->bytes ();
            if (auto values = last->weak_from_this ().lock ())
                old.push_back (std::move (values));
        }
    }
    for (const auto &values : old)
        values->forget ();
}

//---------------------------------------------------------------------------
GribStore::OnlyReady::OnlyReady ()
{
    Q_ASSERT (onlyReady == nullptr);
    onlyReady = this;
}
GribStore::OnlyReady::~OnlyReady ()
{
    onlyReady = nullptr;
}

//---------------------------------------------------------------------------
// Other threads
//---------------------------------------------------------------------------
void GribStore::load (Kind kind, const std::vector<Values> &maps)
{
    std::lock_guard<std::mutex> lock (mutex);
    queue [kind].clear ();
    // What does not fit in memory would only push out what is there.
    double room = limit / (kind == AHEAD ? 3 : 1);
    for (const Values &values : maps) {
        if (values->isInMemory () || values->isLost ())
            continue;
        room -= values->bytes ();
        if (room < 0)
            break;
        queue [kind].push_back (values);
    }
    std::reverse (queue [kind].begin (), queue [kind].end ());
    startTasks ();
}
//---------------------------------------------------------------------------
void GribStore::startTasks ()
{
    const int wanted = int (queue [WANTED].size () + queue [AHEAD].size ());
    while (running < std::min (pool.maxThreadCount (), wanted)) {
        running ++;
        pool.start ([this] {runTasks ();});
    }
}
//---------------------------------------------------------------------------
void GribStore::runTasks ()
{
    for (;;) {
        std::shared_ptr<GribValues> values;
        Kind kind = WANTED;
        {
            std::lock_guard<std::mutex> lock (mutex);
            kind = queue [WANTED].empty () ? AHEAD : WANTED;
            if (queue [kind].empty ()) {
                running --;
                return;
            }
            values = queue [kind].back ().lock ();
            queue [kind].pop_back ();
        }
        if (! values)
            continue;               // its file has been closed
        values->get ();
        // The thread of the store makes room, and is not the last to let go of the map.
        QMetaObject::invokeMethod (this, [this, kind, values = std::move (values)] {
            forgetOldest ();
            if (kind == WANTED)
                emit signalLoaded ();
        }, Qt::QueuedConnection);
    }
}
//---------------------------------------------------------------------------
bool GribStore::inParallel (int count, const std::function<void (int)> &work,
                            const std::function<bool (int)> &progress)
{
    const int threads = std::clamp (std::min (QThread::idealThreadCount (), count), 1, 8);
    std::atomic<int> next {0}, done {0};
    std::atomic<bool> stop {false};
    const auto run = [&] {
        for (int k; ! stop && (k = next ++) < count; ) {
            work (k);
            done ++;
        }
    };
    QThreadPool others;
    others.setMaxThreadCount (threads);
    // With nothing to show, this thread works too.
    for (int k = progress ? 0 : 1; k < threads; k++)
        others.start (run);
    if (! progress) {
        run ();
        others.waitForDone ();
        return true;
    }
    const auto store = ofThisThread ();
    while (! others.waitForDone (40)) {
        store->forgetOldest ();         // (the maps that others are made of)
        if (! stop && ! progress (done))
            stop = true;
    }
    store->forgetOldest ();
    return ! stop && progress (done);
}
