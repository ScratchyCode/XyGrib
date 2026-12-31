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


#ifndef DISPERSIONPANEL_H
#define DISPERSIONPANEL_H

#include <QDockWidget>
#include <map>
#include <memory>
#include <optional>
#include <vector>

#include "Dispersion.h"
#include "EnsembleDownload.h"
#include "LastTask.h"

class DispersionMap;
class EnsembleDownloadBox;
class QCheckBox;
class QComboBox;
class QGroupBox;
class QLabel;
class QPushButton;
class QSlider;
class QSpinBox;
class QToolButton;
class TimeChart;

//---------------------------------------------------------------------------
// Panel "Dispersion matrix" (menu Ensemble): where the models disagree on the map, which one
// goes away from the others, how much in all, from when. While it is open its map takes the
// place of the data of the file, that does not change.
//---------------------------------------------------------------------------
class DispersionPanel : public QDockWidget
{
    Q_OBJECT

    public:
        DispersionPanel (EnsembleDownload *download, const Dispersion::Climate &climate, QWidget *parent);

        // For the map; nullptr: nothing to show
        std::shared_ptr<const DispersionMap> map () const;
        int  time () const;                 // its place in Ensemble::forecastHours ()
        void showFile ();                   // the map goes back to the file open
        void updateTimeZone ();
        // Only the part where all the models are
        void setArea (const GeoArea &area);

    signals:
        void mapChanged ();
        void areaOfTheMapAsked ();          // setArea () with what the map shows
        void selectedAreaAsked ();          // setArea () with the rectangle on the map

    protected:
        bool event (QEvent *event) override;

    private:
        EnsembleDownload *download;
        const Dispersion::Climate &climate;
        LastTask          curves, field;            // the calculations of all the times, of one
        std::vector<QCheckBox *> quantities;
        QSpinBox         *sbDays{};
        QLabel           *lbArea{}, *lbDays{};
        EnsembleDownloadBox *box;

        QWidget          *results;
        QComboBox        *cbQuantity{}, *cbColors{};
        QCheckBox        *cbShow{};
        QSlider          *slTime{};
        QToolButton      *btBefore{}, *btAfter{};
        QLabel           *lbTime{}, *lbNumber{}, *lbModels{}, *lbNotes{};
        TimeChart        *chart{};
        bool settingValues = false;

        // What the results are about
        GeoArea area {-180, -90, 180, 90};
        struct
        {
            Dispersion::Grid grid;
            QDateTime run;
        } about;                            // the comparisons below
        std::vector<int> hours;
        std::map<int, std::vector<Dispersion::Comparison>> comparisons;     // of each quantity
        std::shared_ptr<const DispersionMap> shown;

        QGroupBox *createAreaBox ();
        QGroupBox *createChoiceBox ();
        QWidget   *createResultsBox ();
        void readSettings ();
        void saveSettings () const;
        std::vector<int> wanted () const;           // quantities
        int  quantity () const;                     // the one shown
        void changed ();                            // a choice about what to download
        void compareAll ();                         // all the times, then one
        void compareNow ();                         // the time and the quantity shown
        void showComparison (const Dispersion::Comparison &comparison);
        void showCurves ();
        const Dispersion::Comparison *current () const;
        QDateTime timeOf (int hour) const;
};

#endif
