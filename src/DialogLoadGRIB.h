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

#ifndef DIALOGLOAD_GRIB_H
#define DIALOGLOAD_GRIB_H

#include <QDialog>
#include <QFrame>
#include <QGridLayout>
#include <QLabel>
#include <QSpinBox>
#include <QCheckBox>
#include <QRadioButton>
#include <QComboBox>
#include <QPushButton>
#include <QProgressBar>
#include <QFileDialog>
#include <QElapsedTimer>

#include "DataDefines.h"
#include "DialogBoxBase.h"
#include "FileLoaderGRIB.h"

class DialogLoadGRIB : public DialogBoxBase
{ Q_OBJECT
    public:
        DialogLoadGRIB (QNetworkAccessManager *manager, QWidget *parent);
        ~DialogLoadGRIB ();
        
        void setZone (double x0, double y0, double x1, double y1);
        
        static QString getFile (QNetworkAccessManager *manager, QWidget *parent,
                        double x0, double y0, double x1, double y1);

    public slots:
        void slotBtOK();
        void slotBtCancel();
        void slotBtProxy();
        void slotBtApiKeys();
        void slotGribDataReceived(QString receivedFile, QString fileName);
        void slotGribDownloadProgress(int fileDone, int fileTotal,
                qint64 fileBytesDone, qint64 fileBytesTotal, qint64 allBytesDone);
        void slotGribLoadError(const QString& error);
        void slotGribMessage(const QString& msg);
        void slotGribStartLoadData();
        void slotAtmModelSettings();
        void updateSourceNote ();
        void slotWaveModelSettings();
        void slotParameterUpdated();
        void slotAltitude_All ();
        void slotMoreData_All ();
//        void slotFnmocWW3_All ();
        void slotFinished (int result);
        void slotAltSelections();
        void slotAltSkew();

    private:
        FileLoaderGRIB    *loadgrib;
        QNetworkAccessManager *networkManager;
        QString  savedFileName;
        
        bool     loadInProgress;
        void     endDownload ();
        void     stopDownload ();
        QElapsedTimer timeLoad;
        QCursor  oldcursor;
        
        QDoubleSpinBox *sbNorth;
        QDoubleSpinBox *sbSouth;
        QDoubleSpinBox *sbWest;
        QDoubleSpinBox *sbEast;
        QCheckBox      *chkCrop;    // for the servers which can't do it
        bool            wholeDomain;    // what the file being downloaded holds
        
        QComboBox *cbResolution;
        QComboBox *cbModel;
        QComboBox *cbWvModel;
        QComboBox *cbInterval;
        QComboBox *cbDays;
        QComboBox *cbRunCycle;

        QCheckBox *chkWind;
        QCheckBox *chkPressure;
        QCheckBox *chkRain;
        QCheckBox *chkCloud;
        QCheckBox *chkTemp;
        QCheckBox *chkHumid;
        QCheckBox *chkIsotherm0;
//        QCheckBox *chkTempMin;
//        QCheckBox *chkTempMax;
        QCheckBox *chkSnowCateg;
        QCheckBox *chkFrzRainCateg;
        QCheckBox *chkSnowDepth;
        QCheckBox *chkCAPEsfc;
        QCheckBox *chkCINsfc;
        QCheckBox *chkReflectivity;
        QCheckBox *chkGUSTsfc;
//        QCheckBox *chkSUNSDsfc;
        
        QCheckBox *chkAltitude_SkewT;
        QCheckBox *chkAltitude_All;
        QCheckBox *chkAltitude200;
        QCheckBox *chkAltitude250;
        QCheckBox *chkAltitude300;
        QCheckBox *chkAltitude400;
        QCheckBox *chkAltitude500;
        QCheckBox *chkAltitude600;
        QCheckBox *chkAltitude700;
        QCheckBox *chkAltitude850;
        QCheckBox *chkAltitude925;
        QCheckBox *chkAltitude1000;
        QList<QCheckBox *> altitudeBoxes;       // the ten above

        // Tab "More data": what only some models have. The choice made is kept
        // while a model without the data is selected.
        struct MoreData
        {
            QString    code;                    // see GribProvider::moreData
            QCheckBox *box;
            bool       wanted;
        };
        QList<MoreData> moreData;
        QCheckBox *chkMoreData_All;
        
//        QCheckBox *chkWindAll;
        QCheckBox *chkWaveSig;
//        QCheckBox *chkWaveMax;
        QCheckBox *chkWaveSwell;
        QCheckBox *chkWaveWind;
        
        QPushButton *btOK;
        QPushButton *btCancel;
        QPushButton *btProxy;
        QPushButton *btApiKeys;

        QProgressBar *progressBar;          // bytes of the file in flight
        QProgressBar *progressBarOverall;  // files done out of files total
        QLabel       *labelMsg;
        // Context note shown for models whose upstream throttles (ICON).
        QLabel       *lblSourceNote;
        
        bool    serverIgnoresArea () const;
        QString cropSavedFile (QWidget *parent) const;

        QFrame *createFrameButtonsZone(QWidget *parent);
        void resetProgressBars ();
        
        QString atmosphericModel;
        QString waveModel;
        double   xmin,ymin,xmax,ymax,resolution;
        int     interval,days;
        QString cycle;
        
        bool    rain, cloud, pressure, wind, temp, humid, isotherm0;
//        bool	tempMin, tempMax, snowDepth, snowCateg, frzRainCateg;
        bool	snowDepth, snowCateg, frzRainCateg;
        bool 	CAPEsfc, CINsfc;
        bool 	reflectivity, GUSTsfc;
//		bool 	SUNSDsfc;
        
        void    updateParameters();
        GribRequestParams requestParams () const;
        void    updateMoreData ();
        void    saveParametersSettings ();
        void    setWaveSelectors();

        void    addSeparator (QLayout *layout, char orientation);	// 'H' or 'V'
        QFrame *newSeparator (char orientation);	// 'H' or 'V'
//        QString createStringParameters ();
                
        void    closeEvent (QCloseEvent *event);
};


#endif
