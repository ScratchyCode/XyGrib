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

#include "IconGrid.h"
#include "DataDefines.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numeric>

namespace {

const double DEG2RAD = M_PI / 180.0;

inline void toUnitVector (double lat, double lon,
                          double& x, double& y, double& z)
{
    const double la = lat * DEG2RAD;
    const double lo = lon * DEG2RAD;
    const double cl = std::cos (la);
    x = cl * std::cos (lo);
    y = cl * std::sin (lo);
    z = std::sin (la);
}

// Nice target spacings, smallest first: the first one that is not finer than
// the source keeps its details without storing the same cell several times.
// For ICON, ICON-EU and ICON-D2 they are those of DWD's own regular grids:
// 0.125, 0.0625 and 0.02 degrees.
const double kNiceSpacing[] = {
    0.01, 0.02, 0.025, 0.03125, 0.05, 0.0625, 0.125, 0.25, 0.5, 1.0
};

} // namespace

//---------------------------------------------------------------------------
IconGrid::IconGrid ()
{
}

void IconGrid::KdTree::clear ()
{
    px.clear (); py.clear (); pz.clear ();
    order.clear (); left.clear (); right.clear (); axis.clear ();
    root = -1;
}

void IconGrid::forgetTarget ()
{
    targetPlaced = false;
    targetBuilt = false;
    mapIndex.clear ();
    tree.clear ();
    ni = nj = 0;
}

void IconGrid::setArea (const GeoArea& newArea)
{
    area = newArea;
    hasArea = true;
    forgetTarget ();
}

void IconGrid::setLatitudes (const std::vector<float>& lat)
{
    if (lat.size () != srcLat.size ())
        forgetTarget ();        // a new domain
    srcLat = lat;
    for (float &v : srcLat)         // damaged values are left out
        if (! (std::fabs (v) <= 90.01f))
            v = std::numeric_limits<float>::quiet_NaN ();
    srcN = (int)srcLat.size ();
}

void IconGrid::setLongitudes (const std::vector<float>& lon)
{
    if (lon.size () != srcLon.size ())
        forgetTarget ();
    srcLon = lon;
    for (float &v : srcLon)
        if (! (std::fabs (v) <= 360.01f))
            v = std::numeric_limits<float>::quiet_NaN ();
    srcN = (int)srcLon.size ();
}

bool IconGrid::hasCoordinates () const
{
    return srcN > 0 && srcLat.size () == srcLon.size ();
}

bool IconGrid::isReady () const
{
    return targetBuilt && ni >= 2 && nj >= 2
        && mapIndex.size () == (size_t)ni * (size_t)nj;
}

double IconGrid::chooseSpacing () const
{
    double laMin = 90.0, laMax = -90.0;
    double loMin = 180.0, loMax = -180.0;
    for (int i = 0; i < srcN; i++) {
        const double la = srcLat[i];
        const double lo = srcLon[i];
        if (! std::isfinite (la) || ! std::isfinite (lo))
            continue;
        laMin = std::min (laMin, la);
        laMax = std::max (laMax, la);
        loMin = std::min (loMin, lo);
        loMax = std::max (loMax, lo);
    }

    double lonSpan = std::max (0.001, loMax - loMin);
    if (lonSpan > 300.0)
        lonSpan = 360.0;

    // Square degrees on the sphere: the whole globe has 41253 of them.
    const double height = std::sin (laMax * DEG2RAD) - std::sin (laMin * DEG2RAD);
    const double sphereArea = lonSpan * std::max (1e-6, height / DEG2RAD);
    const double density = std::sqrt (sphereArea / std::max (1, srcN));

    for (size_t i = 0; i < sizeof (kNiceSpacing) / sizeof (kNiceSpacing[0]); i++) {
        // a little tolerance: the bounding box is not exactly the domain
        if (kNiceSpacing[i] >= 0.95 * density)
            return kNiceSpacing[i];
    }
    return kNiceSpacing[sizeof (kNiceSpacing) / sizeof (kNiceSpacing[0]) - 1];
}

void IconGrid::buildTree ()
{
    tree.clear ();
    if (srcN <= 0)
        return;

    tree.px.resize (srcN);
    tree.py.resize (srcN);
    tree.pz.resize (srcN);
    for (int i = 0; i < srcN; i++) {
        // a point without its place goes to the centre, far from every other one
        double x = 0, y = 0, z = 0;
        if (std::isfinite (srcLat[i]) && std::isfinite (srcLon[i]))
            toUnitVector (srcLat[i], srcLon[i], x, y, z);
        tree.px[i] = (float)x;
        tree.py[i] = (float)y;
        tree.pz[i] = (float)z;
    }

    tree.order.resize (srcN);
    std::iota (tree.order.begin (), tree.order.end (), 0);
    tree.left.assign (srcN, -1);
    tree.right.assign (srcN, -1);
    tree.axis.assign (srcN, 0);
    tree.root = buildTreeRec (0, srcN, 0);
}

