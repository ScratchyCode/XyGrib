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


#include "DepthLayer.h"

#include <QPainter>
#include <QtMath>
#include <cmath>

#include "GebcoGrid.h"
#include "Projection.h"
#include "ShallowIsobaths.h"

namespace {

const double MERCATOR_MAX_LAT = 85.0511;
const double MERCATOR_HALF = 20037508.342789244;        // metres (EPSG:3857)
const int    MAX_MOSAIC = 6000;                         // pixels
const double LINES_OVER_WEATHER = 0.65;                 // opacity

//---------------------------------------------------------------------------
// Vertical position in the web maps: 0 at the top (85° N), 1 at the bottom
//---------------------------------------------------------------------------
double mercator (double lat)
{
    const double a = qDegreesToRadians (qBound (-MERCATOR_MAX_LAT, lat, MERCATOR_MAX_LAT));
    return 0.5 - std::log (std::tan (M_PI/4 + a/2)) / (2*M_PI);
}

//---------------------------------------------------------------------------
QString isobathsAddress (int level, int x, int y, int)
{
    const double side = 2*MERCATOR_HALF / (1 << level);
    const auto metres = [] (double v) {return QString::number (v, 'f', 3);};
    return QString ("https://ows.emodnet-bathymetry.eu/wms?service=WMS&version=1.3.0"
                    "&request=GetMap&layers=emodnet:contours&styles=&crs=EPSG:3857"
                    "&format=image/png&transparent=true&width=512&height=512&bbox=")
            + metres (-MERCATOR_HALF + x*side) + "," + metres (MERCATOR_HALF - (y+1)*side) + ","
            + metres (-MERCATOR_HALF + (x+1)*side) + "," + metres (MERCATOR_HALF - y*side);
}
//---------------------------------------------------------------------------
// They come white, with white numbers on dark labels: hard to see on shallow
// waters and on light colours. The opposite, in dark blue.
//---------------------------------------------------------------------------
QImage darkIsobaths (const QImage &source, int, int, int)
{
    QImage image = source.convertToFormat (QImage::Format_ARGB32);
    const int r = 15, g = 25, b = 85;
    for (int j = 0; j < image.height (); j++) {
        auto *line = reinterpret_cast<QRgb *> (image.scanLine (j));
        for (int i = 0; i < image.width (); i++) {
            const int light = 255 - qGray (line [i]);
            line [i] = qRgba (r + (255-r)*light/255, g + (255-g)*light/255,
                              b + (255-b)*light/255, qAlpha (line [i]));
        }
    }
    return image.convertToFormat (QImage::Format_ARGB32_Premultiplied);
}

//---------------------------------------------------------------------------
// From the shaded depths, light blue near the coast and darker in the deep, a
// transparent shadow. Not on the land, which is not blue.
//---------------------------------------------------------------------------
QImage shadowOfTheDepths (const QImage &shading)
{
    QImage image = shading;
    for (int j = 0; j < image.height (); j++) {
        auto *line = reinterpret_cast<QRgb *> (image.scanLine (j));
        for (int i = 0; i < image.width (); i++) {
            const QRgb c = line [i];
            const bool sea = qBlue (c) >= qRed (c);
            const int alpha = sea ? qMax (0, qAlpha (c)*250/255 - qGray (c)) * 6/10 : 0;
            line [i] = qRgba (0, 0, 0, alpha);
        }
    }
    return image;
}

//---------------------------------------------------------------------------
bool isOpaque (const QImage &image)
{
    for (int j = 0; j < image.height (); j++) {
        const auto *line = reinterpret_cast<const QRgb *> (image.constScanLine (j));
        for (int i = 0; i < image.width (); i++)
            if (qAlpha (line [i]) < 255)
                return false;
    }
    return ! image.isNull ();
}

//---------------------------------------------------------------------------
TileCache::Source newSource (const QString &name, const QString &address, int maxLevel)
{
    TileCache::Source s;
    s.name = name;
    s.maxLevel = maxLevel;
    s.address = [address] (int level, int x, int y, int) {
        return QString (address).replace ("{z}", QString::number (level))
                                .replace ("{x}", QString::number (x))
                                .replace ("{y}", QString::number (y));
    };
    return s;
}

//---------------------------------------------------------------------------
// Between four pixels. All the values are premultiplied: they can be averaged.
//---------------------------------------------------------------------------
QRgb between (QRgb a, QRgb b, uint k)           // k: 0-256, share of b
{
    const uint rb = ((a & 0xff00ff) * (256-k) + (b & 0xff00ff) * k) >> 8;
    const uint ag = ((a >> 8) & 0xff00ff) * (256-k) + ((b >> 8) & 0xff00ff) * k;
    return (rb & 0xff00ff) | (ag & 0xff00ff00);
}

} // namespace

