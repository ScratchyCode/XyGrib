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


#include "RoutePanel.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QPushButton>
#include <QScrollBar>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <array>
#include <cmath>

#include "AngleSpinBox.h"
#include "GriddedPlotter.h"
#include "GriddedReader.h"
#include "PanelTools.h"
#include "Projection.h"
#include "RouteWeather.h"
#include "ShallowIsobaths.h"
#include "Util.h"

using namespace PanelTools;
using SailRoute::Plan;
using SailRoute::Point;
using SailRoute::Route;

namespace {

const int HOUR = 3600;

QString shortDuration (double hours)        // +3h, +3h05
{
    const int minutes = int (std::lround (hours * 60));
    QString s = QString ("+%1h").arg (minutes / 60);
    if (minutes % 60)
        s += QString ("%1").arg (minutes % 60, 2, 10, QChar ('0'));
    return s;
}
qint64 toTheMinute (double time)
{
    return std::llround (time / 60) * 60;
}
QString utcAndLocal (double time)
{
    const QDateTime utc = QDateTime::fromSecsSinceEpoch (toTheMinute (time), Qt::UTC);
    const QDateTime local = utc.toLocalTime ();
    return RoutePanel::tr ("%1 UTC (%2 local time)")
            .arg (dayAndTime (utc),
                  local.date () == utc.date () ? local.toString ("hh:mm")
                                               : dayAndTime (local));
}

//---------------------------------------------------------------------------
QString pointOfSailName (SailRoute::PointOfSail sail)
{
    switch (sail) {
        case SailRoute::SAIL_NO_GO:        return RoutePanel::tr ("no-go zone, head to wind");
        case SailRoute::SAIL_CLOSE_HAULED: return RoutePanel::tr ("close hauled");
        case SailRoute::SAIL_BEAM_REACH:   return RoutePanel::tr ("beam reach");
        case SailRoute::SAIL_BROAD_REACH:  return RoutePanel::tr ("broad reach");
        case SailRoute::SAIL_RUNNING:      return RoutePanel::tr ("running");
        default:                           return RoutePanel::tr ("dead run, unstable");
    }
}

void connectSwitch (QCheckBox *box, QAction *action)
{
    box->setChecked (action->isChecked ());
    QObject::connect (action, &QAction::toggled, box, &QCheckBox::setChecked);
    // (trigger: like a click in the menu)
    QObject::connect (box, &QCheckBox::toggled, action, [action] (bool on) {
        if (action->isChecked () != on)
            action->trigger ();
    });
}

} // namespace

//===========================================================================
RoutePanel::RoutePanel (QWidget *parent)
    : QDockWidget (tr ("Route projection"), parent)
{
    setObjectName ("routePanel");
    setAllowedAreas (Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);

    // The results stay in view while the fields above them scroll.
    auto *splitter = new QSplitter (Qt::Vertical);
    splitter->setChildrenCollapsible (false);
    splitter->addWidget (scrollArea ({createBoatBox (), createRouteBox (), createLimitsBox (),
                                      createDepthBox ()}));
    splitter->addWidget (scrollArea ({createResultBox ()}));
    splitter->setStretchFactor (0, 3);
    splitter->setStretchFactor (1, 2);
    setWidget (splitter);

    FieldKeys::install (splitter);

    timerUpdate.setSingleShot (true);
    timerUpdate.setInterval (0);
    connect (&timerUpdate, &QTimer::timeout, this, &RoutePanel::updateRoute);
    timerTime.setSingleShot (true);
    timerTime.setInterval (250);
    connect (&timerTime, &QTimer::timeout, this, &RoutePanel::askTime);
    connect (toggleViewAction (), &QAction::toggled, this, [this] (bool shown) {
        if (! shown) {
            grip.reset ();
            timerTime.stop ();
            stopPicking ();
            saveSettings ();
        }
        changed ();
    });

    readSettings ();
    setDepartureOfMap ();
    updateFields ();
    updateRoute ();
}
//---------------------------------------------------------------------------
RoutePanel::~RoutePanel ()
{
    saveSettings ();
}

//===========================================================================
// Fields
//===========================================================================
QGroupBox *RoutePanel::createBoatBox ()
{
    auto *box = new QGroupBox (tr ("Boat data"));
    QFormLayout *form = formLayout (box);

    sbLength = new QDoubleSpinBox;
    sbLength->setRange (2, 100);
    sbLength->setDecimals (2);
    sbLength->setSingleStep (0.1);
    sbLength->setSuffix (" m");
    cbLength = new QComboBox;
    cbLength->addItem (tr ("LOA"));
    cbLength->addItem (tr ("LWL"));
    cbLength->setToolTip (tr ("LOA: length overall. LWL: length at the waterline, "
                              "taken as 85 % of the LOA when only that one is known."));
    form->addRow (tr ("Length:"), row ({sbLength, cbLength}));

    cbHull = new QComboBox;
    cbHull->addItem (tr ("Cruising"),                 int (SailRoute::HULL_CRUISING));
    cbHull->addItem (tr ("Standard (cruiser-racer)"), int (SailRoute::HULL_STANDARD));
    cbHull->addItem (tr ("Performance (racing)"),     int (SailRoute::HULL_FAST));
    cbHull->addItem (tr ("Light racer (planing)"),    int (SailRoute::HULL_PLANING));
    cbHull->setToolTip (tr ("A heavy hull is held back by its own wave and goes little beyond the "
                            "hull speed. A light one with a flat stern planes, and leaves it far "
                            "behind in a fresh wind."));
    form->addRow (tr ("Hull:"), cbHull);

    lbHullSpeed = new QLabel;
    lbHullSpeed->setToolTip (tr ("2.43 x square root of the LWL in metres, x 0.85 for a "
                                 "cruising hull, x 1.1 for a performance one"));
    form->addRow (tr ("Hull speed:"), lbHullSpeed);

    sbEfficiency = new QSpinBox;
    sbEfficiency->setRange (50, 110);
    sbEfficiency->setSingleStep (5);
    sbEfficiency->setSuffix (" %");
    sbEfficiency->setToolTip (tr ("Of the speeds under sail. 100 % is a racing crew with a clean "
                                  "hull. Lower it if the real boat is slower. Leeway and waves "
                                  "against a fresh wind are already counted."));
    form->addRow (tr ("Efficiency:"), sbEfficiency);

    connect (sbLength, &QDoubleSpinBox::valueChanged, this, &RoutePanel::changed);
    connect (cbLength, &QComboBox::currentIndexChanged, this, &RoutePanel::changed);
    connect (cbHull,   &QComboBox::currentIndexChanged, this, &RoutePanel::changed);
    connect (sbEfficiency, &QSpinBox::valueChanged, this, &RoutePanel::changed);
    return box;
}

