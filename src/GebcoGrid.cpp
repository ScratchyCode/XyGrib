/**********************************************************************
XyGrib: meteorological GRIB file viewer
Copyright (C) 2026 - Pietro Squilla - https://github.com/ScratchyCode/XyGrib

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


#include "GebcoGrid.h"

#include <QHash>
#include <QtMath>
#include <cmath>
#include <vector>

#include "GridCells.h"

namespace {

const double PER_DEGREE = 240;                  // cells of the grid
const double METRES_PER_DEGREE = 111195;
const double EXAGGERATION = 4;                  // of the slopes
const double RELIEF = 0.4;                      // strength of the shadows
// Slopes smaller than this come from the steps between two colours
const double FLAT = 0.010;
// In a picture with 256 colours: some were joined, and the bottom would get steps
const int    TOO_MANY_COLOURS = 250;

struct Shade {double z; double r, g, b;};

// The colours of the web map of GEBCO: elevations asked to it (GetFeatureInfo)
// for some hundreds of its colours. Straight lines between these.
const Shade SEA_THERE [] = {
    {-6978,   0,  10,  59}, {-5069,  14,  68, 133}, {-4058,  22,  90, 168},
    {-2812,  22, 139, 199}, {-1877,  25, 173, 215}, {-1763,  29, 176, 217},
    {-1375,  42, 187, 224}, {-1159,  48, 193, 227}, {-1025,  53, 197, 229},
    { -913,  59, 202, 232}, { -842,  64, 206, 235}, { -589,  80, 221, 243},
    { -547,  82, 223, 245}, { -493,  87, 226, 246}, { -219, 136, 240, 236},
    { -189, 144, 243, 236}, {  -94, 187, 255, 237}, {    0, 220, 255, 237}};
const Shade LAND_THERE [] = {
    {  100,  51, 204, 102}, {  206, 188, 227, 146}, {  477, 249, 220, 182},
    {  557, 253, 217, 179}, { 1945, 218, 167,  44}, { 2456, 172, 155,  31},
    { 4216, 157, 118,  10}, { 5112, 155,  99,  19}, { 5636, 166,  96,  96},
    { 8166, 233, 233, 233}};

// The colours of EMODnet for the same elevations
const Shade SEA_HERE [] = {
    {-8000, 118, 160, 212}, {-5000, 124, 167, 218}, {-3500, 127, 169, 221},
    {-2500, 132, 174, 224}, {-1750, 135, 177, 226}, {-1250, 138, 179, 226},
    { -850, 145, 183, 224}, { -550, 150, 186, 224}, { -300, 156, 190, 226},
    { -150, 172, 204, 234}, {  -75, 192, 214, 235}, {  -35, 216, 226, 235},
    {    0, 228, 233, 239}};
const Shade LAND_HERE [] = {
    {    0, 207, 210, 200}, {  165, 197, 199, 184}, {  300, 205, 206, 184},
    {  550, 205, 199, 177}, {  850, 198, 184, 163}, { 1250, 196, 174, 150},
    { 2200, 196, 169, 137}, { 4000, 205, 195, 185}};

//---------------------------------------------------------------------------
// The nearest point of the lines between the colours: its elevation, and how
// far it is.
//---------------------------------------------------------------------------
template <size_t N>
double nearest (const Shade (&shades) [N], QRgb colour, double *distance)
{
    const double r = qRed (colour), g = qGreen (colour), b = qBlue (colour);
    double best = 1e9, z = 0;
    for (size_t i = 0; i+1 < N; i++) {
        const Shade &p = shades [i], &q = shades [i+1];
        const double vr = q.r-p.r, vg = q.g-p.g, vb = q.b-p.b;
        const double k = qBound (0.0, ((r-p.r)*vr + (g-p.g)*vg + (b-p.b)*vb)
                                        / (vr*vr + vg*vg + vb*vb), 1.0);
        const double dr = r-p.r-k*vr, dg = g-p.g-k*vg, db = b-p.b-k*vb;
        const double d = dr*dr + dg*dg + db*db;
        if (d < best) {
            best = d;
            z = p.z + k*(q.z-p.z);
        }
    }
    *distance = best;
    return z;
}
//---------------------------------------------------------------------------
template <size_t N>
QRgb colourAt (const Shade (&shades) [N], double z, double light)
{
    size_t i = 1;
    while (i+1 < N && z > shades [i].z)
        i ++;
    const Shade &p = shades [i-1], &q = shades [i];
    const double k = qBound (0.0, (z-p.z) / (q.z-p.z), 1.0);
    const auto part = [light] (double a, double b, double k) {
        return qBound (0, int ((a + k*(b-a)) * light + 0.5), 255);
    };
    return qRgb (part (p.r, q.r, k), part (p.g, q.g, k), part (p.b, q.b, k));
}

GridCells cellsOf (int level, int x, int y)
{
    return GridCells (PER_DEGREE, 7, level, x, y);
}

} // namespace

//===========================================================================
QString GebcoGrid::address (int level, int x, int y, int refusals)
{
    return QString ("https://wms.gebco.net/mapserv?service=WMS&version=1.3.0&request=GetMap"
                    "&layers=GEBCO_LATEST_2&styles=&format=image/png")
            + (refusals % 2 == 1 ? ";%20mode=8bit" : "")
            + cellsOf (level, x, y).request ();
}

//---------------------------------------------------------------------------
double GebcoGrid::elevation (QRgb colour)
{
    double farSea = 0, farLand = 0;
    const double sea = nearest (SEA_THERE, colour, &farSea);
    const double land = nearest (LAND_THERE, colour, &farLand);
    return farSea <= farLand ? qMin (sea, -0.1) : land;
}

//---------------------------------------------------------------------------
QImage GebcoGrid::tile (const QImage &answer, int level, int x, int y)
{
    const GridCells cells = cellsOf (level, x, y);
    const int W = cells.width, H = cells.height;
    if (answer.width () != W || answer.height () != H
            || answer.colorCount () > TOO_MANY_COLOURS)
        return QImage ();
    const QImage image = answer.convertToFormat (QImage::Format_RGB32);
    const auto at = [W] (int i, int j) {return size_t (j) * size_t (W) + size_t (i);};

    std::vector<float> z (size_t (W) * size_t (H));
    QHash<QRgb, float> known;                       // some hundreds of colours
    for (int j = 0; j < H; j++) {
        const auto *line = reinterpret_cast<const QRgb *> (image.constScanLine (j));
        for (int i = 0; i < W; i++) {
            auto it = known.constFind (line [i]);
            if (it == known.constEnd ())
                it = known.insert (line [i], float (elevation (line [i])));
            z [at (i, j)] = *it;
        }
    }
    // The bottom, a little smoothed. The land is at 0 there: no false cliffs.
    std::vector<float> bottom (z.size ());
    for (int j = 0; j < H; j++)
        for (int i = 0; i < W; i++) {
            float sum = 0;
            for (int dj = -1; dj <= 1; dj++)
                for (int di = -1; di <= 1; di++) {
                    const float v = z [at (qBound (0, i+di, W-1), qBound (0, j+dj, H-1))];
                    sum += qMin (v, 0.0f) * float ((2 - qAbs (di)) * (2 - qAbs (dj)));
                }
            bottom [at (i, j)] = sum / 16;
        }

    // The relief, with the light from the north-west
    QImage relief (W, H, QImage::Format_RGB32);
    const double side = METRES_PER_DEGREE * cells.step / PER_DEGREE;    // of a cell
    for (int j = 0; j < H; j++) {
        const double lat = qDegreesToRadians (90 - cells.centre (cells.row + j));
        const double sideX = side * qMax (0.05, std::cos (lat));
        const int up = qMax (0, j-1), down = qMin (H-1, j+1);
        auto *out = reinterpret_cast<QRgb *> (relief.scanLine (j));
        for (int i = 0; i < W; i++) {
            const bool land = z [at (i, j)] > 0;
            const std::vector<float> &from = land ? z : bottom;
            const int left = qMax (0, i-1), right = qMin (W-1, i+1);
            double east = (from [at (right, j)] - from [at (left, j)]) / (2*sideX);
            double south = (from [at (i, down)] - from [at (i, up)]) / (2*side);
            const double slope = std::hypot (east, south);
            const double kept = slope > FLAT ? (slope-FLAT) / slope * EXAGGERATION : 0;
            east *= kept;
            south *= kept;
            const double light = ((east + south)*M_SQRT1_2 + 1)
                                    / std::sqrt (1 + east*east + south*south);
            const double shade = qBound (0.62, 1 + RELIEF*(light-1), 1.10);
            out [i] = land ? colourAt (LAND_HERE, z [at (i, j)], shade)
                           : colourAt (SEA_HERE, bottom [at (i, j)], shade);
        }
    }

    // From the grid, in degrees, to the web map (Mercator)
    const int count = 1 << level;
    QImage result (TILE_SIZE, TILE_SIZE, QImage::Format_ARGB32_Premultiplied);
    for (int j = 0; j < TILE_SIZE; j++) {
        const double lat = GridCells::latitudeOf (y + (j + 0.5)/TILE_SIZE, count);
        const double v = qBound (0.0, cells.indexAt (90 - lat) - cells.row, H - 1.001);
        const int j0 = int (v);
        const double kj = v - j0;
        const auto *a = reinterpret_cast<const QRgb *> (relief.constScanLine (j0));
        const auto *b = reinterpret_cast<const QRgb *> (relief.constScanLine (j0 + 1));
        auto *out = reinterpret_cast<QRgb *> (result.scanLine (j));
        for (int i = 0; i < TILE_SIZE; i++) {
            const double lon = 360 * (x + (i + 0.5)/TILE_SIZE) / count;
            const double u = qBound (0.0, cells.indexAt (lon) - cells.column, W - 1.001);
            const int i0 = int (u);
            const double ki = u - i0;
            const auto mix = [&] (int (*channel) (QRgb)) {
                return int ((1-kj) * ((1-ki)*channel (a [i0]) + ki*channel (a [i0+1]))
                            + kj * ((1-ki)*channel (b [i0]) + ki*channel (b [i0+1])) + 0.5);
            };
            out [i] = qRgb (mix (qRed), mix (qGreen), mix (qBlue));
        }
    }
    return result;
}