//===========================================================================
DepthLayer::DepthLayer (QNetworkAccessManager *manager, const QString &cacheDirectory,
                        QObject *parent)
    : QObject (parent), tiles (manager, cacheDirectory)
{
    world = newSource ("emodnet-world",
            "https://tiles.emodnet-bathymetry.eu/2020/baselayer/web_mercator/{z}/{x}/{y}.png", 8);
    gebco.name = "gebco";
    gebco.size = GebcoGrid::TILE_SIZE;
    gebco.minLevel = GebcoGrid::MIN_LEVEL;
    gebco.maxLevel = GebcoGrid::MAX_LEVEL;
    gebco.days = 180;                   // there is a new edition each year
    gebco.address = GebcoGrid::address;
    gebco.adapt = GebcoGrid::tile;
    europe = newSource ("emodnet-europe",
            "https://tiles.emodnet-bathymetry.eu/latest/mean_atlas_land/web_mercator/{z}/{x}/{y}.png", 11);
    europe.minLevel = 7;                // before, the other one is enough
    isobaths.name = "emodnet-isobaths";
    isobaths.size = 512;
    isobaths.minLevel = 3;
    isobaths.maxLevel = 12;
    isobaths.address = isobathsAddress;
    isobaths.adapt = darkIsobaths;
    shallow = ShallowIsobaths::source ();
    marks = newSource ("openseamap",
            "https://tiles.openseamap.org/seamark/{z}/{x}/{y}.png", 18);
    marks.minLevel = 9;                 // nothing in them before
    marks.days = 30;

    timerChanged.setSingleShot (true);
    timerChanged.setInterval (300);
    connect (&timerChanged, &QTimer::timeout, this, &DepthLayer::changed);
    connect (&tiles, &TileCache::arrived, this, [this] {
        revision ++;
        if (! isEmpty () && ! timerChanged.isActive ())
            timerChanged.start ();
    });
    connect (&tiles, &TileCache::allAnswered, this, [this] {
        if (postponed && showDepths && ! timerChanged.isActive ()) {
            revision ++;
            timerChanged.start ();
        }
    });
}

//---------------------------------------------------------------------------
void DepthLayer::update ()
{
    shading = darkness = lines = Picture ();
    emit changed ();
}
void DepthLayer::setDepths (bool show)
{
    if (show != showDepths) {
        showDepths = show;
        update ();
    }
}
void DepthLayer::setSeamarks (bool show)
{
    if (show != showSeamarks) {
        showSeamarks = show;
        update ();
    }
}

//---------------------------------------------------------------------------
QString DepthLayer::credits () const
{
    QStringList list;
    if (showDepths)
        list << "EMODnet Bathymetry, GEBCO Grid";
    if (showSeamarks)
        list << "© OpenSeaMap, © OpenStreetMap contributors";
    return isEmpty () ? QString ()
                      : list.join (", ") + ". " + tr ("Not for navigation");
}