//---------------------------------------------------------------------------
QGroupBox *RoutePanel::createRouteBox ()
{
    auto *box = new QGroupBox (tr ("Route"));
    QFormLayout *form = formLayout (box);

    const auto newPickButton = [this] {
        auto *button = new QPushButton (tr ("Choose on the map"));
        button->setCheckable (true);
        button->setToolTip (tr ("Then click on the map. Dragging moves it as usual."));
        return button;
    };
    const auto addPlace = [&] (QFormLayout *layout, const QString &title,
                               AngleSpinBox *&lat, AngleSpinBox *&lon, QPushButton *&pick) {
        lat = new AngleSpinBox (AngleSpinBox::LATITUDE);
        lon = new AngleSpinBox (AngleSpinBox::LONGITUDE);
        pick = newPickButton ();
        layout->addRow (title, pick);
        layout->addRow (row ({lat, lon}));
    };

    addPlace (form, tr ("Departure:"), sbFromLat, sbFromLon, btPickFrom);

    edDeparture = new QDateTimeEdit;
    edDeparture->setTimeSpec (Qt::UTC);         // see zoneOffset()
    edDeparture->setDisplayFormat ("dd/MM/yyyy HH:mm");
    edDeparture->setCalendarPopup (true);
    lbTimeZone = new QLabel;
    btMapTime = new QPushButton (tr ("Time of the map"));
    btMapTime->setToolTip (tr ("Depart at the time shown on the map"));
    form->addRow (tr ("Time:"), btMapTime);
    QHBoxLayout *lay = row ({edDeparture, lbTimeZone});
    lay->setStretch (0, 1);
    form->addRow (lay);

    cbMode = new QComboBox;
    cbMode->addItem (tr ("Heading and duration"));
    cbMode->addItem (tr ("From A to B"));
    cbMode->setToolTip (tr ("Heading and duration: dead reckoning, where the boat is after some hours.\n"
                            "From A to B: the two places are fixed, the times are calculated."));
    form->addRow (cbMode);

    //-------------------- by heading
    auto *byHeading = new QWidget;
    QFormLayout *fields = formLayout (byHeading);
    fields->setContentsMargins (0, 0, 0, 0);
    sbHeading = new QSpinBox;
    sbHeading->setRange (0, 359);
    sbHeading->setWrapping (true);
    sbHeading->setSuffix ("°");
    sbHeading->setToolTip (tr ("True heading"));
    sbHours = new QSpinBox;
    sbHours->setRange (1, 720);
    sbHours->setSuffix (" h");
    fields->addRow (tr ("Heading:"), sbHeading);
    fields->addRow (tr ("Duration:"), sbHours);
    //-------------------- to the destination
    auto *toDestination = new QWidget;
    fields = formLayout (toDestination);
    fields->setContentsMargins (0, 0, 0, 0);
    addPlace (fields, tr ("Destination:"), sbToLat, sbToLon, btPickTo);
    cbPath = new QComboBox;
    cbPath->addItem (tr ("Great circle (shortest)"),        int (Plan::GREAT_CIRCLE));
    cbPath->addItem (tr ("Rhumb line (constant heading)"),  int (Plan::RHUMB_LINE));
    cbPath->setToolTip (tr ("Nearly the same in the Mediterranean, different in the ocean"));
    chkOtherPath = new QCheckBox (tr ("Show the other line too"));
    chkOtherPath->setToolTip (tr ("Dashed, to compare the great circle and the rhumb line"));
    fields->addRow (cbPath);
    fields->addRow (chkOtherPath);
    fields->addRow (wrappedLabel ("<i>" + tr ("To go around bad weather drag the line on the map: it "
                    "gets a waypoint there. The waypoints can be moved, and removed with the right "
                    "button.") + "</i>"));
    btUndo = new QPushButton (tr ("Undo"));
    btUndo->setToolTip (tr ("Undo the last change of the waypoints"));
    btDirect = new QPushButton (tr ("Direct route"));
    btDirect->setToolTip (tr ("Remove all the waypoints moved"));
    fields->addRow (row ({btUndo, btDirect}));
    chkMapTime = new QCheckBox (tr ("Weather of when the boat gets there"));
    chkMapTime->setToolTip (tr ("When a waypoint is moved or clicked, the map goes to the time the boat "
                                "is there: the low is shown where it will be then"));
    fields->addRow (chkMapTime);
    connect (btUndo, &QPushButton::clicked, this, &RoutePanel::undo);
    connect (btDirect, &QPushButton::clicked, this, [this] {changeVia ({});});
    modeFields = new QStackedWidget;
    modeFields->addWidget (byHeading);
    modeFields->addWidget (toDestination);
    form->addRow (modeFields);

    cbPropulsion = new QComboBox;
    cbPropulsion->addItem (tr ("Sails only"),       int (Plan::SAIL));
    cbPropulsion->addItem (tr ("Sails and engine"), int (Plan::SAIL_AND_ENGINE));
    cbPropulsion->addItem (tr ("Constant speed"),   int (Plan::CONSTANT_SPEED));
    cbPropulsion->setToolTip (tr ("Sails: the speed comes from the forecast wind, its angle and the "
                                  "boat; without wind the boat stops. Against the wind it is the speed "
                                  "made good by tacking.\n"
                                  "Constant speed: always the same, whatever the wind."));
    form->addRow (tr ("Propulsion:"), cbPropulsion);
    const auto newSpeedBox = [] (double lowest) {
        auto *box = new QDoubleSpinBox;
        box->setRange (lowest, 60);
        box->setDecimals (1);
        box->setSingleStep (0.1);
        box->setSuffix (" kt");
        return box;
    };
    lbSpeed = new QLabel;
    sbSpeed = newSpeedBox (0.1);
    sbSpeed->setObjectName ("speed");
    form->addRow (lbSpeed, sbSpeed);
    sbEngineBelow = newSpeedBox (0);
    sbEngineBelow->setObjectName ("engineBelow");
    sbEngineBelow->setToolTip (tr ("The engine is used where the sails would give less than this speed"));
    form->addRow (tr ("Engine below:"), sbEngineBelow);
    chkCurrent = new QCheckBox (tr ("Take the sea current into account"));
    chkCurrent->setToolTip (tr ("When the open file has currents: with a constant heading they carry the "
                                "boat away, from A to B the heading is corrected."));
    form->addRow (chkCurrent);

    cbStep = new QComboBox;
    cbStep->addItem (tr ("every 30 minutes"), 30);
    cbStep->addItem (tr ("every hour"), 60);
    form->addRow (tr ("Points:"), cbStep);

    cbWaypoints = new QComboBox;
    cbWaypoints->addItem (tr ("none"),              int (Plan::NO_WAYPOINTS));
    cbWaypoints->addItem (tr ("number of legs"),    int (Plan::BY_LEGS));
    cbWaypoints->addItem (tr ("every ... hours"),   int (Plan::BY_HOURS));
    cbWaypoints->addItem (tr ("every ... miles"),   int (Plan::BY_MILES));
    sbWaypoints = new QSpinBox;
    sbWaypoints->setRange (1, 500);
    form->addRow (new QLabel (tr ("Check waypoints:")));
    form->addRow (row ({cbWaypoints, sbWaypoints}));

    btClear = new QPushButton (tr ("Clear the route"));
    form->addRow (btClear);

    //--------------------
    for (AngleSpinBox *sb : {sbFromLat, sbFromLon, sbToLat, sbToLon})
        connect (sb, &QDoubleSpinBox::valueChanged, this, [this, sb] {
            if (! settingValues)
                (sb == sbFromLat || sb == sbFromLon ? hasFrom : hasTo) = true;
            changed ();
        });
    connect (btPickFrom, &QPushButton::toggled, this, [this] (bool on) {
        if (on)
            btPickTo->setChecked (false);
        emit pickingPoint (on || btPickTo->isChecked ());
    });
    connect (btPickTo, &QPushButton::toggled, this, [this] (bool on) {
        if (on)
            btPickFrom->setChecked (false);
        emit pickingPoint (on || btPickFrom->isChecked ());
    });
    connect (edDeparture, &QDateTimeEdit::dateTimeChanged, this, [this] (const QDateTime &t) {
        if (settingValues)
            return;
        const qint64 shown = t.toSecsSinceEpoch ();
        departure = shown - zoneOffset (shown - zoneOffset (shown));
        departureChosen = true;
        changed ();
    });
    connect (btMapTime, &QPushButton::clicked, this, [this] {
        departureChosen = false;
        setDepartureOfMap ();
        changed ();
    });
    connect (cbMode, &QComboBox::currentIndexChanged, this, [this] {
        stopPicking ();
        changed ();
    });
    connect (cbStep,      &QComboBox::currentIndexChanged, this, &RoutePanel::changed);
    connect (cbWaypoints, &QComboBox::currentIndexChanged, this, &RoutePanel::changed);
    connect (sbHeading,   &QSpinBox::valueChanged, this, &RoutePanel::changed);
    connect (sbHours,     &QSpinBox::valueChanged, this, &RoutePanel::changed);
    connect (sbWaypoints, &QSpinBox::valueChanged, this, &RoutePanel::changed);
    for (QDoubleSpinBox *sb : {sbSpeed, sbEngineBelow})
        connect (sb, &QDoubleSpinBox::valueChanged, this, &RoutePanel::changed);
    for (QComboBox *combo : {cbPath, cbPropulsion})
        connect (combo, &QComboBox::currentIndexChanged, this, &RoutePanel::changed);
    for (QCheckBox *chk : {chkOtherPath, chkCurrent})
        connect (chk, &QCheckBox::toggled, this, &RoutePanel::changed);
    connect (btClear, &QPushButton::clicked, this, &RoutePanel::clearRoute);
    return box;
}

//---------------------------------------------------------------------------
QGroupBox *RoutePanel::createLimitsBox ()
{
    auto *box = new QGroupBox (tr ("Weather limits"));
    QFormLayout *form = formLayout (box);
    const auto newBox = [this] (double highest, double step, int decimals, const QString &unit) {
        auto *sb = new QDoubleSpinBox;
        sb->setRange (0, highest);
        sb->setDecimals (decimals);
        sb->setSingleStep (step);
        sb->setSuffix (" " + unit);
        sb->setSpecialValueText (tr ("none"));
        sb->setToolTip (tr ("Where the boat would meet more than this, the route has a red band"));
        connect (sb, &QDoubleSpinBox::valueChanged, this, &RoutePanel::changed);
        return sb;
    };
    sbMaxWind = newBox (100, 1, 0, "kt");
    sbMaxWind->setObjectName ("maxWind");
    sbMaxWaves = newBox (20, 0.5, 1, "m");
    sbMaxWaves->setObjectName ("maxWaves");
    form->addRow (tr ("Highest wind:"), sbMaxWind);
    form->addRow (tr ("Highest waves:"), sbMaxWaves);
    return box;
}

