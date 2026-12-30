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

#ifndef MAPDATAFILES_H
#define MAPDATAFILES_H

#include <QByteArray>
#include <QString>
#include <vector>

// One file of the optional high-resolution map pack.
struct MapDataFile
{
    const char *name;        // file name once installed
    qint64 packedSize;       // bytes to download (bzip2)
    qint64 size;             // bytes once installed
    const char *sha256;      // of the downloaded (packed) file
    int tier;                // 0: high detail, 1: full detail
};

const std::vector<MapDataFile>& mapDataFiles ();

// Checks a downloaded file against its published digest and unpacks it.
// Returns an empty array, and the reason in *error, when anything is wrong:
// a damaged map file must never reach the installation directory.
QByteArray unpackMapDataFile (const MapDataFile& file,
                              const QByteArray& packed, QString *error);

// Complete bzip2 stream to its contents; empty when damaged or truncated.
QByteArray bz2Decompress (const QByteArray& packed);

// Writes the file so that it is either complete or not there at all.
bool installMapDataFile (const QString& path, const QByteArray& contents,
                         QString *error);

#endif
