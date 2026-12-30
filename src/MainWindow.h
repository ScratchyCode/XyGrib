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

#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <memory>

#include <QApplication>
#include <QMainWindow>
#include <QMouseEvent>
#include <QTimer>

#include "DialogGraphicsParams.h"
#include "ImageWriter.h"
#include "GshhsReader.h"
#include "Terrain.h"
#include "MenuBar.h"
#include "BoardPanel.h"
#include "DateChooser.h"
#include "ColorScaleWidget.h"

#include "DialogLoadGRIB.h"
#include "DialogProxy.h"
#include "DialogUnits.h"
#include "DialogSelectMetar.h"
#include "POI.h"
#include "GribAnimator.h"
#include "GribFile.h"
#include "EnsembleLayer.h"
#include "GribValues.h"
#include "Projection.h"
#include "DialogFonts.h"
#include "GriddedPlotter.h"
#include "SkewT.h"



//--------------------------------------------
class MainWindow: public QMainWindow
{
    Q_OBJECT
    
    public:
        MainWindow (int w, int h, QWidget *parent = 0);
        ~MainWindow();

        void openMeteoDataFile (const QString& fileName);
        
        void openSkewtDiagramWindow (double lon, double lat, 
                                     GriddedReader *reader = NULL, 
                                     time_t date = 0
                                    );
        void checkUpdates();       
        QString getMTLocation();

public slots:
        void slotDownloadMaps ();
        void updateMapQuality ();
        void slotGenericAction ();
        
        void slotOpenMeteotable ();
// 		void slotOpenCurveDrawer ();		// added by Tim Holtschneider, 05.2010
        void slotCreatePOI ();
        void slotCreateAnimation ();
        void slotExportImage ();
        void slotOpenMeteotablePOI (POI*);
        void slotOpenSelectMetar ();
        void slotMETARsListChanged ();
        void slotMETARSvisibility (bool vis);
        void slotShowSkewtDiagram ();
        
        void slotFile_Open ();
        void slotFile_Close ();
        void slotFile_Load_GRIB ();
        
        void slotFile_Info_GRIB ();
        void slotFile_Quit ();
        void slotMap_Quality ();
        void slotMap_Projection (QAction *);
        void slotMap_CitiesNames ();
        void slotMap_FindCity ();
        void slotIsobarsStep ();
        
        void slotIsotherms0Step  ();
        void slotIsotherms_Step ();
        void slotGroupIsotherms (QAction *);
        void slotGroupLinesThetaE (QAction *);
        void slotGroupLinesThetaE_Step ();
        
        void slotMouseClicked (QMouseEvent * e);
        void slotMouseMoved (QMouseEvent * e);
        void slotPOImoved (POI *);
        void slotMouseLeaveTerre (QEvent * e);

        void slotDateGribChanged (int id);
        void slotDateGribChanged_next ();
        void slotDateGribChanged_prev ();
        void slotTimeZoneChanged ();
        void slotDateChooserChanged (time_t date, bool isMoving);

        void slotModelRectChanged(int sel);
        
        void slot_GroupColorMap (QAction *);
        void slot_GroupAltitude (QAction *);
        void slot_GroupWavesArrows (QAction *);
        
        void slot_GroupGeopotentialLines (QAction *);
        void slot_GroupGeopotentialStep (QAction *);
             
        void updateGraphicsParameters ();
        void slotWindArrows (bool b);
        void slotChangeFonts ();
        void slotChangeTextSize (QAction *action);
        void updateFonts ();

        void slotChangeSkin (bool b);

        void slotShowDateChooser (bool b);
        void slotShowColorScale (bool b);
        void slotShowBoardPanel (bool b);
        void slotOptions_Language ();
        void slotHelp_Help ();
        void slotOpenAngleConverter ();
        void slotHelp_APropos ();
        void slotHelp_AProposQT ();
        void slotUseJetStreamColorMap  (bool);
        void slotUseAbsoluteGustSpeed (bool b);

        void slotPanSelectToggle(); // menu slot
        void slotPanToggle();	    // toolbar slot
        void slotSelectToggle();    // toolbar slot

        void slotCheckForUpdates();
        void slotRunMaintenanceTool();
        void slotNetworkError(QNetworkReply::NetworkError);
        void slotFinished();

