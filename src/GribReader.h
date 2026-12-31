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

/*************************
Lecture mise en mémoire d'un fichier GRIB

*************************/

#ifndef GRIBREADER_H
#define GRIBREADER_H
#include <cstdint>
#include <memory>

#include "RegularGridded.h"
#include "GribRecord.h"
#include "Grib2Record.h"
#include "LongTaskMessage.h"
#include "zuFile.h"
extern "C" {
    #include <grib2.h>
}

class GribFile;
class GribHeaderReader;

//===============================================================
class GribReader : public RegularGridReader, public LongTaskMessage
{
    public:
        GribReader ();
        ~GribReader ();
        
        void  openFile (const QString &fname, int nbrecs);

        // The fields of one GRIB2 message, as they are written in it: nothing is
        // calculated from the others, a precipitation is the total of its period.
        static std::vector<std::unique_ptr<GribRecord>> recordsOfMessage (
                                                    std::vector<unsigned char> message);
        
        FileDataType getReaderFileDataType () override 
                    {return DATATYPE_GRIB;};

        int  getNumberOfGribRecords (DataCode dtc);
        int  getTotalNumberOfGribRecords ();
        
        GribRecord * getFirstGribRecord ();
        GribRecord * getFirstGribRecord (DataCode dtc);
        
        time_t  getFirstRefDate () override;
        time_t  getRefDateForData (const DataCode &dtc) override;
        time_t  getRefDateForDataCenter (const DataCenterModel &dcm) override;
        
        GriddedRecord *getFirstRecord () override 
                            {return getFirstGribRecord();};
        
        GribRecord *getRecord (DataCode dtc, time_t date) override;
        
        
        // Value at a point for an existing date
        double getDateInterpolatedValue (
                            DataCode dtc, double px, double py, time_t date) override;
        
        // Value at a point for a date between 2 existing dates
        double  get2DatesInterpolatedValue (
                            DataCode dtc, double px, double py, time_t date);

        int	   getDewpointDataStatus (int levelType,int levelValue);

        // Rectangle de la zone couverte par les données
        bool getZoneExtension (double *x0,double *y0, double *x1,double *y1) override;

        enum GribFileDataStatus {
                DATA_IN_FILE, NO_DATA_IN_FILE, COMPUTED_DATA
        };

        void  computeAccumulationRecords ();
        void  computeAccumulationRecords (DataCode dtc);

        void  copyFirstCumulativeRecord   ();
        void  removeFirstCumulativeRecord ();
        void  copyFirstCumulativeRecord   (DataCode dtc);
        void  removeFirstCumulativeRecord (DataCode dtc);

        void  copyMissingWaveRecords   ();
        void  removeMissingWaveRecords ();

        bool hasAltitudeData () const override  {return hasAltitude;}
        bool    hasAmbiguousHeader () override  {return ambiguousHeader;}
        
        void   interpolateMissingRecords ();
        void   removeInterpolateRecords ();

        // 0: it is not a GRIB file. (The number is for the compressed ones: 1 for the others)
        int countGribRecords (ZUFILE *f);

        void loadAhead (time_t date, uint32_t moment) override;

        // The file that the maps are read from while they are shown: it tells the problems.
        const GribFile *getFile () const {return gribFile.get ();}

    protected:
        ZUFILE *file{};
        void clean_vector(std::vector<GribRecord *> &ls);
        void clean_all_vectors();
        void createListDates ();
        //void removeRecordInMap (GribRecord *rec);
        void computeMissingData ();   // RH DewPoint ThetaE
        void analyseRecords ();
        void computeSumRecords ();
        void mergeRecords (int type1, int type2, int result,
                           double (*merge) (double, double));
        void removeRecords (const DataCode &dtc);
        void fillMissingRecords (DataCode dtc);

        int seekgb_zu (
                ZUFILE *lugb, g2int iseek, g2int mseek, g2int *lskip, g2int *lgrib);
        
    private:
        bool checkAndStoreRecordInMap (GribRecord *rec);
        bool storeRecordInMap (GribRecord *rec);
        void readGribFileContent (int nbrecs);
        void readGrib2Message (std::vector<unsigned char> &message);
        void storeGrib1Record (std::unique_ptr<GribRecord> record);
        void storeGrib2Record (std::unique_ptr<GribRecord> record);
        void readCompressedFile (int nbrecs);
        void indexFile ();
        void indexGrib1Message (int id, int64_t position, int64_t length);
        void indexGrib2Message (GribHeaderReader &header, int64_t position, int64_t length);

        std::vector<std::shared_ptr<GribRecord>> * getListOfGribRecords (DataCode dtc);
        int	   dewpointDataStatus;
        bool   hasAltitude;
        bool   ambiguousHeader;

        // DWD ICON native-grid support: CLAT/CLON are captured as they are
        // read and every template-101 field is resampled onto a regular grid,
        // that is in the GribFile.
        std::shared_ptr<GribFile>  gribFile;
        std::shared_ptr<GribStore> store;       // the maps in memory
        time_t   dateDrawn = 0;
        double   maxCells = 0;  // of a grid, so that a compressed file fits in memory
        
        std::map <uint64_t, std::vector<std::shared_ptr<GribRecord>>* >  mapGribRecords;

        void   openFilePriv (const QString& fname, int nbrecs);
        
        std::vector<std::shared_ptr<GribRecord>> *  getFirstNonEmptyList();
        
        double   computeDewPoint (double lon, double lat, time_t date);
        double   computeHumidRel (double lon, double lat, time_t date);

        // Interpolation entre 2 GribRecord
        double 	get2GribsInterpolatedValueByDate (
                                    double px, double py, time_t date,
                                    GribRecord *before, GribRecord *after);
        // Détermine les GribRecord qui encadrent une date
        void 	findGribsAroundDate (DataCode dtc, time_t date,
                                    GribRecord **before, GribRecord **after);
};


#endif