int IconGrid::buildTreeRec (int lo, int hi, int depth)
{
    if (lo >= hi)
        return -1;

    const int axisIdx = depth % 3;
    const int mid = lo + (hi - lo) / 2;

    std::vector<int>& ord = tree.order;
    const std::vector<float>& arr =
            axisIdx == 0 ? tree.px : (axisIdx == 1 ? tree.py : tree.pz);

    std::nth_element (ord.begin () + lo, ord.begin () + mid, ord.begin () + hi,
                      [&arr] (int a, int b) { return arr[a] < arr[b]; });

    tree.axis[mid]   = (unsigned char)axisIdx;
    tree.left[mid]   = buildTreeRec (lo, mid, depth + 1);
    tree.right[mid]  = buildTreeRec (mid + 1, hi, depth + 1);
    return mid;
}

void IconGrid::nearestRec (int node, double tx, double ty, double tz,
                           const g2int *valid,
                           int& bestIdx, double& bestDist) const
{
    if (node < 0)
        return;

    const int p = tree.order[node];
    const double dx = (double)tree.px[p] - tx;
    const double dy = (double)tree.py[p] - ty;
    const double dz = (double)tree.pz[p] - tz;
    const double d2 = dx * dx + dy * dy + dz * dz;

    if ((! valid || valid[p]) && d2 < bestDist) {
        bestDist = d2;
        bestIdx  = p;
    }

    const int axisIdx = tree.axis[node];
    const double coord =
            axisIdx == 0 ? tree.px[p] : (axisIdx == 1 ? tree.py[p] : tree.pz[p]);
    const double target = axisIdx == 0 ? tx : (axisIdx == 1 ? ty : tz);
    const double diff = target - coord;

    const int nearChild = diff < 0 ? tree.left[node] : tree.right[node];
    const int farChild  = diff < 0 ? tree.right[node] : tree.left[node];

    nearestRec (nearChild, tx, ty, tz, valid, bestIdx, bestDist);
    if (diff * diff < bestDist)
        nearestRec (farChild, tx, ty, tz, valid, bestIdx, bestDist);
}

double IconGrid::chordTo (int p, double lat, double lon) const
{
    double x, y, z;
    toUnitVector (lat, lon, x, y, z);
    x -= tree.px[p];
    y -= tree.py[p];
    z -= tree.pz[p];
    return std::sqrt (x*x + y*y + z*z);
}

double IconGrid::cellsToChord (double cells) const
{
    return cells * targetSpacing * DEG2RAD;
}

int IconGrid::nearest (double lat, double lon, const g2int *valid,
                       double maxDist) const
{
    if (tree.empty ())
        return -1;

    double tx, ty, tz;
    toUnitVector (lat, lon, tx, ty, tz);

    int bestIdx = -1;
    double bestDist = maxDist > 0 ? maxDist * maxDist
                                  : std::numeric_limits<double>::max ();
    nearestRec (tree.root, tx, ty, tz, valid, bestIdx, bestDist);
    return bestIdx;
}

int IconGrid::nearestFrom (int guess, double lat, double lon) const
{
    if (guess < 0)
        return nearest (lat, lon, nullptr);

    double tx, ty, tz, x, y, z;
    toUnitVector (lat, lon, tx, ty, tz);
    toUnitVector (srcLat[guess], srcLon[guess], x, y, z);
    int bestIdx = guess;
    // slightly more: the tree has its coordinates in single precision
    double bestDist = ((x-tx)*(x-tx) + (y-ty)*(y-ty) + (z-tz)*(z-tz)) * 1.0001;
    nearestRec (tree.root, tx, ty, tz, nullptr, bestIdx, bestDist);
    return bestIdx;
}