//---------------------------------------------------------------------------
void DepthLayer::draw (QPainter &pnt, const Projection *proj, bool overWeather)
{
    if (isEmpty () || ! proj->isCylindrical ())
        return;
    const double ratio = pnt.device () ? pnt.device ()->devicePixelRatioF () : 1;
    const QByteArray key = proj->projKey () + QByteArray::number (proj->getW ())
            + ' ' + QByteArray::number (proj->getH ())
            + ' ' + QByteArray::number (proj->getCX (), 'g', 12)
            + ' ' + QByteArray::number (proj->getCY (), 'g', 12)
            + ' ' + QByteArray::number (proj->getScale (), 'g', 12)
            + ' ' + QByteArray::number (ratio) + ' ' + QByteArray::number (revision);
    if (shading.key != key) {
        tiles.beginAsking ();
        shading.image = showDepths ? renderDepths (proj, ratio) : QImage ();
        QList<const TileCache::Source *> sources;
        if (showDepths)
            sources << &shallow << &isobaths;
        if (showSeamarks)
            sources << &marks;
        lines.image = render (proj, ratio, sources, 1.0);
        shading.key = lines.key = key;
        tiles.endAsking ();
    }
    if (overWeather && darkness.key != key) {
        darkness.image = shadowOfTheDepths (shading.image);
        darkness.key = key;
    }
    pnt.save ();
    const QImage &background = overWeather ? darkness.image : shading.image;
    if (! background.isNull ())
        pnt.drawImage (0, 0, background);
    if (! lines.image.isNull ()) {
        pnt.setOpacity (overWeather ? LINES_OVER_WEATHER : 1);
        pnt.drawImage (0, 0, lines.image);
    }
    pnt.restore ();
}

//---------------------------------------------------------------------------
// The best data first, the others under them where there is nothing. They are
// asked only when it is known that EMODnet is not enough: until then, those
// already here are shown. GEBCO is slower: its older edition does not wait for it.
//---------------------------------------------------------------------------
QImage DepthLayer::renderDepths (const Projection *proj, double ratio)
{
    QImage result;
    bool wait = false;
    postponed = false;
    for (const TileCache::Source *source : {&europe, &gebco, &world}) {
        // The shades can be enlarged, the lines and the symbols are read.
        const QImage layer = render (proj, ratio, {source}, 0.75, ! wait);
        postponed = wait;
        if (result.isNull ())
            result = layer;
        else if (! layer.isNull ()) {
            QPainter pnt (&result);
            pnt.setCompositionMode (QPainter::CompositionMode_DestinationOver);
            pnt.drawImage (0, 0, layer);
        }
        if (isOpaque (result))
            break;
        wait = wait || (source == &europe && tiles.isLoading (europe));
    }
    return result;
}

