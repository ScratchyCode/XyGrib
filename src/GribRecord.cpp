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

#include <cmath>
#include <ctime>
#include <limits>
#include <new>
#include <set>

#include "GribRecord.h"
#include "SailRoute.h"

//-------------------------------------------------------------------------------
// Adjust data type from different meteo center
// and identify the grib source
//-------------------------------------------------------------------------------
// ICON and ECMWF give the geopotential (m2/s2), the program shows heights.
//-------------------------------------------------------------------------------
void  GribRecord::geopotentialToHeight ()
{
    if (dataType==GRB_GEOPOT && levelType==LV_ISOBARIC) {
        dataType = GRB_GEOPOT_HGT;
        multiplyAllData (1.0 / 9.80665);   // m2/s2 -> geopotential metres
    }
}
//-------------------------------------------------------------------------------
void  GribRecord::translateDataType ()
{
    this->knownData = true;
    if (dataType == GRB_PRECIP_RATE) {
        // mm/s -> mm/h
        multiplyAllData( 3600.0 );
    }

    //------------------------
    // NOAA GFS
    //------------------------
    if (   idCenter==7
        && (idModel==96 || idModel==81)		// NOAA
        && (idGrid==0|| idGrid==3|| idGrid==4 || idGrid==255))	// Saildocs, Ocens
    {
        dataCenterModel = NOAA_GFS;
        // NOAA GFS product table differs from NCEP WW3 product table
        // data: http://nomads.ncdc.noaa.gov/data/gfsanl/
        if (idModel==81 && idGrid==3) {
            if (   dataType==GRB_WAV_MAX_DIR
                || dataType==GRB_WAV_MAX_PER
                || dataType==GRB_WAV_MAX_HT
            )
                dataType = GRB_TYPE_NOT_DEFINED;
        }
        else if (dataType == GRB_TEMP            //gfs Water surface Temperature
                && levelType == LV_GND_SURF
                && levelValue == 0 ) {
            dataType = GRB_WTMP;
        }

        // altitude level (entire atmosphere vs entire atmosphere considered as 1 level)
        if (levelType == LV_ATMOS_ENT) {
                levelType = LV_ATMOS_ALL;
        }
    }
    //------------------------
    // NOAA Waves
    //------------------------
    else if (   
                (idCenter==7 && idModel==122 && idGrid==239)  // akw.all.grb
             || (idCenter==7 && idModel==124 && idGrid==253)  // enp.all.grb
             || (idCenter==7 && idModel==123 && idGrid==244)  // nah.all.grb
             || (idCenter==7 && idModel==125 && idGrid==253)  // nph.all.grb
             || (idCenter==7 && idModel==88 && idGrid==233)   // nwww3.all.grb
             || (idCenter==7 && idModel==10 && idGrid==0)    // ww3.mean
             || (idCenter==7 && idModel==11 && idGrid==0)    // ww3 opengribs
             || (idCenter==7 && idModel==121 && idGrid==238)  // wna.all.grb
             || (idCenter==7 && idModel==88 && idGrid==255)   // saildocs
    ) {
        dataCenterModel = NOAA_NCEP_WW3;
    }
    //------------------------
    // NAM (CONUS, CACBN, PACIFIC)
    //------------------------
    else if (idCenter==7 && idModel==84) {
        dataCenterModel = NOAA_NAM;
    }
    //------------------------
    // NCOM
    // https://nomads.ncep.noaa.gov/txt_descriptions/NCOM_doc.shtml
    //------------------------
    else if (idCenter==7 && idModel==0 && idGrid==0) {
        dataCenterModel = NCOM;
        // expect kelvin but it's celsius...
        if (getDataType() == GRB_WTMP) addAllData( 273.15 );
    }
    //------------------------
    // GLOBAL GFS ENSEMBLE 
    // https://nomads.ncep.noaa.gov/txt_descriptions/GFS_Ensemble_high_resolution_doc.shtml
    //------------------------
    else if (idCenter==7 && idModel==107) {
        dataCenterModel = NOAA_GFS_ENSEMBLE;
    }
    //------------------------
    // Meteo France Arome/Arpege
    //------------------------
    else if ((idCenter==84 || idCenter==85)
       && (idModel==204 || idModel==121 || idModel==211) && idGrid==255) {

        if ( (getDataType()==GRB_PRESSURE)
            && getLevelType()==LV_MSL
            && getLevelValue()==0) {
                dataType  = GRB_PRESSURE_MSL;
        }
        if ( (getDataType()==GRB_CLOUD_TOT)
            && getLevelType()==LV_GND_SURF
            && getLevelValue()==0) {
                levelType  = LV_ATMOS_ALL;
                levelValue = 0;
        }
        if (idModel==211) {
            if (Di>=0.5)
                dataCenterModel = MF_ARPEGE;
            else
                dataCenterModel = MF_ARPEGE_EU;
        }
        else if (idModel==204)
            dataCenterModel = MF_AROME;
    }
    else if ( idCenter==85 && idModel==26 ) {
        dataCenterModel = MF_WAM;
    }
//    else if (idCenter==84 && idModel==211 && idGrid==255){
//        dataCenterModel = MF_ARPEGE_GLOBAL;
//	}
    //------------------------
    // CEP navimail
    //------------------------
    else if ( idCenter==85 && idModel==1 && idGrid==255 ) {
        dataCenterModel = NORWAY_METNO;
    }
    //------------------------
    // http://retro.met.no/data/maritim/DNMI-NEurope.grb
    //------------------------
    else if (   
//			    (idCenter==88 && idModel==255 && idGrid==255)
//			 || (idCenter==88 && idModel==230 && idGrid==255)
//			 || (idCenter==88 && idModel==200 && idGrid==255)
//             || (idCenter==88 && idModel==67 && idGrid==255)
//             || (idCenter==88 && idModel==127 && idGrid==255)
             (idCenter==88 && idGrid==255)
    ) {
        dataCenterModel = NORWAY_METNO;
    }
    //----------------------------------------------
    // NCEP sea surface temperature
    //----------------------------------------------
    else if (idCenter==7 && idModel==44 &&
              (idGrid== 0|| idGrid==173|| idGrid==235))
    {
        dataCenterModel = NOAA_NCEP_SST;
        if (dataType == GRB_TEMP && levelType == LV_GND_SURF && levelValue == 0 )
            dataType = GRB_WTMP;
    }
    //----------------------------------------------
    // FNMOC WW3 mediterranean sea
    //----------------------------------------------
    else if (idCenter==58 && idModel==111 && idGrid==179)
    {
        dataCenterModel = FNMOC_WW3_MED;
    }
    //----------------------------------------------
    // FNMOC WW3 equatorial america and europa
    //----------------------------------------------
    else if (idCenter==58 && idModel==11 && idGrid==255)
    {
        dataCenterModel = FNMOC_WW3_EQAM;
    }
    //----------------------------------------------
    // SKIRON Model  http://openskiron.org/en
    //----------------------------------------------
    else if (idCenter==7 && idModel==31 && idGrid==255)
    {
        dataCenterModel = SKIRON;
    }
    //----------------------------------------------
    // DWD wave models GWAM / EWAM / CWAM.
    // Checked BEFORE the generic DWD branch below, which would otherwise
    // swallow every centre-78 file with idGrid==255 (and made the old
    // EWAM/GWAM branches unreachable). Raw open-data files carry an
    // "unspecified" grid marker (igdtmpl[2] = 0xFFFFFFFF) rather than the
    // 255 the broker's re-encoded crops had, so match centre+model only.
    //----------------------------------------------
    else if (idCenter==78 && (idModel==199 || idModel==202 || idModel==203))
    {
        if (idModel==199)      dataCenterModel = DWD_GWAM;
        else if (idModel==202) dataCenterModel = DWD_EWAM;
        else                   dataCenterModel = DWD_CWAM;
    }
    //----------------------------------------------
    // DWD ICON Global and ICON-EU Nest
    //----------------------------------------------
    else if (idCenter==78 && idGrid==255 )
    {
        if ( (getDataType()==GRB_CLOUD_TOT)
            && getLevelType()==LV_GND_SURF
            && getLevelValue()==0) {
                levelType  = LV_ATMOS_ALL;
                levelValue = 0;
        }
        if ( (getDataType()==GRB_CAPE)
             && getLevelType()==LV_PRIVATE) {
            levelType = LV_GND_SURF;        // is actually ML multi-layer type data
        }
        geopotentialToHeight ();
        if (idModel==1) dataCenterModel = DWD_ICON_GLOBAL;
        if (idModel==2) dataCenterModel = DWD_ICON_EU;
        if (idModel==11) dataCenterModel = DWD_ICON;   // ICON-D2


    }
    //----------------------------------------------
    // ItaliaMeteo / ARPAE ICON-2I (centre 80, generating process 62)
    //----------------------------------------------
    else if (idCenter==80 && idModel==62)
    {
        dataCenterModel = ITALIAMETEO_ICON_2I;
        if ( (getDataType()==GRB_CLOUD_TOT)
            && getLevelType()==LV_GND_SURF
            && getLevelValue()==0) {
                levelType  = LV_ATMOS_ALL;
                levelValue = 0;
        }
        if ( (getDataType()==GRB_CAPE || getDataType()==GRB_CIN)
             && getLevelType()==LV_PRIVATE) {
            levelType  = LV_GND_SURF;
            levelValue = 0;
        }
        geopotentialToHeight ();
    }
    //----------------------------------------------
    // FNMOC WW3
    //----------------------------------------------
    else if (idCenter==58 && idModel==110 && idGrid==240)
    {
        dataCenterModel = FNMOC_WW3_GLB;
    }
    // ---------------------------------------------
    // COAMPS
    else if (idCenter==58 && idModel==13 && idGrid==255)
    {
        dataCenterModel = COAMPS;
    }

    //----------------------------------------------
    // Meteorem (Scannav)
    //----------------------------------------------
    else if (idCenter==59 && idModel==78 && idGrid==255)
    {
        if ( (getDataType()==GRB_WIND_VX || getDataType()==GRB_WIND_VY)
            && getLevelType()==LV_MSL
            && getLevelValue()==0)
        {
            levelType  = LV_ABOV_GND;
            levelValue = 0;
        }
        if ( getDataType()==GRB_PRECIP_TOT
            && getLevelType()==LV_MSL
            && getLevelValue()==0)
        {
            levelType  = LV_GND_SURF;
            levelValue = 0;
        }
    }
    //----------------------------------------------
    // NOGAPS
    //----------------------------------------------
    else if (idCenter==58 && idModel==58 && idGrid==240) // NOGAPS
    {
        dataCenterModel = NOGAPS;
        if (getDataType()==133) {
            DBG ("FIXME SEA TEMP");
            dataType = GRB_TEMP;
            levelType  = LV_GND_SURF;
            levelValue = 0;
        }
    }
    //----------------------------------------------
    // ECMWF IFS forecast from the open-data archive:
    // generating-process identifier 161, observed
    // on every published field. Data still loads
    // (with a generic label) if ECMWF renumbers it.
    //----------------------------------------------
    else if (idCenter==98 && idModel==161)
    {
        dataCenterModel = ECMWF;
        geopotentialToHeight ();
    }
    //----------------------------------------------
    // ECMWF ERA5
    //----------------------------------------------
    else if (idCenter==98 && (idModel==145|| idModel==255 ) && idGrid==255 && tableVersion == 128)
    {
        dataCenterModel = ECMWF_ERA5;
        if (getLevelType() == LV_ISOBARIC){ // for pressure level data
            if (getDataType() == 130)
            {
                dataType = GRB_TEMP;
            }
            else if (getDataType() == 131) // u wind
            {
                dataType = GRB_WIND_VX;
            }
            else if (getDataType() == 132)  // v wind
            {
                dataType = GRB_WIND_VY;
            }
            else if (getDataType() == 157)  // rh
            {
                dataType = GRB_HUMID_REL;
            }
            else if (getDataType() == 129)  // geopotential
            {
                dataType = GRB_GEOPOT_HGT;
                multiplyAllData(0.102);     // convert to geopot height
            }

        }
        if (getLevelType()==LV_GND_SURF && getLevelValue()==0) {  // single level data
            if (getDataType() == 141) // Snow depth  (m of water equivalent)
            {
                dataType = GRB_SNOW_DEPTH;
            }
            else if (getDataType() == 151)
            {
                dataType = GRB_PRESSURE_MSL;
                levelType = LV_MSL;
            }
            else if (getDataType() == 165 || getDataType() == 166)
            {
                if (getDataType() == 165)
                    dataType = GRB_WIND_VX;
                if (getDataType()== 166)
                    dataType = GRB_WIND_VY;
                levelType = LV_ABOV_GND;
                levelValue = 10;
            }
            else if (getDataType() == 167)
            {
                dataType = GRB_TEMP;
                levelType = LV_ABOV_GND;
                levelValue = 2;
            }
            else if (getDataType() == 168)
            {
                dataType = GRB_DEWPOINT;
                levelType = LV_ABOV_GND;
                levelValue = 2;
            }
            else if (getDataType() == 34)
            {
                dataType = -1; // Sea surface temperature (K)
            }
            else if (getDataType() == 164)
            {
                dataType = GRB_CLOUD_TOT;
                levelType = LV_ATMOS_ALL;
                multiplyAllData( 100.0 );
            }
            else if (getDataType() == 228)
            {
                dataType = GRB_PRECIP_TOT;
                // m/h -> mm/h
                multiplyAllData( 1000.0 );
            }
        }
    }

    else if (idCenter==227 && idModel==14 && idGrid==255 && tableVersion == 228)
    {
        dataCenterModel = NMC;
            switch (getDataType()) {
            case 41:
                dataType = GRB_PRESSURE_MSL;
                levelType = LV_MSL;
                break;
            case 105:
                dataType = GRB_HUMID_SPEC;
                break;
            case 132:
                dataType = GRB_PRECIP_TOT;
                // m/h -> mm/h
                multiplyAllData( 1000.0 );
                if (timeRange == 10) {
                    periodP2 = periodP1;
                    periodP1 = 0;
                    timeRange = 4;
                }
                break;
            case 192:
                dataType = GRB_WIND_VX;
                break;
            case 193:
                dataType = GRB_WIND_VY;
                break;
            case 98:
            case 194:
                dataType = GRB_TEMP;
                break;
            case 195:
                dataType = GRB_DEWPOINT;
                break;
            case 106:
            case 196:
                dataType = GRB_HUMID_REL;
                break;
            case 198:
                dataType = GRB_TMAX;
                break;
            case 199:
                dataType = GRB_TMIN;
                break;
            case 217:
                dataType = GRB_CLOUD_TOT;
                levelType = LV_ATMOS_ALL;
                multiplyAllData( 100.0 );
                break;
            case 240:
                dataType = GRB_CAPE;
                break;
            default:
                this->knownData = false;
            }
    }
    else if (idCenter==98 && idModel==145 && idGrid==255 && tableVersion == 228)
    {
        dataCenterModel = ECMWF_ERA5;
        if (getLevelType()==LV_GND_SURF && getLevelValue()==0) {
            if (getDataType() == 29)
            {
                dataType = GRB_WIND_GUST;
                // levelValue = 10; // XXX really 10 but we only display 0
            }
        }
    }
    //----------------------------------------------
    // ECMWF ERA5 WAVE
    //----------------------------------------------
    else if (idCenter==98 && idModel==111 && idGrid==255 && tableVersion == 140)
    {
        dataCenterModel = ECMWF_ERA5;
        switch (getDataType()) {
        case 229: // SWH Significant height of combined wind waves and swell (m)
            dataType = GRB_WAV_SIG_HT;
            break;
        case 230: // MWD Mean wave direction (Degree true)
            dataType = GRB_WAV_PRIM_DIR;
            break;
        case 232: // MWP Mean wave period (s)
            dataType = GRB_WAV_PRIM_PER;
            break;
        }
    }
    //------------------------------------------
    // PredictWind EMCWF grib1 Also ECMWF public data grib2
    // contributed by did-g
    //------------------------
    else if (idCenter==98 && (idModel==148 || idModel==149) && idGrid==255)
    {
        dataCenterModel = ECMWF;
        if (getDataType()==GRB_CLOUD_TOT
            && getLevelType()==LV_GND_SURF
            && getLevelValue()==0)
        {
            //dataType=71 levelType=1 levelValue=0
            levelType = LV_ATMOS_ALL;
        }
        else if (getDataType()==GRB_PRESSURE_MSL
            && getLevelType()==LV_GND_SURF
            && getLevelValue()==0)
        {
            // dataType=2 levelType=1 levelValue=0
            levelType = LV_MSL;
        }

        if (getDataType() == GRB_PRESSURE && getLevelType() == LV_MSL)
        {
            dataType = GRB_PRESSURE_MSL;
        }
    }
    else if (idCenter==98 && idModel==114 && idGrid==255)
    {
        dataCenterModel = ECMWF_WAVE;
    }
    //------------------------------------------
    // KNMI
    // ------------------------
    else if (idCenter==99 && idGrid==255)
    {
        if (idModel==8) {
            dataCenterModel = KNMI_HIRLAM;
        }
        else if (idModel==2) {
            dataCenterModel = KNMI_HARMONIE_AROME;
        }
        switch(getDataType()) {
            case GRB_PRESSURE:
                if(getLevelType() == LV_ABOV_MSL) {
                    dataType = GRB_PRESSURE_MSL;
                    levelType = LV_MSL;
                }
                break;
            case GRB_HUMID_REL:
                // 0-1 -> 0-100%
                multiplyAllData( 100.0 );
                break;
            case 162:
                dataType = GRB_WIND_GUST_VX;
                break;
            case 163:
                dataType = GRB_WIND_GUST_VY;
                break;
            case GRB_CLOUD_TOT:
                levelType  = LV_ATMOS_ALL;
                levelValue = 0;
                multiplyAllData( 100.0 );
                break;
            case 181:
                if(getTimeRange() == 4) {
                    dataType = GRB_PRECIP_TOT;
                }
                else if (getTimeRange() == 0) {
                    dataType = GRB_PRECIP_RATE;
                }
                break;
        }
    }
    //------------------------------------------
    // Others recognized grib suppliers
    //------------------------------------------
    else if (
        (idCenter==255 && idModel==1 && idGrid==255) //http://www.navcenter.com/grb/
     || (idCenter==7   && idModel==96 && idGrid==3)    // Maxsea
     || (idCenter==255 && idModel==255 && idGrid==255) // Maxsea: tide current
     || (idCenter==7   && idModel==127 && idGrid==255) // Meteoconsult
     || (idCenter==255 && idModel==220 && idGrid==255) // Actimar
     || (idCenter==7   && idModel==45  && idGrid==255) // saildocs.com RTOFS GulfStream
     || (idCenter==58 && idModel==22 && idGrid==179) // COAMPS
     || (idCenter==58 && idModel==22 && idGrid==158) // COAMPS
     || (idCenter==58 && idModel==22 && idGrid==255) // COAMPS via Saildocs
     || (idCenter==54 && idModel==47 && idGrid==255) // Canada GEM
     || (idCenter==0 && idModel==0 && idGrid==255) // German Hydrographic Office
    ) {
    }
    //------------------------
    // Unknown center
    //------------------------
    else
    {
//        this->print("translateDataType() : Unknown Center GribRecord");
//		this->knownData = false;
        dataCenterModel = OTHER_DATA_CENTER;
        this->knownData = true;
    }
    
    //===================================================================
    if (this->knownData) {
        switch (getDataType()) {
            case GRB_WAV_SIG_HT:
            case GRB_WAV_DIR:
            case GRB_WAV_PER:
            case GRB_WAV_WND_DIR:
            case GRB_WAV_WND_HT:
            case GRB_WAV_WND_PER:
            case GRB_WAV_SWL_DIR:
            case GRB_WAV_SWL_HT:
            case GRB_WAV_SWL_PER:
            case GRB_WAV_PRIM_DIR:
            case GRB_WAV_PRIM_PER:
            case GRB_WAV_SCDY_DIR:
            case GRB_WAV_SCDY_PER:
            case GRB_WAV_WHITCAP_PROB:
            case GRB_WAV_MAX_DIR:
            case GRB_WAV_MAX_PER:
            case GRB_WAV_MAX_HT:
                waveData = true;
                levelType  = LV_GND_SURF;
                levelValue = 0;
                break;
            default:
                waveData = false;
        }
        if (getLevelType()== LV_GND_SURF) {
            levelValue = 0;
        }
        if (getLevelType()== LV_ABOV_GND && getLevelValue()== 0) {
            levelType  = LV_GND_SURF;
        }
        if (getLevelType()== LV_BLW_SURF && getLevelValue()== 0) {
            levelType  = LV_GND_SURF;
        }
    }
}

