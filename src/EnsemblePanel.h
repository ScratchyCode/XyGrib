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


#ifndef ENSEMBLEPANEL_H
#define ENSEMBLEPANEL_H

#include <QDockWidget>
#include <optional>
#include <vector>

#include "EnsembleDownload.h"
#include "LastTask.h"
#include "SailRoute.h"

class AngleSpinBox;
class EnsembleDownloadBox;
class QCheckBox;
class QComboBox;
class QGroupBox;
class QLabel;
class QSpinBox;
class TimeChart;
namespace PanelTools { class PickButton; }

//---------------------------------------------------------------------------
// Panel "Comparison of models" (menu Ensemble): the forecasts of the models at a point,
// a line for each of them and the mean.
//---------------------------------------------------------------------------
class EnsemblePanel : public QDockWidget
{
    Q_OBJECT

    public:
        EnsemblePanel (EnsembleDownload *download, QWidget *parent);

        // The place, while the panel is open: it is marked on the map.
        std::optional<SailRoute::Position> markedPoint () const;
        void showPoint (double lon, double lat);
        void showTime (int index);              // of the longest period: the charts reach it
        void stopPicking ();
        void updateTimeZone ();

    public slots:
        void pointPicked (double lon, double lat);      // on the map

    signals:
        void pickingPoint (bool on);
        void pointChanged ();

    protected:
        bool event (QEvent *event) override;

    private:
        EnsembleDownload *download;
        LastTask          task;             // the calculations of the charts
        AngleSpinBox     *sbLat{}, *sbLon{};
        PanelTools::PickButton *btPick{};
        std::vector<QCheckBox *> quantities;
        QSpinBox         *sbDays{};
        QLabel           *lbDays{};
        EnsembleDownloadBox *box;
        QLabel           *lbRun{}, *lbNotes{};
        QComboBox        *cbPrecipitation{};
        std::vector<TimeChart *> charts;    // one for each quantity
        int  time = -1;                     // under their cursors
        bool hasPoint = false;
        bool settingValues = false;

        QGroupBox *createPointBox ();
        QGroupBox *createChoiceBox ();
        QWidget   *createChartsBox ();
        void readSettings ();
        void saveSettings () const;
        void changed ();                    // a choice
        void drawCharts ();
        void showChart (const Ensemble::Chart &chart, const QDateTime &run);
};

#endif