//---------------------------------------------------------------------------
QGroupBox *RoutePanel::createResultBox ()
{
    auto *box = new QGroupBox (tr ("Result"));
    auto *lay = new QVBoxLayout (box);
    lay->setContentsMargins (6, 4, 6, 4);
    lay->setSpacing (4);
    lbSummary = wrappedLabel ();
    lay->addWidget (lbSummary);

    tableWaypoints = new QTableWidget (0, 6);
    tableWaypoints->setHorizontalHeaderLabels ({ tr ("Waypoint"), tr ("Time"), tr ("NM"),
                                tr ("Wind"), tr ("TWA"), tr ("Position") });
    tableWaypoints->setEditTriggers (QAbstractItemView::NoEditTriggers);
    tableWaypoints->setSelectionBehavior (QAbstractItemView::SelectRows);
    tableWaypoints->setHorizontalScrollMode (QAbstractItemView::ScrollPerPixel);
    tableWaypoints->verticalHeader ()->hide ();
    tableWaypoints->verticalHeader ()->setDefaultSectionSize (fontMetrics ().height () + 6);
    tableWaypoints->horizontalHeader ()->setSectionResizeMode (QHeaderView::ResizeToContents);
    tableWaypoints->horizontalHeaderItem (3)->setToolTip (
                tr ("Of the forecast, at the time the boat is there"));
    tableWaypoints->horizontalHeaderItem (4)->setToolTip (
                tr ("Angle between the bow and the wind. When the current is taken into account "
                    "it is that of the wind over the water, the one the boat feels."));
    lay->addWidget (tableWaypoints);

    lbModel = wrappedLabel ();
    lay->addWidget (lbModel);
    btDownload = new QPushButton (tr ("Download the wind for this route..."));
    btDownload->setToolTip (tr ("Opens the download window with the area, the model and the "
                                "days of the route already chosen"));
    lay->addWidget (btDownload);
    connect (btDownload, &QPushButton::clicked, this, &RoutePanel::askDownload);
    return box;
}

//---------------------------------------------------------------------------
QGroupBox *RoutePanel::createDepthBox ()
{
    auto *box = new QGroupBox (tr ("Seabed"));
    auto *lay = new QVBoxLayout (box);
    lay->setContentsMargins (6, 4, 6, 4);
    lay->setSpacing (4);
    chkDepths = new QCheckBox (tr ("Depths and isobaths (open data)"));
    chkSeamarks = new QCheckBox (tr ("Seamarks (OpenSeaMap)"));
    lay->addWidget (chkDepths);
    lay->addWidget (wrappedLabel ("<i>" + tr ("Open depth data, for guidance only. They do not replace "
                    "the official nautical charts for navigation near the coast, rocks or "
                    "shallow waters.") + "</i>"));
    lay->addWidget (chkSeamarks);
    return box;
}
//---------------------------------------------------------------------------
void RoutePanel::setDepthActions (QAction *depths, QAction *seamarks)
{
    connectSwitch (chkDepths, depths);
    connectSwitch (chkSeamarks, seamarks);
}

//---------------------------------------------------------------------------
void RoutePanel::readSettings ()
{
    settingValues = true;
    const auto setting = [] (const char *name, const QVariant &value) {
        return Util::getSetting (QString ("route_") + name, value);
    };
    const auto choose = [] (QComboBox *combo, const QVariant &data) {
        combo->setCurrentIndex (qMax (0, combo->findData (data.toInt ())));
    };
    sbLength->setValue (setting ("boatLength", 11).toDouble ());
    cbLength->setCurrentIndex (setting ("boatLengthIsWaterline", false).toBool () ? 1 : 0);
    choose (cbHull, setting ("hull", int (SailRoute::HULL_CRUISING)));
    sbEfficiency->setValue (setting ("efficiency", 90).toInt ());
    cbMode->setCurrentIndex (setting ("toDestination", false).toBool () ? 1 : 0);
    sbHeading->setValue (setting ("heading", 90).toInt ());
    sbHours->setValue (setting ("hours", 12).toInt ());
    sbSpeed->setValue (setting ("speed", 5).toDouble ());
    choose (cbPropulsion, setting ("propulsion", int (Plan::SAIL)));
    sbEngineBelow->setValue (setting ("engineBelow", 3).toDouble ());
    choose (cbPath, setting ("path", int (Plan::GREAT_CIRCLE)));
    chkOtherPath->setChecked (setting ("compareRhumbLine", false).toBool ());
    chkCurrent->setChecked (setting ("useCurrent", true).toBool ());
    choose (cbStep, setting ("step", 60));
    choose (cbWaypoints, setting ("waypoints", int (Plan::BY_LEGS)));
    sbWaypoints->setValue (setting ("waypointValue", 4).toInt ());
    hasFrom = setting ("hasDeparture", false).toBool ();
    sbFromLon->setValue (setting ("departureLon", 0).toDouble ());
    sbFromLat->setValue (setting ("departureLat", 0).toDouble ());
    hasTo = setting ("hasDestination", false).toBool ();
    sbToLon->setValue (setting ("destinationLon", 0).toDouble ());
    sbToLat->setValue (setting ("destinationLat", 0).toDouble ());
    chkMapTime->setChecked (setting ("mapFollows", true).toBool ());
    sbMaxWind->setValue (setting ("maxWind", 30).toDouble ());
    sbMaxWaves->setValue (setting ("maxWaves", 4).toDouble ());
    for (const QString &place : setting ("via", "").toString ().split (';', Qt::SkipEmptyParts)) {
        const QStringList angles = place.split (' ');
        bool okLon = false, okLat = false;
        const double lon = angles.value (0).toDouble (&okLon);
        const double lat = angles.value (1).toDouble (&okLat);
        if (okLon && okLat && std::fabs (lon) <= 180 && std::fabs (lat) < 90)
            via.push_back ({lon, lat});
    }
    settingValues = false;
}
//---------------------------------------------------------------------------
void RoutePanel::saveSettings () const
{
    QStringList places;
    for (const SailRoute::Position &p : via)
        places << QString::number (p.lon, 'f', 6) + " " + QString::number (p.lat, 'f', 6);
    const QHash<QString, QVariant> settings {
        { "route_boatLength", sbLength->value () },
        { "route_boatLengthIsWaterline", cbLength->currentIndex () == 1 },
        { "route_hull", cbHull->currentData () },
        { "route_efficiency", sbEfficiency->value () },
        { "route_toDestination", cbMode->currentIndex () == 1 },
        { "route_heading", sbHeading->value () },
        { "route_hours", sbHours->value () },
        { "route_speed", sbSpeed->value () },
        { "route_propulsion", cbPropulsion->currentData () },
        { "route_engineBelow", sbEngineBelow->value () },
        { "route_path", cbPath->currentData () },
        { "route_compareRhumbLine", chkOtherPath->isChecked () },
        { "route_useCurrent", chkCurrent->isChecked () },
        { "route_step", cbStep->currentData () },
        { "route_waypoints", cbWaypoints->currentData () },
        { "route_waypointValue", sbWaypoints->value () },
        { "route_hasDeparture", hasFrom },
        { "route_departureLon", sbFromLon->value () },
        { "route_departureLat", sbFromLat->value () },
        { "route_hasDestination", hasTo },
        { "route_destinationLon", sbToLon->value () },
        { "route_destinationLat", sbToLat->value () },
        { "route_via", places.join (';') },
        { "route_mapFollows", chkMapTime->isChecked () },
        { "route_maxWind", sbMaxWind->value () },
        { "route_maxWaves", sbMaxWaves->value () } };
    Util::setSettings (settings);
}

//===========================================================================
// Changes
//===========================================================================
void RoutePanel::changed ()
{
    if (settingValues)
        return;
    updateFields ();
    timerUpdate.start ();
}

//---------------------------------------------------------------------------
void RoutePanel::setDeparture (qint64 date)
{
    settingValues = true;
    departure = date;
    QString zone;
    Util::applyTimeZone (time_t (date), &zone);
    lbTimeZone->setText (zone);
    edDeparture->setDateTime (QDateTime::fromSecsSinceEpoch (date + zoneOffset (date), Qt::UTC));
    settingValues = false;
}
void RoutePanel::setDepartureOfMap ()
{
    if (plotter && plotter->isReaderOk ())
        setDeparture (plotter->getCurrentDate ());
    else    // the next hour
        setDeparture ((QDateTime::currentSecsSinceEpoch () / HOUR + 1) * HOUR);
}
void RoutePanel::updateTimeZone ()
{
    setDeparture (departure);
    changed ();
}

