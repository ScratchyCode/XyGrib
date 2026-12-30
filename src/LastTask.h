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


#ifndef LASTTASK_H
#define LASTTASK_H

#include <QObject>
#include <QThreadPool>
#include <functional>

//---------------------------------------------------------------------------
// Calculations that must not stop the window: they are done in another thread, one at a
// time, and if meanwhile more than one is asked for only the last one is done.
//---------------------------------------------------------------------------
class LastTask : public QObject
{
    public:
        // What to do, that returns what to do with the result in the thread of the window.
        using Work = std::function<std::function<void ()> ()>;

        explicit LastTask (QObject *parent) : QObject (parent) { pool.setMaxThreadCount (1); }
        ~LastTask () override                { pool.waitForDone (); }

        void run (Work newWork)
        {
            waiting = std::move (newWork);
            if (! isBusy)
                start ();
        }
        void forget ()                       { waiting = nullptr; number ++; }
        bool isRunning () const              { return isBusy; }

    private:
        QThreadPool pool;
        Work waiting;
        int  number = 0;                    // the results of those forgotten are not used
        bool isBusy = false;

        void start ()
        {
            isBusy = true;
            pool.start ([this, work = std::move (waiting), mine = number] {
                auto result = work ();
                QMetaObject::invokeMethod (this, [this, mine, result = std::move (result)] {
                    isBusy = false;
                    if (waiting)
                        start ();
                    if (mine == number)
                        result ();
                }, Qt::QueuedConnection);
            });
            waiting = nullptr;
        }
};

#endif
