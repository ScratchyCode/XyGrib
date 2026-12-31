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

#ifndef GRIBRECORD_H
#define GRIBRECORD_H

#include <iostream>
#include <cmath>
#include <stdint.h>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "zuFile.h"
#include "GribValues.h"
#include "RegularGridded.h"

#define DEBUG_INFO    false
#define DEBUG_ERROR   false
#define debug(format, ...)  {if(DEBUG_INFO)  {fprintf(stderr,format,__VA_ARGS__);fprintf(stderr,"\n");}}
#define erreur(format, ...) {if(DEBUG_ERROR) {fprintf(stderr,"ERROR: ");fprintf(stderr,format,__VA_ARGS__);fprintf(stderr,"\n");}}

using zuint = uint32_t;
using zuchar = uint8_t;

//----------------------------------------------
class GribRecord : public RegularGridRecord  
{
    public:
        GribRecord () = default;
        // Without its values: the message is checked all the same, up to its end, and then
        // setValues () has to say where they are.
        GribRecord (ZUFILE* file, int id_, bool withValues=true);
        // The same values: they are in memory once.
        GribRecord (const GribRecord &rec);
        GribRecord &operator= (const GribRecord &rec) = default;

        // Keeps one point out of several, in both directions, when the grid has more than
        // maxCells of them (0: no limit).
        void   thin (double maxCells);

        void   addAllData(double k);
        void   multiplyAllData(double k);
        void   substract(const GribRecord &rec);
        void   average(const GribRecord &rec);

        // Its values, see GribValues: read or calculated when somebody asks for them.
        const std::shared_ptr<GribValues> &getValues () const   {return values;}
        void   setValues (std::shared_ptr<GribValues> newValues) {values = std::move (newValues);}
        // The ones it takes its values from: more than one between two times.
        std::vector<std::shared_ptr<GribValues>> getSources () const;
        // The values become f (value of a, value of b) at every point, when they are needed.
        // The grid is the one of a, b can have another.
        void   combine (const GribRecord &a, const GribRecord &b,
                        std::function<double (double, double)> f);
        // See GribValues::keepAround.
        void   keepAround (double lon, double lat) const override;
        bool   isKeptAround (double lon, double lat) const override;

        bool  isOk ()  const override {return ok;}
        bool  isDataKnown ()  const {return knownData;}
        int   getId ()  const   	{return id;}
        bool  isOrientationAmbiguous () const 
                        {return verticalOrientationIsAmbiguous;}
        bool  isWaveData () 
                        {return waveData;}
        //-----------------------------------------
        DataCode getDataCode () const
                        { return DataCode(dataType,levelType,levelValue); }
        void    setDataCode(const DataCode &dtc);
        zuchar  getDataType() const     { return dataType; }
        void    setDataType(const zuchar t);

        zuchar  getLevelType() const   { return levelType; }
        zuint   getLevelValue() const  { return levelValue; }

        //-----------------------------------------
        void    translateDataType();  // adapte les codes des différents centres météo
        //-----------------------------------------

        int  getIdCenter() const override { return idCenter; }
        int  getIdModel()  const override { return idModel; }
        int  getIdGrid()   const override { return idGrid; }

        //-----------------------------------------
        uint64_t getKey() const  { return dataKey; }
        static uint64_t makeKey(int dataType,int levelType,int levelValue);

        //-----------------------------------------
        int    getPeriodP1() const  { return periodP1; }
        int    getPeriodP2() const  { return periodP2; }
        zuchar getTimeRange() const { return timeRange; }
        zuint  getPeriodSec() const { return periodsec; }
        zuint  getResoSec() const { return resosec; }

        // Nombre de points de la grille
        int     getNi() const override { return Ni; }
        int     getNj() const override { return Nj; }
        double  getDi() const    { return Di; }
        double  getDj() const    { return Dj; }
        double  getDeltaX() const override { return Di; }
        double  getDeltaY() const override { return Dj; }
        
        int    getTotalNumberOfPoints ()  const override
                        { return ok ? Ni*Nj : 0; }
        double getAveragePointsDensity () const override
                        { return ok ? Ni*Nj/((xmax-xmin)*(-ymin)) : 0; }

        // coordonnées d'un point de la grille
        void getXY(int i, int j, double *lon, double *lat) const override {
                if (!ok) {
                    *lon = GRIB_NOTDEF;
                    *lat = GRIB_NOTDEF;
                    return;
                }
                grid->XY2LonLat(i, j, *lon, *lat);
            }

