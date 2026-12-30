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


#include "LogbookPanel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QGroupBox>
#include <QHeaderView>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollBar>
#include <QSpinBox>
#include <QSplitter>
#include <QTableWidget>
#include <QVBoxLayout>
#include <cmath>

#include "AngleSpinBox.h"
#include "GriddedPlotter.h"
#include "GriddedReader.h"
#include "PanelTools.h"
#include "RoutePanel.h"
#include "RouteWeather.h"
#include "Util.h"

using namespace PanelTools;
using Logbook::Fix;
using SailRoute::Flow;
using SailRoute::Position;

namespace {

// In the time zone of the program (menu Options, Units).
QString shownTime (double time)
{
    return dayAndTime (Util::applyTimeZone (time_t (time)));
}
QString towardsText (const Flow &flow)          // 0.6 kt towards 120°
{
    return LogbookPanel::tr ("%1 kt towards %2").arg (number (flow.speed ()), angleText (flow.towards ()));
}

} // namespace

//===========================================================================
LogbookPanel::LogbookPanel (const QString &fileName, RoutePanel *routePanel, QWidget *parent)
    : QDockWidget (tr ("Logbook"), parent), book (fileName), routePanel (routePanel)
{
    setObjectName ("logbookPanel");
    setAllowedAreas (Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);

    auto *splitter = new QSplitter (Qt::Vertical);
    splitter->setChildrenCollapsible (false);
    splitter->addWidget (scrollArea ({createFixBox (), createDestinationBox ()}));
    splitter->addWidget (scrollArea ({createResultBox (), createTableBox ()}));
    splitter->setStretchFactor (0, 1);
    splitter->setStretchFactor (1, 1);
    setWidget (splitter);
    FieldKeys::install (splitter);

    clock.setInterval (10000);
    connect (&clock, &QTimer::timeout, this, [this] {
        if (! timeChosen)
            setTimeToNow ();
    });
    clock.start ();

    readSettings ();
    prepareNewFix ();
    if (! book.damagedCopy ().isEmpty ())
        showMessage (tr ("Some lines of the logbook can not be read. A copy of the file is in %1")
                        .arg (book.damagedCopy ()));
    else if (! book.error ().isEmpty ())
        showMessage (tr ("The logbook can not be read: %1").arg (book.error ()));
    updateAll ();
}

//---------------------------------------------------------------------------
// Opened or closed; not when another panel only covers it. The action of the dock
// tells nothing when this happens before the window is shown.
//---------------------------------------------------------------------------
bool LogbookPanel::event (QEvent *event)
{
    const bool done = QDockWidget::event (event);
    if (event->type () == QEvent::ShowToParent || event->type () == QEvent::HideToParent) {
        if (isHidden ())
            stopPicking ();
        else if (! hasDestination)
            destinationOfRoute ();
        updateResult ();
        updateLayer ();
    }
    return done;
}

