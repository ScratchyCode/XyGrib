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

#ifndef ICONGRID_H
#define ICONGRID_H

#include <cstddef>
#include <vector>

#include "GridWindow.h"

extern "C" {
    #include <grib2.h>
}

//---------------------------------------------------------------------------
// Support for DWD ICON's native (unstructured) grid.
//
// ICON is delivered on an icosahedral grid with a single coordinate pair per
// cell, described by two extra GRIB fields (CLAT / CLON, parameter category
// 191). XyGrib's whole rendering and point-query path expects a regular
// lat/lon grid, so the values are resampled onto one here with a nearest
// neighbour lookup. The lookup is built once per file and cached.
//
// The synthetic grid is south-to-north, west-to-east (GRIB scanning mode 64)
// so the existing Grib2Record template 0 path can consume the resampled
// values unchanged.
//---------------------------------------------------------------------------
class IconGrid
{
    public:
        IconGrid ();

        // Feed the latitude / longitude fields. They arrive as two separate
        // GRIB messages, so each may be set independently.
        void setLatitudes (const std::vector<float>& lat);
        void setLongitudes (const std::vector<float>& lon);

        bool hasCoordinates () const;
        int  cells () const { return srcN; }
        bool isReady () const;

        // Keep only the part of the target grid that covers this area. The
        // cells left are the same as without it. To be called first.
        void setArea (const GeoArea& area);

        // Derive the regular target grid from the coordinate extents. The grid
        // is as fine as the source, or coarser so as to have about maxCells
        // cells at most (0: no limit). False when there is no such grid: no
        // coordinates, or an area outside them.
        bool placeTarget (double maxCells = 0);
        // Does the area contain the whole domain? Known once it is placed.
        bool isWhole () const { return whole; }

        // Place the target grid and build the nearest neighbour map.
        // Idempotent.
        bool buildTarget (double maxCells = 0);

        int    Ni () const { return ni; }
        int    Nj () const { return nj; }
        double xMin () const { return xmin; }
        double yMin () const { return ymin; }
        double xMax () const { return xmax; }
        double yMax () const { return ymax; }
        double Di () const { return di; }
        double Dj () const { return dj; }

        // Resample one field. values has srcN entries in ICON's native order;
        // valid may be null (no bitmap) or point to a 0/1 bitmap of srcN
        // entries. out receives Ni*Nj values in scanning-mode-64 order, with
        // GRIB_NOTDEF where no valid source point can be found.
        void resample (const g2float *values, const g2int *valid, int srcN,
                       std::vector<g2float>& out) const;

    private:
        // KD-tree over the source points as unit vectors on the sphere. This
        // makes the nearest lookup wrap-safe across the antimeridian and
        // avoids special cases at the poles.
        struct KdTree
        {
            std::vector<float> px, py, pz;
            std::vector<int>   order;
            std::vector<int>   left, right;
            std::vector<unsigned char> axis;
            int root = -1;

            bool empty () const { return order.empty (); }
            void clear ();
        };

        std::vector<float> srcLat;
        std::vector<float> srcLon;
        int srcN = 0;

        int    ni = 0, nj = 0;
        double xmin = 0, ymin = 0, xmax = 0, ymax = 0, di = 0, dj = 0;
        double targetSpacing = 0;

        bool    hasArea = false;
        GeoArea area {};
        bool    whole = true;

        bool targetPlaced = false;
        bool targetBuilt = false;
        std::vector<int> mapIndex;      // nearest source point per target cell
        KdTree tree;

        void   forgetTarget ();
        double chooseSpacing () const;
        void   buildTree ();
        int    buildTreeRec (int lo, int hi, int depth);
        void   nearestRec (int node, double tx, double ty, double tz,
                           const g2int *valid, int& bestIdx, double& bestDist) const;
        // Distances are chords of the unit sphere.
        double chordTo (int p, double lat, double lon) const;
        double cellsToChord (double cells) const;      // cells of the target
        // maxDist: 0 for no limit.
        int    nearest (double lat, double lon, const g2int *valid,
                        double maxDist = 0) const;
        // The same among all points, knowing one that is close (or -1).
        int    nearestFrom (int guess, double lat, double lon) const;
};

#endif // ICONGRID_H
