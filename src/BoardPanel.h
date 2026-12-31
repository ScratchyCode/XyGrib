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

#ifndef BOARDTOOLBAR_H
#define BOARDTOOLBAR_H

#include <vector>

#include <QApplication>
#include <QToolBar>
#include <QScrollBar>
#include <QScrollArea>
#include <QLabel>
#include <QHBoxLayout>
#include <QAction>
#include <QToolButton>
#include <QMenu>
#include <QDockWidget>

#include "DataPointInfo.h"
#include "Util.h"


//----------------------------------------------------------
class BoardPanelCell : public QFrame
{
    public:
        BoardPanelCell (QWidget *parent, QLayout *lay);
        
        // Shown when the user wants it and the file has data for it.
        void setVisible (bool b) override   {wanted=b; QFrame::setVisible(isVisible());}
        void setAvailable (bool b) {available=b; QFrame::setVisible(isVisible());}
        bool isVisible ()          {return wanted && available;}
        
    private:
        bool wanted = true;
        bool available = true;
};

//----------------------------------------------------------
class BoardPanel : public QDockWidget
{ Q_OBJECT
    public:
        BoardPanel(QWidget *parent);
        
        // Does it show the data of every pressure level?
        bool isAltitudeVisible () const {return cellAltitude->isVisible ();}
        void showDataPointInfo (const DataPointInfo &pf, const Altitude &windAlt);
        void showPosition (double x, double y);
        void clearPosition ();
        void updateFonts ();             // after a change of theirs
        int  wholeWidth () const {return mainFrame->width ();}
        void updateLabelsSizes ();
        // Only show the rows that the open file can fill (no reader: no file).
        void setAvailableData (const GriddedReader *reader);

    public slots:
        void actionTriggered (bool b);
        void slotHideEmptyRows (bool b);
        
    //------------------------------------------------------------------------
    private:        
        void     createInterface ();
        void     addWidget (QWidget *widget);
        
        void mouseReleaseEvent (QMouseEvent *) override;
        void createMenuPopup ();
        void addAction (const QString& title,	const QString& settingName, 
                            BoardPanelCell *cell);
        
        void updateAvailableRows ();
        std::set <DataCode> availableData;
        bool hideEmptyRows;

        QHash <QAction*,QString>  hashActionSettingName;
        QHash <QAction*,BoardPanelCell*>  hashActionBoardPanelCell;
        
        QHBoxLayout * newQHBoxLayout ();
        QVBoxLayout * newQVBoxLayout ();
        
        QWidget    *mainFrame{};
        QVBoxLayout *mainFrameLay{};
        QScrollArea *scrollarea{};
        
        BoardPanelCell *cellPosition{};
        BoardPanelCell *cellWind{};
        BoardPanelCell *cellCurrent{};
        BoardPanelCell *cellGust{};
        BoardPanelCell *cellPressure{};
        BoardPanelCell *cellTemp{};
        BoardPanelCell *cellDewPoint{};
        BoardPanelCell *cellTempMinMax{};
        BoardPanelCell *cellRain{};
        BoardPanelCell *cellClouds{};
        BoardPanelCell *cellCloudLayers{};
        BoardPanelCell *cellHumidRel{};
        BoardPanelCell *cellIsotherm0{};
        BoardPanelCell *cellSnowDepth{};
        BoardPanelCell *cellCAPECIN{};
        // added by david
        BoardPanelCell *cellReflect{};
        BoardPanelCell *cellAltitude{};

        BoardPanelCell *cellWaterTemp{};
        BoardPanelCell *cellWaves{};

        // One row for each field of ForecastFields with a place in the panel.
        struct FieldRow {
            int             index;      // in ForecastFields::all()
            BoardPanelCell *cell;
            QLabel         *value;
        };
        std::vector<FieldRow> fieldRows;

        QMenu    *menuPopup{};
        
        QLabel     lbLon;
        QLabel     lbLat;
        QLabel     lbPres;
        QLabel     lbTemp;
        QLabel     lbTempMin;
        QLabel     lbTempMax;
        QLabel     lbWindDir;
        QLabel     lbWindBf;
        QLabel     lbWindSpeed;
        QLabel     lbCurrentDir;
        QLabel     lbCurrentSpeed;
        QLabel     lbRain;
        QLabel     lbCloud;
        QLabel     lbCloudLayers;
        QLabel     lbHumid;
        QLabel     lbDewPoint;
        QLabel     lbIsotherm0HGT;
        QLabel     lbSnowDepth;
        QLabel     lbSnowCateg;
        QLabel     lbCAPEsfc;
        QLabel     lbCINsfc;
        // added by david
        QLabel     lbReflect;
        QLabel     lbGUSTsfc;
        
        QLabel     lbWindTitle;
        QLabel     lbTempTitle;
        QLabel     lbAltTitle;
        QLabel     lbLevel [GEOPOTsize];
        
        QLabel     lbWaterTemp;
        QLabel     lbWaves_sig;	
        QLabel     lbWaves_max;	
        QLabel     lbWaves_swl;	
        QLabel     lbWaves_wnd;	
        QLabel     lbWaves_pri;	
        QLabel     lbWaves_sec;	
        //QLabel     lbWaves_pek;	
        QLabel     lbWaves_wcap;	
        
        QString  formatWave (const QString &title, float ht, float dir, float per);
        Altitude lastDefinedTempAltitude;
};

#endif
