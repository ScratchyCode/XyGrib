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


#ifndef DEPTHLAYER_H
#define DEPTHLAYER_H

#include <QByteArray>
#include <QImage>
#include <QObject>
#include <QTimer>

#include "TileCache.h"

class QPainter;
class Projection;

//---------------------------------------------------------------------------
// The seabed: shaded depths, isobaths and, apart, the seamarks. Open data from
// the web maps of EMODnet Bathymetry (with GEBCO beyond Europe) and
// OpenSeaMap. For guidance only: they are not nautical charts.
//
// The weather keeps its place: on the colours of a wind map the depths only
// darken the sea, the more the deeper, so that the colours can still be read;
// and all is under the isobars, the arrows and the coasts.
//---------------------------------------------------------------------------
class DepthLayer : public QObject
{
    Q_OBJECT

    public:
        DepthLayer (QNetworkAccessManager *manager, const QString &cacheDirectory,
                    QObject *parent = nullptr);

        bool depths () const    {return showDepths;}
        bool seamarks () const  {return showSeamarks;}
        bool isEmpty () const   {return ! showDepths && ! showSeamarks;}

        // What there is now; the rest is asked, see changed().
        // overWeather: a colour map is already there.
        void draw (QPainter &pnt, const Projection *proj, bool overWeather);

        // Of the data on the map, to be written on it: their licences ask it.
        QString credits () const;

    public slots:
        void setDepths (bool show);
        void setSeamarks (bool show);

    signals:
        void changed ();                // to be drawn again

    private:
        // One picture as large as the map, kept while the map does not move
        struct Picture
        {
            QByteArray key;
            QImage image;
        };

        TileCache tiles;
        TileCache::Source world;        // shaded depths
        TileCache::Source europe;       // the same, in detail
        TileCache::Source isobaths;
        TileCache::Source marks;
        bool    showDepths = false;
        bool    showSeamarks = false;
        int     revision = 0;           // changes when tiles arrive
        Picture shading;
        Picture darkness;               // the same over the weather
        Picture lines;
        QTimer  timerChanged;           // many tiles, one drawing

        QImage render (const Projection *proj, double ratio,
                       const QList<const TileCache::Source *> &sources, double sharpness);
        void update ();
};

#endif
