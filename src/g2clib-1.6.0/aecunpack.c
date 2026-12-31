#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libaec.h>
#include "grib2.h"

//---------------------------------------------------------------------------
// Unpack a data field packed with the CCSDS recommended lossless compression
// algorithm (GRIB2 Data Representation Template 5.42).
//
// The layout of idrstmpl is:
//   [0] reference value  (IEEE 32-bit float)
//   [1] binary scale factor
//   [2] decimal scale factor
//   [3] number of bits per value
//   [4] original field type
//   [5] CCSDS compression options mask (libaec flags)
//   [6] CCSDS block size
//   [7] CCSDS reference sample interval
//---------------------------------------------------------------------------
g2int aecunpack(unsigned char *cpack, g2int len, g2int *idrstmpl,
                g2int ndpts, g2float *fld)
{
    struct aec_stream strm;
    enum { STEP = 1024 };
    g2int ifld[STEP];
    g2int j, n, first, nbits, nbytes, ctemplen;
    int ret;
    g2float ref, bscale, dscale;
    unsigned char *ctemp = 0;

    rdieee(idrstmpl, &ref, 1);
    bscale = int_power(2.0, idrstmpl[1]);
    dscale = int_power(10.0, -idrstmpl[2]);
    nbits  = idrstmpl[3];

    // A constant field carries the reference value at each grid point.
    if (nbits == 0) {
        for (j = 0; j < ndpts; j++)
            fld[j] = ref * dscale;
        return 0;
    }

    // (libaec writes out of its buffers with an interval of 0 blocks)
    if (nbits > 32 || idrstmpl[7] < 1 || idrstmpl[7] > 4096
            || idrstmpl[6] < 8 || idrstmpl[6] > 64)
        return 1;

    // The AEC stream is decoded into byte-aligned samples, big-endian, of 1, 2
    // or 4 bytes. The flags of the file can ask for another layout (ecCodes
    // sets AEC_DATA_3BYTE, which matters from 17 to 24 bits): that only told
    // the encoder where to read, the packed values are the same.
    nbytes = (nbits + 7) / 8;
    if (nbytes == 3)
        nbytes = 4;
    ctemplen = nbytes * ndpts;
    ctemp = (unsigned char *)malloc(ctemplen ? ctemplen : 1);
    if (ctemp == 0) {
        fprintf(stderr, "aecunpack: memory allocation error.\n");
        return 1;
    }

    memset(&strm, 0, sizeof(strm));
    strm.bits_per_sample = nbits;
    strm.block_size      = idrstmpl[6];
    strm.rsi             = idrstmpl[7];
    strm.flags           = (idrstmpl[5] & ~AEC_DATA_3BYTE) | AEC_DATA_MSB;
    strm.next_in         = cpack;
    strm.avail_in        = (size_t)len;
    strm.next_out        = ctemp;
    strm.avail_out       = (size_t)ctemplen;

    ret = aec_buffer_decode(&strm);
    if (ret == AEC_OK && strm.total_out < (size_t)ctemplen)
        ret = AEC_DATA_ERROR;       // fewer values than expected
    if (ret != AEC_OK) {
        fprintf(stderr, "aecunpack: libaec decoder error %d.\n", ret);
        free(ctemp);
        return 1;
    }

    // gbits works on bit offsets; the decoded buffer is byte-aligned.
    // (A few values at a time: they take twice the memory of the field.)
    for (first = 0; first < ndpts; first += STEP) {
        n = ndpts - first < STEP ? ndpts - first : STEP;
        gbits(ctemp, ifld, first * nbytes * 8, nbytes * 8, 0, n);
        for (j = 0; j < n; j++)
            fld[first + j] = (((g2float)ifld[j] * bscale) + ref) * dscale;
    }

    free(ctemp);
    return 0;
}
