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

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>
#include <vector>

#include "GribReader.h"
#include "ForecastFields.h"
#include "Util.h"
#include "DataQString.h"
#include "RouteWeather.h"
#include "Therm.h"

//-------------------------------------------------------------------------------
GribReader::GribReader()
{
    ok = false;
    hasAltitude = false;
    ambiguousHeader = false;
    dewpointDataStatus = NO_DATA_IN_FILE;
    xmin =  1e300;
    xmax = -1e300;
    ymin =  1e300;
    ymax = -1e300;
}
//-------------------------------------------------------------------------------
void GribReader::openFile (const QString &fname, int nbrecs)
{
    continueDownload = true;
    setAllDataCenterModel.clear();
    setAllDates.clear ();
    setAllDataCode.clear ();
    
    if (!fname.isEmpty()) {
        openFilePriv (fname, nbrecs);
        createListDates ();
        ok = getNumberOfDates() > 0;
        if (ok) {
            computeAccumulationRecords ();
            computeSumRecords ();
            analyseRecords ();
            computeMissingData ();   // RH DewPoint ThetaE
            if (! continueDownload)
                ok = false;
        }
    }
    else {
        clean_all_vectors();
    }
}
//-------------------------------------------------------------------------------
GribReader::~GribReader()
{
// 	DBGS("Destroy GribReader");
    clean_all_vectors();
}
//-------------------------------------------------------------------------------
void GribReader::clean_all_vectors ()
{
    for (auto const &it : mapGribRecords) {
        std::vector<std::shared_ptr<GribRecord>> *ls = it.second;
        // clean_vector( *ls );
        delete ls;
    }
    mapGribRecords.clear();
}
//-------------------------------------------------------------------------------
void GribReader::clean_vector (std::vector<GribRecord *> &ls)
{
    for (auto & l : ls) {
        delete l;
        l = NULL;
    }
    ls.clear();
}
//---------------------------------------------------------------------------------
bool GribReader::storeRecordInMap (GribRecord *rec)
{
    if (rec==nullptr || !rec->isOk())
        return false;
    auto it = mapGribRecords.find(rec->getKey());
    if (it == mapGribRecords.end())
    {
        mapGribRecords[rec->getKey()] = new std::vector<std::shared_ptr<GribRecord>>;
        assert(mapGribRecords[rec->getKey()]);
    }

    mapGribRecords [rec->getKey()]->push_back (std::shared_ptr<GribRecord>(rec));

    if (xmin > rec->getXmin()) xmin = rec->getXmin();
    if (xmax < rec->getXmax()) xmax = rec->getXmax();
    if (ymin > rec->getYmin()) ymin = rec->getYmin();
    if (ymax < rec->getYmax()) ymax = rec->getYmax();

    if (rec->isOrientationAmbiguous()) {
        ambiguousHeader = true;
    }

    // Update list of records types
    setAllDataCode.insert (rec->getDataCode());
    setAllDataCenterModel.insert (rec->getDataCenterModel());

    if (rec->getLevelType()==LV_ISOBARIC && GEOPOTidx (rec->getLevelValue()) >= 0) {
        hasAltitude = true;
    }
    return true;
}

