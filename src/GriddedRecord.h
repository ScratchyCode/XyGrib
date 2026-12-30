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

#ifndef GRIDDEDRECORD_H
#define GRIDDEDRECORD_H

#include <cstdio>
#include <cmath>

#include "DataDefines.h"
#include "DataMeteoAbstract.h"
#include "GridType.h"

//====================================================================
class GriddedRecord : public DataRecordAbstract
{
    public:
        GriddedRecord ();
        virtual ~GriddedRecord () {}
        virtual bool isOk () const = 0;

        virtual int  getIdCenter () const = 0;
        virtual int  getIdModel ()  const = 0;
        virtual int  getIdGrid ()   const = 0;
        virtual DataCenterModel getDataCenterModel () {return dataCenterModel;}
        
        virtual bool  isDuplicated ()  const   {return duplicated;}
        virtual void  setDuplicated (bool b)   {duplicated = b;}
        
        virtual bool  isInterpolated ()  const   {return interpolated;}
        virtual void  setInterpolated (bool b)   {interpolated = b;}
        /** Is a point into the covered space ?
        */
        virtual bool isXInMap(double x) const
                        { return entireWorldInLongitude 
                                    || (x>=xmin && x<=xmax); }
        /** Does the grid go around the world? Its columns then wrap: the one
        *   after the last is the first again.
        */
        bool isEntireWorldInLongitude () const {return entireWorldInLongitude;}
        virtual bool isYInMap(double y) const
                        { return y>=ymin && y<=ymax; }
        virtual bool isPointInMap(double x, double y) const
                        { return isXInMap(x) && isYInMap(y); }

        virtual data_t  getInterpolatedValue (
                            double px, double py,
                            bool interpolate=true ) const = 0;
                                
        /** Grid type.
        */
        virtual bool isRegularGrid () const = 0;
        
        /** All records must have (or simulate) a rectangular regular grid.
        */ 
        virtual data_t getValueOnRegularGrid ( 
                                int i, int j ) const = 0;
        virtual data_t  getInterpolatedValueUsingRegularGrid (
                                double px, double py,
                                bool interpolateValues) const;
                        
        /** Position of a point in the grid, in cells. False: outside.
        *   isBeyondLast: after the last column of a grid that goes around the world.
        */
        bool   findInGrid (double lon, double lat, double *i, double *j,
                           bool *isBeyondLast = nullptr) const;
        /** For those who need this record only near some points: the values around them
        *   stay in memory, the rest of the map is not needed. See GribValues.
        */
        virtual void keepAround (double /*lon*/, double /*lat*/) const {}
        virtual bool isKeptAround (double /*lon*/, double /*lat*/) const {return true;}

        virtual int     getNi () const = 0;
        virtual int     getNj () const = 0;
        virtual double  getDeltaX () const = 0;
        virtual double  getDeltaY () const = 0;
        virtual void getXY(int i, int j, double *lon, double *lat) const = 0;
        virtual void lonLat2XY(double lon, double lat, double *x, double *y) const = 0;
                                
        virtual int    getTotalNumberOfPoints ()  const = 0;
        virtual double getAveragePointsDensity () const = 0;
        
        virtual double  getXmin () const {return xmin;}
        virtual double  getXmax () const {return xmax;}
        virtual double  getYmin () const {return ymin;}
        virtual double  getYmax () const {return ymax;}
        virtual double  getWidth () const {return xmax-xmin;}
        virtual double  getHeight () const {return ymax-ymin;}
        
        bool   entireWorldInLongitude;

    protected:
        double xmin{0},xmax{0}, ymin{0},ymax{0};
        DataCenterModel    dataCenterModel;
    private:
        bool   duplicated{false};
        bool   interpolated{false};
};



#endif