    signals:
        void signalMapQuality (int quality);

    private:
        std::shared_ptr<GshhsReader> gshhsReader;
        Projection  *proj{};
        
        QString      gribFileName;
        QString      gribFilePath;
        
        QNetworkAccessManager *networkManager{};

        DialogProxy      *dialogProxy{};
        DialogUnits      *dialogUnits{};
        DialogFonts      *dialogFonts{};
        DialogGraphicsParams *dialogGraphicsParams{};
        
        DialogSelectMetar    *dialogSelectMetar{};
        QList <MetarWidget *> listAllMetars;
        
        Terrain      *terre{};
        class DialogDownloadMaps *dialogMaps = nullptr;
        MenuBar      *menuBar{};
        QToolBar     *toolBar{};
        BoardPanel   *boardPanel{};
        class RoutePanel *routePanel;
        class LogbookPanel *logbookPanel;
        class EnsembleDownload *ensembleDownload;
        class EnsemblePanel *ensemblePanel;
        class DispersionPanel *dispersionPanel;
        EnsembleLayer ensembleLayer;
        void stopPickingBut (const QWidget *panel);     // one panel at a time
        std::shared_ptr<GribStore> gribStore = GribStore::ofThisThread ();
        QTimer timerBoard;
        class DepthLayer *depthLayer;
        QStatusBar   *statusBar{};
        DateChooser  *dateChooser{};
        ColorScaleWidget *colorScaleWidget{};

        QString errorMessage;
        QNetworkReply *reply{};
        bool downloadError = false;
        bool startCheckUpdateFlag = false;
        QString maintenanceToolLocation = "";


        QMenu    *menuPopupBtRight{};
        
        void    connectSignals();
        void    openMeteotable (double lon, double lat, const QString& name);
        void    createPOIs ();
        void    connectPOI (POI *poi);
        
        void    createAllMETARs ();
        
        void    disableMenubarItems();
        void    setMenubarItems();

        void    InitActionsStatus();
        void 	setMenubarColorMapData (const DataCode &dtc, bool trigAction=true);
        void 	setMenubarAltitudeData (DataCode dtc);
        void 	checkAltitude (int levelType,int levelValue, 
                               QAction *action, 
                               const Altitude &alt, 
                               const DataCode &dtc
                               );
        void 	setMenuBarGeopotentialLines (const DataCode &dtc,
                                             bool drawGeopot,
                                             bool drawLabels,
                                             int  step );

        void        statusBar_showSelectedZone();
        QString     dataPresentInGrib (GribReader* grib,
                                int dataType,int levelType,int levelValue,
                                bool *ok=NULL);
        void		initProjection();
        
        int  mouseClicX = 0, mouseClicY = 0;
        void updateBoardPanel ();
        void slotGribFileProblem (int problem);
        void showRouteToolTip (QMouseEvent *e);
        void showPopupMenu (QMouseEvent *e);
        void showForecastAt (double time);
        bool routeToolTip = false;      // shown now
        void openDownloadedFile (const QString& fileName, int missing);
        void downloadForRoute (double west, double south, double east, double north,
                               const QString& model, int days, bool isLight);
        void updateGriddedData ();

        bool selectToggled = false; // true - select mode, false - pan mode
        void setSelectPanToggle(bool isSelect);

        void closeEvent (QCloseEvent *event);
        void moveEvent  (QMoveEvent *event);
        void resizeEvent(QResizeEvent *event);
        void createToolBar ();
        void autoClose ();
        int versionCompare(QString v1, QString v2);
        QString findMaintenanceTool();
        // In the order of MenuBar::cbModelRect
        const double modelRectangles[7][4] = {{-8, 38, 12, 53 },                // Arome 0.025
                                        {-25.5, 24.8, 64.0, 71.7 },             // ICON-EU Nest
                                        {-32.0, 20.0, 42.0, 72.0},              // Arpege 0.1 deg
                                        {-4.2, 43.0, 20.6, 58.2},               // ICON-D2
                                        {3.0, 33.7, 22.0, 48.9},                // ICON-2I
                                        {-10.5, 30.0, 42.0, 66.0},              // EWAM
                                        {6.2, 53.2, 14.9, 56.4}                 // CWAM
                                       };

};

#endif