//---------------------------------------------------------------------------------
// Pressure levels with wind and heights, and those of the vertical profiles.
//---------------------------------------------------------------------------------
static bool isMainLevel (int hpa)
{
    return hpa == 100 || hpa == 150 || hpa == 800 || GEOPOTidx (hpa) >= 0;
}
static bool isSoundingLevel (int hpa)
{
    switch (hpa) {
        case 975 : case 950 : case 900 : case 875 : case 825 :
        case 775 : case 750 : case 725 : case 650 : case 550 :
            return true;
    }
    return isMainLevel (hpa);
}
//---------------------------------------------------------------------------------
static bool isIconField (const GribRecord *rec)
{
    if (rec->getIdCenter() != 78 && rec->getIdCenter() != 80)
        return false;
    switch (rec->getDataType()) {
        case GRB_SNOW_CONV :
        case GRB_SNOW_GRID :
        case GRB_SHEAR_VX :
        case GRB_SHEAR_VY :
        case GRB_RADIATION_DIR :
        case GRB_RADIATION_DIF :
            return true;
    }
    return ForecastFields::indexOf (rec->getDataCode()) >= 0;
}
//---------------------------------------------------------------------------------
bool GribReader::checkAndStoreRecordInMap (GribRecord *rec)
{
    if (rec==nullptr || !rec->isOk())
        return false;
      if (! (//-----------------------------------------
                (rec->getDataType()==GRB_PRESSURE_MSL
                    && rec->getLevelType()==LV_MSL && rec->getLevelValue()==0)
            //-----------------------------------------
            || ( (rec->getDataType()==GRB_PRESSURE)
                    && rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
            //-----------------------------------------
            || ( (rec->getDataType()==GRB_TMIN || rec->getDataType()==GRB_TMAX)
                    && rec->getLevelType()==LV_ABOV_GND && rec->getLevelValue()==2)
            //-----------------------------------------
            || ( rec->getDataType()==GRB_DEWPOINT
                    && rec->getLevelType()==LV_ABOV_GND && rec->getLevelValue()==2)
            //-----------------------------------------
            || (rec->getDataType()==GRB_TEMP
                    && rec->getLevelType()==LV_ABOV_GND && rec->getLevelValue()==2)
            || (rec->getDataType()==GRB_TEMP
                    && rec->getLevelType()==LV_ABOV_GND && rec->getLevelValue()==0)
            || (rec->getDataType()==GRB_TEMP
                    && rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
            || (rec->getDataType()==GRB_TEMP
                    && rec->getLevelType()==LV_ISOBARIC
                    && isSoundingLevel (rec->getLevelValue()) )
            //-----------------------------------------
            // Fields of ForecastFields.h, and the parts some are made of
            //-----------------------------------------
            || isIconField (rec)
            //-----------------------------------------
            // Current
            //-----------------------------------------
            || ( (rec->getDataType()==GRB_CUR_VX || rec->getDataType()==GRB_CUR_VY
                  || rec->getDataType()==GRB_CUR_DIR || rec->getDataType()==GRB_CUR_SPEED)
                    /*&& rec->getLevelType()==LV_GND_SURF
                    && rec->getLevelValue()==0*/ )
            //-----------------------------------------
            // Wind
            //-----------------------------------------
            || ( (rec->getDataType()==GRB_WIND_VX || rec->getDataType()==GRB_WIND_VY
                || rec->getDataType()==GRB_WIND_DIR || rec->getDataType()==GRB_WIND_SPEED)
                    && rec->getLevelType()==LV_ABOV_GND
                    && (   rec->getLevelValue()==1
                        || rec->getLevelValue()==2
                        || rec->getLevelValue()==3
                        || rec->getLevelValue()==10 ) )
            || ( (rec->getDataType()==GRB_WIND_VX || rec->getDataType()==GRB_WIND_VY
                || rec->getDataType()==GRB_WIND_DIR || rec->getDataType()==GRB_WIND_SPEED)
                    && rec->getLevelType()==LV_MSL
                    && rec->getLevelValue()==0 )
            || ( (rec->getDataType()==GRB_WIND_VX || rec->getDataType()==GRB_WIND_VY
                || rec->getDataType()==GRB_WIND_DIR || rec->getDataType()==GRB_WIND_SPEED)
                    && rec->getLevelType()==LV_GND_SURF)
            || ( (rec->getDataType()==GRB_WIND_VX || rec->getDataType()==GRB_WIND_VY
                || rec->getDataType()==GRB_WIND_DIR || rec->getDataType()==GRB_WIND_SPEED)
                    && rec->getLevelType()==LV_ISOBARIC
                    && isMainLevel (rec->getLevelValue()) )
            //-----------------------------------------
            //-----------------------------------------
            || (rec->getDataType()==GRB_HUMID_SPEC
                    && rec->getLevelType()==LV_ISOBARIC
                    && isMainLevel (rec->getLevelValue()) )
            //-----------------------------------------
            || (rec->getDataType()==GRB_HUMID_SPEC
                    && rec->getLevelType()==LV_ABOV_GND
                    && (   rec->getLevelValue()==2 ) )
            //-----------------------------------------
            || (rec->getDataType()==GRB_GEOPOT_HGT
                    && rec->getLevelType()==LV_ISOTHERM0 && rec->getLevelValue()==0)
            || (rec->getDataType()==GRB_GEOPOT_HGT
                    && rec->getLevelType()==LV_ISOBARIC
                    && isMainLevel (rec->getLevelValue()) )
            //-----------------------------------------
            || (rec->getDataType()==GRB_PRECIP_TOT
                    && rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
            //-----------------------------------------
            || (rec->getDataType()==GRB_PRECIP_RATE
                    && rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
            //-----------------------------------------
            || (rec->getDataType()==GRB_SNOW_DEPTH
                    && rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
            //-----------------------------------------
            || (rec->getDataType()==GRB_SNOW_CATEG
                    && rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
            //-----------------------------------------
            || (rec->getDataType()==GRB_FRZRAIN_CATEG
                    && rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
            //-----------------------------------------
            || (rec->getDataType()==GRB_CLOUD_TOT
                    && rec->getLevelType()==LV_ATMOS_ALL && rec->getLevelValue()==0)
            //-----------------------------------------
            || (rec->getDataType()==GRB_CLOUD_TOT
                    && rec->getLevelType()==LV_CLOUD_LOW_LAYER && rec->getLevelValue()==0)
            || (rec->getDataType()==GRB_CLOUD_TOT
                    && rec->getLevelType()==LV_CLOUD_MID_LAYER && rec->getLevelValue()==0)
            || (rec->getDataType()==GRB_CLOUD_TOT
                    && rec->getLevelType()==LV_CLOUD_HIG_LAYER && rec->getLevelValue()==0)
            || (rec->getDataType()==GRB_PRESSURE
                    && rec->getLevelType()==LV_CLOUD_LOW_TOP && rec->getLevelValue()==0)
            || (rec->getDataType()==GRB_PRESSURE
                    && rec->getLevelType()==LV_CLOUD_MID_TOP && rec->getLevelValue()==0)
            || (rec->getDataType()==GRB_PRESSURE
                    && rec->getLevelType()==LV_CLOUD_HIG_TOP && rec->getLevelValue()==0)
            || (rec->getDataType()==GRB_PRESSURE
                    && rec->getLevelType()==LV_CLOUD_LOW_BOTTOM && rec->getLevelValue()==0)
            || (rec->getDataType()==GRB_PRESSURE
                    && rec->getLevelType()==LV_CLOUD_MID_BOTTOM && rec->getLevelValue()==0)
            || (rec->getDataType()==GRB_PRESSURE
                    && rec->getLevelType()==LV_CLOUD_HIG_BOTTOM && rec->getLevelValue()==0)
            //-----------------------------------------
            || (rec->getDataType()==GRB_HUMID_REL
                    && rec->getLevelType()==LV_ABOV_GND && rec->getLevelValue()==2)
            || (rec->getDataType()==GRB_HUMID_REL
                    && rec->getLevelType()==LV_ISOBARIC
                    && isSoundingLevel (rec->getLevelValue()) )
            //-----------------------------------------
            || (rec->getDataType()==GRB_TEMP_POT
                    && rec->getLevelType()==LV_SIGMA && rec->getLevelValue()==9950)
            //-----------------------------------------
            || (rec->getDataType()==GRB_CAPE
                            && rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
            || (rec->getDataType()==GRB_CIN
                    && rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
            || (rec->getDataType()==GRB_WIND_GUST
                && (( rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
                    || (rec->getLevelType()==LV_ABOV_GND && rec->getLevelValue()==10)
                ))
            || (rec->getDataType()==GRB_WIND_GUST_VX
                && (( rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
                    || (rec->getLevelType()==LV_ABOV_GND && rec->getLevelValue()==10)
                ))
            || (rec->getDataType()==GRB_WIND_GUST_VY
                && (( rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
                    || (rec->getLevelType()==LV_ABOV_GND && rec->getLevelValue()==10)
                ))
            //-----------------------------------------
            || (rec->getDataType()==GRB_WTMP
                            && rec->getLevelType()==LV_GND_SURF && rec->getLevelValue()==0)
            || (rec->getDataType()==GRB_COMP_REFL
                    && rec->getLevelType()==LV_ATMOS_ALL)
            //-----------------------------------------
            || (rec->getLevelType()==LV_GND_SURF
                && (   rec->getDataType()==GRB_WAV_SIG_HT
                    || rec->getDataType()==GRB_WAV_DIR
                    || rec->getDataType()==GRB_WAV_PER
                    || rec->getDataType()==GRB_WAV_WND_DIR
                    || rec->getDataType()==GRB_WAV_WND_HT
                    || rec->getDataType()==GRB_WAV_WND_PER
                    || rec->getDataType()==GRB_WAV_SWL_DIR
                    || rec->getDataType()==GRB_WAV_SWL_HT
                    || rec->getDataType()==GRB_WAV_SWL_PER
                    || rec->getDataType()==GRB_WAV_PRIM_DIR
                    || rec->getDataType()==GRB_WAV_PRIM_PER
                    || rec->getDataType()==GRB_WAV_SCDY_DIR
                    || rec->getDataType()==GRB_WAV_SCDY_PER
                    || rec->getDataType()==GRB_WAV_WHITCAP_PROB
                    || rec->getDataType()==GRB_WAV_MAX_PER
                    || rec->getDataType()==GRB_WAV_MAX_DIR
                    || rec->getDataType()==GRB_WAV_MAX_HT
                ))
            )
        )
    {
        return false;
    }
    storeRecordInMap (rec);
    return true;
}

//---------------------------------------------------------------------------------
int GribReader::seekgb_zu (
    ZUFILE *lugb, g2int iseek, g2int mseek,g2int *lskip,g2int *lgrib)
{
    g2int ipos,nread,lim;
    uint32_t end;
    unsigned char *cbuf = (unsigned char *) malloc (mseek);
    unsigned char version = 0;
    *lgrib = 0;
    nread=mseek;
    ipos=iseek;
    while (*lgrib==0 && nread==mseek) {
        zu_seek (lugb, ipos, SEEK_SET);
        nread = zu_read (lugb, cbuf, mseek);
        lim = nread-16;     // the bytes read below, up to the length
        //Util::dumpchars(cbuf,0,16);
        for (g2int k=0; k<lim; k++) {
            // search GRIB...2
            if (cbuf[k]=='G' && cbuf[k+1]=='R' && cbuf[k+2]=='I' && cbuf[k+3]=='B'
                && (cbuf[k+7] == 1 || cbuf[k+7] == 2)    // requested version
            ) {
                g2int k4, lengrib;

                version = cbuf[k+7];
                //  LOOK FOR '7777' AT END OF GRIB MESSAGE
                if (version == 1) {
                    lengrib = (g2int)(cbuf[k+4]<<16)+(cbuf[k+5]<<8)+cbuf[k+6];
                }
                else {
                    lengrib = (g2int)(cbuf[k+12]<<24)+(cbuf[k+13]<<16)+(cbuf[k+14]<<8)+(cbuf[k+15]);
                }
                zu_seek (lugb, ipos+k+lengrib-4, SEEK_SET);
                k4 = zu_read (lugb, &end, 4);
                if (k4 == 4 && end == 926365495) {      // "7777" found
                    //DBG("FOUND GRIB2 FIELD lengrib=%ld", lengrib);
                    *lskip=ipos+k;
                    *lgrib=lengrib;
                    break;
                }
            }
        }
        ipos=ipos+lim;
    }
    free(cbuf);
    return version;
}

//---------------------------------------------------------------------------------
bool GribReader::readGribRecord(int id)
{
    //--------------------------------------------------------
    // Lecture de l'ensemble des GribRecord du fichier
    // et stockage dans les listes appropriées.
    //--------------------------------------------------------
    GribRecord *rec;
    bool eof;

    rec = new GribRecord(file, id);

    if (!rec->isOk()) {
        delete rec;
        return true;
    }

    eof = rec->isEof();

    if (rec->isDataKnown())
    {
//            DBG("%d %d %d %d", rec->getDataType(),rec->getLevelType(), rec->getLevelValue(), rec->getRecordCurrentDate());
        if (checkAndStoreRecordInMap (rec)) {
            rec = nullptr; // release ownership
            ok = true;   // at least 1 record ok
        }
        else {
            fprintf(stderr,
                "GribReader: id=%d unknown data: key=0x%lx  idCenter==%d && idModel==%d && idGrid==%d dataType==%d\n",
                rec->getId(),
                rec->getKey(),
                rec->getIdCenter(), rec->getIdModel(), rec->getIdGrid(),
                rec->getDataType()
            );
        }
    }
    delete rec;
    return eof;
}
//---------------------------------------------------------------------------------
// DWD ICON native grid helpers.
//
// ICON ships on an unstructured icosahedral grid described by two extra
// fields (parameter category 191, numbers 1 and 2). Values are resampled onto
// a regular lat/lon grid and presented to the rest of the reader as a
// synthetic GRIB2 template 0 field. The grid id is forced to 255 so the
// existing DWD branch in GribRecord recognises the centre/model pair.
//---------------------------------------------------------------------------------
static bool iconCoordKind (const gribfield *gfld, int& kind)
{
    kind = 0;
    if (! gfld || gfld->igdtnum != 101 || ! gfld->ipdtmpl || gfld->ipdtlen < 2)
        return false;
    const g2int cat = gfld->ipdtmpl[0];
    const g2int num = gfld->ipdtmpl[1];
    if (cat == 191 && (num == 1 || num == 2)) {
        kind = (num == 1) ? 1 : 2;   // 1 = latitude, 2 = longitude
        return true;
    }
    return false;
}

static bool iconFieldToGrid (const gribfield *gfld, const IconGrid& grid,
                             std::vector<g2float>& out)
{
    const g2int *valid = (gfld->ibmap != 255) ? gfld->bmap : nullptr;
    grid.resample (gfld->fld, valid, (int)gfld->ngrdpts, out);
    return ! out.empty ();
}

static gribfield * makeSyntheticIconField (const gribfield *src,
                                           const IconGrid& grid,
                                           std::vector<g2float>& resampled)
{
    if (resampled.empty ())
        return nullptr;

    gribfield *g = (gribfield *)calloc (1, sizeof (gribfield));
    if (! g)
        return nullptr;

    g->version    = src->version;
    g->discipline = src->discipline;
    g->ifldnum    = src->ifldnum;
    g->griddef    = 0;
    g->ngrdpts    = grid.Ni () * grid.Nj ();
    g->numoct_opt = 0;
    g->interp_opt = 0;
    g->num_opt    = 0;

    g->igdtnum = 0;
    g->igdtlen = 19;
    g->igdtmpl = (g2int *)calloc (19, sizeof (g2int));
    if (! g->igdtmpl) {
        free (g);
        return nullptr;
    }
    g2int *t = g->igdtmpl;
    t[0]  = 6;                       // spherical earth
    t[1]  = 0;
    t[2]  = 255;                     // DWD marker used by GribRecord
    t[3]  = 0;
    t[4]  = 0;
    t[5]  = 0;
    t[6]  = 0;
    t[7]  = grid.Ni ();
    t[8]  = grid.Nj ();
    t[9]  = 0;                       // basic angle
    t[10] = 0;                       // subdivisions -> 1e-6 degrees
    t[11] = (g2int)llround (grid.yMin () * 1e6);
    t[12] = (g2int)llround (grid.xMin () * 1e6);
    t[13] = 0x30;                    // i/j increments given
    t[14] = (g2int)llround (grid.yMax () * 1e6);
    t[15] = (g2int)llround (grid.xMax () * 1e6);
    t[16] = (g2int)llround (grid.Di () * 1e6);
    t[17] = (g2int)llround (grid.Dj () * 1e6);
    t[18] = 64;                      // south->north, west->east

    g->ipdtnum = src->ipdtnum;
    g->ipdtlen = src->ipdtlen;
    if (src->ipdtlen > 0 && src->ipdtmpl) {
        g->ipdtmpl = (g2int *)calloc (src->ipdtlen, sizeof (g2int));
        if (! g->ipdtmpl) {
            g2_free (g);
            return nullptr;
        }
        memcpy (g->ipdtmpl, src->ipdtmpl, src->ipdtlen * sizeof (g2int));
    }

    g->ndpts   = g->ngrdpts;
    g->idrtnum = 0;
    g->idrtlen = 0;
    g->unpacked = 1;
    g->expanded = 1;
    g->ibmap    = 255;               // GRIB_NOTDEF already marks missing cells
    g->fld = (g2float *)calloc (g->ngrdpts ? g->ngrdpts : 1, sizeof (g2float));
    if (! g->fld) {
        g2_free (g);
        return nullptr;
    }
    for (g2int i = 0; i < g->ngrdpts; i++)
        g->fld[i] = resampled[(size_t)i];

    return g;
}

//---------------------------------------------------------------------------------
// Keeps one point out of several, in both directions, of a regular lat/lon
// field with more than maxCells of them (0: no limit).
//---------------------------------------------------------------------------------
static void thinRegularField (gribfield *gfld, double maxCells)
{
    if (maxCells <= 0 || gfld->igdtnum != 0 || gfld->igdtlen < 19 || ! gfld->fld)
        return;
    g2int *t = gfld->igdtmpl;
    const g2int ni = t[7], nj = t[8];
    const g2int size = gfld->expanded ? gfld->ngrdpts : gfld->ndpts;
    const bool hasBitmap = gfld->ibmap == 0 || gfld->ibmap == 254;
    if (ni < 2 || nj < 2 || size != ni*nj || double (size) <= maxCells
            || (hasBitmap && ! gfld->bmap)
            || (t[18] & 0x10) != 0)         // every other row is reversed
        return;

    // Unit of the angles, see Grib2Record.
    const bool otherUnit = t[9] != 0 && t[10] != 0;
    const g2int turn = otherUnit ? 360*t[10]/t[9] : 360000000;
    const bool westwards = (t[18] & 0x80) != 0;
    g2int lonSpan = t[15] - t[12];
    if (! westwards && lonSpan < 0)  lonSpan += turn;
    if (westwards && lonSpan > 0)    lonSpan -= turn;
    const double fullSpan = std::fabs ((double) lonSpan) * ni/(ni-1);
    const bool global = std::fabs (fullSpan - turn) < 0.5*turn/ni;

    g2int step = (g2int) std::ceil (std::sqrt (size / maxCells));
    // The columns around the world have to stay evenly spaced.
    while (global && step < ni/2 && ni % step != 0)
        step ++;
    step = std::min (step, std::min (ni, nj) - 1);
    if (step < 2)
        return;

    const bool byRows = (t[18] & 0x20) == 0;
    const g2int length = byRows ? ni : nj;
    g2int out = 0;
    for (g2int start = 0; start < size; start += step*length) {
        for (g2int k = 0; k < length; k += step, out++) {
            gfld->fld[out] = gfld->fld[start + k];
            if (hasBitmap)
                gfld->bmap[out] = gfld->bmap[start + k];
        }
    }
    if (gfld->expanded)
        gfld->ngrdpts = out;
    gfld->ndpts = out;

    t[7]  = (ni-1)/step + 1;
    t[8]  = (nj-1)/step + 1;
    t[14] = t[11] + std::llround ((double) (t[14]-t[11]) * (t[8]-1)*step / (nj-1));
    t[15] = t[12] + std::llround ((double) lonSpan * (t[7]-1)*step / (ni-1));
    t[16] *= step;
    t[17] *= step;
}

//---------------------------------------------------------------------------------
bool GribReader::readGrib2Record(int id, g2int lgrib)
{
    bool eof = false;
    unsigned char *cgrib;
    g2int  listsec0[3],listsec1[13],numlocal,numfields;
    int    unpack=1, ierr=0;
    gribfield  *gfld;
    g2int expand=1;
    int idrec=0;

    if (lgrib < 100)        // the sections alone are longer than this
        return false;
    cgrib = (unsigned char *) malloc (lgrib);
    if (cgrib == nullptr)
        return true;

    if (zu_read(file, cgrib, lgrib) == lgrib)
    {
        numfields = 0;
        numlocal = 0;
        ierr = g2_info (cgrib,listsec0,listsec1,&numfields,&numlocal);
        if (ierr == 0) {
            // analyse values returned by g2_info
            // added by david to handle discipling
            int discipline = listsec0[0];

            int idCenter = listsec1[0];
            int refyear  = listsec1[5];
            int refmonth = listsec1[6];
            int refday   = listsec1[7];
            int refhour  = listsec1[8];
            int refminute= listsec1[9];
            int refsecond= listsec1[10];
            time_t refDate = DataRecordAbstract::UTC_mktime
                                (refyear,refmonth,refday,refhour,refminute,refsecond);
            // 				idModel
            // 				idGrid
            // extract fields
            for (g2int n=0; n<numfields; n++) {
                gfld = nullptr;
                ierr = g2_getfld (cgrib, n+1, unpack, expand, &gfld);
                if (ierr == 0) {
                    idrec++;
                    //DBG("LOAD FIELD idrec=%d/%d field=%ld/%ld numlocal=%ld",idrec,nbrecs, n+1,numfields, numlocal);
                    gribfield *field = gfld;
                    gribfield *synthetic = nullptr;
                    // a damaged message can have fewer values than points
                    const bool isWhole = gfld->fld != nullptr
                            && (gfld->ndpts >= gfld->ngrdpts
                                || (gfld->expanded && gfld->bmap != nullptr));
                    bool skip = ! isWhole;
                    std::vector<g2float> resampled;

                    if (skip) {
                        DBG ("Record %d: values missing", idrec);
                    }
                    else if (gfld->igdtnum == 101) {
                        int coordKind = 0;
                        if (iconCoordKind (gfld, coordKind)) {
                            // CLAT / CLON: remember the geometry, no record.
                            std::vector<float> coord ((size_t)gfld->ngrdpts);
                            for (g2int k = 0; k < gfld->ngrdpts; k++)
                                coord[(size_t)k] = gfld->fld[k];
                            if (coordKind == 1)
                                iconGrid.setLatitudes (coord);
                            else
                                iconGrid.setLongitudes (coord);
                            skip = true;
                        }
                        else if (iconGrid.hasCoordinates ()
                                 && iconGrid.buildTarget (maxCells)) {
                            if (iconFieldToGrid (gfld, iconGrid, resampled)) {
                                synthetic = makeSyntheticIconField (
                                                gfld, iconGrid, resampled);
                                if (synthetic)
                                    field = synthetic;
                                else
                                    skip = true;
                            }
                            else {
                                skip = true;
                            }
                        }
                        else {
                            // No CLAT/CLON seen (or the grid could not be
                            // built), so the native field cannot be placed.
                            skip = true;
                        }
                    }
                    else {
                        thinRegularField (gfld, maxCells);
                    }

                    if (! skip) {
                        Grib2Record *rec = new Grib2Record (field, idrec, idCenter, refDate, discipline);
                        if (rec->isOk() && checkAndStoreRecordInMap(rec)) {
                            //DBG("storeRecordInMap %d", rec->getId());
                            rec = nullptr; // release ownership
                            ok = true;   // at least 1 record ok
                        }
                        else {
                            delete rec;
#if 0						
                            Grib2RecordMarker mark = rec->getGrib2RecordMarker();
                            if (!allUnknownRecords.contains(mark)) {
                                allUnknownRecords << mark;
                                mark.dbgRec();
                            }
#endif
                        }
                    }
                    if (synthetic)
                        g2_free (synthetic);
                }
                if (gfld)
                    g2_free(gfld);
            }
        }
    }
    free(cgrib);
    return eof;
}
//---------------------------------------------------------------------------------
void GribReader::readGribFileContent (int nbrecs)
{
    int id = 0;
    bool end;
    g2int lskip=0,lgrib=0,iseek=0;

    ok = false;
    // All the fields of the file stay in memory: with many of them the grid is
    // made coarser rather than take more than the computer has.
    maxCells = nbrecs > 0
                    ? Util::memoryForData () / sizeof (data_t) / nbrecs : 0;
    fileSize = zu_filesize(file);
    if (file->type == ZU_COMPRESS_BZIP) {
        do{
            if (id%4 == 1)
                emit valueChanged ((int)(100.0*id/nbrecs));
            id ++;
            end = readGribRecord(id);
        } while (continueDownload && !end);
    }
    else do {
        int version = seekgb_zu (file, iseek, 64*1024, &lskip, &lgrib);
        if (id%4 == 1)
            emit valueChanged ((int)(100.0*id/nbrecs));

        if (lgrib == 0)
            break;    // end loop at EOF or problem
        iseek = lskip + lgrib;
        if (zu_seek (file, lskip, SEEK_SET) )
            break;

        id ++;
        if (version == 1) {
            readGribRecord(id);     // a damaged one does not hide the next ones
            end = false;
        }
        else {
            end = readGrib2Record(id, lgrib);
        }
    } while (continueDownload && !end);

    if (! continueDownload)
        ok = false;
}

//---------------------------------------------------------------------------------
void  GribReader::computeAccumulationRecords (DataCode dtc)
{
    std::set<time_t>  setdates = getListDates();
    GribRecord *prev = nullptr;
    int p1 = 0, p2 = 0;

    if (setdates.empty())
        return;

    // XXX only work if P2 -P1 === delta time
    std::set<time_t>::reverse_iterator rit;
    for (rit = setdates.rbegin(); rit != setdates.rend(); ++rit)
    {
        time_t date = *rit;
        GribRecord *rec = getRecord( dtc, date );
        if ( !rec )
            continue;

        if (prev != nullptr ) {
#if 0
            printf("rec %d, prev %d %d timerange %d per sec %d\n", rec->getPeriodP1(), prev->getPeriodP1(), prev->getPeriodP2(), prev->getTimeRange(),
             prev->getResoSec());
#endif
            if (prev->getPeriodP1() == rec->getPeriodP1()) {
                if (rec->getTimeRange() == 4) {
                    // accumulation 
                    // prev = prev -rec
                    prev->substract(*rec);
                    p1 = rec->getPeriodP2();
                }
                else if (rec->getTimeRange() == 3) {
                    // average
                    // prev = (prev*d2 - rec*d1) / (double) (d2 - d1);
                    prev->average(*rec);
                    p1 = rec->getPeriodP2();
                }
            }
            if (p2 > p1 && rec->getTimeRange() == 4) {
                //p1 and p2 units is getPeriodSec second convert to hour
                prev->multiplyAllData( 3600.0/((p2 -p1)* prev->getResoSec()) );
            }
        }
        prev = rec;
        p1 = prev->getPeriodP1();
        p2 = prev->getPeriodP2();
    }
    if (prev != nullptr && p2 > p1 && prev->getTimeRange() == 4 ) {
        // the last one
        prev->multiplyAllData( 3600.0/((p2 -p1) * prev->getResoSec()));
    }
}

//---------------------------------------------------------------------------------
void  GribReader::computeAccumulationRecords ()
{
    computeAccumulationRecords (DataCode(GRB_PRECIP_TOT,  LV_GND_SURF, 0));
    computeAccumulationRecords (DataCode(GRB_PRECIP_RATE, LV_GND_SURF, 0));
    computeAccumulationRecords (DataCode(GRB_CLOUD_TOT,   LV_ATMOS_ALL, 0));
    for (int type : { GRB_SNOW_CONV, GRB_SNOW_GRID, GRB_GRAUPEL,
                      GRB_RADIATION_DIR, GRB_RADIATION_DIF })
        computeAccumulationRecords (DataCode(type, LV_GND_SURF, 0));
}

//---------------------------------------------------------------------------------
// Fields that ICON publishes in two parts: only the whole is kept, the parts
// would take as much memory each.
//---------------------------------------------------------------------------------
void  GribReader::computeSumRecords ()
{
    auto sum    = [] (double a, double b) { return a + b; };
    auto length = [] (double a, double b) { return std::hypot (a, b); };
    mergeRecords (GRB_SNOW_GRID, GRB_SNOW_CONV, GRB_SNOWFALL, sum);
    // a mean since the start of the run, less the previous one: at night the
    // rounding can leave something under zero
    mergeRecords (GRB_RADIATION_DIR, GRB_RADIATION_DIF, GRB_RADIATION,
                  [] (double a, double b) { return std::max (0.0, a + b); });
    mergeRecords (GRB_SHEAR_VX, GRB_SHEAR_VY, GRB_SHEAR, length);
}
//---------------------------------------------------------------------------------
void  GribReader::mergeRecords (int type1, int type2, int result,
                                double (*merge) (double, double))
{
    const DataCode dtc1 (type1, LV_GND_SURF, 0);
    const DataCode dtc2 (type2, LV_GND_SURF, 0);
    for (time_t date : setAllDates)
    {
        GribRecord *rec1 = getRecord (dtc1, date);
        GribRecord *rec2 = getRecord (dtc2, date);
        // One part alone would pass for the whole.
        if (rec1 == nullptr || rec2 == nullptr
                || rec1->getNi() != rec2->getNi() || rec1->getNj() != rec2->getNj())
            continue;
        GribRecord *rec = new GribRecord (*rec1);
        rec->setDuplicated (false);
        rec->setDataType (result);
        for (int j=0; j<rec->getNj(); j++) {
            for (int i=0; i<rec->getNi(); i++) {
                const double v1 = rec1->getValue (i, j);
                const double v2 = rec2->getValue (i, j);
                rec->setValue (i, j, GribDataIsDef(v1) && GribDataIsDef(v2)
                                        ? merge (v1, v2) : GRIB_NOTDEF);
            }
        }
        storeRecordInMap (rec);
    }
    removeRecords (dtc1);
    removeRecords (dtc2);
}
//---------------------------------------------------------------------------------
void  GribReader::removeRecords (const DataCode &dtc)
{
    auto it = mapGribRecords.find (GribRecord::makeKey
                            (dtc.dataType, dtc.levelType, dtc.levelValue));
    if (it != mapGribRecords.end()) {
        delete it->second;
        mapGribRecords.erase (it);
    }
    setAllDataCode.erase (dtc);
}

//---------------------------------------------------------------------------------
void  GribReader::copyFirstCumulativeRecord ()
{
    copyFirstCumulativeRecord (DataCode(GRB_TMIN, LV_ABOV_GND, 2));
    copyFirstCumulativeRecord (DataCode(GRB_TMAX, LV_ABOV_GND, 2));
    copyFirstCumulativeRecord (DataCode(GRB_CLOUD_TOT,   LV_ATMOS_ALL, 0));
    copyFirstCumulativeRecord (DataCode(GRB_PRECIP_TOT,  LV_GND_SURF, 0));
    copyFirstCumulativeRecord (DataCode(GRB_PRECIP_RATE, LV_GND_SURF, 0));
    copyFirstCumulativeRecord (DataCode(GRB_SNOW_CATEG,  LV_GND_SURF, 0));
    copyFirstCumulativeRecord (DataCode(GRB_FRZRAIN_CATEG, LV_GND_SURF, 0));
    for (int type : { GRB_SNOWFALL, GRB_GRAUPEL, GRB_RADIATION })
        copyFirstCumulativeRecord (DataCode(type, LV_GND_SURF, 0));
}
//---------------------------------------------------------------------------------
void  GribReader::removeFirstCumulativeRecord ()
{
    removeFirstCumulativeRecord (DataCode(GRB_TMIN, LV_ABOV_GND, 2));
    removeFirstCumulativeRecord (DataCode(GRB_TMAX, LV_ABOV_GND, 2));
    removeFirstCumulativeRecord (DataCode(GRB_CLOUD_TOT,   LV_ATMOS_ALL, 0));
    removeFirstCumulativeRecord (DataCode(GRB_PRECIP_TOT,  LV_GND_SURF, 0));
    removeFirstCumulativeRecord (DataCode(GRB_PRECIP_RATE, LV_GND_SURF, 0));
    removeFirstCumulativeRecord (DataCode(GRB_SNOW_CATEG,  LV_GND_SURF, 0));
    removeFirstCumulativeRecord (DataCode(GRB_FRZRAIN_CATEG, LV_GND_SURF, 0));
    for (int type : { GRB_SNOWFALL, GRB_GRAUPEL, GRB_RADIATION })
        removeFirstCumulativeRecord (DataCode(type, LV_GND_SURF, 0));
}
//---------------------------------------------------------------------------------
void  GribReader::removeFirstCumulativeRecord (DataCode dtc)
{
    time_t dateref = getRefDateForData (dtc);
    GribRecord *rec = getFirstGribRecord (dtc);

    if (rec!= nullptr && rec->getRecordCurrentDate() == dateref)
    {
        auto liste = getListOfGribRecords (dtc);
        if (liste != nullptr) {
            std::vector<std::shared_ptr<GribRecord>>::iterator it;
            for (it=liste->begin(); it!=liste->end() && (*it).get() !=rec; ++it)
            {
            }
            assert(it!=liste->end());
            if ((*it).get() == rec) {
                liste->erase(it);
            }
        }
    }
}
//---------------------------------------------------------------------------------
void  GribReader::copyFirstCumulativeRecord (DataCode dtc)
{
    time_t dateref = getRefDateForData (dtc);
    GribRecord *rec = getRecord (dtc, dateref);
    if (rec == nullptr && dateref != 0)
    {
        rec = getFirstGribRecord (dtc);
        if (rec != nullptr)
        {
            GribRecord *r2 = new GribRecord (*rec, false);
            r2->setRecordCurrentDate (dateref);    // 1er enregistrement factice
            storeRecordInMap (r2);
        }
    }
}
//---------------------------------------------------------------------------------
// The data of a file can have different steps: the wind every 3 hours and the waves every
// hour. At the times that only the others have, the values come from the two times around.
// Never when they are more than RouteWeather::maxWindGap apart: they would be made up.
//---------------------------------------------------------------------------------
void  GribReader::fillMissingRecords (DataCode dtc)
{
    using Records = std::map<time_t, GribRecord *>;
    const auto recordsOfTheFile = [this] (const DataCode &code) {
        Records records;
        if (const auto *list = getListOfGribRecords (code))
            for (const auto &rec : *list)
                if (rec && rec->isOk () && ! rec->isInterpolated ())
                    records [rec->getRecordCurrentDate ()] = rec.get ();
        return records;
    };
    const Records records = recordsOfTheFile (dtc);
    if (records.empty ())
        return;
    const bool isEast  = dtc.dataType == GRB_WIND_VX;
    const bool isNorth = dtc.dataType == GRB_WIND_VY;
    Records others;                                 // the other component
    if (isEast || isNorth)
        others = recordsOfTheFile (DataCode (isEast ? GRB_WIND_VY : GRB_WIND_VX,
                                             dtc.levelType, dtc.levelValue));
    const auto isYesOrNo = [] (int type) {
        return type == GRB_SNOW_CATEG || type == GRB_FRZRAIN_CATEG;
    };

    for (time_t date : getListDates ()) {
        const auto next = records.lower_bound (date);
        if (next == records.end ())
            break;                                  // nothing is known any more
        if (next->first == date || getRecord (dtc, date))
            continue;
        const GribRecord &after = *next->second;
        std::unique_ptr<GribRecord> rec (new GribRecord (after, false));
        rec->setRecordCurrentDate (date);
        rec->setInterpolated (true);
        // What is about the hours before its time (rain, gusts) is right for this one too
        if (! after.isAboutAPeriod () && ! isYesOrNo (dtc.dataType)) {
            const bool isFirst = next == records.begin ();
            const time_t from = isFirst ? date : std::prev (next)->first;
            if (RouteWeather::Gap {from, next->first}.isTooLong ())
                continue;
            if (! isFirst) {
                const GribRecord &before = *std::prev (next)->second;
                const double share = double (date - from) / double (next->first - from);
                const auto a = others.find (from), b = others.find (next->first);
                if (! (a != others.end () && b != others.end ()
                        ? rec->interpolateWind (isEast, before, after, *a->second, *b->second, share)
                        : rec->interpolateInTime (before, after, share)))
                    continue;
            }
        }
        storeRecordInMap (rec.release ());
    }
}
//---------------------------------------------------------------------------------
void  GribReader::copyMissingWaveRecords ()
{
    fillMissingRecords (DataCode(GRB_WAV_SIG_HT,LV_GND_SURF,0));
    fillMissingRecords (DataCode(GRB_WAV_DIR,LV_GND_SURF,0));
    fillMissingRecords (DataCode(GRB_WAV_PER,LV_GND_SURF,0));
    fillMissingRecords (DataCode(GRB_WAV_WND_DIR,LV_GND_SURF,0));
    fillMissingRecords (DataCode(GRB_WAV_WND_HT,LV_GND_SURF,0));
    fillMissingRecords (DataCode(GRB_WAV_WND_PER,LV_GND_SURF,0));
    fillMissingRecords (DataCode(GRB_WAV_SWL_DIR,LV_GND_SURF,0));
    fillMissingRecords (DataCode(GRB_WAV_SWL_HT,LV_GND_SURF,0));
    fillMissingRecords (DataCode(GRB_WAV_SWL_PER,LV_GND_SURF,0));
    fillMissingRecords (DataCode(GRB_WAV_PRIM_DIR,LV_GND_SURF,0));
    fillMissingRecords (DataCode(GRB_WAV_PRIM_PER,LV_GND_SURF,0));
    fillMissingRecords (DataCode(GRB_WAV_SCDY_DIR,LV_GND_SURF,0));
    fillMissingRecords (DataCode(GRB_WAV_SCDY_PER,LV_GND_SURF,0));
    fillMissingRecords (DataCode(GRB_WAV_WHITCAP_PROB,LV_GND_SURF,0));
    fillMissingRecords (DataCode(GRB_WAV_MAX_DIR,LV_GND_SURF,0));
    fillMissingRecords (DataCode(GRB_WAV_MAX_PER,LV_GND_SURF,0));
    fillMissingRecords (DataCode(GRB_WAV_MAX_HT,LV_GND_SURF,0));
}
//---------------------------------------------------------------------------------
void  GribReader::removeMissingWaveRecords ()
{
    std::vector<std::shared_ptr<GribRecord>>::iterator itv;
    for (auto const & it: mapGribRecords) {
        auto ls = it.second;
        for (itv=ls->begin(); itv!=ls->end();  ) {
            GribRecord *rec = (*itv).get();
            if (rec && rec->isOk()
                  && rec->isWaveData() && rec->isDuplicated()) 
            {
                itv = ls->erase (itv);
            }
            else {
                ++itv;
            }
        }
    }
}
//---------------------------------------------------------------------------------
void GribReader::interpolateMissingRecords ()
{
    fillMissingRecords (DataCode(GRB_PRESSURE_MSL,LV_MSL,0));
    fillMissingRecords (DataCode(GRB_WIND_GUST,LV_GND_SURF,0));
    fillMissingRecords (DataCode(GRB_WIND_GUST,LV_ABOV_GND,10));
    fillMissingRecords (DataCode(GRB_TEMP,LV_ABOV_GND,2));
    fillMissingRecords (DataCode(GRB_HUMID_REL, LV_ABOV_GND, 2));

    fillMissingRecords (DataCode(GRB_CLOUD_TOT,   LV_ATMOS_ALL, 0));
    fillMissingRecords (DataCode(GRB_PRECIP_TOT,  LV_GND_SURF, 0));
    fillMissingRecords (DataCode(GRB_PRECIP_RATE, LV_GND_SURF, 0));
    fillMissingRecords (DataCode(GRB_SNOW_CATEG,  LV_GND_SURF, 0));
    fillMissingRecords (DataCode(GRB_FRZRAIN_CATEG, LV_GND_SURF, 0));

    for (const ForecastField &field : ForecastFields::all())
        if (! ForecastFields::isCategorical (field.dataType))
            fillMissingRecords (field.code ());

    fillMissingRecords (DataCode(GRB_WIND_VX,LV_ABOV_GND,10));
    fillMissingRecords (DataCode(GRB_WIND_VY,LV_ABOV_GND,10));

    fillMissingRecords (DataCode(GRB_WIND_SPEED,LV_ABOV_GND,10));
    fillMissingRecords (DataCode(GRB_WIND_DIR,LV_ABOV_GND,10));

    fillMissingRecords (DataCode(GRB_WIND_VX,LV_GND_SURF,0));
    fillMissingRecords (DataCode(GRB_WIND_VY,LV_GND_SURF,0));

    fillMissingRecords (DataCode(GRB_CUR_VX,LV_GND_SURF,0));
    fillMissingRecords (DataCode(GRB_CUR_VY,LV_GND_SURF,0));

    fillMissingRecords (DataCode(GRB_CUR_DIR,LV_GND_SURF,0));
    fillMissingRecords (DataCode(GRB_CUR_SPEED,LV_GND_SURF,0));
}

//---------------------------------------------------------------------------------
void GribReader::removeInterpolateRecords ()
{
    std::vector<std::shared_ptr<GribRecord>>::iterator itv;
    for (auto const & it: mapGribRecords) {
        std::vector<std::shared_ptr<GribRecord>> *ls = it.second;
        
        for (itv=ls->begin(); itv!=ls->end();  ) {
            GribRecord *rec = (*itv).get();
            if (rec && rec->isOk()
                  && ! rec->isWaveData() && rec->isInterpolated()) 
            {
                itv = ls->erase (itv);
            }
            else {
                ++itv;
            }
        }
    }
}
//----------------------------------------------------------------------------
static bool sameGrid (const GribRecord *a, const GribRecord *b)
{
    return a->getNi() == b->getNi() && a->getNj() == b->getNj()
        && a->getXmin() == b->getXmin() && a->getXmax() == b->getXmax()
        && a->getYmin() == b->getYmin() && a->getYmax() == b->getYmax();
}
//----------------------------------------------------------------------------
// result = f (a, b) at every point. The two records may have different grids:
// the result has the one of a.
//----------------------------------------------------------------------------
template <class F>
static void combineRecords (const GribRecord *a, const GribRecord *b,
                            GribRecord *result, F f)
{
    const bool same = sameGrid (a, b);
    for (int j=0; j<a->getNj(); j++) {
        for (int i=0; i<a->getNi(); i++) {
            const double va = a->getValue (i, j);
            double vb;
            if (same) {
                vb = b->getValue (i, j);
            }
            else {
                double lon, lat;
                a->getXY (i, j, &lon, &lat);
                vb = b->getInterpolatedValue (lon, lat);
            }
            result->setValue (i, j, GribDataIsDef(va) && GribDataIsDef(vb)
                                        ? f (va, vb) : GRIB_NOTDEF);
        }
    }
}
//----------------------------------------------------------------------------
void GribReader::computeMissingData ()
{
    emit newMessage (LongTaskMessage::LTASK_ANALYSE_DATA);
    // Two passes over the dates, and one more for each altitude: the levels
    // in the file and the one at 2 m.
    const size_t nbAlts = hasAltitude ? getAllAltitudes(GRB_HUMID_REL).size() + 1 : 0;
    const size_t steps = setAllDates.size() * (2 + nbAlts);
    size_t step = 0;
    const auto progress = [&] {
        emit valueChanged (int (100 * step++ / steps));
        return continueDownload;
    };

    //-----------------------------------------------------
    // Relative humidity, from the specific one or from the dew point
    //-----------------------------------------------------
    const DataCode humidRel2m  (GRB_HUMID_REL,  LV_ABOV_GND, 2);
    const DataCode humidSpec2m (GRB_HUMID_SPEC, LV_ABOV_GND, 2);
    const DataCode dewpoint2m  (GRB_DEWPOINT,   LV_ABOV_GND, 2);
    const DataCode temp2m      (GRB_TEMP,       LV_ABOV_GND, 2);
    const bool fromSpecific = getNumberOfGribRecords (humidSpec2m) > 0;
    const DataCode source = fromSpecific ? humidSpec2m : dewpoint2m;
    if (   getNumberOfGribRecords (humidRel2m) == 0
        && getNumberOfGribRecords (source) > 0)
    {
        for (time_t date : setAllDates)
        {
            if (! progress ())
                return;
            GribRecord *recSource = getRecord (source, date);
            GribRecord *recTemp = getRecord (temp2m, date);
            if (recSource == nullptr || recTemp == nullptr)
                continue;
            GribRecord *recHumidRel = new GribRecord (*recSource);
            recHumidRel->setDataType (GRB_HUMID_REL);
            combineRecords (recTemp, recSource, recHumidRel,
                            fromSpecific ? Therm::relHumidFromSpecific
                                         : Therm::relHumidFromDewpoint);
            storeRecordInMap (recHumidRel);
        }
    }
    
    //-----------------------------------------------------
    // Are dewpoint data in file ?
    // If no, compute it with Magnus-Tetens formula, if possible.
    //-----------------------------------------------------
    dewpointDataStatus = DATA_IN_FILE;
    if (getNumberOfGribRecords (dewpoint2m) == 0)
    {
        dewpointDataStatus = NO_DATA_IN_FILE;
        if (  getNumberOfGribRecords (humidRel2m) > 0
           && getNumberOfGribRecords (temp2m) > 0)
        {
            dewpointDataStatus = COMPUTED_DATA;
            for (time_t date : setAllDates)
            {
                if (! progress ())
                    return;
                GribRecord *recTemp = getRecord (temp2m, date);
                GribRecord *recHumid = getRecord (humidRel2m, date);
                if (recTemp == nullptr || recHumid == nullptr)
                    continue;
                GribRecord *recDewpoint = new GribRecord (*recTemp);
                recDewpoint->setDataType (GRB_DEWPOINT);
                combineRecords (recTemp, recHumid, recDewpoint,
                                DataRecordAbstract::dewpointHardy);
                storeRecordInMap (recDewpoint);
            }
        }
    }
    //-----------------------------------------------------
    // Precompute theta-e records in altitude
    //-----------------------------------------------------
    if (! hasAltitude)
        return;
    for (const Altitude &altitude : getAllAltitudes (GRB_HUMID_REL))
    {	// all altitudes
        // the vertical profiles compute it themselves at the other levels
        if (altitude.levelType == LV_ISOBARIC && altitude.index() < 0)
            continue;
        double P = -1;
        if (altitude.levelType == LV_ISOBARIC)
            P = altitude.levelValue;
        else if (altitude.levelType == LV_ABOV_GND)
            P = Therm::m2hpa (altitude.levelValue);
        if (P <= 0)
            continue;
        for (time_t date : setAllDates)
        {	// all dates
            if (! progress ())
                return;
            GribRecord *recHumidRel = getRecord (DataCode(GRB_HUMID_REL,altitude.levelType, altitude.levelValue),date);
            GribRecord *recTemp = getRecord (DataCode(GRB_TEMP,altitude.levelType, altitude.levelValue),date);
            if (recHumidRel == nullptr || recTemp == nullptr)
                continue;
            GribRecord *recThetaE = new GribRecord (*recTemp);
            recThetaE->setDuplicated (false);
            recThetaE->setDataType (GRB_PRV_THETA_E);
            combineRecords (recTemp, recHumidRel, recThetaE,
                            [P] (double tempK, double humid) {
                                return Therm::thetaEfromHR (tempK, P, humid);
                            });
            storeRecordInMap (recThetaE);
        }
    }
}
//-------------------------------------------------------
double GribReader::computeDewPoint (double lon, double lat, time_t now)
{
    double dewpoint = GRIB_NOTDEF;

    GribRecord *recTempDew =  getRecord (DataCode(GRB_DEWPOINT,LV_ABOV_GND,2), now);
    if (recTempDew != nullptr)
    {
        // GRIB file contains dew point data
        dewpoint = recTempDew->getInterpolatedValue(lon, lat);
    }
    else
    {
        // Compute dew point with Magnus-Tetens formula
        GribRecord *recTemp =  getRecord (DataCode(GRB_TEMP,LV_ABOV_GND,2), now);
        GribRecord *recHumid = getRecord (DataCode(GRB_HUMID_REL,LV_ABOV_GND,2), now);
        if (recTemp && recHumid) {
            double temp = recTemp->getInterpolatedValue   (lon, lat);
            double humid = recHumid->getInterpolatedValue (lon, lat);
            dewpoint = DataRecordAbstract::dewpointHardy (temp, humid);
        }
    }
    return dewpoint;
}
//-------------------------------------------------------
double GribReader::computeHumidRel (double lon, double lat, time_t now)
{
    double hr = GRIB_NOTDEF;
    GribRecord *recHR =  getRecord (DataCode(GRB_HUMID_REL,LV_ABOV_GND,2), now);
    if (recHR != nullptr)
    {  // GRIB file contains HR
        hr = recHR->getInterpolatedValue(lon, lat);
    }
    else
    {  // Compute HR from HS
        GribRecord *recTemp =  getRecord (DataCode(GRB_TEMP,LV_ABOV_GND,2), now);
        GribRecord *recHS = getRecord (DataCode(GRB_HUMID_SPEC,LV_ABOV_GND,2), now);
        if (recTemp && recHS) {
            double tempK = recTemp->getInterpolatedValue   (lon, lat);
            double hs = recHS->getInterpolatedValue (lon, lat);
            hr = Therm::relHumidFromSpecific (tempK, hs);
        }
    }
    return hr;
}

//---------------------------------------------------
int GribReader::getDewpointDataStatus(int /*levelType*/,int /*levelValue*/)
{
    return dewpointDataStatus;
}

//---------------------------------------------------
int GribReader::getTotalNumberOfGribRecords() {
    int nb=0;
    for (auto const & it : mapGribRecords)
    {
        nb += it.second->size();
    }
    return nb;
}

//---------------------------------------------------
std::vector<std::shared_ptr<GribRecord>> *  GribReader::getFirstNonEmptyList()
{
    std::vector<std::shared_ptr<GribRecord>> *ls = nullptr;
    for (auto it=mapGribRecords.begin(); ls==nullptr && it!=mapGribRecords.end(); ++it)
    {
        if (!(*it).second->empty())
            ls = (*it).second;
    }
    return ls;
}

//---------------------------------------------------
int GribReader::getNumberOfGribRecords (DataCode dtc)
{
    auto liste = getListOfGribRecords (dtc);
    if (liste != nullptr)
        return liste->size();
    return 0;
}

//---------------------------------------------------------------------
std::vector<std::shared_ptr<GribRecord>> * GribReader::getListOfGribRecords (DataCode dtc)
{
    auto key = GribRecord::makeKey (dtc.dataType, dtc.levelType, dtc.levelValue);
    if (mapGribRecords.find(key) != mapGribRecords.end())
        return mapGribRecords[key];

    return nullptr;
}
//---------------------------------------------------------------------------
double  GribReader::getDateInterpolatedValue (
                        DataCode dtc, double lon, double lat, time_t date)
{
    if (dtc.dataType == GRB_DEWPOINT) {
        if (dtc.levelType==LV_ABOV_GND && dtc.levelValue==2)
            return computeDewPoint(lon, lat, date);
    }
    else {
        GribRecord *rec = getRecord (dtc, date);
        if ( rec != nullptr)
            return rec->getInterpolatedValue (lon, lat,
                            ! ForecastFields::isCategorical (dtc.dataType));
    }
    return GRIB_NOTDEF;
}

//---------------------------------------------------------------------------
double  GribReader::get2DatesInterpolatedValue (
                DataCode dtc, double lon, double lat, time_t date)
{
    GribRecord *before, *after;
    findGribsAroundDate (dtc, date, &before, &after);
    return get2GribsInterpolatedValueByDate (lon, lat, date, before, after);
}
//------------------------------------------------------------------
void GribReader::findGribsAroundDate (DataCode dtc, time_t date,
                            GribRecord **before, GribRecord **after)
{
    // Cherche les GribRecord qui encadrent la date
    auto ls = getListOfGribRecords (dtc);
    *before = nullptr;
    *after  = nullptr;
    zuint nb = ls->size();
    for (zuint i=0; i<nb && *before==nullptr && *after==nullptr; i++)
    {
        GribRecord *rec = (*ls)[i].get();
        assert(rec->isOk());
        if (rec->getRecordCurrentDate() == date) {
            *before = rec;
            *after = rec;
        }
        else if (rec->getRecordCurrentDate() < date) {
            *before = rec;
        }
        else if (rec->getRecordCurrentDate() > date  &&  *before != nullptr) {
            *after = rec;
        }
    }
}
//------------------------------------------------------------------
double 	GribReader::get2GribsInterpolatedValueByDate (
                double lon, double lat, time_t date,
                GribRecord *before, GribRecord *after)
{
    double val = GRIB_NOTDEF;
    if (before!=nullptr && after!=nullptr) {
        if (before == after) {
            val = before->getInterpolatedValue(lon, lat);
        }
        else {
            time_t t1 = before->getRecordCurrentDate();
            time_t t2 = after->getRecordCurrentDate();
            if (t1 == t2) {
                val = before->getInterpolatedValue(lon, lat);
            }
            else {
                double v1 = before->getInterpolatedValue(lon, lat);
                double v2 = after->getInterpolatedValue(lon, lat);
                if (GribDataIsDef(v1) && GribDataIsDef(v2)) {
                    double k  = fabs( (double)(date-t1)/(t2-t1) );
                    val = (1.0-k)*v1 + k*v2;
                }
            }
        }
    }
    return val;
}

//---------------------------------------------------
// Rectangle of the area covered by the data
bool GribReader::getZoneExtension (double *x0,double *y0, double *x1,double *y1)
{
    if (ok) {
        *x0 = getXmin();
        *y0 = getYmin ();
        *x1 = getXmax();
        *y1 = getYmax ();
        return true;
    }

    return false;
}
//---------------------------------------------------
// Premier GribRecord trouvé (pour récupérer la grille)
GribRecord * GribReader::getFirstGribRecord()
{
    auto ls = getFirstNonEmptyList();
    if (ls == nullptr) {
        return nullptr;
    }
    GribRecord *ret = ls->at(0).get();
    assert(ret->isOk());
    return ret;
}
//---------------------------------------------------
// Premier GribRecord (par date) pour un type donné
GribRecord * GribReader::getFirstGribRecord (DataCode dtc)
{
    std::set<time_t>::iterator it;
    GribRecord *rec = nullptr;
    for (it=setAllDates.begin(); rec== nullptr && it!=setAllDates.end(); ++it)
    {
        time_t date = *it;
        rec = getRecord (dtc, date);
    }
    return rec;
}

//---------------------------------------------------
GribRecord * GribReader::getRecord (DataCode dtc, time_t date)
{
    auto ls = getListOfGribRecords (dtc);
    GribRecord *res = nullptr;
    if (ls != nullptr) {
        // Cherche le premier enregistrement à la bonne date
        zuint nb = ls->size();
        for (zuint i=0; i<nb && res==nullptr; i++) {
            GribRecord *p = (*ls)[i].get();
            if (p->isOk() && p->getRecordCurrentDate() == date) {
                res = p;
            }
        }
    }
    return res;
}

//-------------------------------------------------------
// Génère la liste des dates pour lesquelles des prévisions existent
void GribReader::createListDates()
{   // Le set assure l'ordre et l'unicité des dates
    setAllDates.clear();
    for (auto const & it : mapGribRecords )
    {
        std::vector<std::shared_ptr<GribRecord>> *ls = it.second;
        for (auto & l : *ls) {
            assert(l->isOk());
            setAllDates.insert( l->getRecordCurrentDate() );
        }
    }
}


//-------------------------------------------------------------------------------
// Lecture complète d'un fichier GRIB
//-------------------------------------------------------------------------------
void GribReader::openFilePriv (const QString& fname, int nbrecs)
{
//     debug("Open file: %s", fname.c_str());
    fileName = fname;
    ok = false;
    clean_all_vectors();
    //--------------------------------------------------------
    // Ouverture du fichier
    //--------------------------------------------------------
    file = zu_open (qPrintable(fname), "rb", ZU_COMPRESS_AUTO);
    if (file == nullptr) {
        erreur("Can't open file: %s", qPrintable(fname));
        return;
    }
    
    emit newMessage (LongTaskMessage::LTASK_OPEN_FILE);
    if (nbrecs > 0) {
        emit newMessage (LongTaskMessage::LTASK_PREPARE_MAPS);
        readGribFileContent (nbrecs);
    }
    else {
        ok = false;
    }
    zu_close (file);
}
//-------------------------------------------------------------------------------
// int GribReader::countGribRecords (ZUFILE *f, LongTaskProgress *taskProgress)
// {
// 	long fsize = zu_filesize(f);
// 	long i=0;
// 	int nb=0, j=0;
// 	char c;
// 	// count 'GRIB' patterns
// 	zu_rewind (f);
// 	while (taskProgress->continueDownload &&  zu_read (f, &c, 1) == 1) {
// 		i ++;
// 		if (i%1000 == 1)
// 			taskProgress->setValue ((int)(100.0*i/fsize));
// 		
// 		if (nb==0 && i>4) {
// 			break;	// not a grib file
// 		}
// 		
// 		if (  (j==0 && c=='G')
// 			||(j==1 && c=='R')
// 			||(j==2 && c=='I')
// 			||(j==3 && c=='B') )
// 			j ++;
// 		else
// 			j = 0;
// 		if (j == 4) {
// 			nb ++;
// 			j = 0;
// 		}
// 	}
// 	if (! taskProgress->continueDownload)
// 		nb = 0;
// 	zu_rewind (f);
// 	return nb;
// }
//-------------------------------------------------------------------------------
int GribReader::countGribRecords (ZUFILE *f)
{
    // count 'GRIB' patterns
    const double fsize = zu_filesize (f);
    double done = 0;
    int nb = 0;
    // The end of a buffer is searched again with the next one.
    const int sizebuf = 1024*1024, tail = 3;
    std::vector<char> buf (tail + sizebuf);
    int kept = 0, nblus;
    zu_rewind (f);
    while (continueDownload && (nblus=zu_read(f, buf.data()+kept, sizebuf))>0) {
        const char *p = buf.data(), *end = p + kept + nblus;
        while (end-p >= 4 && (p = (const char *) memchr (p, 'G', end-p-3)) != nullptr) {
            if (memcmp (p, "GRIB", 4) == 0)
                nb ++;
            p ++;
        }
        const int length = kept + nblus;
        kept = std::min (tail, length);
        memmove (buf.data(), end-kept, kept);
        done += nblus;
        if (fsize > 0)      // compressed: more bytes than the file has
            emit valueChanged (std::min (100, int (100.0*done/fsize)));
    }
    if (! continueDownload)
        nb = 0;
    zu_rewind (f);
    return nb;
}

//---------------------------------------------------------------------------------
time_t  GribReader::getRefDateForData (const DataCode &dtc)
{
    GribRecord *rec = getFirstGribRecord (dtc);
    if (rec)
        return rec->getRecordRefDate ();

    return 0;
}

//------------------------------------------------------------
time_t  GribReader::getFirstRefDate ()
{
    time_t t, t2;
    std::set<DataCode> all = getAllDataCode ();
    t = 0;
    for (auto dtc : all) {
            t2 = getRefDateForData (dtc); 
        if (t==0 || (t2!=0 && t>t2)) {
            t = t2;
        }
    }
    return t;
}

//------------------------------------------------------------
time_t  GribReader::getRefDateForDataCenter (const DataCenterModel &dcm)
{
    time_t t, t2;
    t = 0;
    for (auto const & it : mapGribRecords)
    {
        std::vector<std::shared_ptr<GribRecord>> *ls = it.second;
        for (auto & l : *ls) {
            if (l->getDataCenterModel() == dcm) {
                t2 = l->getRecordRefDate (); 
                if (t==0 || (t2!=0 && t>t2)) {
                    t = t2;
                }
            }
        }
        
    }
    return t;
}

//---------------------------------------------------------------------------------
void GribReader::analyseRecords ()
{
    // Make a speed wind gust record from a vx and a vy records
    // TODO : display also gust direction
    Altitude alt (LV_ABOV_GND, 10);
    if (hasData(DataCode(GRB_WIND_GUST, alt)))
        return;

    DataCode dtcx (GRB_WIND_GUST_VX, alt);
    DataCode dtcy (GRB_WIND_GUST_VY, alt);
    if (!hasData(dtcx) || !hasData(dtcy))
        return;

    for (long date : setAllDates)
    {
            GribRecord *recx = getRecord (dtcx, date);
            GribRecord *recy = getRecord (dtcy, date);
            if (recx && recy) {
                GribRecord *recGust = new GribRecord (*recx);
                // compatibility with NOAA : gust is given at the surface
                recGust->setDataCode (DataCode(GRB_WIND_GUST,LV_GND_SURF,0));
                for (int i=0; i<recx->getNi(); i++)
                {
                    for (int j=0; j<recx->getNj(); j++)
                    {
                        double vx = recx->getValue(i,j);
                        double vy = recy->getValue(i,j);
                        if (GribDataIsDef(vx) && GribDataIsDef(vy)) {
                            //DBG("%d %d : %g %g : %g", i,j, vx,vy, sqrt(vx*vx+vy*vy));
                            recGust->setValue (i, j, sqrt(vx*vx+vy*vy));
                        }
                        else
                            recGust->setValue(i, j, GRIB_NOTDEF);
                    }
                }
                storeRecordInMap (recGust);
                //recGust->print("recGust");
            }
    }
}