//---------------------------------------------------------------------------
// The tiles that cover the map, put together and then adapted to the
// projection. All the projections are cylindrical: the columns stay the same,
// only the height of the rows changes.
//---------------------------------------------------------------------------
QImage DepthLayer::render (const Projection *proj, double ratio,
                           const QList<const TileCache::Source *> &sources, double sharpness,
                           bool ask)
{
    const int W = proj->getW (), H = proj->getH ();
    double west = 0, east = 0, lat = 0;
    proj->screen2map (0, 0, &west, &lat);
    proj->screen2map (W, 0, &east, &lat);
    if (W <= 0 || H <= 0 || east - west <= 0 || sources.isEmpty ())
        return QImage ();
    std::vector<double> rows (size_t (H) + 1);          // vertical positions
    for (int j = 0; j <= H; j++) {
        double lon = 0;
        proj->screen2map (0, j, &lon, &lat);
        rows [size_t (j)] = mercator (lat);
    }
    const double left = (west + 180) / 360, right = (east + 180) / 360;
    const double top = rows.front (), bottom = rows.back ();

    QImage result;
    for (const TileCache::Source *source : sources) {
        // Pixels of the screen for each one of the level 0
        const double zoom = W*ratio / (right - left) / source->size;
        int level = int (std::floor (std::log2 (zoom * sharpness) + 0.5));
        if (level < source->minLevel)
            continue;
        level = qMin (level, source->maxLevel);
        const int count = 1 << level;
        const int x0 = int (std::floor (left*count)), x1 = int (std::floor (right*count));
        const int y0 = qBound (0, int (std::floor (top*count)), count-1);
        const int y1 = qBound (0, int (std::floor (bottom*count)), count-1);
        const int size = source->size;
        if ((x1-x0+1)*size > MAX_MOSAIC || (y1-y0+1)*size > MAX_MOSAIC)
            continue;

        QImage mosaic ((x1-x0+1)*size, (y1-y0+1)*size, QImage::Format_ARGB32_Premultiplied);
        mosaic.fill (Qt::transparent);
        bool empty = true;
        {
            QPainter pnt (&mosaic);
            pnt.setCompositionMode (QPainter::CompositionMode_Source);
            pnt.setRenderHint (QPainter::SmoothPixmapTransform);
            for (int y = y0; y <= y1; y++) {
                for (int column = x0; column <= x1; column++) {
                    const int x = ((column % count) + count) % count;
                    const QRectF place ((column-x0)*size, (y-y0)*size, size, size);
                    // In the meantime, the part of a wider one
                    for (int up = 0; up <= 5 && level - up >= source->minLevel; up++) {
                        const QImage tile = tiles.tile (*source, level-up, x >> up, y >> up,
                                                          ask && up == 0);
                        if (tile.isNull ())
                            continue;
                        const double part = double (tile.width ()) / (1 << up);
                        const int inside = (1 << up) - 1;
                        pnt.drawImage (place, tile, QRectF ((x & inside)*part, (y & inside)*part,
                                                            part, part));
                        empty = false;
                        break;
                    }
                }
            }
        }
        if (empty)
            continue;

        const int width = qCeil (W*ratio), height = qCeil (H*ratio);
        QImage layer (width, height, QImage::Format_ARGB32_Premultiplied);
        layer.fill (Qt::transparent);
        std::vector<int>  columns (size_t (width), 0);
        std::vector<uint> shares (size_t (width), 0);
        for (int i = 0; i < width; i++) {
            const double x = ((left + (right-left)*(i + 0.5)/(W*ratio))*count - x0)*size - 0.5;
            const double whole = std::floor (qBound (0.0, x, mosaic.width () - 1.001));
            columns [size_t (i)] = int (whole);
            shares [size_t (i)] = uint (qBound (0.0, x - whole, 1.0) * 256);
        }
        for (int j = 0; j < height; j++) {
            const double row = qMin ((j + 0.5)/ratio, H - 1e-6);
            const size_t above = size_t (row);
            const double position = rows [above] + (row - double (above))
                                                    * (rows [above+1] - rows [above]);
            if (position <= 0 || position >= 1)
                continue;               // beyond the limits of the web maps
            const double y = (position*count - y0)*size - 0.5;
            const double whole = std::floor (qBound (0.0, y, mosaic.height () - 1.001));
            const uint share = uint (qBound (0.0, y - whole, 1.0) * 256);
            const auto *a = reinterpret_cast<const QRgb *> (mosaic.constScanLine (int (whole)));
            const auto *b = reinterpret_cast<const QRgb *> (mosaic.constScanLine (int (whole) + 1));
            auto *out = reinterpret_cast<QRgb *> (layer.scanLine (j));
            for (int i = 0; i < width; i++) {
                const int c = columns [size_t (i)];
                const uint k = shares [size_t (i)];
                out [i] = between (between (a [c], a [c+1], k), between (b [c], b [c+1], k), share);
            }
        }
        if (result.isNull ())
            result = layer;
        else {
            QPainter pnt (&result);
            pnt.drawImage (0, 0, layer);
        }
    }
    if (! result.isNull ())
        result.setDevicePixelRatio (ratio);
    return result;
}
