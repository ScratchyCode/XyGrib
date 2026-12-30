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


#ifndef TIMECHART_H
#define TIMECHART_H

#include <QColor>
#include <QString>
#include <QVector>
#include <QWidget>
#include <vector>

//---------------------------------------------------------------------------
// Lines in time, all with the same unit. Every line has its dash besides its colour. The
// values under the cursor are written next to the names; charts with the same times can
// share the cursor. A missing value interrupts the line.
//---------------------------------------------------------------------------
class TimeChart : public QWidget
{
    Q_OBJECT

    public:
        struct Series
        {
            QString name;
            QColor  light, dark;            // on the two skins; not valid: that of the text
            QVector<qreal> dashes;          // empty: a whole line
            bool    isThick = false;
            std::vector<double> values;     // one for each time; NaN: missing
            // Is there a line from the previous time? Empty: wherever there are both values
            std::vector<bool> joined;
        };
        struct Contents
        {
            QString title, unit;
            int     decimals = 1;
            bool    fromZero = false;           // the scale of the values
            std::vector<qint64> times;          // UTC
            qint64  start = 0;                  // of the forecast, for the hours of the cursor
            std::vector<Series> series;
            int     change = -1;                // from this time on...
            QString changeText;                 // ...this
        };

        explicit TimeChart (QWidget *parent = nullptr);
        void setContents (const Contents &newContents);
        const Contents &contents () const   {return data;}
        int  cursor () const                {return cursorIndex;}

        QSize sizeHint () const override;
        QSize minimumSizeHint () const override;
        bool  hasHeightForWidth () const override   {return true;}
        int   heightForWidth (int width) const override;

        // Colours of the models, the same ones everywhere: by place in Ensemble::models ().
        static void setStyleOfModel (Series &series, int model);

    public slots:
        void setCursor (int index);             // -1: none

    signals:
        void cursorMoved (int index);           // by the user
        void clicked (int index);
        void left ();                       // the mouse went away

    protected:
        void paintEvent (QPaintEvent *) override;
        void mouseMoveEvent (QMouseEvent *event) override;
        void mousePressEvent (QMouseEvent *event) override;
        void leaveEvent (QEvent *) override         {emit left ();}
        void keyPressEvent (QKeyEvent *event) override;

    private:
        Contents data;
        int      cursorIndex = -1;

        // Name, sample of the line and value under the cursor, one after the other
        int  layLegend (QPainter *painter, int width) const;    // its height
        int  below () const;            // height of what is under the plot
        QRectF plotArea () const;
        void drawTimes (QPainter &painter, const QRectF &plot) const;
        void drawLine (QPainter &painter, const Series &series,
                       const std::vector<QPointF> &points) const;
        double xOf (qint64 time, const QRectF &plot) const;
        int  indexAt (double x) const;
        void moveCursor (int index);
};

#endif