//---------------------------------------------------------------------------
void RoutePanel::setPlotter (GriddedPlotter *newPlotter)
{
    plotter = newPlotter;
    if (plotter && ! departureChosen)
        setDepartureOfMap ();
    changed ();
    // (the data may be deleted right after)
    if (! plotter)
        updateRoute ();
}

//---------------------------------------------------------------------------
void RoutePanel::pointPicked (double lon, double lat)
{
    const bool isDeparture = btPickFrom->isChecked ();
    if (! isDeparture && ! btPickTo->isChecked ())
        return;
    // Far from the old one it is another route: the old waypoints would be anywhere.
    // (Undo takes them back)
    const AngleSpinBox *oldLon = isDeparture ? sbFromLon : sbToLon;
    const AngleSpinBox *oldLat = isDeparture ? sbFromLat : sbToLat;
    if (! via.empty () && SailRoute::greatCircleDistance ({oldLon->value (), oldLat->value ()},
                                                          {lon, lat}) > 0.1 * route.miles)
        changeVia ({});
    settingValues = true;
    (isDeparture ? sbFromLat : sbToLat)->setValue (lat);
    (isDeparture ? sbFromLon : sbToLon)->setValue (SailRoute::normalized180 (lon));
    settingValues = false;
    (isDeparture ? hasFrom : hasTo) = true;
    stopPicking ();
    // After the departure, the destination is the next thing needed
    if (isDeparture && mode () == Plan::TO_DESTINATION && ! hasTo)
        btPickTo->setChecked (true);
    changed ();
}
void RoutePanel::stopPicking ()
{
    btPickFrom->setChecked (false);
    btPickTo->setChecked (false);
}

//---------------------------------------------------------------------------
void RoutePanel::clearRoute ()
{
    stopPicking ();
    hasFrom = hasTo = false;
    via.clear ();
    undoList.clear ();
    grip.reset ();
    changed ();
}

//===========================================================================
// Waypoints moved on the map
//===========================================================================
void RoutePanel::changeVia (const std::vector<SailRoute::Position> &places)
{
    const size_t MAX_UNDO = 100;
    undoList.push_back (via);
    if (undoList.size () > MAX_UNDO)
        undoList.erase (undoList.begin ());
    via = places;
    changed ();
}
void RoutePanel::undo ()
{
    if (undoList.empty () || grip)
        return;
    via = undoList.back ();
    undoList.pop_back ();
    changed ();
}

//---------------------------------------------------------------------------
bool RoutePanel::isHandle (const Projection *proj, const QPointF &mouse) const
{
    return mode () == Plan::TO_DESTINATION && layer.gripNear (proj, mouse);
}
bool RoutePanel::grab (const Projection *proj, const QPointF &mouse)
{
    grip = mode () == Plan::TO_DESTINATION ? layer.gripNear (proj, mouse) : std::nullopt;
    gripMoved = false;
    return bool (grip);
}
void RoutePanel::dragTo (const Projection *proj, const QPointF &mouse)
{
    if (! grip)                     // the route is not there any more
        return;
    if (! gripMoved) {
        std::vector<SailRoute::Position> places = via;
        if (grip->isNew)
            places.insert (places.begin () + std::min (grip->index, places.size ()), grip->position);
        changeVia (places);
        gripMoved = true;
    }
    if (grip->index >= via.size ())
        return;
    double lon = 0, lat = 0;
    proj->screen2map (int (std::lround (mouse.x ())), int (std::lround (mouse.y ())), &lon, &lat);
    via [grip->index] = { SailRoute::normalized180 (lon), std::clamp (lat, -89.0, 89.0) };
    timerTime.start ();
    changed ();
}
void RoutePanel::drop (bool moved)
{
    if (! grip)
        return;
    if (moved || ! grip->isNew)
        askTime ();
    timerTime.stop ();
    grip.reset ();
    emit dragged (QString ());
    changed ();                     // now the shoals too
}

//---------------------------------------------------------------------------
const Point *RoutePanel::pointHeld () const
{
    if (grip)
        for (const Point &p : route.track)
            if (p.via == int (grip->index))
                return &p;
    return nullptr;
}
void RoutePanel::askTime ()
{
    if (! chkMapTime->isChecked ())
        return;
    if (timerUpdate.isActive ())
        updateRoute ();
    if (const Point *p = pointHeld ())
        emit timeAsked (p->time);
}

//---------------------------------------------------------------------------
bool RoutePanel::fillMenu (QMenu *menu, const Projection *proj, const QPointF &mouse)
{
    if (mode () != Plan::TO_DESTINATION)
        return false;
    const auto here = layer.gripNear (proj, mouse);
    if (! here)
        return false;
    if (here->isNew)
        menu->addAction (tr ("Add a waypoint here"), this, [this, here] {
            std::vector<SailRoute::Position> places = via;
            places.insert (places.begin () + std::min (here->index, places.size ()),
                    { SailRoute::normalized180 (here->position.lon), here->position.lat });
            changeVia (places);
        });
    else
        menu->addAction (tr ("Remove this waypoint"), this, [this, here] {
            std::vector<SailRoute::Position> places = via;
            if (here->index < places.size ())
                places.erase (places.begin () + here->index);
            changeVia (places);
        });
    menu->addAction (tr ("Undo the last change of the waypoints"), this, &RoutePanel::undo)
            ->setEnabled (! undoList.empty ());
    menu->addAction (tr ("Direct route"), this, [this] {changeVia ({});})
            ->setEnabled (! via.empty ());
    return true;
}

//---------------------------------------------------------------------------
Plan::Mode RoutePanel::mode () const
{
    return cbMode->currentIndex () == 1 ? Plan::TO_DESTINATION : Plan::BY_HEADING;
}
Plan::Path RoutePanel::path () const
{
    return Plan::Path (cbPath->currentData ().toInt ());
}
Plan::Propulsion RoutePanel::propulsion () const
{
    return Plan::Propulsion (cbPropulsion->currentData ().toInt ());
}
SailRoute::HullProfile RoutePanel::hull () const
{
    return SailRoute::HullProfile (cbHull->currentData ().toInt ());
}
double RoutePanel::waterlineLength () const
{
    return cbLength->currentIndex () == 1 ? sbLength->value ()
                                          : SailRoute::waterlineLength (sbLength->value ());
}
SailRoute::RoughBoat RoutePanel::boat () const
{
    return SailRoute::RoughBoat (waterlineLength (), hull (), sbEfficiency->value () / 100.0);
}

//---------------------------------------------------------------------------
std::optional<SailRoute::Position> RoutePanel::destination () const
{
    if (! hasTo || mode () != Plan::TO_DESTINATION)
        return std::nullopt;
    return SailRoute::Position { sbToLon->value (), sbToLat->value () };
}
std::optional<SailRoute::Position> RoutePanel::nextPlace (const SailRoute::Position &boat) const
{
    const auto end = destination ();
    if (! end || via.empty ())
        return end;
    const auto ahead = SailRoute::stillAhead (route, via, boat);
    return ahead.empty () ? end : ahead.front ();
}
SailRoute::RoughBoat RoutePanel::boatAtItsBest () const
{
    return SailRoute::RoughBoat (waterlineLength (), hull (), 1);
}
int RoutePanel::efficiency () const
{
    return sbEfficiency->value ();
}
void RoutePanel::startFrom (const SailRoute::Position &place, qint64 time)
{
    const auto ahead = SailRoute::stillAhead (route, via, place);
    if (ahead.size () != via.size ())
        changeVia (ahead);
    settingValues = true;
    sbFromLat->setValue (place.lat);
    sbFromLon->setValue (SailRoute::normalized180 (place.lon));
    settingValues = false;
    hasFrom = true;
    departureChosen = true;
    stopPicking ();
    setDeparture (time);
    changed ();
}

