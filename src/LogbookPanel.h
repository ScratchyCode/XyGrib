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


#ifndef LOGBOOKPANEL_H
#define LOGBOOKPANEL_H

#include <QDockWidget>
#include <QTimer>
#include <optional>

#include "Logbook.h"
#include "LogbookLayer.h"

class QCheckBox;
class QComboBox;
class QDateTimeEdit;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;
class AngleSpinBox;
class GriddedPlotter;
class RoutePanel;
namespace PanelTools {class Sheet;}

//---------------------------------------------------------------------------
// "Logbook", in the menu Sea: the fixes noted on board, the drift that was met
// compared with the current of the forecast, and what to steer now. The
// calculations are in Logbook, the marks on the map in LogbookLayer.
//---------------------------------------------------------------------------
class LogbookPanel : public QDockWidget
{
    Q_OBJECT

    public:
        // routePanel: for the destination and the boat; can be missing.
        LogbookPanel (const QString &fileName, RoutePanel *routePanel, QWidget *parent);

        const LogbookLayer *logbookLayer () const {return &layer;}
        const Logbook::Book &logbook () const {return book;}

        // The data open. nullptr: none, or about to be deleted.
        void setPlotter (GriddedPlotter *plotter);

    public slots:
        void pointPicked (double lon, double lat);
        void stopPicking ();
        void updateTimeZone ();

    signals:
        void logbookChanged ();             // to be drawn again
        void pickingPoint (bool on);        // the next click on the map is for it
        void routeAsked ();                 // the route starts from the last fix

    protected:
        bool event (QEvent *event) override;

    private:
        Logbook::Book   book;
        RoutePanel     *routePanel;
        GriddedPlotter *plotter = nullptr;
        LogbookLayer    layer;
        QTimer          clock;              // the time of a new fix is now

        qint64 time = 0;                    // UTC
        bool   timeChosen = false;          // or now
        bool   positionChosen = false;
        bool   hasDestination = false;
        bool   settingValues = false;       // by the program, not by the user
        std::optional<double> edited;       // time of the fix being changed

        // Fix
        AngleSpinBox   *sbLat{}, *sbLon{};
        QPushButton    *btPick{};
        QDateTimeEdit  *edTime{};
        QLabel         *lbTimeZone{};
        QPushButton    *btNow{};
        QCheckBox      *chkStart{};
        QSpinBox       *sbHeading{};
        QDoubleSpinBox *sbCorrection{};
        QComboBox      *cbLog{};
        QDoubleSpinBox *sbLog{};
        QCheckBox      *chkEngine{};
        QCheckBox      *chkWind{};
        QSpinBox       *sbWindFrom{};
        QSpinBox       *sbWindSpeed{};
        QLineEdit      *edNote{};
        QPushButton    *btSave{};
        QPushButton    *btCancel{};
        QLabel         *lbMessage{};
        // Destination
        AngleSpinBox   *sbToLat{}, *sbToLon{};
        QPushButton    *btPickTo{};
        QPushButton    *btOfRoute{};
        QDoubleSpinBox *sbSpeed{};
        // Results
        QLabel         *lbResult{};
        QPushButton    *btRoute{};
        QTableWidget   *table{};
        QPushButton    *btEdit{};
        QPushButton    *btDelete{};
        QPushButton    *btExport{};

        QGroupBox *createFixBox ();
        QGroupBox *createDestinationBox ();
        QGroupBox *createResultBox ();
        QGroupBox *createTableBox ();
        void readSettings ();
        void saveSettings () const;

        void setTime (qint64 date);
        void setTimeToNow ();
        void prepareNewFix ();
        void showInFields (const Logbook::Fix &fix);
        void updateFields ();
        void showMessage (const QString &text);
        void saveFix ();
        void editFix ();
        void deleteFix ();
        void exportCopy ();
        void destinationOfRoute ();

        int  chosenFix () const;            // -1: none
        void fillForecast ();
        void updateAll (std::optional<double> chosenTime = std::nullopt);
        void updateTable (std::optional<double> chosenTime);
        void updateResult ();
        void updateLayer ();
        void addSteering (PanelTools::Sheet &sheet, QStringList &notes, size_t index) const;
        void addLeg (PanelTools::Sheet &sheet, QStringList &notes, size_t index) const;
        void addPassage (PanelTools::Sheet &sheet, QStringList &notes, size_t index) const;
};

#endif
