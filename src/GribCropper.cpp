/**********************************************************************
XyGrib: meteorological GRIB file viewer
Copyright (C) 2008-2012 - Jacques Zaninetti - http://www.zygrib.org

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

#include "GribCropper.h"
#include "DataDefines.h"

#include <QFile>
#include <QSaveFile>
#include <QtEndian>

#include <cmath>
#include <cstring>
#include <memory>

extern "C" {
    #include <grib2.h>
    #ifdef USE_AEC
    g2int aecpack (const g2int *ifld, g2int ndpts, const g2int *idrstmpl,
                   unsigned char *cpack, g2int cpacklen);
    #endif
}

namespace {

// Kinds of grid (code table 3.1) and of data packing (5.0).
enum { REGULAR_LATLON = 0, NATIVE_ICON = 101 };
enum { SIMPLE = 0, COMPLEX = 2, COMPLEX_DIFFERENCES = 3, JPEG2000 = 40,
       PNG = 41, CCSDS = 42, JPEG2000_LOCAL = 40000, PNG_LOCAL = 40010 };

const quint32 MISSING = 0xffffffff;
const int SIZE_GRID = 72;               // section 3 of a regular lat/lon grid

//-------------------------------------------------------------------------------
// Numbers of the sections: big-endian, the negative ones with a sign bit.
//-------------------------------------------------------------------------------
quint32 get16 (const char *p) { return qFromBigEndian<quint16> (p); }
quint32 get32 (const char *p) { return qFromBigEndian<quint32> (p); }
int getSigned16 (const char *p)
{
    const int v = int (get16 (p));
    return (v & 0x8000) ? -(v & 0x7fff) : v;
}
qint64 getSigned32 (const char *p)
{
    const qint64 v = get32 (p);
    return (v & 0x80000000) ? -(v & 0x7fffffff) : v;
}
void put16 (char *p, quint32 v) { qToBigEndian (quint16 (v), p); }
void put32 (char *p, quint32 v) { qToBigEndian (v, p); }
void putSigned32 (char *p, qint64 v)
{
    put32 (p, v < 0 ? 0x80000000u | quint32 (-v) : quint32 (v));
}

int gridTemplate (QByteArrayView grid) { return int (get16 (grid.data () + 12)); }

//-------------------------------------------------------------------------------
struct FreeField
{
    void operator() (gribfield *field) const { g2_free (field); }
};
typedef std::unique_ptr<gribfield, FreeField> FieldPtr;

// A field of a message (the first one is number 1) with its values on the whole
// grid. Null when it can't be decoded.
FieldPtr decode (const QByteArray& message, int number)
{
    gribfield *field = nullptr;
    unsigned char *data = reinterpret_cast<unsigned char *> (
                                const_cast<char *> (message.constData ()));
    const g2int error = g2_getfld (data, number, 1, 1, &field);
    FieldPtr result (field);
    if (error != 0 || ! field || ! field->fld || ! field->expanded
            || (field->ibmap != 255 && ! field->bmap))
        return nullptr;
    return result;
}

//-------------------------------------------------------------------------------
// The first message from pos on. False at the end of the file.
//-------------------------------------------------------------------------------
bool findMessage (QFile& file, qint64& pos, qint64& length)
{
    const qint64 size = file.size ();
    while (pos + 16 <= size) {
        if (! file.seek (pos))
            return false;
        const QByteArray part = file.read (64*1024);
        if (part.size () < 16)
            return false;
        const qsizetype start = part.indexOf ("GRIB");
        if (start < 0) {
            pos += part.size () - 3;
            continue;
        }
        pos += start;
        if (start > part.size () - 16)
            continue;                   // the rest of its header comes next
        const char *header = part.constData () + start;
        length = 0;
        if (header[7] == 1)
            length = get32 (header + 4) >> 8;
        else if (header[7] == 2)
            length = qint64 (qFromBigEndian<quint64> (header + 8));
        if (length >= 16 && length <= size - pos
                && file.seek (pos + length - 4) && file.read (4) == "7777")
            return true;
        pos += 4;
    }
    return false;
}

} // namespace

//-------------------------------------------------------------------------------
GribCropper::GribCropper (const GeoArea& area)
{
    this->area = area;
}

//-------------------------------------------------------------------------------
GribCropper::Result GribCropper::cropFile (const QString& source,
                const QString& target, const std::function<bool (int)>& progress)
{
    kept = cropped = outside = unreadable = 0;
    coordinates.clear ();
    nativeGrid = IconGrid ();
    nativeGrid.setArea (area);

    QFile in (source);
    if (! in.open (QIODevice::ReadOnly))
        return CANT_READ;
    QSaveFile out (target);             // discarded unless it is committed
    if (! out.open (QIODevice::WriteOnly))
        return CANT_WRITE;

    qint64 pos = 0, length = 0;
    while (findMessage (in, pos, length)) {
        if (! in.seek (pos))
            return CANT_READ;
        const QByteArray message = in.read (length);
        if (message.size () != length)
            return CANT_READ;
        const QByteArray result = cropMessage (message);
        if (out.write (result) != result.size ())
            return CANT_WRITE;
        pos += length;
        if (progress && ! progress (int (100 * pos / in.size ())))
            return CANCELLED;
    }

    if (cropped + outside == 0)
        return kept > 0 ? NOTHING_TO_CROP : CANT_READ;
    if (cropped + kept == 0)
        return OUTSIDE;
    return out.commit () ? CROPPED : CANT_WRITE;
}

//-------------------------------------------------------------------------------
// What the new file has in place of a message: maybe nothing.
//-------------------------------------------------------------------------------
QByteArray GribCropper::cropMessage (const QByteArray& message)
{
    if (message.at (7) == 1) {
        kept ++;
        return message;
    }
    QList<Field> fields;
    if (! splitMessage (message, fields)) {
        unreadable ++;
        return QByteArray ();
    }

    QByteArray result;
    bool changed = false, needsCoordinates = false;
    for (int i = 0; i < fields.size (); i++) {
        Field& field = fields [i];
        const int kind = gridTemplate (field.section[3]);
        // Parameters 191/1 and 191/2 of the native grid: CLAT and CLON.
        if (kind == NATIVE_ICON && quint8 (field.section[4].at (9)) == 191) {
            const int parameter = field.section[4].at (10);
            const FieldPtr values = decode (message, i+1);
            if (values && (parameter == 1 || parameter == 2)) {
                const std::vector<float> list (values->fld,
                                               values->fld + values->ngrdpts);
                if (parameter == 1)
                    nativeGrid.setLatitudes (list);
                else
                    nativeGrid.setLongitudes (list);
                coordinates += joinSections (message, field);
            }
            changed = true;
            continue;
        }

        Window window;
        Outcome outcome = KEEP;
        if (kind == REGULAR_LATLON)
            outcome = cropRegular (message, i+1, field, window);
        else if (kind == NATIVE_ICON)
            outcome = cropNative (message, i+1, window);

        QByteArray representation, bitmap, data;
        if (outcome == CROP && ! pack (window, field.section[5],
                                       representation, bitmap, data))
            outcome = (kind == REGULAR_LATLON) ? KEEP : UNREADABLE;
        switch (outcome) {
            case KEEP :
                kept ++;
                needsCoordinates |= (kind == NATIVE_ICON);
                result += joinSections (message, field);
                break;
            case CROP :
                cropped ++;
                changed = true;
                field.section[3] = window.grid;
                field.section[5] = representation;
                field.section[6] = bitmap;
                field.section[7] = data;
                result += joinSections (message, field);
                break;
            case DROP :
                outside ++;
                changed = true;
                break;
            case UNREADABLE :
                unreadable ++;
                changed = true;
                break;
        }
    }
    if (! changed)
        result = message;
    if (needsCoordinates && ! coordinates.isEmpty ()) {
        result.prepend (coordinates);       // once, before the first field
        coordinates.clear ();
    }
    return result;
}

//-------------------------------------------------------------------------------
// The part of a regular lat/lon grid that covers the area.
//-------------------------------------------------------------------------------
GribCropper::Outcome GribCropper::cropRegular (const QByteArray& message,
                int number, const Field& field, Window& window) const
{
    const QByteArrayView grid = field.section[3];
    if (grid.size () < SIZE_GRID)
        return KEEP;
    const char *g = grid.data ();
    const qint64 ni = get32 (g+30), nj = get32 (g+34);
    const int scan = quint8 (g[71]);
    // Not the grids with rows of different lengths, or shifted.
    if (g[10] != 0 || ni < 2 || nj < 2 || ni > 1000000 || nj > 1000000
            || ni*nj != get32 (g+6) || (scan & 0x0f) != 0)
        return KEEP;
    const bool westwards  = (scan & 0x80) != 0;
    const bool northwards = (scan & 0x40) != 0;
    const bool byRows     = (scan & 0x20) == 0;
    const bool alternate  = (scan & 0x10) != 0;     // one out of two is reversed

    // Angles are in millionths of a degree unless the grid says otherwise.
    const quint32 basicAngle = get32 (g+38), divisions = get32 (g+42);
    const double unit = basicAngle != 0 && basicAngle != MISSING
                        && divisions != 0 && divisions != MISSING
                            ? double (basicAngle) / divisions : 1e-6;
    const double lat1 = getSigned32 (g+46) * unit, lat2 = getSigned32 (g+55) * unit;
    const double lon1 = getSigned32 (g+50) * unit, lon2 = getSigned32 (g+59) * unit;
    double width = westwards ? lon1 - lon2 : lon2 - lon1;
    if (width <= 0)
        width += 360;
    const double di = width / (ni-1), dj = std::fabs (lat2 - lat1) / (nj-1);
    if (! (di > 0) || ! (dj > 0))
        return KEEP;
    const double west = westwards ? lon1 - width : lon1;
    const double south = std::min (lat1, lat2);
    const bool around = std::fabs (di*ni - 360) < di/2;

    const GridSpan columns = columnsCovering (west, di, int (ni), around,
                                              area.west, area.east);
    const GridSpan rows = pointsCovering (south, dj, int (nj),
                                          area.south, area.north);
    if (columns.count == 0 || rows.count == 0)
        return DROP;
    if (columns.count == ni && rows.count == nj)
        return KEEP;

    // The columns and the rows to take, in the order they are written.
    std::vector<qint64> is, js;
    for (int k = 0; k < columns.count; k++) {
        const qint64 i = (columns.first + (westwards ? columns.count-1-k : k)) % ni;
        is.push_back (westwards ? ni-1-i : i);
    }
    for (int k = 0; k < rows.count; k++) {
        const qint64 j = rows.first + (northwards ? k : rows.count-1-k);
        js.push_back (northwards ? j : nj-1-j);
    }

    const FieldPtr whole = decode (message, number);
    if (! whole || whole->ngrdpts != ni*nj)
        return UNREADABLE;
    const auto take = [&] (qint64 i, qint64 j) {
        if (alternate && byRows && j % 2 != 0)
            i = ni-1-i;
        if (alternate && ! byRows && i % 2 != 0)
            j = nj-1-j;
        const qint64 k = byRows ? j*ni + i : i*nj + j;
        // Complex packing has missing values without a bitmap.
        const float value = whole->fld [k];
        window.values.push_back (value);
        window.valid.push_back ((whole->ibmap == 255 || whole->bmap [k])
                                && GribDataIsDef (value));
    };
    window.values.reserve (is.size () * js.size ());
    window.valid.reserve (is.size () * js.size ());
    if (byRows) {
        for (qint64 j : js)
            for (qint64 i : is)
                take (i, j);
    }
    else {
        for (qint64 i : is)
            for (qint64 j : js)
                take (i, j);
    }

    window.grid = grid.toByteArray ();
    char *w = window.grid.data ();
    put32 (w+6,  quint32 (window.values.size ()));
    put32 (w+30, quint32 (columns.count));
    put32 (w+34, quint32 (rows.count));
    w[71] = char (scan & ~0x10);
    if (rows.count < nj) {
        const double first = south + rows.first*dj;
        const double last  = first + (rows.count-1)*dj;
        putSigned32 (w+46, std::llround ((northwards ? first : last) / unit));
        putSigned32 (w+55, std::llround ((northwards ? last : first) / unit));
    }
    if (columns.count < ni) {
        const auto normal = [] (double lon) {       // 0 to 360
            return lon - 360 * std::floor (lon / 360);
        };
        const double first = normal (west + columns.first*di);
        const double last  = normal (first + (columns.count-1)*di);
        putSigned32 (w+50, std::llround ((westwards ? last : first) / unit));
        putSigned32 (w+59, std::llround ((westwards ? first : last) / unit));
    }
    return CROP;
}

//-------------------------------------------------------------------------------
// The part of a native grid that covers the area, on a regular lat/lon one.
//-------------------------------------------------------------------------------
GribCropper::Outcome GribCropper::cropNative (const QByteArray& message,
                                              int number, Window& window)
{
    if (! nativeGrid.hasCoordinates ())
        return UNREADABLE;
    if (! nativeGrid.placeTarget ())
        return DROP;
    if (nativeGrid.isWhole ())
        return KEEP;
    if (! nativeGrid.buildTarget ())
        return UNREADABLE;
    const FieldPtr whole = decode (message, number);
    if (! whole || whole->ngrdpts != nativeGrid.cells ())
        return UNREADABLE;

    nativeGrid.resample (whole->fld, whole->ibmap != 255 ? whole->bmap : nullptr,
                         int (whole->ngrdpts), window.values);
    for (float v : window.values)
        window.valid.push_back (GribDataIsDef (v));

    window.grid = QByteArray (SIZE_GRID, char (0));
    char *w = window.grid.data ();
    put32 (w, SIZE_GRID);
    w[4] = 3;
    put32 (w+6, quint32 (window.values.size ()));
    put16 (w+12, REGULAR_LATLON);
    w[14] = 6;                          // spherical earth, radius 6371229 m...
    memset (w+15, 0xff, 15);            // ...which makes these fields useless
    put32 (w+30, quint32 (nativeGrid.Ni ()));
    put32 (w+34, quint32 (nativeGrid.Nj ()));
    put32 (w+42, MISSING);              // angles in millionths of a degree
    const auto angle = [] (double degrees) { return std::llround (degrees * 1e6); };
    const auto longitude = [&] (double lon) {
        return angle (lon - 360 * std::floor (lon / 360));
    };
    putSigned32 (w+46, angle (nativeGrid.yMin ()));
    putSigned32 (w+50, longitude (nativeGrid.xMin ()));
    w[54] = 0x30;                       // the increments are given
    putSigned32 (w+55, angle (nativeGrid.yMax ()));
    putSigned32 (w+59, longitude (nativeGrid.xMax ()));
    putSigned32 (w+63, angle (nativeGrid.Di ()));
    putSigned32 (w+67, angle (nativeGrid.Dj ()));
    w[71] = 0x40;                       // eastwards, northwards, by rows
    return CROP;
}

//-------------------------------------------------------------------------------
// The sections of each field. The last ones of every kind stay valid for the
// next field of the message.
//-------------------------------------------------------------------------------
bool GribCropper::splitMessage (const QByteArray& message, QList<Field>& fields)
{
    const char *data = message.constData ();
    const qint64 end = message.size () - 4;         // of the sections
    Field field;
    QByteArrayView lastBitmap;
    qint64 pos = 16;
    while (pos + 5 <= end) {
        const qint64 size = get32 (data + pos);
        const int number = data [pos+4];
        if (size < 5 || size > end - pos || number < 1 || number > 7)
            return false;
        QByteArrayView section (data + pos, size);
        if (number == 6) {
            if (size < 6)
                return false;
            const int indicator = quint8 (section.at (5));
            if (indicator == 0)
                lastBitmap = section;
            else if (indicator == 254)              // the same as before
                section = lastBitmap;
        }
        field.section [number] = section;
        if (number == 7) {
            static const int minimum [8] = { 0, 21, 0, 14, 11, 11, 6, 5 };
            for (int k = 1; k < 8; k++)
                if (field.section[k].size () < minimum[k])
                    return false;
            fields << field;
        }
        pos += size;
    }
    return pos == end && ! fields.isEmpty ();
}

//-------------------------------------------------------------------------------
QByteArray GribCropper::joinSections (const QByteArray& message, const Field& field)
{
    QByteArray result = message.left (16);
    for (int k = 1; k < 8; k++)
        result.append (field.section[k]);
    result.append ("7777");
    qToBigEndian (quint64 (result.size ()), result.data () + 8);
    return result;
}

//-------------------------------------------------------------------------------
// Sections 5, 6 and 7 of a window. original: section 5 of the whole field, whose
// scaling is kept. The kind of packing too, if it is a usual one of the models
// that need a crop; or else it becomes the simplest one.
//-------------------------------------------------------------------------------
bool GribCropper::pack (const Window& window, QByteArrayView original,
                QByteArray& representation, QByteArray& bitmap, QByteArray& data)
{
    const char *o = original.data ();
    const int packing = int (get16 (o+9));
    switch (packing) {
        case SIMPLE : case COMPLEX : case COMPLEX_DIFFERENCES : case CCSDS :
        case JPEG2000 : case JPEG2000_LOCAL : case PNG : case PNG_LOCAL :
            break;
        default :
            return false;
    }
    if (original.size () < (packing == CCSDS ? 25 : 21))
        return false;

    // value = (reference + n * 2^E) * 10^-D, computed like g2clib does
    const float reference = qFromBigEndian<float> (o+11);
    const int binaryScale = getSigned16 (o+15), decimalScale = getSigned16 (o+17);
    const float binary  = float (int_power (2.0, binaryScale));
    const float decimal = float (int_power (10.0, -decimalScale));
    const double toUnits = int_power (10.0, decimalScale);
    const double toSteps = int_power (2.0, -binaryScale);
    const auto unpacked = [&] (g2int n) {
        return (float (n) * binary + reference) * decimal;
    };

    std::vector<g2int> numbers;
    numbers.reserve (window.values.size ());
    g2int largest = 0;
    for (size_t k = 0; k < window.values.size (); k++) {
        if (! window.valid[k])
            continue;
        const float value = window.values[k];
        const double x = (double (value) * toUnits - reference) * toSteps;
        if (! (x > -2 && x < 2147483647.0))
            return false;
        g2int n = std::max (g2int (0), g2int (std::llround (x)));
        // The rounding of the value can be larger than half a step.
        if (unpacked (n) != value) {
            if (unpacked (n+1) == value)
                n ++;
            else if (n > 0 && unpacked (n-1) == value)
                n --;
        }
        numbers.push_back (n);
        largest = std::max (largest, n);
    }

    // No bits at all: every point has the reference value.
    const bool constant = numbers.empty ()
            || (o[19] == 0 && packing != COMPLEX && packing != COMPLEX_DIFFERENCES);
    int nbits = 0;
    if (! constant) {
        nbits = 1;
        while ((largest >> nbits) != 0)
            nbits ++;
    }

    QByteArray packed;
    bool ccsds = false;
    #ifdef USE_AEC
    if (packing == CCSDS && nbits > 0) {
        const g2int parameters [8] = { 0, 0, 0, nbits, 0, quint8 (o[21]),
                                       quint8 (o[22]), g2int (get16 (o+23)) };
        // Noise can take a little more than what is not compressed.
        packed.resize (qsizetype (numbers.size ()) * 5 + 1024);
        const g2int size = aecpack (numbers.data (), g2int (numbers.size ()),
                        parameters, reinterpret_cast<uchar *> (packed.data ()),
                        packed.size ());
        if (size < 0)
            return false;
        packed.truncate (size);
        ccsds = true;
    }
    #endif
    if (! ccsds) {
        packed = QByteArray (qsizetype ((numbers.size () * nbits + 7) / 8), char (0));
        if (nbits > 0)
            sbits (reinterpret_cast<uchar *> (packed.data ()), numbers.data (),
                   0, nbits, 0, g2int (numbers.size ()));
    }

    representation = original.first (ccsds ? 25 : 21).toByteArray ();
    put32 (representation.data (), quint32 (representation.size ()));
    put32 (representation.data () + 5, quint32 (numbers.size ()));
    put16 (representation.data () + 9, ccsds ? CCSDS : SIMPLE);
    representation [19] = char (nbits);

    const bool complete = numbers.size () == window.values.size ();
    bitmap = QByteArray (6 + (complete ? 0 : (window.valid.size () + 7) / 8), char (0));
    put32 (bitmap.data (), quint32 (bitmap.size ()));
    bitmap [4] = 6;
    bitmap [5] = char (complete ? 255 : 0);
    if (! complete)
        for (size_t k = 0; k < window.valid.size (); k++)
            if (window.valid[k])
                bitmap.data () [6 + k/8] |= char (0x80 >> (k % 8));

    data = QByteArray (5, char (0));
    put32 (data.data (), quint32 (5 + packed.size ()));
    data [4] = 7;
    data += packed;
    return true;
}