//----------------------------------------------------------------------------
// Try to detect ambiguous header from bad grib file providers :(
//----------------------------------------------------------------------------
bool GribRecord::verticalDataAreMirrored() {
    //---------------------------------------------
    // Malformed Maxsea grib file ?
    //---------------------------------------------
    if (    (idCenter==7 && idModel==96 && idGrid==4)   // same ident than NOAA
         || (idCenter==7 && idModel==81 && idGrid==4)	// 2nd ident values
         || (idCenter==7 && idModel==96 && idGrid==3)	// "oceanic" model
         || (idCenter==7 && idModel==88 && idGrid==233)	// "oceanic" model
         || (idCenter==255 && idModel==255 && idGrid==255)	// "oceanic" model: tide current
    ) {
        if ( ! hasDiDj 
            && savXmin < savXmax   
            && savYmin > savYmax
            && Di>0  && Dj>0
            && isScanIpositive
            && !isScanJpositive
           )
        {
            verticalOrientationIsAmbiguous = true;
            return true;
        }
    }
    //---------------------------------------------
    // Malformed Meteorem (Scannav) grib file ?
    //---------------------------------------------
    else if (    (idCenter==59 && idModel==78 && idGrid==255) 
    ) {
        if ( ! hasDiDj 
            && savXmin < savXmax
            && savYmin < savYmax
            && Di>0  && Dj>0
            && isScanIpositive
            && !isScanJpositive
           )
        {
            verticalOrientationIsAmbiguous = true;
            return true;
        }
    }
    else {
        //print ("verticalDataAreMirrored()");
    }
    
    return false;
}