bool IconGrid::placeTarget (double maxCells)
{
    if (! hasCoordinates ())
        return false;
    if (targetPlaced)
        return ni > 0;

    double laMin = 90.0, laMax = -90.0;
    double loMin = 180.0, loMax = -180.0;
    for (int i = 0; i < srcN; i++) {
        const double la = srcLat[i];
        const double lo = srcLon[i];
        if (! std::isfinite (la) || ! std::isfinite (lo))
            continue;
        laMin = std::min (laMin, la);
        laMax = std::max (laMax, la);
        loMin = std::min (loMin, lo);
        loMax = std::max (loMax, lo);
    }
    if (laMin > laMax || loMin > loMax)
        return false;

    const bool globalLon = (loMax - loMin) > 300.0;

    double spacing = chooseSpacing ();
    if (! (spacing > 0.0))
        return false;
    if (maxCells > 0) {
        const double lonSpan = globalLon ? 360.0 : loMax - loMin;
        spacing = std::max (spacing,
                            std::sqrt ((laMax - laMin) * lonSpan / maxCells));
    }

    if (globalLon) {
        // Cover the full circle with cell-centre coordinates, duplicating
        // neither seam.  Keep xmin strictly greater than -180: Grib2Record
        // shifts any grid whose xmin <= -180 by +360, which would move half
        // the globe off-screen and centre the map on the Pacific.
        ni = (int)std::llround (360.0 / spacing);
        if (ni < 2) ni = 2;
        di = 360.0 / ni;
        xmin = -180.0 + 0.5 * di;
        xmax = xmin + (ni - 1) * di;

        ymin = -90.0;
        ymax = 90.0;
        nj = (int)std::llround (180.0 / spacing) + 1;
        if (nj < 2) nj = 2;
        dj = (ymax - ymin) / (nj - 1);
    }
    else {
        xmin = std::floor (loMin / spacing) * spacing;
        xmax = std::ceil  (loMax / spacing) * spacing;
        ni = (int)std::llround ((xmax - xmin) / spacing) + 1;
        if (ni < 2) ni = 2;
        di = (xmax - xmin) / (ni - 1);

        ymin = std::floor (laMin / spacing) * spacing;
        ymax = std::ceil  (laMax / spacing) * spacing;
        nj = (int)std::llround ((ymax - ymin) / spacing) + 1;
        if (nj < 2) nj = 2;
        dj = (ymax - ymin) / (nj - 1);
    }

    targetSpacing = spacing;
    targetPlaced = true;
    whole = true;
    if (hasArea) {
        const GridSpan columns = columnsCovering (xmin, di, ni, globalLon,
                                                  area.west, area.east);
        const GridSpan rows = pointsCovering (ymin, dj, nj,
                                              area.south, area.north);
        whole = columns.count == ni && rows.count == nj;
        if (columns.count == 0 || rows.count == 0) {
            ni = nj = 0;
            return false;
        }
        xmin += columns.first * di;
        ymin += rows.first * dj;
        ni = columns.count;
        nj = rows.count;
        xmax = xmin + (ni - 1) * di;
        ymax = ymin + (nj - 1) * dj;
    }
    return true;
}

bool IconGrid::buildTarget (double maxCells)
{
    if (targetBuilt)
        return true;
    if (! placeTarget (maxCells))
        return false;

    buildTree ();

    mapIndex.assign ((size_t)ni * (size_t)nj, -1);
    for (int j = 0; j < nj; j++) {
        const double lat = ymin + j * dj;
        int idx = -1;
        for (int i = 0; i < ni; i++) {
            const double lon = xmin + i * di;
            // the neighbour's point is a good start and saves half the time
            idx = nearestFrom (idx, lat, lon);
            // Nothing out of the domain, which is not a rectangle for all
            // models; but its borders have to reach those of the grid.
            if (idx >= 0 && chordTo (idx, lat, lon) <= cellsToChord (4))
                mapIndex[(size_t)j * ni + i] = idx;
        }
    }

    targetBuilt = true;
    return true;
}

void IconGrid::resample (const g2float *values, const g2int *valid, int srcCount,
                         std::vector<g2float>& out) const
{
    const size_t n = (size_t)ni * (size_t)nj;
    out.assign (n, GRIB_NOTDEF);
    if (! values || ! isReady () || srcCount < srcN)
        return;

    for (int j = 0; j < nj; j++) {
        const double lat = ymin + j * dj;
        for (int i = 0; i < ni; i++) {
            const size_t t = (size_t)j * ni + i;
            int idx = mapIndex[t];
            if (idx < 0 || idx >= srcN) {
                out[t] = GRIB_NOTDEF;
                continue;
            }
            if (valid && ! valid[idx]) {
                // The nearest cell has no data for this field: take one of
                // its neighbours, if they have some (edge of the land/sea
                // mask). Further away the gap is real and must stay one.
                const double lon = xmin + i * di;
                idx = nearest (lat, lon, valid, cellsToChord (1.5));
                if (idx < 0)
                    continue;
            }
            out[t] = values[idx];
        }
    }
}