//---------------------------------------------------------------------------
void RoutePanel::updateFields ()
{
    modeFields->setCurrentIndex (cbMode->currentIndex ());
    lbHullSpeed->setText ("<b>" + number (SailRoute::hullSpeed (waterlineLength (),
                                            SailRoute::hullFactor (hull ()))) + " kt</b>");
    switch (propulsion ()) {
        case Plan::SAIL:
            lbSpeed->setText (tr ("Without forecast:"));
            sbSpeed->setToolTip (tr ("Speed where the file has no wind, for example after "
                                     "the end of the forecast"));
            break;
        case Plan::SAIL_AND_ENGINE:
            lbSpeed->setText (tr ("With the engine:"));
            sbSpeed->setToolTip (tr ("Speed with the engine on a flat sea, and where the file has no "
                                     "wind. Against a fresh wind the route uses a lower one."));
            break;
        case Plan::CONSTANT_SPEED:
            lbSpeed->setText (tr ("Speed:"));
            sbSpeed->setToolTip (QString ());
            break;
    }
    sbEngineBelow->setEnabled (propulsion () == Plan::SAIL_AND_ENGINE);
    sbWaypoints->setEnabled (cbWaypoints->currentData ().toInt () != Plan::NO_WAYPOINTS);
    btClear->setEnabled (hasFrom || hasTo);
    btUndo->setEnabled (! undoList.empty ());
    btDirect->setEnabled (! via.empty ());
    chkOtherPath->setEnabled (via.empty ());        // compared with the direct route then
}

//---------------------------------------------------------------------------
Plan RoutePanel::plan () const
{
    Plan p;
    p.mode = mode ();
    p.from.lon = sbFromLon->value ();
    p.from.lat = sbFromLat->value ();
    p.departure = double (departure);
    p.heading = sbHeading->value ();
    p.hours = sbHours->value ();
    p.to.lon = sbToLon->value ();
    p.to.lat = sbToLat->value ();
    p.via = via;
    p.path = path ();
    p.propulsion = propulsion ();
    p.speed = sbSpeed->value ();
    p.engineBelow = sbEngineBelow->value ();
    p.stepMinutes = cbStep->currentData ().toInt ();
    p.waypoints = Plan::Waypoints (cbWaypoints->currentData ().toInt ());
    p.waypointValue = sbWaypoints->value ();
    return p;
}

//===========================================================================
// Route
//===========================================================================
void RoutePanel::updateRoute ()
{
    timerUpdate.stop ();
    layer.clear ();
    route = Route ();
    comparison = Route ();
    land.clear ();

    GriddedReader *reader = plotter && plotter->isReaderOk () ? plotter->getReader () : nullptr;
    const SailRoute::Sampler wind = RouteWeather::wind (reader);
    chkCurrent->setEnabled (bool (RouteWeather::current (reader)));
    const SailRoute::Sampler current = this->current ();

    // Nothing stays on the map once the panel is closed.
    if (! isHidden () && hasFrom && (hasTo || mode () == Plan::BY_HEADING)) {
        const SailRoute::RoughBoat boat = this->boat ();
        const SailRoute::Sampler noCurrent;
        const SailRoute::WaveSampler waves = RouteWeather::waves (reader);
        const Plan p = plan ();
        route = SailRoute::compute (p, boat, wind, current, waves);
        Plan other = p;
        other.waypoints = Plan::NO_WAYPOINTS;
        if (p.mode == Plan::BY_HEADING) {
            if (current && route.driftMiles > 0.05)
                comparison = SailRoute::compute (other, boat, wind, noCurrent);
        }
        else if (! p.via.empty ()) {
            other.via.clear ();
            comparison = SailRoute::compute (other, boat, wind, current, waves);
        }
        else if (chkOtherPath->isChecked ()) {
            other.path = p.path == Plan::RHUMB_LINE ? Plan::GREAT_CIRCLE : Plan::RHUMB_LINE;
            comparison = SailRoute::compute (other, boat, wind, current);
        }
        updateLand ();
        updateMarks ();
    }
    updateShoals ();
    updateSummary ();
    updateTable ();
    updateModel ();
    emit routeChanged ();
    if (gripMoved && grip)
        emit dragged (textWhileDragging ());
}

//---------------------------------------------------------------------------
SailRoute::Sampler RoutePanel::current () const
{
    return chkCurrent->isChecked () && plotter && plotter->isReaderOk ()
                ? RouteWeather::current (plotter->getReader ()) : SailRoute::Sampler ();
}
bool RoutePanel::endsInHarbour () const
{
    return mode () == Plan::TO_DESTINATION && route.end == Route::COMPLETE;
}

//---------------------------------------------------------------------------
// The detailed coastlines can be downloaded while the panel is open.
//---------------------------------------------------------------------------
void RoutePanel::updateLand ()
{
    const QString file = LandMap::bestFile ();
    if (file != landFile) {
        landFile = file;
        landMap.load (file);
    }
    land = landMap.along (route, endsInHarbour ());
}

//---------------------------------------------------------------------------
// The depths arrive a little at a time.
//---------------------------------------------------------------------------
void RoutePanel::setNetwork (QNetworkAccessManager *manager, const QString &cacheDirectory)
{
    delete shoalMap;
    shoalMap = new ShoalMap (manager, cacheDirectory, this);
    connect (shoalMap, &ShoalMap::changed, this, [this] {
        if (route.empty ())
            return;
        updateShoals ();
        updateSummary ();
        emit routeChanged ();
    });
    changed ();
}
void RoutePanel::updateShoals ()
{
    // Without a route it forgets what it was asking. While a waypoint moves nothing is asked:
    // the depths would arrive for places already left.
    shoals = shoalMap && ! (grip && gripMoved) ? shoalMap->along (route, endsInHarbour (), land) : ShoalMap::Result ();
    layer.setShoals (shoals.shoals);
}

//---------------------------------------------------------------------------
void RoutePanel::updateMarks ()
{
    if (route.empty ())
        return;
    std::vector<RouteLayer::Mark> marks;
    marks.push_back ({ route.track.front (), tr ("Departure") });
    const auto endLabel = [&] {
        return (endsInHarbour () ? tr ("Arrival") : tr ("End")) + " " + shortDuration (route.hours);
    };
    for (size_t i = 0; i < route.waypoints.size (); i++) {
        const Point &p = route.waypoints [i];
        const QString name = QString ("WP%1 · ").arg (i + 1);
        marks.push_back ({ p, name + (i + 1 == route.waypoints.size () ? endLabel ()
                                    : p.via >= 0 ? shortDuration (p.hours)
                                    : tr ("Check") + " " + shortDuration (p.hours)) });
    }
    if (route.waypoints.empty ())
        marks.push_back ({ route.track.back (), endLabel () });
    layer.setLimits (limits ());
    layer.setRoute (route, comparison, marks, land);
}

//---------------------------------------------------------------------------
// A warning apart from that of the land, and never silent where nothing is known:
// no warning would seem a good one.
//---------------------------------------------------------------------------
QStringList RoutePanel::shoalWarning () const
{
    if (shoals.shoals.empty ())
        return {};
    double miles = 0;
    for (const LandMap::Stretch &stretch : shoals.shoals)
        miles += stretch.miles ();
    const LandMap::Stretch &first = shoals.shoals.front ();
    const QString howMuch = number (std::max (0.1, miles));
    return { QString ("<b style='background-color:%1; color:#ffffff'>&nbsp;\u26a0 ")
                    .arg (QColor (ShallowIsobaths::DANGER_COLOR).name ())
                + tr ("Danger: shoals") + "&nbsp;</b> "
             + (shoals.shoals.size () == 1
                    ? tr ("less than %1 m of water, or rocks, for %2 NM")
                            .arg (ShallowIsobaths::DANGER).arg (howMuch)
                    : tr ("less than %1 m of water, or rocks, for %2 NM, in %3 places")
                            .arg (ShallowIsobaths::DANGER).arg (howMuch).arg (shoals.shoals.size ()))
             + ", " + tr ("beginning %1 NM from the departure (%2).")
                        .arg (number (first.from), positionText (first.first)) };
}
QStringList RoutePanel::shoalNotes () const
{
    QStringList notes;
    if (! shoalMap)
        return notes;
    if (grip && gripMoved)
        return { tr ("Shoals: they are checked when the waypoint is released.") };
    if (shoals.missing > 0.05)
        notes << (shoals.loading
                ? tr ("Shoals: the depths are arriving, %1 NM still to be checked.")
                        .arg (number (std::max (0.1, shoals.missing)))
                : "<b>" + tr ("Shoals not checked for %1 NM: the depths do not arrive. They need "
                              "the Internet, and are asked again from time to time.")
                        .arg (number (std::max (0.1, shoals.missing))) + "</b>");
    if (! shoals.shoals.empty ())
        notes << tr ("The depths are those of EMODnet, the mean of 115 m: a rock can be missing. "
                     "Look at the nautical chart.");
    else if (shoals.known > 0.05 && shoals.missing <= 0.05)
        notes << tr ("Shoals: less than %1 m never found on the line, but a rock can be missing "
                     "(depths of EMODnet, the mean of 115 m). Look at the nautical chart.")
                    .arg (ShallowIsobaths::DANGER);
    if (shoals.outside > 0.05)
        notes << tr ("Shoals not checked for %1 NM: EMODnet has no depths there.")
                    .arg (number (std::max (0.1, shoals.outside)));
    return notes;
}