//===========================================================================
// Fields
//===========================================================================
QGroupBox *LogbookPanel::createFixBox ()
{
    auto *box = new QGroupBox (tr ("Fix"));
    QFormLayout *form = formLayout (box);

    sbLat = new AngleSpinBox (AngleSpinBox::LATITUDE);
    sbLon = new AngleSpinBox (AngleSpinBox::LONGITUDE);
    btPick = new PickButton;
    btPick->setToolTip (tr ("Better to write the position of the GPS: a click on the map is less precise"));
    form->addRow (tr ("Position:"), btPick);
    form->addRow (row ({sbLat, sbLon}));

    edTime = new QDateTimeEdit;
    edTime->setTimeSpec (Qt::UTC);              // see zoneOffset()
    edTime->setDisplayFormat ("dd/MM/yyyy HH:mm");
    edTime->setCalendarPopup (true);
    lbTimeZone = new QLabel;
    btNow = new QPushButton (tr ("Now"));
    form->addRow (tr ("Time:"), btNow);
    QHBoxLayout *lay = row ({edTime, lbTimeZone});
    lay->setStretch (0, 1);
    form->addRow (lay);

    chkStart = new QCheckBox (tr ("A new passage starts here"));
    chkStart->setToolTip (tr ("Nothing is calculated between this fix and the one before"));
    form->addRow (chkStart);

    form->addRow (wrappedLabel (tr ("Kept since the fix before, on average:")));
    sbHeading = new QSpinBox;
    sbHeading->setObjectName ("heading");
    sbHeading->setRange (0, 359);
    sbHeading->setWrapping (true);
    sbHeading->setSuffix ("°");
    sbHeading->setToolTip (tr ("As read on the compass. If you already have the true heading, "
                               "leave 0 in the correction."));
    form->addRow (tr ("Compass heading:"), sbHeading);
    sbCorrection = new QDoubleSpinBox;
    sbCorrection->setObjectName ("correction");
    sbCorrection->setRange (-60, 60);
    sbCorrection->setDecimals (1);
    sbCorrection->setSuffix ("°");
    sbCorrection->setToolTip (tr ("Variation and deviation added together, east positive and west "
                                  "negative: true heading = compass + correction"));
    form->addRow (tr ("Compass correction:"), sbCorrection);

    cbLog = new QComboBox;
    cbLog->addItem (tr ("Log, speed"),  int (Fix::KNOTS));
    cbLog->addItem (tr ("Log, miles"),  int (Fix::MILES));
    cbLog->addItem (tr ("No log"),      int (Fix::NO_LOG));
    cbLog->setToolTip (tr ("Through the water, not that of the GPS: the current is the difference "
                           "between the two. The miles are those since the fix before."));
    sbLog = new QDoubleSpinBox;
    sbLog->setObjectName ("log");
    sbLog->setDecimals (1);
    sbLog->setSingleStep (0.1);
    form->addRow (row ({cbLog, sbLog}));
    chkEngine = new QCheckBox (tr ("With the engine"));
    form->addRow (chkEngine);

    chkWind = new QCheckBox (tr ("True wind:"));
    chkWind->setToolTip (tr ("Direction it comes from, from true north. Without it the program uses "
                             "that of the forecast."));
    sbWindFrom = new QSpinBox;
    sbWindFrom->setRange (0, 359);
    sbWindFrom->setWrapping (true);
    sbWindFrom->setSuffix ("°");
    sbWindSpeed = new QSpinBox;
    sbWindSpeed->setRange (0, 120);
    sbWindSpeed->setSuffix (" kt");
    form->addRow (chkWind, row ({sbWindFrom, sbWindSpeed}));
    edNote = new QLineEdit;
    edNote->setMaxLength (500);
    form->addRow (tr ("Note:"), edNote);

    btSave = new QPushButton;
    btSave->setObjectName ("save");
    btCancel = new QPushButton (tr ("Cancel"));
    form->addRow (row ({btSave, btCancel}));
    lbMessage = wrappedLabel ();
    lbMessage->setObjectName ("message");
    lbMessage->hide ();
    form->addRow (lbMessage);

    //--------------------
    for (AngleSpinBox *sb : {sbLat, sbLon})
        connect (sb, &QDoubleSpinBox::valueChanged, this, [this] {
            if (! settingValues)
                positionChosen = true;
        });
    connect (btPick, &QPushButton::toggled, this, [this] (bool on) {
        if (on)
            btPickTo->setChecked (false);
        emit pickingPoint (on || btPickTo->isChecked ());
    });
    connect (edTime, &QDateTimeEdit::dateTimeChanged, this, [this] (const QDateTime &t) {
        if (settingValues)
            return;
        const qint64 shown = t.toSecsSinceEpoch ();
        time = shown - zoneOffset (shown - zoneOffset (shown));
        timeChosen = true;
    });
    connect (btNow, &QPushButton::clicked, this, [this] {
        timeChosen = false;
        setTimeToNow ();
    });
    connect (cbLog, &QComboBox::currentIndexChanged, this, &LogbookPanel::updateFields);
    connect (chkWind, &QCheckBox::toggled, this, &LogbookPanel::updateFields);
    connect (chkStart, &QCheckBox::toggled, this, &LogbookPanel::updateFields);
    connect (btSave, &QPushButton::clicked, this, &LogbookPanel::saveFix);
    connect (btCancel, &QPushButton::clicked, this, [this] {
        stopPicking ();
        prepareNewFix ();
    });
    return box;
}

//---------------------------------------------------------------------------
QGroupBox *LogbookPanel::createDestinationBox ()
{
    auto *box = new QGroupBox (tr ("Destination"));
    QFormLayout *form = formLayout (box);
    sbToLat = new AngleSpinBox (AngleSpinBox::LATITUDE);
    sbToLon = new AngleSpinBox (AngleSpinBox::LONGITUDE);
    btPickTo = new PickButton;
    btOfRoute = new QPushButton (tr ("That of the route"));
    btOfRoute->setToolTip (tr ("The destination written in \"Weather routing\", from A to B, or the "
                                  "first of its waypoints that is still ahead of the last fix"));
    form->addRow (row ({btPickTo, btOfRoute}));
    form->addRow (row ({sbToLat, sbToLon}));
    sbSpeed = new QDoubleSpinBox;
    sbSpeed->setObjectName ("speedToKeep");
    sbSpeed->setRange (0, 60);
    sbSpeed->setDecimals (1);
    sbSpeed->setSingleStep (0.1);
    sbSpeed->setSuffix (" kt");
    sbSpeed->setSpecialValueText (tr ("that of the log"));
    sbSpeed->setToolTip (tr ("Speed through the water from now on. At zero it is the one kept "
                             "until the last fix."));
    form->addRow (tr ("Speed:"), sbSpeed);

    for (AngleSpinBox *sb : {sbToLat, sbToLon})
        connect (sb, &QDoubleSpinBox::valueChanged, this, [this] {
            if (settingValues)
                return;
            hasDestination = true;
            saveSettings ();
            updateResult ();
        });
    connect (sbSpeed, &QDoubleSpinBox::valueChanged, this, [this] {
        if (settingValues)
            return;
        saveSettings ();
        updateResult ();
    });
    connect (btPickTo, &QPushButton::toggled, this, [this] (bool on) {
        if (on)
            btPick->setChecked (false);
        emit pickingPoint (on || btPick->isChecked ());
    });
    connect (btOfRoute, &QPushButton::clicked, this, [this] {
        destinationOfRoute ();
        updateResult ();
    });
    return box;
}