//-------------------------------------------------------------------------------
void GribRecord::print (const char *title)
{
fprintf(stderr,"====== GribRecord %d : %s\n", id, title);
fprintf(stderr,"idCenter=%d idModel=%d idGrid=%d\n", idCenter,idModel,idGrid);
fprintf(stderr,"dataType=%d levelType=%d levelValue=%d\n", dataType, levelType,levelValue);
fprintf(stderr,"hour=%02g  cur=%s  ref=%s\n", (curDate-refDate)/3600.0,strCurDate,strRefDate);
fprintf(stderr,"sav   xmin=%f xmax=%f    ymin=%f ymax=%f   savDi=%f savDj=%f\n", savXmin,savXmax,savYmin,savYmax, savDi,savDj);
fprintf(stderr,"final xmin=%f xmax=%f    ymin=%f ymax=%f\n", xmin,xmax,ymin,ymax);
fprintf(stderr,"Ni=%d Nj=%d    entireWorldInLongitude=%d\n", Ni,Nj, (int)entireWorldInLongitude);
fprintf(stderr,"hasDiDj=%d Di,Dj=(%f %f)\n", hasDiDj, savDi,savDj);
fprintf(stderr,"final     Di,Dj=(%f %f)\n", Di,Dj);
fprintf(stderr,"hasBMS=%d isScanIpositive=%d isScanJpositive=%d isAdjacentI=%d\n",
                       hasBMS, isScanIpositive,isScanJpositive,isAdjacentI );
}

