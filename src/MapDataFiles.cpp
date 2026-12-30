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

#include "MapDataFiles.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <bzlib.h>

//-------------------------------------------------------------------------------
const std::vector<MapDataFile>& mapDataFiles ()
{
    static const std::vector<MapDataFile> files = {
        { "gshhs_1.rim", 16785739, 20775224,
          "c8a0ca76f4a4aefc9c2d34bdab2a924856677b08d32388b94907d14b20889245", 0 },
        { "rangs_1.cat", 185530, 259200,
          "2a2cc0686ec9d3e5c8beaa522f16ea5364868376c0013ac60d3b94ba0c1edc7f", 0 },
        { "rangs_1.cel", 1927258, 5945492,
          "4cb139fbadf5f4405ceb6be993e993df0a478461cd5059a6f73871cf68f777b1", 0 },
        { "wdb_borders_h.b", 916791, 1030056,
          "58355458924e0fd100cd79b237e3573ae47e6f10eced53c1826457bf40aed952", 0 },
        { "wdb_rivers_h.b", 4651814, 5775128,
          "cdf877add1216068705170e485a6a336332b447fb767b4e30e2de7a2c05da46d", 0 },
        { "gshhs_0.rim", 73026349, 89496428,
          "dc8b84d2dbf233a245da820ef6f5e92f523aba87bc8626c4124239ff251122e2", 1 },
        { "rangs_0.cat", 185561, 259200,
          "c4a1457240d84bf967316d84a9229d8d2f240da8375b7b05d0c9bfa45e67bb74", 1 },
        { "rangs_0.cel", 2226285, 6518664,
          "4d3da297f845a058f0e624b9cab52dee19c966e51759435dace39ecda294b573", 1 },
        { "wdb_borders_f.b", 5022927, 6035296,
          "0f6f5f63ea6c7e31ee3ac69f91bfa08884c7a06db42bec54ab403347df1af223", 1 },
        { "wdb_rivers_f.b", 16288470, 21753168,
          "631ce1354644171992352d372f491e3b50de27e4a732084338fc5ec98d970444", 1 },
    };
    return files;
}

//-------------------------------------------------------------------------------
QByteArray bz2Decompress (const QByteArray& packed)
{
    // The stream struct must be zero-initialised, and next_in is char* by API.
    bz_stream stream = {};
    if (BZ2_bzDecompressInit (&stream, 0, 0) != BZ_OK)
        return QByteArray ();
    QByteArray out;
    out.reserve (qMax (packed.size () * 2, qsizetype (65536)));
    stream.next_in  = const_cast<char *> (packed.constData ());
    stream.avail_in = static_cast<unsigned int> (packed.size ());
    int ret = BZ_OK;
    while (ret == BZ_OK) {
        char chunk[65536];
        stream.next_out  = chunk;
        stream.avail_out = sizeof (chunk);
        ret = BZ2_bzDecompress (&stream);
        out.append (chunk, sizeof (chunk) - stream.avail_out);
        if (ret == BZ_OK && stream.avail_in == 0 && stream.avail_out > 0)
            break;          // wants more input and there is none: truncated
    }
    BZ2_bzDecompressEnd (&stream);
    return ret == BZ_STREAM_END ? out : QByteArray ();
}

//-------------------------------------------------------------------------------
QByteArray unpackMapDataFile (const MapDataFile& file,
                              const QByteArray& packed, QString *error)
{
    const QByteArray digest =
            QCryptographicHash::hash (packed, QCryptographicHash::Sha256).toHex ();
    if (digest != file.sha256) {
        *error = QCoreApplication::translate ("DialogDownloadMaps",
                    "%1 is damaged or is not the expected file").arg (file.name);
        return QByteArray ();
    }
    const QByteArray plain = bz2Decompress (packed);
    if (plain.size () != file.size) {
        *error = QCoreApplication::translate ("DialogDownloadMaps",
                    "could not unpack %1").arg (file.name);
        return QByteArray ();
    }
    return plain;
}

//-------------------------------------------------------------------------------
bool installMapDataFile (const QString& path, const QByteArray& contents,
                         QString *error)
{
    QDir ().mkpath (QFileInfo (path).path ());
    QSaveFile out (path);
    if (out.open (QIODevice::WriteOnly)
        && out.write (contents) == contents.size ()
        && out.commit ())
        return true;
    *error = QCoreApplication::translate ("DialogDownloadMaps",
                    "cannot write %1 (%2)").arg (path, out.errorString ());
    return false;
}