//---------------------------------------------------------------------------
void RoutePanel::updateSummary ()
{
    if (route.empty ()) {
        lbSummary->setText (! hasFrom ? tr ("Choose the departure on the map.")
            : mode () == Plan::TO_DESTINATION && ! hasTo ? tr ("Choose the destination on the map.")
            : tr ("Departure and destination are the same place."));
        return;
    }
    const bool hasWind = plotter && plotter->isReaderOk ()
                                 && RouteWeather::wind (plotter->getReader ());
    const bool hasCurrent = bool (current ());
    const bool toDestination = mode () == Plan::TO_DESTINATION;
    const Point &end = route.track.back ();
    QStringList lines, notes;

    if (! land.empty ()) {
        double miles = 0;
        for (const LandMap::Stretch &stretch : land)
            miles += stretch.miles ();
        const LandMap::Stretch &first = land.front ();
        const QString howMuch = number (std::max (0.1, miles));
        lines << "<b style='background-color:#ffd700; color:#000000'>&nbsp;\u26a0 "
                    + tr ("The route touches land") + "&nbsp;</b> "
                 + (land.size () == 1 ? tr ("for %1 NM").arg (howMuch)
                        : tr ("for %1 NM, in %2 places").arg (howMuch).arg (land.size ()))
                 + ", " + tr ("beginning %1 NM from the departure (%2).")
                            .arg (number (first.from), positionText (first.first))
                 + " " + (toDestination ? tr ("Drag the line on the map to go around it.")
                                        : tr ("Move the departure, or change the heading."));
    }
    lines << shoalWarning ();
    lines << tr ("<b>%1 NM</b> in <b>%2</b>").arg (number (route.miles), durationText (route.hours));
    lines << (toDestination && route.end == Route::COMPLETE ? tr ("Arrival:") : tr ("End:"))
                + " " + utcAndLocal (end.time);
    if (hasDirectRoute ())
        lines << comparisonTable ();
    if (toDestination) {
        const QString first = angleText (route.track.front ().course);
        const QString last  = angleText (end.course);
        lines << (first == last ? tr ("True course %1").arg (first)
                                : tr ("True course from %1 to %2").arg (first, last));
    }
    else
        lines << tr ("Position: %1").arg (positionText (end.position));

    // Wind along the route, and what moves the boat: the colours of the line
    double weakest = 1e9, strongest = 0;
    std::array<double, RouteLayer::SECTIONS> hoursOf {};
    for (size_t i = 0; i < route.track.size (); i++) {
        const Point &p = route.track [i];
        if (p.wind.known) {
            weakest = std::min (weakest, p.wind.speed ());
            strongest = std::max (strongest, p.wind.speed ());
        }
        if (i + 1 < route.track.size ())
            hoursOf [RouteLayer::sectionOf (p)] += route.track [i+1].hours - p.hours;
    }
    if (weakest <= strongest)
        lines << tr ("Wind that the boat meets: %1 to %2 kt, in each place at the time it gets there")
                    .arg (number (weakest, 0), number (strongest, 0));
    const QString weather = weatherLines (notes);
    if (! weather.isEmpty ())
        lines << weather;
    const auto addSection = [&] (RouteLayer::Section section, const QString &text) {
        if (hoursOf [section] > 0.01)
            lines << QString ("<span style='background-color:#ffffff; color:%1'>&nbsp;\u25a0\u25a0&nbsp;</span> ")
                            .arg (RouteLayer::colorOf (section).name ())
                     + text.arg (durationText (hoursOf [section]));
    };
    addSection (RouteLayer::SAILING, propulsion () == Plan::CONSTANT_SPEED
                                        ? tr ("At constant speed: <b>%1</b>")
                                        : tr ("Under sail: <b>%1</b>"));
    addSection (RouteLayer::TACKING, tr ("With tacks or gybes: <b>%1</b>"));
    addSection (RouteLayer::WIND_AHEAD_OR_BEHIND, tr ("Wind ahead or right behind: <b>%1</b>"));
    addSection (RouteLayer::ENGINE, tr ("Engine: <b>%1</b>"));
    addSection (RouteLayer::WITHOUT_WIND, tr ("Without a forecast: <b>%1</b>"));
    if (hasWind && propulsion () == Plan::SAIL_AND_ENGINE && route.hoursOfEngine < 0.01)
        lines << tr ("Engine: not needed");
    if (hasWind && propulsion () != Plan::SAIL && route.hoursWithoutWind == 0) {
        Plan sailing = plan ();
        sailing.propulsion = Plan::SAIL;
        sailing.waypoints = Plan::NO_WAYPOINTS;
        const Route r = SailRoute::compute (sailing, boat (),
                                RouteWeather::wind (plotter->getReader ()), current ());
        if (r.end == Route::COMPLETE && r.hoursWithoutWind == 0 && r.hours > 0)
            lines << (toDestination
                ? tr ("With the sails only: %1, %2 kt on average")
                        .arg (durationText (r.hours))
                : tr ("With the sails only: %1 NM, %2 kt on average")
                        .arg (number (r.miles)))
                    .arg (number (r.miles / r.hours));
        else if (r.end == Route::STOPPED)
            lines << tr ("With the sails only: stopped by the calm after %1 NM").arg (number (r.miles));
    }
    if (! comparison.empty () && ! hasDirectRoute () && toDestination && comparison.end == Route::COMPLETE) {
        const QString miles = number (comparison.miles), time = durationText (comparison.hours);
        const QString first = angleText (comparison.track.front ().course);
        lines << (path () == Plan::GREAT_CIRCLE
                    ? tr ("Rhumb line (dashed): %1 NM, course %2, %3").arg (miles, first, time)
                    : tr ("Great circle (dashed): %1 NM, course from %2 to %3, %4")
                            .arg (miles, first, angleText (comparison.track.back ().course), time));
    }

    if (hasCurrent) {
        double correction = 0;
        // (hardly moving, the boat would only seem to turn against the current)
        for (const Point &p : route.track)
            if (p.speed >= SailRoute::becalmedSpeed)
                correction = std::max (correction, std::fabs (SailRoute::normalized180 (
                                                            p.heading - p.course)));
        if (! toDestination)
            lines << tr ("Current: carries the boat %1 NM towards %2 (dashed: without current)")
                        .arg (number (route.driftMiles), angleText (route.driftBearing));
        else
            lines << tr ("Current: heading corrected by up to %1°").arg (number (correction, 0));
        if (route.hoursWithoutCurrent > 0.01)
            notes << tr ("The file has no current for %1 of the route.")
                        .arg (durationText (route.hoursWithoutCurrent));
    }

    if (route.end == Route::STOPPED)
        notes << tr ("The boat does not advance any more: no wind, or the current is stronger.");
    else if (route.end == Route::TOO_LONG)
        notes << tr ("Longer than %1 days: the rest is not calculated.")
                    .arg (int (SailRoute::maxHours / 24));
    if (route.hoursBecalmed > 0.01)
        notes << tr ("Becalmed, slower than %1 kt, for %2.")
                    .arg (number (SailRoute::becalmedSpeed, 0), durationText (route.hoursBecalmed));
    notes << shoalNotes ();
    // They are known only under the line drawn
    const double notStraight = hoursOf [RouteLayer::TACKING]
                             + hoursOf [RouteLayer::WIND_AHEAD_OR_BEHIND];
    if (notStraight > 0.01)
        notes << tr ("Land and shoals are checked only on the line drawn. Where the boat tacks or "
                     "gybes (%1) it leaves that line and the check is not valid: "
                     "look at the nautical chart.")
                    .arg (durationText (notStraight));
    // Where the wind is not known
    const QString speedThere = propulsion () == Plan::CONSTANT_SPEED ? QString ()
                : " " + tr ("There the speed is the one written, %1 kt.").arg (number (sbSpeed->value ()));
    time_t first = 0, last = 0;
    if (! hasWind)
        notes << (propulsion () == Plan::CONSTANT_SPEED
                ? tr ("Open a file with the wind to see its angles and the estimated speeds.")
                : tr ("Open a file with the wind: without it the speed is the one written, %1 kt.")
                        .arg (number (sbSpeed->value ())));
    else if (route.hoursWithoutWind > 0.01
             && RouteWeather::windPeriod (plotter->getReader (), &first, &last)) {
        QString note = tr ("The file has no wind for %1 of the route.")
                            .arg (durationText (route.hoursWithoutWind));
        if (route.track.back ().time > last)
            note += " " + tr ("Its forecast ends on %1.").arg (Util::formatDateTimeShort (last));
        else if (departure < first)
            note += " " + tr ("Its forecast starts on %1.").arg (Util::formatDateTimeShort (first));
        for (const RouteWeather::Gap &gap : RouteWeather::windGaps (plotter->getReader ()))
            if (gap.isTooLong () && double (gap.to) > route.track.front ().time
                                 && double (gap.from) < route.track.back ().time) {
                note += " " + tr ("It has nothing between %1 and %2: with more than %3 hours from a "
                                  "time to the next one the wind would be made up.")
                                .arg (Util::formatDateTimeShort (gap.from),
                                      Util::formatDateTimeShort (gap.to))
                                .arg (RouteWeather::maxWindGap);
                break;                      // one is enough to understand
            }
        notes << note + speedThere;
    }
    // It is easy to compare them with the arrows of the map
    if (weakest <= strongest && route.hours >= 3)
        notes << tr ("The map shows the wind of one moment only. Change its time: the boat moves "
                     "along the route, with the wind of that hour.");
    for (const QString &note : notes)
        lines << "• " + note;
    lbSummary->setText (lines.join ("<br>"));
}

