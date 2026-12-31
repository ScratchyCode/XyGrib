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
#include <QComboBox>
#include <QPushButton>
#include <QProgressBar>
#include <QFileDialog>
#include <QElapsedTimer>

#include <functional>

#include "DataDefines.h"
#include "DialogBoxBase.h"
#include "FileLoaderGRIB.h"

class GriddedReader;

class DialogLoadGRIB : public DialogBoxBase
{ Q_OBJECT
    public:
        DialogLoadGRIB (QNetworkAccessManager *manager, QWidget *parent);
        ~DialogLoadGRIB ();
        
        void setZone (double x0, double y0, double x1, double y1);
        
        // Returns the file to open, or an empty name. missing: how many of the fields
        // or hours asked the server did not have.
        static QString getFile (QNetworkAccessManager *manager, QWidget *parent,
                        double x0, double y0, double x1, double y1, int *missing = nullptr);
        // With the model, the period and the wind already chosen. The light one is for a slow
        // connection, at sea: the smallest file with which the arrival changes little.
        static QString getFileForRoute (QNetworkAccessManager *manager, QWidget *parent,
                        double x0, double y0, double x1, double y1,
                        const QString &model, int days, bool isLight = false,
                        int *missing = nullptr);
        // What to say about them, once the file is open
        static QString missingDataText (int missing, GriddedReader *reader);

    public slots:
        void slotBtOK();
        void slotBtCancel();
        void slotBtAvailability();
        void slotBtProxy();
        void slotBtApiKeys();
        void slotGribDataReceived(QString receivedFile, QString fileName);
        void slotGribDownloadProgress(int fileDone, int fileTotal,
                qint64 fileBytesDone, qint64 fileBytesTotal, qint64 allBytesDone);
        void slotGribLoadError(const QString& error);
        void slotGribMessage(const QString& msg);
        void slotGribStartLoadData();
        void slotAtmModelSettings();
        void slotWaveModelSettings();
        void slotPeriodChosen();
        void slotParameterUpdated();
        void slotAltitude_All ();
        void slotMoreData_All ();
        void slotFinished (int result);
        void slotAltSelections();
        void slotAltSkew();

    private:
        FileLoaderGRIB    *loadgrib;
        QNetworkAccessManager *networkManager;
        QString  savedFileName;
        int      missingData;       // in that file: see getFile()
        
        bool     loadInProgress;
        void     endDownload ();
        void     stopDownload ();
        QElapsedTimer timeLoad;
        QCursor  oldcursor;
        
        QDoubleSpinBox *sbNorth{};
        QDoubleSpinBox *sbSouth{};
        QDoubleSpinBox *sbWest{};
        QDoubleSpinBox *sbEast{};
        QCheckBox      *chkCrop{};    // for the servers which can't do it
        bool            wholeDomain;    // what the file being downloaded holds
        
        QComboBox *cbResolution{};
        QComboBox *cbModel{};
        QComboBox *cbWvModel{};
        QComboBox *cbInterval{};
        QComboBox *cbDays{};
        QComboBox *cbRunCycle{};
        // The choices of the user, kept while a model without them is selected
        QString    wantedResolution;
        int        wantedInterval{};
        int        wantedDays{};

        // The data that can be selected, a box for each
        enum DataGroup { SURFACE, MORE, ALTITUDE, SOUNDING, WAVES, CURRENTS };
        struct DataBox
        {
            DataGroup  group;       // the tab
            QString    code;
            QString    setting;
            QCheckBox *box{};
            bool       wanted{};      // the choice, as above
        };
        QList<DataBox> dataBoxes;
        QCheckBox *chkAltitude_All{};
        QCheckBox *chkMoreData_All{};
        
        QPushButton *btOK{};
        QPushButton *btCancel{};
        QPushButton *btAvailability{};
        QPushButton *btProxy{};
        QPushButton *btApiKeys{};

        QLabel       *lbSummary{};            // run, size and notes
        QProgressBar *progressBar{};          // bytes of the file in flight
        QProgressBar *progressBarOverall{};  // files done out of files total
        QLabel       *labelMsg{};             // what the download is doing
        
        // Models chosen whose server always gives the whole domain
        QStringList modelsIgnoringArea () const;
        QString cropSavedFile (QWidget *parent) const;

        QFrame *createFrameButtonsZone(QWidget *parent);
        void createDataBoxes ();
        void prepareForRoute (const QString &model, const QString &waves, int days);
        void prepareLight (int days);
        void chooseData (const std::function<bool (const DataBox &)> &isWanted);
        bool remembersChoices = true;
        QString run (QWidget *parent);
        QList<QCheckBox *> boxesOf (DataGroup group) const;
        void uncheckGroup (DataGroup group);
        void resetProgressBars ();
        
        // Values of the window: see updateParameters()
        QString atmosphericModel;           // "None" when there is none
        QString waveModel;
        double  xmin{},ymin{},xmax{},ymax{},resolution{};
        int     interval{},days{};
        QString cycle;
        
        void    updateParameters();
        GribRequestParams requestParams () const;
        void    fillChoices ();
        void    updateDataBoxes ();
        static QString runHourLabel (int hour);
        QStringList modelsChosen () const;
        QDateTime runOf (const QString &model) const;
        QString describeRun (const QString &model) const;
        QString shortRunNote (const QString &model) const;
        void    updateSummary (const GribSizeEstimate &size);
        void    readSettings ();
        void    saveParametersSettings ();

        void    addSeparator (QLayout *layout, char orientation);	// 'H' or 'V'
        QFrame *newSeparator (char orientation);	// 'H' or 'V'
        void    closeEvent (QCloseEvent *event) override;
};


#endif