        virtual void lonLat2XY(double lon, double lat, double *x, double *y) const override {
                grid->lonLat2XY(lon, lat, *x, *y);
            }

        // Valeur pour un point de la grille
        data_t getValue (int i, int j) const 
                            {
                                // No gap between the last column of a global
                                // grid and the first one.
                                if ((i < 0 || i >= Ni) && entireWorldInLongitude && Ni > 0)
                                    i = ((i % Ni) + Ni) % Ni;
                                if (! ok || i < 0 || i >= Ni || j < 0 || j >= Nj)
                                    return GRIB_NOTDEF;
                                return between ? valueBetween (j*Ni+i) : values->at (j*Ni+i);
                            }

        // This record, a copy of the one after, becomes the one at a time between the two:
        // share is 0 at the time of the one before, 1 at that of the one after. The values
        // are calculated when they are asked: they take no memory. The components of a wind
        // need the other component too, see SailRoute::windBetween.
        // False: the grids are not the same, nothing is done.
        bool interpolateInTime (const GribRecord &before, const GribRecord &after, double share);
        bool interpolateWind (bool isEast, const GribRecord &before, const GribRecord &after,
                              const GribRecord &otherBefore, const GribRecord &otherAfter,
                              double share);
        // About the hours before its time (a mean, a total, an extreme), not that moment
        bool isAboutAPeriod () const {return timeRange >= 2 && timeRange <= 5;}
        
        // Valeur pour un point quelconque
        data_t  getInterpolatedValue (
                            double px, double py,
                            bool interpolate=true ) const override;
         
        data_t getValueOnRegularGrid ( int i, int j ) const override;


        // (for this record, and for the copies made after)
        void setValue (int i, int j, double v);

        // La valeur est-elle définie (grille à trous) ?
        inline bool   hasValue (int i, int j) const;

        // Date de référence (création du fichier)
        time_t getRecordRefDate () const override { return refDate; }

        // Date courante des prévisions
        time_t getRecordCurrentDate () const override { return curDate; }
        void  setRecordCurrentDate (time_t t)   { curDate = t; }
        
        bool  isEof () const   {return eof;};

    protected:
        struct Between
        {
            enum Kind {NUMBER, ANGLE, WIND_EAST, WIND_NORTH} kind;
            std::shared_ptr<GribValues> before, after, otherBefore, otherAfter;
            double share;
        };
        std::shared_ptr<const Between> between{};
        data_t  valueBetween (int index) const;
        bool    hasGridOf (const GribRecord &rec) const;
        template <class F> void changeAllData (F change);
        void    geopotentialToHeight ();
        bool    isAroundTheWorld () const
                    {return fabs(xmax-xmin)>=360.0 || fabs(xmax-360.0+Di-xmin) < fabs(Di/20);}
        std::shared_ptr<GridType> grid{};
        int    id{0};      // unique identifiant
        bool   ok{false};    // validité des données
        bool   knownData{false}; 	// type de donnée connu
        bool   waveData{false};
        
        bool   eof{false};   // fin de fichier atteinte lors de la lecture
        uint64_t dataKey{0};

