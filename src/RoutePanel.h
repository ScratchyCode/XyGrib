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


#ifndef ROUTEPANEL_H
#define ROUTEPANEL_H

#include <QDockWidget>
#include <QTimer>
#include <optional>

#include "LandMap.h"
#include "MapHandles.h"
#include "RouteLayer.h"
#include "SailRoute.h"
#include "ShoalMap.h"

class QAction;
class QCheckBox;
class QComboBox;
class QDateTimeEdit;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QMenu;
class QNetworkAccessManager;
class QPushButton;
class QSpinBox;
class QTableWidget;
class AngleSpinBox;
class GriddedPlotter;
namespace PanelTools {class PickButton; class Sheet;}

//---------------------------------------------------------------------------
// "Weather routing", in the menu Sea: the boat, the route, the results. Every
// change is calculated at once (SailRoute) and drawn on the map (RouteLayer).
// The wind is that of the file open, whatever its model.
//---------------------------------------------------------------------------
class RoutePanel : public QDockWidget, public MapHandles
{
    Q_OBJECT

    public:
        explicit RoutePanel (QWidget *parent);
        ~RoutePanel ();

        // The route as drawn on the map; empty when the panel is closed.
        RouteLayer *routeLayer () {return &layer;}
        const SailRoute::Route &currentRoute () const {return route;}
        const std::vector<LandMap::Stretch> &landOnTheRoute () const {return land;}
        const ShoalMap::Result &shoalsOnTheRoute () const {return shoals;}

        // The data open. nullptr: none, or about to be deleted.
        void setPlotter (GriddedPlotter *plotter);

        // To look for the shoals on the route, see ShoalMap. Without it nothing is
        // told about them.
        void setNetwork (QNetworkAccessManager *manager, const QString &cacheDirectory);

        // The boat at the point of the route under the mouse, that is also
        // marked on the map. Empty: the mouse is not on the route.
        QString textUnderMouse (const Projection *proj, const QPointF &mouse);
        void mouseLeft ();

        // The waypoints that the user moves on the map (Plan::via): a new one is made by
        // dragging the line. The weather and the times follow at every movement.
        bool isHandle (const Projection *proj, const QPointF &mouse) const override;
        bool grab (const Projection *proj, const QPointF &mouse) override;
        void dragTo (const Projection *proj, const QPointF &mouse) override;
        void drop (bool moved) override;
        const std::vector<SailRoute::Position> &waypointsMoved () const {return via;}
        // Actions for what is under the mouse. False: nothing is there.
        bool fillMenu (QMenu *menu, const Projection *proj, const QPointF &mouse);

        // The switches of the depths, the same ones as in the menu
        void setDepthActions (QAction *depths, QAction *seamarks);

        // For the logbook: the destination, when there is one, and the boat.
        std::optional<SailRoute::Position> destination () const;
        // Where a boat that is there goes now: a waypoint, or the destination.
        std::optional<SailRoute::Position> nextPlace (const SailRoute::Position &boat) const;
        SailRoute::RoughBoat boatAtItsBest () const;        // efficiency 100 %
        int efficiency () const;                            // %
        // The route goes on from where the boat is.
        void startFrom (const SailRoute::Position &place, qint64 time);

        // Model whose wind suits a route best
        static QString recommendedModel (const SailRoute::Route &route, double now);

    public slots:
        void pointPicked (double lon, double lat);
        void stopPicking ();
        void updateTimeZone ();

    signals:
        void dragged (const QString &text);         // what changes, near the mouse
        void timeAsked (double time);       // when the boat is at the waypoint moved
        void routeChanged ();               // to be drawn again
        void pickingPoint (bool on);        // the next click on the map is for it
        // (the light one chooses its model by itself)
        void downloadAsked (double west, double south, double east, double north,
                            const QString &model, int days, bool isLight);

    private:
        GriddedPlotter  *plotter = nullptr;
        RouteLayer       layer;
        SailRoute::Route route;
        SailRoute::Route comparison;
        LandMap          landMap;           // read with the first route
        QString          landFile;
        std::vector<LandMap::Stretch> land; // where the route is on land
        ShoalMap        *shoalMap = nullptr;
        ShoalMap::Result shoals;            // where there is little water
        std::vector<SailRoute::Position> via;
        std::vector<std::vector<SailRoute::Position>> undoList;     // of via
        std::optional<RouteLayer::Grip> grip;           // held by the mouse
        bool             gripMoved = false;
        QTimer           timerTime;         // the mouse is still: the map changes time
        QTimer           timerUpdate;       // many changes, one calculation

