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


#ifndef ENSEMBLELAYER_H
#define ENSEMBLELAYER_H

#include <QColor>
#include <QCoreApplication>
#include <QPainter>
#include <QString>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "Dispersion.h"
#include "SailRoute.h"

class IsoLine;
class Projection;

//---------------------------------------------------------------------------
// The map of the dispersion of the models at a time, in place of the data of the file open.
//---------------------------------------------------------------------------
class DispersionMap
{
    Q_DECLARE_TR_FUNCTIONS (DispersionMap)

    public:
        // What the colours are: how much the models differ, or a model minus their mean
        static const int ALL_MODELS = -1;

        DispersionMap (int quantity, const Dispersion::Grid &grid, Dispersion::Comparison comparison,
                       int model, const QString &title, const QString &subtitle);
        ~DispersionMap ();

        // Under the coasts: the colours, and the isolines of the mean of the models
        void draw (QPainter &painter, const Projection *proj) const;
        // Over the map: what it is, and the scale of the colours
        void drawLegend (QPainter &painter, int mapWidth) const;
        // At a point; empty: nothing to say there
        QString textAt (double lon, double lat) const;
        bool contains (double lon, double lat) const;

        // The value coloured and the one of the last colour, the same at all the times
        double value (int point) const;
        double last () const                {return highest;}
        QColor colorOf (double value) const;        // NaN: not compared
        bool   isDifference () const        {return model != ALL_MODELS;}

    private:
        int quantity, model;
        Dispersion::Grid grid;
        Dispersion::Comparison comparison;
        size_t row = 0;                     // of the model
        QString title, subtitle;
        double highest = 1;
        std::vector<std::unique_ptr<IsoLine>> isolines;
        std::vector<QRgb> colors;           // from the lowest value to the highest

        void drawColors (QPainter &painter, const Projection *proj) const;
        QRgb colorAt (double lon, double lat) const;        // transparent: outside
};

//---------------------------------------------------------------------------
// What the menu Ensemble draws on the map: the point of the comparison, and the dispersion.
//---------------------------------------------------------------------------
class EnsembleLayer
{
    public:
        void setPoint (const std::optional<SailRoute::Position> &newPoint) {point = newPoint;}
        void drawPoint (QPainter &painter, const Projection *proj) const;

        // nullptr: the map is the one of the file open
        void setMap (std::shared_ptr<const DispersionMap> newMap)   {shown = std::move (newMap);}
        const DispersionMap *map () const                           {return shown.get ();}

    private:
        std::optional<SailRoute::Position> point;
        std::shared_ptr<const DispersionMap> shown;
};

#endif
