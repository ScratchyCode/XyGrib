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

// (before any other header: positions of 64 bits on every Unix)
#ifndef _FILE_OFFSET_BITS
#define _FILE_OFFSET_BITS 64
#endif

#include "zuFile.h"

#include <algorithm>
#include <climits>
#include <vector>
#include <string.h>

#include <QFile>
#include <zlib.h>
#undef LP
#include <bzlib.h>

#define ZU_BUFREADSIZE   256000

//----------------------------------------------------
// GRIB files can be longer than the 2 GB of a long of 32 bits.
//----------------------------------------------------
static int seekInFile (FILE *f, int64_t offset, int whence)
{
#ifdef _WIN32
    return _fseeki64 (f, offset, whence);
#else
    return fseeko (f, (off_t) offset, whence);
#endif
}
static int64_t positionInFile (FILE *f)
{
#ifdef _WIN32
    return _ftelli64 (f);
#else
    return ftello (f);
#endif
}

//----------------------------------------------------
// The names of 8 bits of Windows have only the letters of one language.
//----------------------------------------------------
FILE * zu_fopen (const QString &fname, const char *mode)
{
    if (fname.isEmpty ())
        return nullptr;
#ifdef _WIN32
    return _wfopen (fname.toStdWString ().c_str (), QString (mode).toStdWString ().c_str ());
#else
    return fopen (QFile::encodeName (fname).constData (), mode);
#endif
}
static gzFile openGzip (const QString &fname, const char *mode)
{
#ifdef _WIN32
    const gzFile f = gzopen_w (fname.toStdWString ().c_str (), mode);
#else
    const gzFile f = gzopen (QFile::encodeName (fname).constData (), mode);
#endif
    if (f != nullptr)
        gzbuffer (f, ZU_BUFREADSIZE);
    return f;
}

//----------------------------------------------------
int    zu_can_read_file (const QString &fname)
{
    ZUFILE *f = zu_open (fname);
    if (f == nullptr) {
        return 0;
    }
    zu_close(f);
    return 1;
}

//----------------------------------------------------
// bzip2: a file can have several streams, one after the other (pbzip2)
//----------------------------------------------------
static bool openBzipStream (ZUFILE *f, void *begin, int length)
{
    int bzerror = BZ_OK;
    f->zfile = BZ2_bzReadOpen (&bzerror, f->faux, 0, 0, begin, length);
    if (bzerror != BZ_OK) {
        BZ2_bzReadClose (&bzerror, (BZFILE*)(f->zfile));
        f->zfile = nullptr;
        f->ok = 0;
    }
    return f->zfile != nullptr;
}
static void closeBzipStream (ZUFILE *f)
{
    int bzerror = BZ_OK;
    if (f->zfile != nullptr)
        BZ2_bzReadClose (&bzerror, (BZFILE*)(f->zfile));
    f->zfile = nullptr;
}
static bool nextBzipStream (ZUFILE *f)
{
    int bzerror = BZ_OK, length = 0;
    void *unused = nullptr;
    char begin [BZ_MAX_UNUSED];
    BZ2_bzReadGetUnused (&bzerror, (BZFILE*)(f->zfile), &unused, &length);
    if (bzerror != BZ_OK)
        length = 0;
    if (length > 0)
        memcpy (begin, unused, length);
    closeBzipStream (f);
    if (length == 0) {
        const int c = fgetc (f->faux);
        if (c == EOF)
            return false;
        ungetc (c, f->faux);
    }
    return openBzipStream (f, begin, length);
}
static int readBzip (ZUFILE *f, char *buf, int len)
{
    int total = 0;
    while (f->zfile != nullptr && total < len) {
        int bzerror = BZ_OK;
        const int nb = BZ2_bzRead (&bzerror, (BZFILE*)(f->zfile), buf+total, len-total);
        if (bzerror != BZ_OK && bzerror != BZ_STREAM_END) {
            closeBzipStream (f);        // damaged from here on
            f->ok = 0;
            break;
        }
        total += nb;
        if (bzerror == BZ_STREAM_END)
            nextBzipStream (f);
    }
    return total;
}

//----------------------------------------------------
ZUFILE * zu_open (const QString &fname, const char *mode, int type)
{
    ZUFILE *f = new ZUFILE;
    f->fname = fname;
    f->type  = type;

    if (type == ZU_COMPRESS_AUTO)
    {
        if (zu_isBZIP (fname))
            f->type = ZU_COMPRESS_BZIP;
        else if (zu_isGZIP (fname))
            f->type = ZU_COMPRESS_GZIP;
        else
            f->type = ZU_COMPRESS_NONE;
    }
    
    switch(f->type) {
        case ZU_COMPRESS_NONE :
            f->zfile = (void *) zu_fopen (fname, mode);
            break;
        case ZU_COMPRESS_GZIP :
            f->zfile = (void *) openGzip (fname, mode);
            break;
        case ZU_COMPRESS_BZIP :
            f->faux = zu_fopen (fname, mode);
            if (f->faux && ! openBzipStream (f, nullptr, 0))
                fclose (f->faux);
            break;
    }

    if (f->zfile == nullptr) {
        delete f;
        f = nullptr;
    }

    return f;
}
//----------------------------------------------------
ZUFILE * zu_openMemory (const unsigned char *bytes, int64_t size)
{
    ZUFILE *f = new ZUFILE;
    f->type  = ZU_MEMORY;
    f->bytes = bytes;
    f->size  = size;
    return f;
}