//-------------------------------------------------------------------------------
// Lecture depuis un fichier
//-------------------------------------------------------------------------------
GribRecord::GribRecord (ZUFILE* file, int id_)
{
    id = id_;
    seekStart = zu_tell(file);
    eof     = false;
    knownData = true;
    editionNumber = 0;
    setDuplicated (false);
    dataCenterModel = OTHER_DATA_CENTER;
    ok = readGribSection0_IS (file);
    if (ok) {
        ok = readGribSection1_PDS (file);
        ok = ok && zu_seek(file, fileOffset1+sectionSize1, SEEK_SET) == 0;
    }
    if (ok) {
        ok = readGribSection2_GDS (file);
        ok = ok && zu_seek(file, fileOffset2+sectionSize2, SEEK_SET) == 0;
    }
    if (ok) {
        ok = readGribSection3_BMS (file);
        ok = ok && zu_seek(file, fileOffset3+sectionSize3, SEEK_SET) == 0;
    }
    if (ok) {
        ok = readGribSection4_BDS (file);
        ok = ok && zu_seek(file, fileOffset4+sectionSize4, SEEK_SET) == 0;
    }
    if (ok) {
        ok = readGribSection5_ES (file);
    }
    
    if (ok) {
//        zu_seek (file, seekStart+totalSize, SEEK_SET);
    }
    
    if (ok && hasBMS) { // replace the BMS bits table with a faster bool table
        boolBMStab = new bool [Ni*Nj];
        assert (boolBMStab);
        for (int j=0; j<Nj; j++) {
            for (int i=0; i<Ni; i++) {
                boolBMStab [j*Ni+i] = hasValueInBitBMS (i,j);
            }
        }
    }
    
    checkOrientation ();
    if (ok) {
        grid = std::make_shared<PlateCarree>(Ni, Nj, xmin, ymin, Di, Dj);
        translateDataType ();
        setDataType (dataType);

        entireWorldInLongitude = (fabs(xmax-xmin)>=360.0)||(fabs(xmax-360.0+Di-xmin) < fabs(Di/20));
        //DBG("xmin=%g xmax=%g Di=%g %g entireWorldInLongitude=%d : ", xmin, xmax, Di, 
        //			fabs(xmax-360.0+Di-xmin),(int)entireWorldInLongitude);
        //this->print("");
    }
    else {
        //this->print("");
    }
}
//-------------------------------------------------------------------------------
// Constructeur de recopie
//-------------------------------------------------------------------------------
GribRecord::GribRecord (const GribRecord &rec)
    : RegularGridRecord ()
{
    *this = rec;
    setDuplicated (true);
    // recopie les champs de bits
    if (rec.BMSbits != nullptr) {
        int size = rec.sectionSize3-6;
        this->BMSbits = new zuchar[size];
        assert (this->BMSbits);
        for (int i=0; i<size; i++)
            this->BMSbits[i] = rec.BMSbits[i];
    }
    if (rec.boolBMStab != nullptr) {
        int size = rec.Ni*rec.Nj;
        this->boolBMStab = new bool[size];
        assert (this->boolBMStab);
        for (int i=0; i<size; i++)
            this->boolBMStab[i] = rec.boolBMStab[i];
    }
}
//--------------------------------------------------------------------------
GribRecord::~GribRecord()
{
    delete [] BMSbits;
    delete [] boolBMStab;
}
//------------------------------------------------------------------------------
void  GribRecord::checkOrientation ()
{
    if (!ok || !values || ymin==ymax
        || Ni<=1 || Nj<=1
    ) {
        ok = false;
        return;
    }
    if (xmin==xmax) {
        if (Di >= 0)
            xmin = xmin-360.0;
        else
            xmin = xmin+360.0;
        Di = 360.0/Ni;
    }
        double v;
    if (xmin > xmax) 
    {
        reverseData ('H');
        v=xmin;  xmin=xmax;  xmax=v;
        Di = fabs(Di);
    }
    if (ymin > ymax) 
    {
        //printf("GribRecord::checkOrientation (): ymin>ymax => must reverse data\n");		
        reverseData ('V');
        v=ymin;  ymin=ymax;  ymax=v;
        Dj = fabs(Dj);
    }
    
    while (xmin<=-180) {
        xmin += 360.0;
        xmax += 360.0;
    }
    
    if (verticalDataAreMirrored()) 
    {
        //printf("GribRecord::checkOrientation (): AMBIGUOUS FILE => must reverse data\n");		
        reverseData ('V');
        Dj = fabs(Dj);
    }
}
//------------------------------------------------------------------------------
void GribRecord::reverseData (char orientation) // orientation = 'H' or 'V'
{
    int i, j, i1, j1, i2, j2;
    data_t v;
    bool b;
    data_t *data = values->fixedData ();
    if (orientation == 'H') 
    {
        for (j=0; j<Nj; j++) {
            for (i1=0,i2=Ni-1;  i1<i2;  i1++,i2--) // Reverse line j
            {
                v = data [j*Ni+i1];
                data [j*Ni+i1] = data [j*Ni+i2];
                data [j*Ni+i2] = v;
                if (boolBMStab) {
                    b = boolBMStab [j*Ni+i1];
                    boolBMStab [j*Ni+i1] = boolBMStab [j*Ni+i2];
                    boolBMStab [j*Ni+i2] = b;
                }
            }
        } 
    }
    else if (orientation == 'V') 
    {
        for (i=0; i<Ni; i++) {
            for (j1=0,j2=Nj-1;  j1<j2;  j1++,j2--) // Reverse row i
            {
                v = data [j1*Ni+i];
                data [j1*Ni+i] = data [j2*Ni+i];
                data [j2*Ni+i] = v;
                if (boolBMStab) {
                    b = boolBMStab [j1*Ni+i];
                    boolBMStab [j1*Ni+i] = boolBMStab [j2*Ni+i];
                    boolBMStab [j2*Ni+i] = b;
                }
            }
        }
    }
}	
//------------------------------------------------------------------------------
void  GribRecord::setDataCode(const DataCode &dtc)
{
    dataType = dtc.dataType;
    levelType = dtc.levelType;
    levelValue = dtc.levelValue;
    dataKey = makeKey(dataType, levelType, levelValue);
}
//------------------------------------------------------------------------------
void  GribRecord::setDataType(const zuchar t)
{
    dataType = t;
    dataKey = makeKey(dataType, levelType, levelValue);
}
//------------------------------------------------------------------------------
uint64_t GribRecord::makeKey(int dataType,int levelType,int levelValue)
{
    return (((static_cast<uint64_t>(dataType) << 16) | static_cast<uint64_t>(levelType)) << 32) | levelValue;
}

