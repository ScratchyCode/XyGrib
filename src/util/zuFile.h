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

#ifndef ZU_FILE_H
#define ZU_FILE_H

// zuFile : uniform interface for READING uncompressed, gziped and bziped files, or some
// bytes already in memory (with fseek ftell not so bugged as in ... library)
#include <stdint.h>
#include <stdio.h>

#include <QString>

#define ZU_COMPRESS_AUTO  -1
#define ZU_COMPRESS_NONE   0
#define ZU_COMPRESS_GZIP   1
#define ZU_COMPRESS_BZIP   2
#define ZU_MEMORY          3

struct ZUFILE
{
    int     type = ZU_COMPRESS_NONE;
    int     ok = 1;
    QString fname;
    int64_t pos = 0;            // (a long has only 32 bits on Windows)

    void *zfile = nullptr;      // exact file type depends of compress type
    FILE *faux = nullptr;       // auxiliary file for bzip

    const unsigned char *bytes = nullptr;       // ZU_MEMORY: they belong to who opens it
    int64_t size = 0;
};

// The names with any letter work on Windows too.
FILE   * zu_fopen (const QString &fname, const char *mode);

ZUFILE * zu_open (const QString &fname, const char *mode="rb", int type=ZU_COMPRESS_AUTO);
ZUFILE * zu_openMemory (const unsigned char *bytes, int64_t size);
int    zu_close (ZUFILE *f);

int    zu_can_read_file (const QString &fname);

int    zu_read (ZUFILE *f, void *buf, int64_t len);     // number of bytes, 0: end or error

int64_t zu_tell (ZUFILE *f);

int    zu_seek (ZUFILE *f, int64_t offset, int whence);        // TODO: whence=SEEK_END

void   zu_rewind (ZUFILE *f);

int64_t zu_filesize (ZUFILE *f);

bool zu_isBZIP (const QString &fname);
bool zu_isGZIP (const QString &fname);

char * zu_fgets (char *s, int size, ZUFILE *file);

#endif