//-----------------------------------------------------------------
static int firstBytes (const QString &fname, unsigned char (&buf) [8])
{
    FILE *f = zu_fopen (fname, "rb");
    if (!f)
        return 0;
    const int nb = fread (buf, 1, 8, f);
    fclose (f);
    return nb;
}
//-----------------------------------------------------------------
bool zu_isGZIP (const QString &fname)
{
    unsigned char buf [8];
    return firstBytes (fname, buf) == 8 && buf[0]==0x1f && buf[1]==0x8b;
}
//-----------------------------------------------------------------
bool zu_isBZIP (const QString &fname)
{
    unsigned char buf [8];
    if (firstBytes (fname, buf) != 8)
        return false;
    //BZh91AY
    return buf[0]=='B' && buf[1]=='Z' 
            &&  (buf[2]=='h'||  buf[2]=='1')
            &&  (buf[3]>='0'&&  buf[3]<='9')
            &&  buf[4]=='1' &&  buf[5]=='A' &&  buf[6]=='Y';
}
//----------------------------------------------------
int  zu_read (ZUFILE *f, void *buf, int64_t len)
{
    int nb = 0;
    len = std::min<int64_t> (len, INT_MAX);
    if (len <= 0)
        return 0;
    switch(f->type) {
        case ZU_COMPRESS_NONE :
            nb = fread(buf, 1, len, (FILE*)(f->zfile));
            break;
        case ZU_COMPRESS_GZIP :
            nb = std::max (0, gzread((gzFile)(f->zfile), buf, len));
            break;
        case ZU_COMPRESS_BZIP :
            nb = readBzip (f, (char *) buf, len);
            break;
        case ZU_MEMORY :
            nb = std::max<int64_t> (0, std::min (len, f->size - f->pos));
            memcpy (buf, f->bytes + f->pos, nb);
            break;
    }
    f->pos += nb;
    return nb;
}

//----------------------------------------------------
int zu_close (ZUFILE *f)
{
    if (f == nullptr)
        return 0;
    switch(f->type) {
        case ZU_COMPRESS_NONE :
            fclose((FILE*)(f->zfile));
            break;
        case ZU_COMPRESS_GZIP :
            gzclose((gzFile)(f->zfile));
            break;
        case ZU_COMPRESS_BZIP :
            closeBzipStream (f);
            fclose(f->faux);
            break;
    }
    delete f;
    return 0;
}

//----------------------------------------------------
int64_t zu_tell(ZUFILE *f)
{
    return f->pos;
}

//----------------------------------------------------
int64_t zu_filesize(ZUFILE *f)
{
    if (f->type == ZU_MEMORY)
        return f->size;
    int64_t res = 0;
    if (FILE *ftmp = zu_fopen (f->fname, "rb"))
    {
        seekInFile (ftmp, 0, SEEK_END);
        res = positionInFile (ftmp);        
        fclose(ftmp);
    }
    return res;
}

//-----------------------------------------------------------------
static int bzSeekForward (ZUFILE *f, int64_t nbytes)
{
    std::vector<char> buf (ZU_BUFREADSIZE);
    while (nbytes > 0) {
        const int nb = zu_read (f, buf.data (), std::min<int64_t> (nbytes, ZU_BUFREADSIZE));
        if (nb == 0)
            return -1;
        nbytes -= nb;
    }
    return 0;
}
//----------------------------------------------------
int zu_seek(ZUFILE *f, int64_t offset, int whence)
{
    int res = 0;
    if (whence == SEEK_END) {
        return -1;              // TODO
    }
    if (whence == SEEK_CUR && f->type != ZU_COMPRESS_NONE) {
        offset += f->pos;       // (SEEK_CUR has a bug in ZLIB)
    }
    
    switch(f->type) {         //SEEK_SET, SEEK_CUR
        case ZU_COMPRESS_NONE :
            res = seekInFile ((FILE*)(f->zfile), offset, whence);
            f->pos = positionInFile ((FILE*)(f->zfile));
            break;
        case ZU_COMPRESS_GZIP :
            res = gzseek ((gzFile)(f->zfile), offset, SEEK_SET) >= 0 ? 0 : -1;
            f->pos = gztell ((gzFile)(f->zfile));
            break;
        case ZU_COMPRESS_BZIP :
            if (offset < f->pos) {      // BAD : reopen file
                closeBzipStream (f);
                rewind(f->faux);
                f->pos = 0;
                f->ok = 1;
                if (! openBzipStream (f, nullptr, 0))
                    return -1;
            }
            res = bzSeekForward (f, offset - f->pos);
            break;
        case ZU_MEMORY :
            if (offset < 0 || offset > f->size)
                return -1;
            f->pos = offset;
            break;
    }
    return res;
}

//-----------------------------------------------------------------
void   zu_rewind(ZUFILE *f)
{
    zu_seek(f, 0, SEEK_SET);
}

//-----------------------------------------------------------------
char * zu_fgets(char *s, int size, ZUFILE *file)
{
    char *p = s;
    char buf = 0;
    int  nb = 0;
    while (buf!='\n' && nb<size-1 && zu_read(file, (void*)(&buf), 1)==1)
    {
        nb ++;
        *p = buf;
        p ++;
    }
    *p = '\0';
    if (nb == 0)
        return nullptr;
    else
        return s;
}