        qint64 departure = 0;               // UTC
        bool   departureChosen = false;     // or that of the map
        bool   hasFrom = false;
        bool   hasTo = false;
        bool   settingValues = false;       // by the program, not by the user

        // Boat
        QDoubleSpinBox *sbLength{};
        QComboBox      *cbLength{};
        QComboBox      *cbHull{};
        QLabel         *lbHullSpeed{};
        QSpinBox       *sbEfficiency{};
        // Route
        QComboBox      *cbMode{};
        AngleSpinBox   *sbFromLat{}, *sbFromLon{};
        PanelTools::PickButton *btPickFrom{};
        QDateTimeEdit  *edDeparture{};
        QLabel         *lbTimeZone{};
        QPushButton    *btMapTime{};
        QWidget        *headingFields{};          // one or the other, see cbMode
        QWidget        *destinationFields{};
        QSpinBox       *sbHeading{};
        QSpinBox       *sbHours{};
        AngleSpinBox   *sbToLat{}, *sbToLon{};
        PanelTools::PickButton *btPickTo{};
        QComboBox      *cbPath{};
        QCheckBox      *chkOtherPath{};
        QGroupBox      *viaBox{};
        QPushButton    *btUndo{};
        QPushButton    *btDirect{};
        QCheckBox      *chkMapTime{};
        QDoubleSpinBox *sbMaxWind{};
        QDoubleSpinBox *sbMaxWaves{};
        QComboBox      *cbPropulsion{};
        QLabel         *lbSpeed{};
        QDoubleSpinBox *sbSpeed{};
        QDoubleSpinBox *sbEngineBelow{};
        QComboBox      *cbStep{};
        QComboBox      *cbWaypoints{};
        QSpinBox       *sbWaypoints{};
        QCheckBox      *chkCurrent{};
        QPushButton    *btClear{};
        // Results
        QLabel         *lbSummary{};
        QTableWidget   *tableWaypoints{};
        QLabel         *lbModel{};
        QPushButton    *btDownload{};
        QPushButton    *btLight{};
        // Depths
        QCheckBox      *chkDepths{};
        QCheckBox      *chkSeamarks{};

        QGroupBox *createBoatBox ();
        QGroupBox *createRouteBox ();
        QGroupBox *createViaBox ();
        QGroupBox *createSpeedBox ();
        QGroupBox *createLimitsBox ();
        QGroupBox *createPointsBox ();
        QGroupBox *createResultBox ();
        QGroupBox *createDepthBox ();
        void readSettings ();
        void saveSettings () const;

        SailRoute::Plan::Mode mode () const;
        SailRoute::Plan::Path path () const;
        SailRoute::Plan::Propulsion propulsion () const;
        SailRoute::HullProfile hull () const;
        double waterlineLength () const;
        SailRoute::RoughBoat boat () const;
        SailRoute::Plan plan () const;
        SailRoute::Sampler current () const;        // empty: none, or not wanted
        bool endsInHarbour () const;
        void setDeparture (qint64 date);
        void setDepartureOfMap ();
        void changed ();
        void updateFields ();
        void updateRoute ();
        void changeVia (const std::vector<SailRoute::Position> &places);
        void undo ();
        void askTime ();
        const SailRoute::Point *pointHeld () const;
        bool hasDirectRoute () const;               // to compare with
        SailRoute::Limits limits () const;
        void addWeather (PanelTools::Sheet &sheet, QStringList &notes) const;
        QString comparisonTable () const;
        QString textWhileDragging () const;
        void updateLand ();
        void updateShoals ();
        void updateMarks ();
        void updateSummary ();
        QStringList shoalWarning () const;
        QStringList shoalNotes () const;
        void updateTable ();
        void updateModel ();
        void addVmg (PanelTools::Sheet &sheet, const SailRoute::Point &point) const;
        QString describe (const SailRoute::Point &point, const QString &title) const;
        void clearRoute ();
        void askDownload (bool isLight);
};

#endif