//===========================================================================
// Weather met, and the direct route to compare it with
//===========================================================================
SailRoute::Limits RoutePanel::limits () const
{
    const auto valueOf = [] (const QDoubleSpinBox *box) {
        return box->value () > 0 ? box->value () : 1e9;         // none
    };
    return { valueOf (sbMaxWind), valueOf (sbMaxWaves) };
}
bool RoutePanel::hasDirectRoute () const
{
    return ! via.empty () && mode () == Plan::TO_DESTINATION && ! comparison.empty ();
}
//---------------------------------------------------------------------------
QString RoutePanel::weatherLines (QStringList &notes) const
{
    const SailRoute::Exposure met = SailRoute::exposure (route, limits ());
    const auto place = [] (const Point &p) {
        return tr ("on %1, %2 NM from the departure").arg (utcAndLocal (p.time), number (p.miles));
    };
    QStringList lines;
    if (met.highest)
        lines << tr ("Waves that the boat meets: up to %1 m").arg (number (*met.highest->waves));
    if (met.hoursBeyond > 0.01) {
        QStringList worst;
        if (met.strongest && met.strongest->wind.speed () > limits ().wind)
            worst << tr ("%1 kt of wind").arg (number (met.strongest->wind.speed (), 0))
                        + " " + place (*met.strongest);
        if (met.highest && *met.highest->waves > limits ().waves)
            worst << tr ("%1 m of waves").arg (number (*met.highest->waves))
                        + " " + place (*met.highest);
        lines << QString ("<b style='background-color:%1; color:#ffffff'>&nbsp;\u26a0 ")
                        .arg (RouteLayer::colorBeyondLimits ().name ())
                    + tr ("Beyond your limits") + "&nbsp;</b> "
                    + tr ("for %1: %2.").arg (durationText (met.hoursBeyond), worst.join ("; "));
    }
    if (met.strongest && sbMaxWaves->value () > 0) {
        if (! met.highest)
            notes << tr ("The file has no waves on this route: only the wind is compared with your limits.");
        else if (met.hoursWithoutWaves > 0.01)
            notes << tr ("The waves are not known for %1 of the route.")
                        .arg (durationText (met.hoursWithoutWaves));
    }
    return lines.join ("<br>");
}
//---------------------------------------------------------------------------
QString RoutePanel::comparisonTable () const
{
    const SailRoute::Exposure mine = SailRoute::exposure (route, limits ());
    const SailRoute::Exposure direct = SailRoute::exposure (comparison, limits ());
    QString rows;
    const auto add = [&rows] (const QString &title, const QString &a, const QString &b) {
        const QString cell = "<td align='right' style='white-space:nowrap'>&nbsp;&nbsp;&nbsp;%1</td>";
        rows += "<tr><td style='white-space:nowrap'>" + title + "</td>"
                    + cell.arg (a) + cell.arg (b) + "</tr>";
    };
    // (short: three columns in a narrow panel)
    const auto hours = [] (double h) {return h > 0.01 ? shortDuration (h).mid (1) : QString ("0h");};
    const auto time = [&] (const Route &r) {
        return r.end == Route::COMPLETE ? hours (r.hours) : tr ("does not arrive");
    };
    const auto wind = [] (const SailRoute::Exposure &e) {
        return e.strongest ? number (e.strongest->wind.speed (), 0) + " kt" : QString ("-");
    };
    const auto waves = [] (const SailRoute::Exposure &e) {
        return e.highest ? number (*e.highest->waves) + " m" : QString ("-");
    };
    add ("", "<b>" + tr ("Waypoints") + "</b>", "<b>" + tr ("Direct") + "</b>");
    add (tr ("Distance"), number (route.miles) + " NM", number (comparison.miles) + " NM");
    add (tr ("Duration"), time (route), time (comparison));
    if (mine.strongest || direct.strongest)
        add (tr ("Strongest wind"), wind (mine), wind (direct));
    if (mine.highest || direct.highest)
        add (tr ("Highest waves"), waves (mine), waves (direct));
    add (tr ("Beyond the limits"), hours (mine.hoursBeyond), hours (direct.hoursBeyond));
    add (tr ("Less than %1 kt of wind").arg (number (SailRoute::lightWind, 0)),
         hours (mine.hoursOfLightWind), hours (direct.hoursOfLightWind));
    if (route.hoursWithoutWind > 0.01 || comparison.hoursWithoutWind > 0.01)
        add (tr ("Without a forecast"), hours (route.hoursWithoutWind),
                                        hours (comparison.hoursWithoutWind));
    return "<table cellspacing='0' cellpadding='1'>" + rows + "</table>";
}
//---------------------------------------------------------------------------
QString RoutePanel::textWhileDragging () const
{
    const Point *p = pointHeld ();
    if (! p)
        return tr ("The boat does not get here");
    QStringList lines;
    lines << "<b>" + utcAndLocal (p->time) + "</b> (" + shortDuration (p->hours) + ")";
    QStringList weather;
    if (p->wind.known)
        weather << tr ("Wind: %1 at %2 kt").arg (angleText (p->wind.from ()), number (p->wind.speed ()));
    else
        weather << tr ("Wind not known here at this time");
    if (p->waves)
        weather << tr ("waves %1 m").arg (number (*p->waves));
    lines << weather.join (", ");
    if (comparison.end == Route::COMPLETE && route.end == Route::COMPLETE) {
        const auto withSign = [] (double value, const QString &text) {
            return (value < 0 ? "-" : "+") + text;
        };
        const double miles = route.miles - comparison.miles, hours = route.hours - comparison.hours;
        lines << tr ("Compared with the direct route: %1 NM, %2")
                    .arg (withSign (miles, number (std::fabs (miles))),
                          withSign (hours, durationText (std::fabs (hours))));
    }
    const SailRoute::Exposure met = SailRoute::exposure (route, limits ());
    if (met.strongest) {
        QString worst = tr ("Worst on the route: %1 kt").arg (number (met.strongest->wind.speed (), 0));
        if (met.highest)
            worst += ", " + tr ("waves %1 m").arg (number (*met.highest->waves));
        lines << worst;
    }
    if (met.hoursBeyond > 0.01)
        lines << "<b>\u26a0 " + tr ("Beyond your limits") + ": " + durationText (met.hoursBeyond) + "</b>";
    if (! land.empty ())
        lines << "<b>\u26a0 " + tr ("The route touches land") + "</b>";
    return "<div style='white-space:pre'>" + lines.join ("<br>") + "</div>";
}