//-------------------------------------------------------------------------------
// The values that come from the file on demand change on demand too.
//-------------------------------------------------------------------------------
void  GribRecord::addAllData(double val)
{
    const data_t k = val;
    changeAllData ([k] (data_t v) {return v + k;});
}
//-------------------------------------------------------------------------------
void  GribRecord::multiplyAllData(double val)
{
    const data_t k = val;
    changeAllData ([k] (data_t v) {return v * k;});
}
//-------------------------------------------------------------------------------
template <class F>
void  GribRecord::changeAllData (F change)
{
    if (! values)               // only the header is known: see Grib2Record
        return;
    const int size = Ni*Nj;
    if (data_t *data = values->fixedData ()) {
        for (int i=0; i<size; i++)
            if (boolBMStab ? boolBMStab [i] : data [i] != GRIB_NOTDEF)
                data [i] = change (data [i]);
        return;
    }
    values = values->changedBy ([size, change] (data_t *data) {
        for (int i=0; i<size; i++)
            if (data [i] != GRIB_NOTDEF)
                data [i] = change (data [i]);
        return true;
    });
}

//-------------------------------------------------------------------------------
void GribRecord::setValue (int i, int j, double v)
{
    if (i<0 || i>=Ni || j<0 || j>=Nj)
        return;
    if (! values->isFixed ()) {
        const GribValues::Block own = values->copy ();
        if (! own)
            return;
        values = GribValues::fixed (own, Ni, Nj);
    }
    values->fixedData () [j*Ni+i] = v;
}
//-------------------------------------------------------------------------------
void GribRecord::average(const GribRecord &rec)
{

    // for now only average records of same size
    // this : 6-12
    // rec  : 6-9
    // compute average 9-12
    //
    // this : 0-12
    // rec  : 0-11
    // compute average 11-12

    if (rec.values == nullptr || !rec.isOk())
        return;

    if (values == nullptr || !isOk())
        return;

    if (Ni != rec.Ni || Nj != rec.Nj)
        return;

    if (getPeriodP1() != rec.getPeriodP1())
        return;

    double d2 = getPeriodP2() - getPeriodP1();
    double d1 = rec.getPeriodP2() - rec.getPeriodP1();

    if (d2 <= d1)
        return;

    const int size = Ni *Nj;
    double diff = d2 -d1;
    const auto change = [=, other = rec.values] (data_t *data) {
        const GribValues::Block before = other->get ();
        if (! before)
            return false;
        for (int i=0; i<size; i++) {
            if (GribDataIsDef (before [i]) && GribDataIsDef (data [i]))
                data [i] = (data [i]*d2 -before [i]*d1)/diff;
        }
        return true;
    };
    if (values->isFixed ())
        change (values->fixedData ());
    else
        values = values->changedBy (change);
}

//-------------------------------------------------------------------------------
void GribRecord::substract(const GribRecord &rec)
{
    // for now only substract records of same size
    if (rec.values == nullptr || !rec.isOk())
        return;

    if (values == nullptr || !isOk())
        return;

    if (Ni != rec.Ni || Nj != rec.Nj)
        return;

    const int size = Ni *Nj;
    // (GRIB1 has a table of the points with a value)
    const auto change = [size, other = rec.values] (data_t *data, bool *isPresent) {
        const GribValues::Block before = other->get ();
        if (! before)
            return false;
        for (int i=0; i<size; i++) {
            if (before [i] == GRIB_NOTDEF)
                continue;
            if (! GribDataIsDef(data [i])) {
                data [i] = -before [i];
                if (isPresent)
                    isPresent [i] = true;
            }
            else
                data [i] -= before [i];
            if (data [i] < 0.)
                data [i] = 0.;
        }
        return true;
    };
    if (values->isFixed ())
        change (values->fixedData (), boolBMStab);
    else
        values = values->changedBy ([change] (data_t *data) {return change (data, nullptr);});
}
//-------------------------------------------------------------------------------
void GribRecord::combine (const GribRecord &a, const GribRecord &b,
                          std::function<double (double, double)> f)
{
    // A record with the grid of b, for its values at other points
    std::shared_ptr<GribRecord> other;
    if (! a.hasGridOf (b))
        other = std::make_shared<GribRecord> (b);
    const auto make = [=, grid = a.grid, ni = a.Ni, nj = a.Nj,
                       first = a.values, second = b.values, f = std::move (f)] {
        const GribValues::Block va = first->get (), vb = second->get ();
        if (! va || ! vb)
            return GribValues::Block ();
        GribRecord there;
        if (other) {
            there = *other;
            there.BMSbits = nullptr;            // (they are of the other one)
            there.boolBMStab = nullptr;
            there.values = GribValues::fixed (vb, other->Ni, other->Nj);
        }
        const size_t size = size_t (ni) * nj;
        GribValues::Block result (new data_t [size]);
        for (size_t k = 0; k < size; k++) {
            const double x = va [k];
            double y;
            if (! other) {
                y = vb [k];
            }
            else {
                double lon, lat;
                grid->XY2LonLat (int (k % ni), int (k / ni), lon, lat);
                y = there.getInterpolatedValue (lon, lat);
            }
            result [k] = GribDataIsDef (x) && GribDataIsDef (y) ? f (x, y) : GRIB_NOTDEF;
        }
        return result;
    };
    values = GribValues::onDemand (make, a.Ni, a.Nj);
}