//---------------------------------------------------------------------------
QGroupBox *LogbookPanel::createResultBox ()
{
    auto *box = new QGroupBox (tr ("Result"));
    auto *lay = new QVBoxLayout (box);
    lay->setContentsMargins (6, 4, 6, 4);
    lay->setSpacing (4);
    lbResult = wrappedLabel ();
    lbResult->setObjectName ("result");
    lay->addWidget (lbResult);
    btRoute = new QPushButton (tr ("Weather routing from the last fix"));
    btRoute->setToolTip (tr ("Calculates the route again, with the wind of the forecast, from the "
                             "last fix and its time"));
    lay->addWidget (btRoute);
    connect (btRoute, &QPushButton::clicked, this, [this] {
        if (book.fixes ().empty () || ! routePanel)
            return;
        const Fix &last = book.fixes ().back ();
        routePanel->startFrom (last.position, qint64 (last.time));
        emit routeAsked ();
    });
    return box;
}

//---------------------------------------------------------------------------
QGroupBox *LogbookPanel::createTableBox ()
{
    auto *box = new QGroupBox (tr ("Fixes"));
    auto *lay = new QVBoxLayout (box);
    lay->setContentsMargins (6, 4, 6, 4);
    lay->setSpacing (4);
    table = new QTableWidget (0, 7);
    table->setHorizontalHeaderLabels ({ tr ("Time"), tr ("Over the ground"), tr ("Heading and log"),
                                        tr ("Drift"), tr ("Forecast current"), tr ("Leeway"),
                                        tr ("Note") });
    table->setEditTriggers (QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior (QAbstractItemView::SelectRows);
    table->setSelectionMode (QAbstractItemView::SingleSelection);
    table->setHorizontalScrollMode (QAbstractItemView::ScrollPerPixel);
    table->verticalHeader ()->hide ();
    table->verticalHeader ()->setDefaultSectionSize (fontMetrics ().height () + 6);
    table->horizontalHeader ()->setSectionResizeMode (QHeaderView::ResizeToContents);
    table->setMinimumHeight (table->horizontalHeader ()->sizeHint ().height ()
                             + 6 * table->verticalHeader ()->defaultSectionSize ()
                             + table->horizontalScrollBar ()->sizeHint ().height ());
    lay->addWidget (table);
    btEdit = new QPushButton (tr ("Change"));
    btDelete = new QPushButton (tr ("Delete"));
    btExport = new QPushButton (tr ("Save a copy..."));
    btExport->setToolTip (tr ("The whole logbook as a table (CSV), to be opened with a spreadsheet.\n"
                              "The program keeps it in %1").arg (book.fileName ()));
    lay->addLayout (row ({btEdit, btDelete}));
    lay->addWidget (btExport);

    connect (table, &QTableWidget::itemSelectionChanged, this, [this] {
        if (settingValues)
            return;
        updateResult ();
        updateLayer ();
    });
    connect (table, &QTableWidget::cellDoubleClicked, this, &LogbookPanel::editFix);
    connect (btEdit, &QPushButton::clicked, this, &LogbookPanel::editFix);
    connect (btDelete, &QPushButton::clicked, this, &LogbookPanel::deleteFix);
    connect (btExport, &QPushButton::clicked, this, &LogbookPanel::exportCopy);
    return box;
}

//---------------------------------------------------------------------------
void LogbookPanel::readSettings ()
{
    settingValues = true;
    hasDestination = Util::getSetting ("logbook_hasDestination", false).toBool ();
    sbToLon->setValue (Util::getSetting ("logbook_destinationLon", 0).toDouble ());
    sbToLat->setValue (Util::getSetting ("logbook_destinationLat", 0).toDouble ());
    sbSpeed->setValue (Util::getSetting ("logbook_speed", 0).toDouble ());
    settingValues = false;
}
// At every change: when the program ends nothing deletes the window.
void LogbookPanel::saveSettings () const
{
    Util::setSettings ({ { "logbook_hasDestination", hasDestination },
                         { "logbook_destinationLon", sbToLon->value () },
                         { "logbook_destinationLat", sbToLat->value () },
                         { "logbook_speed", sbSpeed->value () } });
}

//===========================================================================
// The fix being written
//===========================================================================
void LogbookPanel::setTime (qint64 date)
{
    settingValues = true;
    time = date;
    QString zone;
    Util::applyTimeZone (time_t (date), &zone);
    lbTimeZone->setText (zone);
    edTime->setDateTime (QDateTime::fromSecsSinceEpoch (date + zoneOffset (date), Qt::UTC));
    settingValues = false;
}
void LogbookPanel::setTimeToNow ()
{
    setTime (QDateTime::currentSecsSinceEpoch () / 60 * 60);
}
void LogbookPanel::updateTimeZone ()
{
    setTime (time);
    const int i = chosenFix ();
    updateAll (i >= 0 ? std::optional<double> (book.fixes () [i].time) : std::nullopt);
}

//---------------------------------------------------------------------------
// What changes little stays as it was in the last fix.
//---------------------------------------------------------------------------
void LogbookPanel::prepareNewFix ()
{
    edited.reset ();
    if (! book.fixes ().empty ()) {
        Fix fix = book.fixes ().back ();
        fix.start = false;
        fix.note.clear ();
        fix.wind = Flow ();                 // it has to be looked at every time
        showInFields (fix);
    }
    positionChosen = false;
    timeChosen = false;
    setTimeToNow ();
    showMessage (QString ());
    updateFields ();
}
void LogbookPanel::showInFields (const Fix &fix)
{
    settingValues = true;
    sbLat->setValue (fix.position.lat);
    sbLon->setValue (fix.position.lon);
    chkStart->setChecked (fix.start);
    sbHeading->setValue (int (std::lround (fix.compass)) % 360);
    sbCorrection->setValue (fix.correction);
    cbLog->setCurrentIndex (cbLog->findData (int (fix.log)));
    updateFields ();                        // (the limits, before the value)
    sbLog->setValue (fix.logValue);
    chkEngine->setChecked (fix.engine);
    chkWind->setChecked (fix.wind.known);
    if (fix.wind.known) {
        sbWindFrom->setValue (int (std::lround (fix.wind.from ())) % 360);
        sbWindSpeed->setValue (int (std::lround (fix.wind.speed ())));
    }
    edNote->setText (fix.note);
    settingValues = false;
}

//---------------------------------------------------------------------------
void LogbookPanel::updateFields ()
{
    // The start has nothing before it
    const bool isFirst = book.fixes ().empty ()
                      || (edited && book.fixes ().front ().time == *edited);
    if (isFirst)
        chkStart->setChecked (true);
    chkStart->setEnabled (! isFirst);
    const bool hasLeg = ! chkStart->isChecked ();
    const auto log = Fix::Log (cbLog->currentData ().toInt ());
    for (QWidget *w : std::initializer_list<QWidget *> {sbHeading, cbLog, chkEngine})
        w->setEnabled (hasLeg);
    sbLog->setEnabled (hasLeg && log != Fix::NO_LOG);
    sbLog->setRange (0, log == Fix::MILES ? 5000 : 60);
    sbLog->setSuffix (log == Fix::MILES ? tr (" NM") : " kt");
    sbWindFrom->setEnabled (chkWind->isChecked ());
    sbWindSpeed->setEnabled (chkWind->isChecked ());
    btSave->setText (edited ? tr ("Save the change") : tr ("Save the fix"));
    btCancel->setVisible (edited.has_value ());
}
void LogbookPanel::showMessage (const QString &text)
{
    lbMessage->setText (text.isEmpty () ? QString () : "<b>" + text.toHtmlEscaped () + "</b>");
    lbMessage->setVisible (! text.isEmpty ());
}

//---------------------------------------------------------------------------
void LogbookPanel::saveFix ()
{
    // (what is being typed: a button takes it, a shortcut would not)
    for (QAbstractSpinBox *sb : std::initializer_list<QAbstractSpinBox *> {
                sbLat, sbLon, edTime, sbHeading, sbCorrection, sbLog, sbWindFrom, sbWindSpeed})
        sb->interpretText ();
    if (! timeChosen)
        setTimeToNow ();
    if (! positionChosen) {
        showMessage (tr ("Write the position, or choose it on the map."));
        return;
    }
    if (book.hasFixAt (double (time)) && ! (edited && *edited == double (time))) {
        showMessage (tr ("There is already a fix at this time."));
        return;
    }
    Fix fix;
    fix.time = double (time);
    fix.position.lat = sbLat->value ();
    fix.position.lon = sbLon->value ();
    fix.start = chkStart->isChecked ();
    fix.compass = sbHeading->value ();
    fix.correction = sbCorrection->value ();
    fix.log = Fix::Log (cbLog->currentData ().toInt ());
    fix.logValue = fix.log == Fix::NO_LOG ? 0 : sbLog->value ();
    fix.engine = chkEngine->isChecked ();
    if (chkWind->isChecked ())
        fix.wind = Flow::blowingFrom (sbWindFrom->value (), sbWindSpeed->value ());
    fix.note = edNote->text ();
    if (! book.put (fix, edited)) {
        showMessage (tr ("Not saved: %1").arg (book.error ()));
        return;
    }
    stopPicking ();
    prepareNewFix ();
    fillForecast ();
    updateAll (fix.time);
}

//---------------------------------------------------------------------------
void LogbookPanel::editFix ()
{
    const int i = chosenFix ();
    if (i < 0)
        return;
    const Fix fix = book.fixes () [i];
    stopPicking ();
    edited = fix.time;
    showInFields (fix);
    setTime (qint64 (fix.time));
    timeChosen = true;
    positionChosen = true;
    showMessage (QString ());
    updateFields ();
}
void LogbookPanel::deleteFix ()
{
    const int i = chosenFix ();
    if (i < 0)
        return;
    const double t = book.fixes () [i].time;
    if (QMessageBox::question (this, tr ("Logbook"), tr ("Delete the fix of %1?").arg (shownTime (t)))
            != QMessageBox::Yes)
        return;
    if (! book.remove (t)) {
        showMessage (tr ("Not saved: %1").arg (book.error ()));
        return;
    }
    if (! edited || *edited == t)
        prepareNewFix ();
    fillForecast ();
    updateAll ();
}
void LogbookPanel::exportCopy ()
{
    QString name = Util::getSaveFileName (this, tr ("Save a copy..."), "logbook.csv", "*.csv");
    if (name.isEmpty ())
        return;
    if (QFileInfo (name).suffix ().isEmpty ())
        name += ".csv";
    if (QFileInfo (name) == QFileInfo (book.fileName ()))
        return;
    QFile file (name);
    const QByteArray data = Logbook::toCsv (book.fixes ());
    if (! file.open (QIODevice::WriteOnly) || file.write (data) != data.size () || ! file.flush ())
        showMessage (tr ("Not saved: %1").arg (file.errorString ()));
}

//---------------------------------------------------------------------------
void LogbookPanel::pointPicked (double lon, double lat)
{
    const bool isFix = btPick->isChecked ();
    if (! isFix && ! btPickTo->isChecked ())
        return;
    settingValues = true;
    (isFix ? sbLat : sbToLat)->setValue (lat);
    (isFix ? sbLon : sbToLon)->setValue (SailRoute::normalized180 (lon));
    settingValues = false;
    (isFix ? positionChosen : hasDestination) = true;
    if (! isFix)
        saveSettings ();
    stopPicking ();
    updateResult ();
}
void LogbookPanel::stopPicking ()
{
    btPick->setChecked (false);
    btPickTo->setChecked (false);
}
void LogbookPanel::destinationOfRoute ()
{
    // (where the boat goes now: with waypoints ahead, to the first one)
    const auto place = ! routePanel ? std::nullopt
                     : book.fixes ().empty () ? routePanel->destination ()
                     : routePanel->nextPlace (book.fixes ().back ().position);
    if (! place)
        return;
    settingValues = true;
    sbToLat->setValue (place->lat);
    sbToLon->setValue (place->lon);
    settingValues = false;
    hasDestination = true;
    saveSettings ();
}

//===========================================================================
// Forecast
//===========================================================================
void LogbookPanel::setPlotter (GriddedPlotter *newPlotter)
{
    plotter = newPlotter;
    if (! plotter)
        return;
    const int i = chosenFix ();
    const auto chosen = i >= 0 ? std::optional<double> (book.fixes () [i].time) : std::nullopt;
    fillForecast ();
    updateAll (chosen);
}
void LogbookPanel::fillForecast ()
{
    GriddedReader *reader = plotter && plotter->isReaderOk () ? plotter->getReader () : nullptr;
    if (reader)
        book.fillForecast (RouteWeather::wind (reader), RouteWeather::current (reader));
}

//===========================================================================
// Results
//===========================================================================
int LogbookPanel::chosenFix () const
{
    const int i = table->currentRow ();
    return i >= 0 && size_t (i) < book.fixes ().size () ? i : -1;
}
void LogbookPanel::updateAll (std::optional<double> chosenTime)
{
    updateTable (chosenTime);
    updateFields ();
    updateResult ();
    updateLayer ();
}

//---------------------------------------------------------------------------
void LogbookPanel::updateTable (std::optional<double> chosenTime)
{
    settingValues = true;
    const auto &fixes = book.fixes ();
    table->setRowCount (int (fixes.size ()));
    int chosen = int (fixes.size ()) - 1;
    for (size_t i = 0; i < fixes.size (); i++) {
        const Fix &fix = fixes [i];
        if (chosenTime && fix.time == *chosenTime)
            chosen = int (i);
        const auto leg = i > 0 ? Logbook::legBetween (fixes [i-1], fix) : std::nullopt;
        const auto withSpeed = [] (double angle, double speed) {
            return angleText (angle) + " " + number (speed) + " kt";
        };
        const QStringList texts {
            shownTime (fix.time),
            leg ? withSpeed (leg->course, leg->speedOverGround) : tr ("start"),
            ! leg ? QString () : leg->hasLog ? withSpeed (leg->heading, leg->speed)
                                             : angleText (leg->heading),
            leg && leg->hasLog ? withSpeed (leg->drift.towards (), leg->drift.speed ()) : QString (),
            fix.forecastCurrent.known ? withSpeed (fix.forecastCurrent.towards (),
                                                   fix.forecastCurrent.speed ()) : QString (),
            leg && leg->hasSide ? number (leg->leeway, 0) + "°" : QString (),
            fix.note };
        for (int col = 0; col < texts.size (); col++)
            table->setItem (int (i), col, new QTableWidgetItem (texts [col]));
        table->item (int (i), 0)->setToolTip (positionText (fix.position));
    }
    if (chosen >= 0) {
        table->selectRow (chosen);
        table->setCurrentCell (chosen, 0);
        table->scrollToItem (table->item (chosen, 0));
    }
    settingValues = false;
    for (QPushButton *button : {btEdit, btDelete, btExport})
        button->setEnabled (! fixes.empty ());
    btRoute->setEnabled (! fixes.empty () && routePanel);
}

//---------------------------------------------------------------------------
void LogbookPanel::updateResult ()
{
    const int i = chosenFix ();
    if (i < 0) {
        lbResult->setText (tr ("Save the fix of the departure, then one from time to time: the program "
                               "compares where you should be with where you are."));
        return;
    }
    const size_t index = size_t (i);
    const bool isLast = index + 1 == book.fixes ().size ();
    const Fix &fix = book.fixes () [index];
    Sheet sheet;
    QStringList notes;
    sheet.wide (Sheet::bold (shownTime (fix.time)) + "<br>" + positionText (fix.position));
    // First what is needed at the helm
    if (isLast)
        addSteering (sheet, notes, index);
    else
        notes << tr ("What to steer is told with the last fix chosen in the table.");
    addLeg (sheet, notes, index);
    addPassage (sheet, notes, index);
    sheet.section (tr ("To know"));
    for (const QString &note : notes)
        sheet.wide ("• " + note);
    lbResult->setText (sheet.html ());
}

//---------------------------------------------------------------------------
void LogbookPanel::addLeg (Sheet &sheet, QStringList &notes, size_t index) const
{
    const auto &fixes = book.fixes ();
    const Fix &fix = fixes [index];
    sheet.section (tr ("From the fix before to this one"));
    const auto leg = index > 0 ? Logbook::legBetween (fixes [index-1], fix) : std::nullopt;
    if (! leg) {
        sheet.wide (tr ("Start of the passage. The results come with the next fix."));
        return;
    }
    if (leg->isImplausible ())
        sheet.wide (Sheet::badge (tr ("Check position, time and log"), QColor (0xb0, 0x00, 0x20)) + "<br>"
                    + tr ("These numbers are not possible."));
    sheet.row (tr ("Made good"), tr ("%1 NM in %2").arg (number (leg->miles), durationText (leg->hours)));
    sheet.row (tr ("True course"), tr ("%1 at %2 kt").arg (angleText (leg->course), number (leg->speedOverGround)));
    if (! leg->hasLog) {
        notes << tr ("Without the speed of the log the drift can not be calculated.");
        return;
    }
    sheet.row (tr ("True heading"), tr ("%1 at %2 kt").arg (angleText (leg->heading), number (leg->speed)));
    sheet.row (tr ("Drift measured"), Sheet::bold (towardsText (leg->drift)) + "<br>"
                    + tr ("%1 NM in all").arg (number (leg->drift.speed () * leg->hours)));
    sheet.row (tr ("Forecast current"), leg->hasForecast ? Sheet::bold (towardsText (fix.forecastCurrent))
                                                         : tr ("not known"));
    if (leg->hasForecast) {
        sheet.section (tr ("What the forecast does not explain"));
        sheet.row (tr ("In all"), towardsText (leg->rest));
        if (leg->hasSide) {
            const QString leeward  = tr ("%1° to leeward").arg (number (leg->leeway, 0));
            const QString across   = tr ("Across the bow");
            if (fix.engine)
                sheet.row (across, tr ("%1 (with the engine)").arg (leeward));
            else if (leg->leeway > leg->usualLeeway) {
                sheet.row (across, Sheet::bold (leeward));
                notes << tr ("The drift to leeward is more than the usual leeway with this wind angle "
                             "(up to about %1°), so the current is another one too.")
                            .arg (number (leg->usualLeeway, 0));
            }
            else if (leg->leeway >= 0.5) {
                sheet.row (across, Sheet::bold (leeward) + "<br>" + tr ("probable leeway"));
                notes << tr ("The probable leeway is valid if the current was that of the forecast.");
            }
            else if (leg->leeway > -0.5)
                sheet.row (across, tr ("nothing, no leeway seen"));
            else {
                sheet.row (across, tr ("%1° to windward").arg (number (-leg->leeway, 0)));
                notes << tr ("A drift to windward is not leeway, but another current or the compass.");
            }
            sheet.row (tr ("Along the bow"), (leg->restAhead >= 0 ? tr ("ahead %1 kt") : tr ("astern %1 kt"))
                                                .arg (number (std::fabs (leg->restAhead))));
        }
    }
    else
        notes << tr ("For the current of the forecast open a file with the sea currents that covers this leg.");
    // The errors on board can be as large as what is measured
    const bool isSmall = leg->drift.speed () < leg->uncertainty;
    const QString errors = tr ("%1° of compass and helm and %2 % of log are worth up to %3 kt")
                            .arg (number (Logbook::COMPASS_ERROR, 0), number (100*Logbook::LOG_ERROR, 0),
                                  number (leg->uncertainty));
    notes << (isSmall ? Sheet::bold (errors + ": " + tr ("this drift is too small to be sure of it."))
                      : errors + ".");

    if (const auto s = Logbook::separate (fixes, index)) {
        sheet.section (tr ("From the two tacks"));
        if (s->isPlausible ()) {
            sheet.row (tr ("Current"), Sheet::bold (towardsText (s->current)));
            sheet.row (tr ("Leeway"), Sheet::bold (number (std::max (0.0, s->leeway), 0) + "°"));
            notes << tr ("The two tacks are this leg and that until %1. Valid if the current was the "
                         "same on both; they do not agree by %2 kt.")
                        .arg (shownTime (s->firstTime), number (s->disagreement));
        }
        else
            sheet.wide (tr ("They do not agree: the current changed, or compass and log are wrong."));
    }
}

//---------------------------------------------------------------------------
// The heading for the destination, with each of the currents known.
//---------------------------------------------------------------------------
void LogbookPanel::addSteering (Sheet &sheet, QStringList &notes, size_t index) const
{
    const auto &fixes = book.fixes ();
    const Fix &fix = fixes [index];
    if (! hasDestination) {
        notes << tr ("Choose the destination to know what to steer.");
        return;
    }
    sheet.section (tr ("To the destination"));
    const Position to { sbToLon->value (), sbToLat->value () };
    const double miles = SailRoute::greatCircleDistance (fix.position, to);
    if (miles < 0.05) {
        sheet.wide (tr ("You are at the destination."));
        return;
    }
    const double course = SailRoute::greatCircleBearing (fix.position, to);
    sheet.row (tr ("Distance"), Sheet::bold (number (miles) + " NM"));
    sheet.row (tr ("True course"), Sheet::bold (angleText (course)));

    const auto passage = Logbook::passageOf (fixes, index);
    const Position &start = fixes [passage.first].position;
    if (passage.first != index && SailRoute::greatCircleDistance (start, to) > 0.05) {
        const auto off = Logbook::offTrack (start, to, fix.position);
        sheet.row (tr ("Off the line from the start"),
                   off.miles < 0.05 ? tr ("no") : tr ("%1 NM towards %2")
                                                    .arg (number (off.miles), angleText (off.towards)));
    }

    const auto leg = index > 0 ? Logbook::legBetween (fixes [index-1], fix) : std::nullopt;
    const double speed = sbSpeed->value () > 0 ? sbSpeed->value ()
                                               : leg && leg->hasLog ? leg->speed : 0;
    if (speed < 0.1) {
        notes << tr ("Write the speed you will keep to know what to steer.");
        return;
    }
    sheet.section (tr ("What to steer at %1 kt through the water").arg (number (speed)));
    std::optional<double> firstHeading;
    const auto add = [&] (const QString &name, const Flow &current, double leeway = 0) {
        const auto s = Logbook::steer (course, speed, current, leeway, fix.bestWind ());
        if (! s) {
            sheet.row (name, tr ("this current is stronger than the boat"));
            return;
        }
        QString heading = tr ("true heading <b>%1</b>").arg (angleText (s->heading));
        if (fix.correction != 0)
            heading += "<br>" + tr ("(compass %1)").arg (angleText (SailRoute::normalized360 (
                                                                    s->heading - fix.correction)));
        sheet.row (name, heading + "<br>" + tr ("%1 kt over the ground").arg (number (s->speedOverGround))
                    + "<br>" + tr ("arrival %1").arg (shownTime (fix.time + 3600*miles/s->speedOverGround)));
        if (! firstHeading)
            firstHeading = s->heading;
    };
    if (leg && leg->hasLog && ! leg->isImplausible ()) {
        add (tr ("With the drift measured"), leg->drift);
        const auto s = Logbook::separate (fixes, index);
        if (s && s->isPlausible ())
            add (tr ("With current and leeway of the two tacks"), s->current, std::max (0.0, s->leeway));
    }
    // Here and now, if the file open has it
    GriddedReader *reader = plotter && plotter->isReaderOk () ? plotter->getReader () : nullptr;
    const auto sampler = RouteWeather::current (reader);
    Flow forecast = sampler ? sampler (fix.position, fix.time) : Flow ();
    if (! forecast.known)
        forecast = fix.forecastCurrent;
    if (forecast.known)
        add (tr ("With the current of the forecast"), forecast);
    if (! firstHeading)
        add (tr ("Without any current"), Flow ());
    if (! firstHeading)
        return;

    const Flow &wind = fix.bestWind ();
    if (wind.known && ! fix.engine) {
        const double twa = std::fabs (SailRoute::normalized180 (wind.from () - *firstHeading));
        if (SailRoute::pointOfSail (twa) == SailRoute::SAIL_NO_GO)
            sheet.wide (Sheet::bold (tr ("With wind from %1 the TWA would be %2°: under sail this heading can "
                                 "not be kept.").arg (angleText (wind.from ()), number (twa, 0))));
    }
    if (leg && leg->hasLog
            && std::fabs (SailRoute::normalized180 (*firstHeading - leg->heading)) > 45)
        notes << tr ("The heading changes a lot: the leeway in the drift measured will be another one.");
    notes << tr ("What to steer is valid if current, wind and speed do not change: make another fix often.")
          << tr ("Look at the nautical chart: land and shoals are not checked here.");
}

//---------------------------------------------------------------------------
void LogbookPanel::addPassage (Sheet &sheet, QStringList &notes, size_t index) const
{
    const auto &fixes = book.fixes ();
    const auto passage = Logbook::passageOf (fixes, index);
    if (passage.last < passage.first + 2)               // one leg: already told
        return;
    double miles = 0;
    for (size_t i = passage.first + 1; i <= passage.last; i++)
        miles += SailRoute::rhumbDistance (fixes [i-1].position, fixes [i].position);
    const double hours = (fixes [passage.last].time - fixes [passage.first].time) / 3600;
    sheet.section (tr ("Whole passage"));
    sheet.row (tr ("Made good"), tr ("%1 NM in %2").arg (number (miles), durationText (hours)));
    sheet.row (tr ("Average speed"), number (miles / hours) + " kt");
    if (! routePanel)
        return;
    const auto e = Logbook::efficiencyOf (fixes, passage, routePanel->boatAtItsBest ());
    if (e.legs > 0) {
        sheet.row (tr ("Efficiency of the boat"), Sheet::bold (number (100*e.share, 0) + " %"));
        notes << tr ("The efficiency is that between beam and broad reach, measured in %1. "
                     "\"Weather routing\" uses %2 %.")
                    .arg (durationText (e.hours)).arg (routePanel->efficiency ());
    }
}

//---------------------------------------------------------------------------
void LogbookPanel::updateLayer ()
{
    layer.clear ();
    const int i = chosenFix ();
    if (! isHidden () && i >= 0) {
        const auto &fixes = book.fixes ();
        const auto passage = Logbook::passageOf (fixes, size_t (i));
        std::vector<LogbookLayer::Mark> marks;
        for (size_t j = passage.first; j <= passage.last; j++)
            marks.push_back ({ fixes [j].position,
                               Util::applyTimeZone (time_t (fixes [j].time)).toString ("hh:mm") });
        std::optional<Position> estimated;
        if (i > 0)
            if (const auto leg = Logbook::legBetween (fixes [i-1], fixes [i]); leg && leg->hasLog)
                estimated = leg->estimated;
        layer.setFixes (marks, size_t (i) - passage.first, estimated);
    }
    emit logbookChanged ();
}