//---------------------------------------------------------------------------
void RoutePanel::updateTable ()
{
    const int count = int (route.waypoints.size ());
    tableWaypoints->setVisible (count > 0);
    tableWaypoints->setRowCount (count);
    for (int i = 0; i < count; i++) {
        const Point &p = route.waypoints [i];
        const QString name = QString ("WP%1").arg (i + 1);
        const QStringList texts {
            name + " " + shortDuration (p.hours),
            QLocale ().toString (Util::applyTimeZone (time_t (toTheMinute (p.time))), "ddd hh:mm"),
            number (p.miles),
            p.wind.known ? angleText (p.wind.from ()) + " " + number (p.wind.speed (), 0) + " kt" : "-",
            p.wind.known ? QString ("%1° %2").arg (number (p.twa, 0), p.starboard ? tr ("stbd") : tr ("port"))
                         : "-",
            positionText (p.position) };
        const QString tip = describe (p, name);
        QFont font = tableWaypoints->font ();
        font.setBold (p.via >= 0);              // moved by the user
        for (int col = 0; col < texts.size (); col++) {
            auto *item = new QTableWidgetItem (texts [col]);
            item->setToolTip (tip);
            item->setFont (font);
            tableWaypoints->setItem (i, col, item);
        }
    }
    // Up to 6 rows, then it scrolls
    const int rows = qBound (2, count, 6);
    tableWaypoints->setFixedHeight (tableWaypoints->horizontalHeader ()->sizeHint ().height ()
            + rows * tableWaypoints->verticalHeader ()->defaultSectionSize ()
            + tableWaypoints->horizontalScrollBar ()->sizeHint ().height ()
            + 2*tableWaypoints->frameWidth ());
}

//---------------------------------------------------------------------------
// ICON-EU where it arrives, in space and in time; the global model elsewhere.
//---------------------------------------------------------------------------
QString RoutePanel::recommendedModel (const Route &route, double now)
{
    const double WEST = -23.5, EAST = 62.5, SOUTH = 29.5, NORTH = 70.5;
    const double LAST_HOUR = 120 - 9;       // of a run that began hours ago
    if (route.empty ())
        return QString ();
    for (const Point &p : route.track) {
        const double lon = SailRoute::normalized180 (p.position.lon);
        if (lon < WEST || lon > EAST || p.position.lat < SOUTH || p.position.lat > NORTH)
            return "ECMWF";
    }
    return route.track.back ().time - now > LAST_HOUR*HOUR ? "ECMWF" : "ICON-EU";
}
void RoutePanel::updateModel ()
{
    const QString model = recommendedModel (route, double (QDateTime::currentSecsSinceEpoch ()));
    lbModel->setVisible (! model.isEmpty ());
    btDownload->setVisible (! model.isEmpty ());
    lbModel->setText (model == "ECMWF"
        ? tr ("Recommended wind for this route: <b>ECMWF</b> (the whole world, up to 10 days).")
        : tr ("Recommended wind for this route: <b>ICON-EU</b> (Europe in detail, up to 5 days)."));
}
//---------------------------------------------------------------------------
void RoutePanel::askDownload ()
{
    if (route.empty ())
        return;
    double west = 1e9, east = -1e9, south = 90, north = -90;
    for (const Route *r : { &route, &comparison })
        for (const Point &p : r->track) {
            west  = std::min (west,  p.position.lon);
            east  = std::max (east,  p.position.lon);
            south = std::min (south, p.position.lat);
            north = std::max (north, p.position.lat);
        }
    const double margin = 1 + 0.1 * std::max (east - west, north - south);
    const double now = double (QDateTime::currentSecsSinceEpoch ());
    // (from the start of the run, that can be half a day old)
    const int days = int (std::ceil ((route.track.back ().time - now) / 86400 + 0.5));
    emit downloadAsked (west - margin, std::max (-90.0, south - margin),
                        east + margin, std::min (90.0, north + margin),
                        recommendedModel (route, now), qBound (1, days, 10));
}

//===========================================================================
// Under the mouse
//===========================================================================
QString RoutePanel::textUnderMouse (const Projection *proj, const QPointF &mouse)
{
    QString title;
    if (grip)
        return QString ();                  // see dragged()
    const Point *point = layer.pointNear (proj, mouse, &title);
    if (layer.highlight (point))
        emit routeChanged ();
    return point ? describe (*point, title) : QString ();
}

void RoutePanel::mouseLeft ()
{
    if (layer.highlight (nullptr))
        emit routeChanged ();
}

//---------------------------------------------------------------------------
// Under sail: the VMG and, when another angle gives a better one, the headings
// that have it and how the wind is about to turn. Directions are from true north.
//---------------------------------------------------------------------------
QStringList RoutePanel::vmgLines (const Point &p) const
{
    const QString vmg = number (std::fabs (p.vmg));
    const auto best = SailRoute::betterVmg (boat (), p.twa, p.windOnWater.speed ());
    if (! best)
        return { tr ("VMG %1 kt").arg (vmg) };
    const auto direction = [] (double angle) {
        return angleText (SailRoute::normalized360 (angle));
    };
    const double wind = p.windOnWater.from ();
    QStringList headings { tr ("%1 (port tack)").arg (direction (wind + best->twa)),
                           tr ("%1 (starboard tack)").arg (direction (wind - best->twa)) };
    if (p.starboard)                    // first the nearest to the route
        headings.swapItemsAt (0, 1);
    QStringList lines { tr ("VMG %1 kt; the best is %2 kt at TWA %3°: true heading %4 or %5")
                            .arg (vmg, number (best->vmg), number (best->twa, 0),
                                  headings [0], headings [1]) };

    const double shift = SailRoute::windShift (route, p);
    if (shift != 0) {
        QString text = tr ("Within %1 hours the wind goes from %2 to %3")
                            .arg (number (SailRoute::shiftHours, 0),
                                  direction (wind), direction (wind + shift));
        // Against the wind the tack that goes to the side of the new wind
        if (best->twa < 90 && mode () == Plan::TO_DESTINATION)
            text += ": " + (shift > 0 ? tr ("port tack favoured") : tr ("starboard tack favoured"));
        lines << text;
    }
    return lines;
}

//---------------------------------------------------------------------------
QString RoutePanel::describe (const Point &p, const QString &title) const
{
    QStringList lines;
    if (! title.isEmpty ())
        lines << "<b>" + title.toHtmlEscaped () + "</b>";
    lines << "<b>" + utcAndLocal (p.time) + "</b>";
    QString distance = tr ("%1 NM from the departure (%2)")
                            .arg (number (p.miles), shortDuration (p.hours));
    if (mode () == Plan::TO_DESTINATION && route.end == Route::COMPLETE)
        distance += ", " + tr ("%1 to go").arg (number (std::max (0.0, route.miles - p.miles)));
    lines << distance;
    lines << positionText (p.position);

    for (const LandMap::Stretch &stretch : land)
        if (p.miles >= stretch.from && p.miles <= stretch.to) {
            lines << "<b>\u26a0 " + tr ("Here the route is on land") + "</b>";
            break;
        }
    for (const LandMap::Stretch &stretch : shoals.shoals)
        if (p.miles >= stretch.from && p.miles <= stretch.to) {
            lines << "<b>\u26a0 " + tr ("Danger: shoals here, less than %1 m of water, or rocks")
                                        .arg (ShallowIsobaths::DANGER) + "</b>";
            break;
        }

    const bool hasCurrent = p.current.known && p.current.speed () > 0.005;
    lines << tr ("True course %1, true heading %2").arg (angleText (p.course), angleText (p.heading));
    QString speed = tr ("Speed %1 kt").arg (number (p.speed));
    if (p.engine)
        speed += " " + tr ("with the engine");
    else if (p.zigzag)
        speed += p.twa < 90 ? " " + tr ("made good by tacking") : " " + tr ("made good by gybing");
    if (p.wind.known) {
        lines << tr ("Wind: %1 at %2 kt").arg (angleText (p.wind.from ()), number (p.wind.speed ()));
        if (hasCurrent)
            lines << tr ("Over the water, with the current: %1 at %2 kt")
                        .arg (angleText (p.windOnWater.from ()), number (p.windOnWater.speed ()));
        lines << (p.starboard ? tr ("TWA %1° to starboard of the bow: <b>%2</b>")
                              : tr ("TWA %1° to port of the bow: <b>%2</b>"))
                    .arg (number (p.twa, 0), pointOfSailName (p.sail));
        lines << speed;
        lines << tr ("With this wind about %1 kt").arg (number (p.expectedSpeed));
        if (! p.engine && propulsion () != Plan::CONSTANT_SPEED
                       && p.speed >= SailRoute::becalmedSpeed)
            lines << vmgLines (p);
    }
    else {
        lines << speed;
        lines << tr ("Wind not known here at this time");
    }
    if (p.waves)
        lines << tr ("Waves: %1 m").arg (number (*p.waves));
    if (hasCurrent)
        lines << tr ("Current: %1 kt towards %2; over the ground %3 kt")
                    .arg (number (p.current.speed ()), angleText (p.current.towards ()),
                          number (p.speedOverGround));
    if (p.wind.known)
        lines << "<i>" + tr ("Course, heading and wind: degrees from true north. "
                             "TWA: degrees from the bow.") + "</i>";
    return "<div style='white-space:pre'>" + lines.join ("<br>") + "</div>";
}
