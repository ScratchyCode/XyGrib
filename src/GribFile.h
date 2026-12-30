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

#ifndef GRIBFILE_H
#define GRIBFILE_H

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

#include <QDateTime>
#include <QObject>
#include <QString>

#include "IconGrid.h"

//---------------------------------------------------------------------------
// The file open, for the maps that are read when they are needed: from any thread. It is
// opened again for each map: the user can move or delete it, on Windows too.
//---------------------------------------------------------------------------
class GribFile : public QObject
{
    Q_OBJECT
    public:
        explicit GribFile (const QString &fileName);

        enum Problem {
            MISSING,                // moved, deleted, on a disk that is not there any more
            CHANGED,                // another one took its place
            DAMAGED                 // some of its messages cannot be decoded
        };

        // Empty: impossible, and signalProblem () says why, once for each reason.
        std::vector<unsigned char> read (int64_t position, int64_t length);
        void report (Problem problem);

        // Grid of the ICON files, complete before any map is read.
        IconGrid iconGrid;

    signals:
        // (from any thread: connect it with Qt::QueuedConnection)
        void signalProblem (int problem);

    private:
        const QString fileName;
        qint64    size;
        QDateTime date;
        std::atomic<unsigned> reported {0};         // a bit for each reason
};

#endif