//==============================================================
// Lecture des données
//==============================================================
//----------------------------------------------
// SECTION 0: THE INDICATOR SECTION (IS)
//----------------------------------------------
bool GribRecord::readGribSection0_IS (ZUFILE* file) {
    char strgrib[4];
    fileOffset0 = zu_tell(file);

// DBG ("START ftell=%ld %lx", zu_tell (file), zu_tell (file));
    // Cherche le 1er 'G' de 'GRIB'
    strgrib[0] = 'X';
    while ( (zu_read(file, strgrib, 1) == 1)
                &&  (strgrib[0] != 'G') )
    { 
// 		fprintf(stderr,"%02X ", (unsigned char) strgrib[0]);
    }

    if (strgrib[0] != 'G') {
        ok = false;
        eof = true;
        return false;
    }
    if (zu_read(file, strgrib+1, 3) != 3) {
        ok = false;
        eof = true;
        return false;
    }
    if (strncmp(strgrib, "GRIB", 4) != 0)  {
        erreur("readGribSection0_IS(): Unknown file header : %c%c%c%c",
                    strgrib[0],strgrib[1],strgrib[2],strgrib[3]);
        ok = false;
        eof = true;
        return false;
    }
    totalSize = readInt3(file);

    editionNumber = readChar(file);
    if (editionNumber != 1)  {	// 1=GRIB1, 2=GRIB2
        ok = false;
        eof = true;
        return false;
    }

    return true;
} 
//----------------------------------------------
// SECTION 1: THE PRODUCT DEFINITION SECTION (PDS)
//----------------------------------------------
bool GribRecord::readGribSection1_PDS(ZUFILE* file) {
    fileOffset1 = zu_tell(file);
    if (zu_read(file, data1, 28) != 28) {
        ok=false;
        eof = true;
        return false;
    }
    sectionSize1 = makeInt3(data1[0],data1[1],data1[2]);
    tableVersion = data1[3];
    idCenter = data1[4];
    idModel  = data1[5];
    idGrid   = data1[6];
    hasGDS = (data1[7]&128)!=0;
    hasBMS = (data1[7]&64)!=0;

    dataType  = (int) data1[8];	 // octet 9 = parameters and units
    levelType = (int) data1[9];
    levelValue = (int) makeInt2(data1[10],data1[11]);

    refyear   = (data1[24]-1)*100+data1[12];
    refmonth  = data1[13];
    refday    = data1[14];
    refhour   = data1[15];
    refminute = data1[16];

    refDate = UTC_mktime(refyear,refmonth,refday,refhour,refminute,0);
    sprintf(strRefDate, "%04d-%02d-%02d %02d:%02d", refyear,refmonth,refday,refhour,refminute);

    periodP1  = data1[18];
    periodP2  = data1[19];
    timeRange = data1[20];
    periodsec = periodSeconds(data1[17],data1[18],data1[19],timeRange);
    resosec   = resoSecond(data1[17]);
    curDate = UTC_mktime(refyear,refmonth,refday,refhour,refminute,periodsec);

    int decim;
    decim = (int)(((((zuint)data1[26]&0x7F)<<8)+(zuint)data1[27])&0x7FFF);
    if (data1[26]&0x80)
        decim *= -1;
    decimalFactorD = pow(10.0, decim);

    // Controls
    if (! hasGDS) {
        erreur("Record %d: GDS not found",id);
        ok = false;
    }
    if (decimalFactorD == 0) {
        erreur("Record %d: decimalFactorD null",id);
        ok = false;
    }
    return ok;
}
//----------------------------------------------
// SECTION 2: THE GRID DESCRIPTION SECTION (GDS)
//----------------------------------------------
bool GribRecord::readGribSection2_GDS(ZUFILE* file) {
    if (! hasGDS)
        return false;
    fileOffset2 = zu_tell(file);
    sectionSize2 = readInt3(file);  // byte 1-2-3
    NV = readChar(file);			// byte 4
    PV = readChar(file); 			// byte 5
    gridType = readChar(file); 		// byte 6

    if (gridType != 0
            // && gridType != 4
        ) {
        erreur("Record %d: unknown grid type GDS(6) : %d",id,gridType);
        ok = false;
    }

    Ni  = readInt2(file);				// byte 7-8
    Nj  = readInt2(file);				// byte 9-10
    ymin = readSignedInt3(file)/1000.0;	// byte 11-12-13
    xmin = readSignedInt3(file)/1000.0;	// byte 14-15-16
    resolFlags = readChar(file);		// byte 17
    ymax = readSignedInt3(file)/1000.0;	// byte 18-19-20
    xmax = readSignedInt3(file)/1000.0;	// byte 21-22-23
    savXmin = xmin;
    savXmax = xmax;
    savYmin = ymin;
    savYmax = ymax;

    Di  = readSignedInt2(file)/1000.0;	// byte 24-25
    Dj  = readSignedInt2(file)/1000.0;	// byte 26-27
    savDi = Di;
    savDj = Dj;
    
    while ( xmin> xmax   &&  Di >0) {   // horizontal size > 360 °
        xmin -= 360.0;
    }
     while ( xmax> 360) {
        xmin -= 360.0;
        xmax -= 360.0;
    }
    hasDiDj = (resolFlags&0x80) !=0;
    isEarthSpheric = (resolFlags&0x40) ==0;
    isUeastVnorth =  (resolFlags&0x08) ==0;

    scanFlags = readChar(file);			// byte 28
    isScanIpositive = (scanFlags&0x80) ==0;
    isScanJpositive = (scanFlags&0x40) !=0;
    isAdjacentI     = (scanFlags&0x20) ==0;
    
    // 65535 is "not given": the rows do not all have the same length.
    if (Ni<=1 || Nj<=1 || Ni==65535 || Nj==65535
            || (int64_t) Ni*Nj > std::numeric_limits<int>::max()) {
        erreur("Record %d: Ni=%d Nj=%d",id,Ni,Nj);
        ok = false;
    }
    else { 
        Di = (xmax-xmin) / (Ni-1);
        Dj = (ymax-ymin) / (Nj-1);
    }
// printf ("Ni=%d Nj=%d\n", Ni, Nj);
//print ("readGribSection2_GDS");	

    return ok;
}
//----------------------------------------------
// SECTION 3: BIT MAP SECTION (BMS)
//----------------------------------------------
bool GribRecord::readGribSection3_BMS(ZUFILE* file) {
    fileOffset3 = zu_tell(file);
    if (! hasBMS) {
        sectionSize3 = 0;
        return ok;
    }
    sectionSize3 = readInt3(file);
    (void) readChar(file);
    int bitMapFollows = readInt2(file);

    if (bitMapFollows != 0) {
        return ok;
    }
    if (sectionSize3 <= 6) {
        erreur("Record %d: Bad BMS size %d",id, sectionSize3);
        ok = false;
        return ok;
    }
    if (ok && (int64_t) (sectionSize3-6)*8 < (int64_t) Ni*Nj) {
        erreur("Record %d: BMS too short: %d bytes",id, sectionSize3);
        ok = false;
        return ok;
    }
    BMSbits = new zuchar[sectionSize3-6];
    for (zuint i=0; i<sectionSize3-6; i++) {
        BMSbits[i] = readChar(file);
    }
    return ok;
}
//----------------------------------------------
// SECTION 4: BINARY DATA SECTION (BDS)
//----------------------------------------------
bool GribRecord::readGribSection4_BDS(ZUFILE* file) {
    fileOffset4  = zu_tell(file);
    sectionSize4 = readInt3(file);  // byte 1-2-3

    zuchar flags  = readChar(file);			// byte 4
    scaleFactorE = readSignedInt2(file);	// byte 5-6
    refValue     = readFloat4(file);		// byte 7-8-9-10
    nbBitsInPack = readChar(file);			// byte 11
    scaleFactorEpow2 = pow(2,scaleFactorE);
    unusedBitsEndBDS = flags & 0x0F;
    
    isGridData      = (flags&0x80) == 0;
    isSimplePacking = (flags&0x40) == 0;
    isFloatValues   = (flags&0x20) == 0;
    hasAdditionalFlags = (flags&0x10) != 0;

// printf("BDS type=%3d - bits=%02d - level %3d - %d\n", dataType, nbBitsInPack, levelType,levelValue);

    if (! isGridData) {
        erreur("Record %d: need grid data",id);
        ok = false;
    }
    if (! isSimplePacking) {
        erreur("Record %d: need simple packing",id);
        ok = false;
    }
    if (! isFloatValues) {
        erreur("Record %d: need double values",id);
        ok = false;
    }
    if (hasAdditionalFlags) {
        erreur("Record %d: can't process additional flags",id);
        ok = false;
    }

    if (sectionSize4 < 11) {
        erreur("Record %d: Bad BDS size %d",id, sectionSize4);
        ok = false;
    }
    if (nbBitsInPack > 32) {
        erreur("Record %d: can't process %d bits per value",id, nbBitsInPack);
        ok = false;
    }

    if (!ok) {
        return ok;
    }

    // Allocate memory for the data
    const size_t nbPoints = (size_t) Ni*Nj;
    auto ptr = new (std::nothrow) data_t[nbPoints];
    if (ptr == nullptr) {
        erreur("Record %d: out of memory",id);
        ok = false;
        return ok;
    }
    values = GribValues::fixed (GribValues::Block (ptr), Ni, Nj);

    zuint  startbit  = 0;
    int  datasize = sectionSize4-11;
    zuchar *buf = new zuchar[datasize+4]();  // +4 pour simplifier les décalages ds readPackedBits
    
    if (zu_read(file, buf, datasize) != datasize) {
        erreur("Record %d: data read error",id);
        ok = false;
        eof = true;
    }
    if (!ok) {
        delete [] buf;
        return ok;
    }
    

    // Read data in the order given by isAdjacentI. A damaged section can be
    // shorter than what the grid needs: the values it lacks are not defined.
    const zuint nbBits = (zuint) datasize*8;
    const auto isPresent = [&] (int i, int j) {
        return hasValueInBitBMS (i,j) && startbit+nbBitsInPack <= nbBits;
    };
    int i, j;
    zuint x;
    int ind;
    if (isAdjacentI) {
        for (j=0; j<Nj; j++) {
            for (i=0; i<Ni; i++) {
                if (!hasDiDj && !isScanJpositive) {
                    ind = (Nj-1 -j)*Ni+i;
                }
                else {
                    ind = j*Ni+i;
                }
                if (isPresent (i,j)) {
                    x = readPackedBits(buf, startbit, nbBitsInPack);
                    ptr[ind] = (refValue + x*scaleFactorEpow2)/decimalFactorD;
                    startbit += nbBitsInPack;
                }
                else {
                    ptr[ind] = GRIB_NOTDEF;
                }
            }
        }
    }
    else {
        for (i=0; i<Ni; i++) {
            for (j=0; j<Nj; j++) {
                if (!hasDiDj && !isScanJpositive) {
                    ind = (Nj-1 -j)*Ni+i;
                }
                else {
                    ind = j*Ni+i;
                }
                if (isPresent (i,j)) {
                    x = readPackedBits(buf, startbit, nbBitsInPack);
                    startbit += nbBitsInPack;
                    ptr[ind] = (refValue + x*scaleFactorEpow2)/decimalFactorD;
                }
                else {
                    ptr[ind] = GRIB_NOTDEF;
                }
            }
        }
    }

    delete [] buf;
    return ok;
}



