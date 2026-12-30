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

#include "GribFile.h"

#include <QFile>
#include <QFileInfo>

//---------------------------------------------------------------------------
GribFile::GribFile (const QString &fileName_)
    : fileName (QFileInfo (fileName_).absoluteFilePath ())
{
    const QFileInfo info (fileName);
    size = info.size ();
    date = info.lastModified ();
}
//---------------------------------------------------------------------------
std::vector<unsigned char> GribFile::read (int64_t position, int64_t length)
{
    QFile file (fileName);
    if (! file.open (QIODevice::ReadOnly)) {
        report (MISSING);
        return {};
    }
    const QFileInfo info (fileName);
    if (info.size () != size || info.lastModified () != date) {
        report (CHANGED);
        return {};
    }
    std::vector<unsigned char> message (length);
    if (! file.seek (position)
            || file.read (reinterpret_cast<char *> (message.data ()), length) != length) {
        report (MISSING);
        return {};
    }
    return message;
}
//---------------------------------------------------------------------------
void GribFile::report (Problem problem)
{
    const unsigned bit = 1u << problem;
    if (! (reported.fetch_or (bit) & bit))
        emit signalProblem (problem);
}
