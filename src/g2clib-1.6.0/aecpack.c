#include <stdlib.h>
#include <string.h>
#include <libaec.h>
#include "grib2.h"

//---------------------------------------------------------------------------
// Pack integers with the CCSDS recommended lossless compression algorithm
// (GRIB2 Data Representation Template 5.42): the reverse of aecunpack().
//
//   ifld     - the ndpts scaled values, of idrstmpl[3] bits at most
//   idrstmpl - as in aecunpack(); the entries used are the number of bits and
//              the three CCSDS parameters
//   cpack    - receives the packed values, cpacklen bytes at most
//
// Returns the number of bytes written, or -1 in case of error.
//---------------------------------------------------------------------------
g2int aecpack(const g2int *ifld, g2int ndpts, const g2int *idrstmpl,
              unsigned char *cpack, g2int cpacklen)
{
    struct aec_stream strm;
    const g2int nbits = idrstmpl[3];
    g2int nbytes = (nbits + 7) / 8;
    unsigned char *ctemp;
    int ret;

    if (nbits < 1 || nbits > 32 || ndpts < 1)
        return -1;
    if (nbytes == 3)
        nbytes = 4;
    ctemp = (unsigned char *)calloc(ndpts, nbytes);
    if (ctemp == 0)
        return -1;
    sbits(ctemp, ifld, 0, nbytes * 8, 0, ndpts);

    memset(&strm, 0, sizeof(strm));
    strm.bits_per_sample = nbits;
    strm.block_size      = idrstmpl[6];
    strm.rsi             = idrstmpl[7];
    // The layout of the samples in ctemp, whatever it was for who wrote the
    // original file; the packed values do not depend on it.
    strm.flags           = (idrstmpl[5] & ~AEC_DATA_3BYTE) | AEC_DATA_MSB;
    strm.next_in         = ctemp;
    strm.avail_in        = (size_t)(ndpts * nbytes);
    strm.next_out        = cpack;
    strm.avail_out       = (size_t)cpacklen;

    ret = aec_buffer_encode(&strm);
    free(ctemp);
    return ret == AEC_OK ? (g2int)strm.total_out : -1;
}