//----------------------------------------------
// SECTION 5: END SECTION (ES)
//----------------------------------------------
bool GribRecord::readGribSection5_ES (ZUFILE* file) {
    
// DBG ("7777? ftell=%ld %lx", zu_tell (file), zu_tell (file));

    char str[4];
    if (zu_read(file, str, 4) != 4) {
        DBG("can't read 4 chars");
        ok = false;
        eof = true;
        return false;
    }
    if (strncmp(str, "7777", 4) != 0)  {
        DBG ("Final 7777 not read: %c%c%c%c",str[0],str[1],str[2],str[3]);
        ok = false;
        return false;
    }
    return ok;
}






//==============================================================
// Fonctions utiles
//==============================================================
double GribRecord::readFloat4(ZUFILE* file) {
    unsigned char t[4];
    if (zu_read(file, t, 4) != 4) {
        ok = false;
        eof = true;
        return 0;
    }

    double val;
    int A = (zuint)t[0]&0x7F;
    int B = ((zuint)t[1]<<16)+((zuint)t[2]<<8)+(zuint)t[3];

    val = pow(2,-24)*B*pow(16,A-64);
    if (t[0]&0x80)
        return -val;
    else
        return val;
}
//----------------------------------------------
zuchar GribRecord::readChar(ZUFILE* file) {
    zuchar t;
    if (zu_read(file, &t, 1) != 1) {
        ok = false;
        eof = true;
        return 0;
    }
    return t;
}
//----------------------------------------------
int GribRecord::readSignedInt3(ZUFILE* file) {
    unsigned char t[3];
    if (zu_read(file, t, 3) != 3) {
        ok = false;
        eof = true;
        return 0;
    }
    int val = (((zuint)t[0]&0x7F)<<16)+((zuint)t[1]<<8)+(zuint)t[2];
    if (t[0]&0x80)
        return -val;
    else
        return val;
}
//----------------------------------------------
int GribRecord::readSignedInt2(ZUFILE* file) {
    unsigned char t[2];
    if (zu_read(file, t, 2) != 2) {
        ok = false;
        eof = true;
        return 0;
    }
    int val = (((zuint)t[0]&0x7F)<<8)+(zuint)t[1];
    if (t[0]&0x80)
        return -val;
    else
        return val;
}
//----------------------------------------------
zuint GribRecord::readInt3(ZUFILE* file) {
    unsigned char t[3];
    if (zu_read(file, t, 3) != 3) {
        ok = false;
        eof = true;
        return 0;
    }
    return ((zuint)t[0]<<16)+((zuint)t[1]<<8)+(zuint)t[2];
}
//----------------------------------------------
zuint GribRecord::readInt2(ZUFILE* file) {
    unsigned char t[2];
    if (zu_read(file, t, 2) != 2) {
        ok = false;
        eof = true;
        return 0;
    }
    return ((zuint)t[0]<<8)+(zuint)t[1];
}
//----------------------------------------------
zuint GribRecord::makeInt3(zuchar a, zuchar b, zuchar c) {
    return ((zuint)a<<16)+((zuint)b<<8)+(zuint)c;
}
//----------------------------------------------
zuint GribRecord::makeInt2(zuchar b, zuchar c) {
    return ((zuint)b<<8)+(zuint)c;
}
//-----------------------------[A-----------------
zuint GribRecord::readPackedBits(const zuchar *buf, zuint first, zuint nbBits)
{
    if (nbBits == 0)        // every value is the reference one
        return 0;
    zuint oct = first / 8;
    zuint bit = first % 8;

    zuint val = ((zuint) buf[oct]<<24) + (buf[oct+1]<<16) + (buf[oct+2]<<8) + (buf[oct+3]);
    val = val << bit;
    val = val >> (32-nbBits);
    return val;
}