        //---------------------------------------------
        // SECTION 0: THE INDICATOR SECTION (IS)
        //---------------------------------------------
        int64_t fileOffset0{0};
        int64_t seekStart{0};
        zuint  totalSize{0};
        zuchar editionNumber{0};
        // SECTION 1: THE PRODUCT DEFINITION SECTION (PDS)
        int64_t fileOffset1{0};
        zuint  sectionSize1{0};
        zuchar tableVersion{0};
        zuchar data1[28] {};
        zuchar idCenter{0};
        zuchar idModel{0};
        zuchar idGrid{0};
        int  dataType{0};   // octet 9 = parameters and units
        int  levelType{0};
        int  levelValue{0};
        bool   hasGDS{false};
        bool   hasBMS{false};
        zuint  refyear{0}, refmonth{0}, refday{0}, refhour{0}, refminute{0};
        zuchar periodP1{0}, periodP2{0};
        zuchar timeRange{255};
        zuint  resosec{0};   // period resolution in second
        zuint  periodsec{0}; // seconds from reference time
        time_t refDate{0};   // Reference date
        time_t curDate{0};   // Current date
        double  decimalFactorD{1};
        // SECTION 2: THE GRID DESCRIPTION SECTION (GDS)
        int64_t fileOffset2{0};
        zuint  sectionSize2{0};
        zuchar NV{0}, PV{0};
        zuchar gridType{0};
        int    Ni{0}, Nj{0};
        double Di{0}, Dj{0};
        zuchar resolFlags{0}, scanFlags{0};
        bool  hasDiDj{false};
        bool  isEarthSpheric{false};
        bool  isUeastVnorth{false};
        bool  isScanIpositive{false};
        bool  isScanJpositive{false};
        bool  isAdjacentI{false};
        // SECTION 3: BIT MAP SECTION (BMS)
        int64_t fileOffset3{0};
        zuint  sectionSize3{0};
        std::vector<zuchar> BMSbits;        // while it is read
        // SECTION 4: BINARY DATA SECTION (BDS)
        int64_t fileOffset4{0};
        zuint  sectionSize4{0};
        zuchar unusedBitsEndBDS{0};
        bool  isGridData{false};          // not spherical harmonics
        bool  isSimplePacking{false};
        bool  isFloatValues{false};
        bool   hasAdditionalFlags{false};
        int   scaleFactorE{0};
        double scaleFactorEpow2{1};
        double refValue{0};
        zuint  nbBitsInPack{0};
        std::shared_ptr<GribValues> values;
        // SECTION 5: END SECTION (ES)

        //---------------------------------------------
        // Lecture des données
        //---------------------------------------------
        bool readGribSection0_IS (ZUFILE* file);
        bool readGribSection1_PDS(ZUFILE* file);
        bool readGribSection2_GDS(ZUFILE* file);
        bool readGribSection3_BMS(ZUFILE* file);
        bool readGribSection4_BDS(ZUFILE* file, bool withValues);
        bool readGribSection5_ES (ZUFILE* file);

        //---------------------------------------------
        // Fonctions utiles
        //---------------------------------------------
        zuchar readChar(ZUFILE* file);
        int    readSignedInt3(ZUFILE* file);
        int    readSignedInt2(ZUFILE* file);
        zuint  readInt2(ZUFILE* file);
        zuint  readInt3(ZUFILE* file);
        double readFloat4(ZUFILE* file);

        zuint  readPackedBits(const zuchar *buf, zuint first, zuint nbBits);
        zuint  makeInt3(zuchar a, zuchar b, zuchar c);
        zuint  makeInt2(zuchar b, zuchar c);

        inline bool   hasValueInBitBMS (int i, int j) const;
        zuint  resoSecond(zuchar unit) const;
        zuint  periodSeconds(zuchar unit, zuchar P1, zuchar P2, zuchar range);

        void   checkOrientation ();
        void   reverseData (char orientation); // orientation = 'H' or 'V'
        bool   verticalDataAreMirrored ();
        
        // original values (to detect ambiguous headers)
        double savXmin{0},savXmax{0}, savYmin{0},savYmax{0};
        double savDi{0}, savDj{0};
        bool   verticalOrientationIsAmbiguous{false};
};

//==========================================================================
inline bool   GribRecord::hasValue (int i, int j) const
{
    static_assert((double)GRIB_NOTDEF == (float)GRIB_NOTDEF, "float double GRIB_NOTDEF not the same");
    static_assert((int)GRIB_NOTDEF == (float)GRIB_NOTDEF, "float int GRIB_NOTDEF not the same");
    if (entireWorldInLongitude) {
        while (i>=Ni)
            i -= Ni;
        while (i<0)
            i += Ni;
    }
    if (!ok) {
        return false;
    }
    if (i<0 || j<0 || i>=Ni || j>=Nj) {
        return false;
    }
    return values->at (j*Ni+i) != GRIB_NOTDEF;
}
//-----------------------------------------------------------------
inline bool   GribRecord::hasValueInBitBMS (int i, int j) const
{
    // is data present in BMS ?
    if (entireWorldInLongitude) {
        while (i>=Ni)
            i -= Ni;
        while (i<0)
            i += Ni;
    }
    if (!ok) {
        return false;
    }
    if (BMSbits.empty ()) {
        return true;
    }
    int bit;
    if (isAdjacentI) {
        bit = j*Ni + i;
    }
    else {
        bit = i*Nj + j;
    }
    zuchar c = BMSbits[bit/8];
    zuchar m = (zuchar)128 >> (bit % 8);
    return (m & c) != 0;
}

#endif



