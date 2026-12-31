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

#ifndef GRIBCROPPER_H
#define GRIBCROPPER_H

#include <QByteArray>
#include <QByteArrayView>
#include <QList>
#include <QString>

#include <functional>
#include <vector>

#include "GridWindow.h"
#include "IconGrid.h"

//---------------------------------------------------------------------------
// Writes a new GRIB file with only the part of another one that covers an
// area, for the models whose server always gives the whole domain.
//
// The values are not changed: they are packed again with the same scaling, so
// that a point has exactly the value it has in the whole file. The fields of
// ICON, ICON-EU and ICON-D2 are on a native grid, not regular: they are written
// on the regular grid that the reader would make for them (see IconGrid), and
// their coordinates (CLAT, CLON) are not needed any more. What the map shows
// is the same, and other programs can read the file too.
//
// Fields on other kinds of grid (Lambert, polar...) and GRIB1 messages, which
// come from servers that crop, are copied as they are.
//---------------------------------------------------------------------------
class GribCropper
{
    public:
        enum Result {
            CROPPED,            // the new file is complete
            NOTHING_TO_CROP,    // all the data are in the area: no new file
            OUTSIDE,            // none of the data are: no new file
            CANCELLED,
            CANT_READ,          // not a GRIB file, or nothing can be decoded
            CANT_WRITE
        };

        explicit GribCropper (const GeoArea& area);

        // The source is only read. The target must be another file; it appears
        // when it is complete, and not at all if the result is not CROPPED.
        // progress is given a percentage, and stops the work by returning false.
        Result cropFile (const QString& source, const QString& target,
                         const std::function<bool (int)>& progress = nullptr);

        // What the new file has in place of a message: maybe nothing.
        QByteArray cropMessage (const QByteArray& message);

        // Fields of the last file left out because they could not be decoded.
        int unreadableFields () const { return unreadable; }

    private:
        // The sections of a field, by number: 1 identification, 2 local use,
        // 3 grid, 4 product, 5 representation, 6 bitmap, 7 data. Empty: none.
        struct Field
        {
            QByteArrayView section [8];
        };
        // One regular grid of values, in the order of its scanning mode.
        struct Window
        {
            QByteArray grid;                    // its section 3
            std::vector<float> values;
            std::vector<unsigned char> valid;   // 0: a missing value
        };
        enum Outcome { KEEP, CROP, DROP, UNREADABLE };

        GeoArea    area{};
        IconGrid   nativeGrid;
        QByteArray coordinates;     // the messages with CLAT and CLON
        int        kept = 0, cropped = 0, outside = 0, unreadable = 0;

        Outcome cropRegular (const QByteArray& message, int number,
                             const Field& field, Window& window) const;
        Outcome cropNative (const QByteArray& message, int number,
                            Window& window);

        static bool splitMessage (const QByteArray& message, QList<Field>& fields);
        static bool pack (const Window& window, QByteArrayView original,
                          QByteArray& representation, QByteArray& bitmap,
                          QByteArray& data);
        static QByteArray joinSections (const QByteArray& message,
                                        const Field& field);
};

#endif