//----------------------------------------------
void  GribRecord::setRecordCurrentDate (time_t t)
{
    curDate = t;
    struct tm *date = gmtime(&t);
    zuint year   = date->tm_year+1900;
    zuint month  = date->tm_mon+1;
    zuint day    = date->tm_mday;
    zuint hour   = date->tm_hour;
    zuint minute = date->tm_min;
    sprintf(strCurDate, "%04d-%02d-%02d %02d:%02d", year,month,day,hour,minute);
}

//----------------------------------------------
zuint GribRecord::resoSecond(zuchar unit) const {
    zuint res;
    switch (unit) {
        case 0: //	Minute
            res = 60; break;
        case 1: //	Hour
            res = 3600; break;
        case 2: //	Day
            res = 86400; break;
        case 10: //	3 hours
            res = 10800; break;
        case 11: //	6 hours
            res = 21600; break;
        case 12: //	12 hours
            res = 43200; break;
        case 254: // Second
            res = 1; break;
        case 3: //	Month
        case 4: //	Year
        case 5: //	Decade (10 years)
        case 6: //	Normal (30 years)
        case 7: //	Century (100 years)
        default:
            res = 0;
    }
    return res;
}
//----------------------------------------------
zuint GribRecord::periodSeconds(zuchar unit,zuchar P1,zuchar P2,zuchar range) {
    zuint res, dur;
    res = resoSecond(unit);
    if (res == 0) {
        erreur("id=%d: unknown time unit in PDS b18=%d",id,unit);
        res = 0;
        ok = false;
    }
    debug("id=%d: PDS (time range) b21=%d P1=%d P2=%d",id,range,P1,P2);
    dur = 0;
    switch (range) {
        case 0:
            dur = (zuint)P1; break;
        case 1:
            dur = 0; break;
        case 2:
        case 3:
            // dur = ((zuint)P1+(zuint)P2)/2; break;     // TODO
            dur = (zuint)P2; break;
         case 4: // Accumulation (reference time + P1 to reference time + P2) product considered valid at reference time + P2
            dur = (zuint)P2; break;
        case 10: // product valid at reference time + P1
            dur = ((zuint)P1<<8) + (zuint)P2; break;
        default:
            erreur("id=%d: unknown time range in PDS b21=%d",id,range);
            dur = 0;
            ok = false;
    }
    return res*dur;
}

//===============================================================================================
data_t GribRecord::getInterpolatedValue (double lon, double lat, bool interpolate) const
{
    return getInterpolatedValueUsingRegularGrid (lon, lat, interpolate);
}
//--------------------------------------------------------------------------
data_t GribRecord::getValueOnRegularGrid (int i, int j ) const
{
    return getValue (i,j);
}

//--------------------------------------------------------------------------
// Between two times
//--------------------------------------------------------------------------
bool GribRecord::hasGridOf (const GribRecord &rec) const
{
    return Ni == rec.Ni && Nj == rec.Nj && values && rec.values
        && xmin == rec.xmin && xmax == rec.xmax && ymin == rec.ymin && ymax == rec.ymax;
}
bool GribRecord::interpolateInTime (const GribRecord &before, const GribRecord &after, double share)
{
    if (! hasGridOf (before) || ! hasGridOf (after))
        return false;
    static const std::set<int> angles { GRB_WIND_DIR, GRB_CUR_DIR, GRB_WAV_DIR, GRB_WAV_WND_DIR,
                    GRB_WAV_SWL_DIR, GRB_WAV_PRIM_DIR, GRB_WAV_SCDY_DIR, GRB_WAV_MAX_DIR };
    between = std::make_shared<const Between> (Between {
                    angles.count (dataType) ? Between::ANGLE : Between::NUMBER,
                    before.values, after.values, nullptr, nullptr, share });
    return true;
}
bool GribRecord::interpolateWind (bool isEast, const GribRecord &before, const GribRecord &after,
                                  const GribRecord &otherBefore, const GribRecord &otherAfter,
                                  double share)
{
    if (! hasGridOf (before) || ! hasGridOf (after)
            || ! hasGridOf (otherBefore) || ! hasGridOf (otherAfter))
        return false;
    between = std::make_shared<const Between> (Between {
                    isEast ? Between::WIND_EAST : Between::WIND_NORTH,
                    before.values, after.values, otherBefore.values, otherAfter.values, share });
    return true;
}
//--------------------------------------------------------------------------
std::vector<std::shared_ptr<GribValues>> GribRecord::getSources () const
{
    std::vector<std::shared_ptr<GribValues>> sources;
    if (between) {
        for (const auto &source : { between->before, between->after,
                                    between->otherBefore, between->otherAfter })
            if (source)
                sources.push_back (source);
    }
    else if (values)
        sources.push_back (values);
    return sources;
}
//--------------------------------------------------------------------------
void GribRecord::keepAround (double lon, double lat) const
{
    double i, j;
    if (findInGrid (lon, lat, &i, &j))
        for (const auto &source : getSources ())
            source->keepAround (int (floor (i)), int (floor (j)));
}
bool GribRecord::isKeptAround (double lon, double lat) const
{
    double x, y;
    if (! findInGrid (lon, lat, &x, &y))
        return true;
    const int i = int (floor (x)), j = int (floor (y));
    if (! between)
        return values->isKeptAround (i, j);
    for (const auto &source : getSources ())
        if (! source->isKeptAround (i, j))
            return false;
    return true;
}
//--------------------------------------------------------------------------
data_t GribRecord::valueBetween (int index) const
{
    const double a = between->before->at (index);
    const double b = between->after->at (index);
    const double k = between->share;
    if (! GribDataIsDef (a) || ! GribDataIsDef (b))
        return GRIB_NOTDEF;
    if (between->kind == Between::NUMBER)
        return a + k*(b - a);
    if (between->kind == Between::ANGLE) {
        const double turn = std::remainder (b - a, 360);        // the short way
        return std::fmod (a + k*turn + 360, 360);
    }
    const double c = between->otherBefore->at (index);
    const double d = between->otherAfter->at (index);
    if (! GribDataIsDef (c) || ! GribDataIsDef (d))
        return GRIB_NOTDEF;
    using SailRoute::Flow;
    const bool isEast = between->kind == Between::WIND_EAST;
    const Flow wind = SailRoute::windBetween (
                    isEast ? Flow::fromComponents (a, c) : Flow::fromComponents (c, a),
                    isEast ? Flow::fromComponents (b, d) : Flow::fromComponents (d, b), k);
    return isEast ? wind.east : wind.north;
}
