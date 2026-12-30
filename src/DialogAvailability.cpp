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

#include "DialogAvailability.h"

#include "GribProvider.h"
#include "Util.h"

#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLocale>
#include <QSet>
#include <QVBoxLayout>

enum Column { MODEL, RUN, FORECAST, PUBLISHED, NEXT, NB_COLUMNS };

// Data of the rows that can be chosen
enum { ModelRole = Qt::UserRole, CycleRole };

static const char* const WHEN = "ddd d MMM HH:mm";

//-------------------------------------------------------------------------------
QString DialogAvailability::runName (const QDateTime& run)
{
    return QLocale ().toString (run.toUTC (), WHEN) + " UTC";
}

QString DialogAvailability::localTime (const QDateTime& time)
{
    QString zone;
    const QDateTime local = Util::applyTimeZone (time.toSecsSinceEpoch (), &zone);
    return QLocale ().toString (local, WHEN) + " " + zone;
}

//-------------------------------------------------------------------------------
DialogAvailability::DialogAvailability (QNetworkAccessManager *manager,
                                const QStringList& selected, QWidget *parent)
    : QDialog (parent), selected (selected), nbChecked (0)
{
    setWindowTitle (tr("Availability of the models"));
    checker = new RunChecker (manager, this);

    QVBoxLayout *lay = new QVBoxLayout (this);
    QLabel *intro = new QLabel (tr(
            "The last complete run of each model, as its server has it now. "
            "Open a model to see its other runs."), this);
    intro->setWordWrap (true);
    lay->addWidget (intro);

    tree = new QTreeWidget (this);
    tree->setColumnCount (NB_COLUMNS);
    tree->setHeaderLabels (QStringList () << tr("Model") << tr("Run")
            << tr("Forecast") << tr("Complete since") << tr("Next run"));
    tree->setAlternatingRowColors (true);
    tree->setUniformRowHeights (true);
    tree->setExpandsOnDoubleClick (false);
    tree->header ()->setStretchLastSection (true);
    for (const QString& name : GribProvider::atmosphericModels ()
                                    + GribProvider::waveModels ()) {
        QTreeWidgetItem *row = new QTreeWidgetItem (tree, QStringList (name));
        QFont font = row->font (MODEL);
        font.setBold (true);
        row->setFont (MODEL, font);
    }
    lay->addWidget (tree);

    lbState = new QLabel (this);
    lay->addWidget (lbState);

    QDialogButtonBox *box = new QDialogButtonBox (QDialogButtonBox::Close, this);
    box->button (QDialogButtonBox::Close)->setText (tr("Close"));
    btUse = box->addButton (tr("Use this run"), QDialogButtonBox::AcceptRole);
    btRefresh = box->addButton (tr("Refresh"), QDialogButtonBox::ActionRole);
    lay->addWidget (box);

    connect (box, SIGNAL(rejected()), this, SLOT(reject()));
    connect (btUse, SIGNAL(clicked()), this, SLOT(useSelected()));
    connect (btRefresh, SIGNAL(clicked()), this, SLOT(refresh()));
    connect (tree, SIGNAL(itemSelectionChanged()), this, SLOT(selectionChanged()));
    connect (tree, SIGNAL(itemDoubleClicked(QTreeWidgetItem*,int)),
             this, SLOT(useSelected()));
    connect (checker, SIGNAL(modelChecked(QString,QString)),
             this, SLOT(modelChecked(QString,QString)));
    connect (checker, SIGNAL(finished()), this, SLOT(allChecked()));

    // Wide enough for the longest texts, before they arrive
    const QFontMetrics fm (tree->font ());
    const int margin = fm.horizontalAdvance ("MMM");
    const QDateTime now = QDateTime::currentDateTimeUtc ();
    ModelRun next;
    next.time = now;
    next.published = now.addSecs (3600);
    next.state = ModelRun::Publishing;
    const int widths [NB_COLUMNS] = {
        fm.horizontalAdvance ("Arome 0.025° M") + 2*tree->indentation (),
        fm.horizontalAdvance (runName (now)),
        fm.horizontalAdvance (forecastText (240)),
        fm.horizontalAdvance (localTime (now)),
        fm.horizontalAdvance (nextRunText (next)) };
    int width = 0;
    for (int i=0; i < NB_COLUMNS; i++) {
        tree->setColumnWidth (i, widths[i] + margin);
        width += widths[i] + margin;
    }
    const int rowHeight = fm.height () + fm.height ()/3;
    resize (width + fm.horizontalAdvance ("MMMMM"),
            rowHeight*(tree->topLevelItemCount () + 4) + sizeHint ().height ()
                - tree->sizeHint ().height ());

    refresh ();
}

//-------------------------------------------------------------------------------
QTreeWidgetItem * DialogAvailability::rowOf (const QString& name) const
{
    for (int i=0; i < tree->topLevelItemCount (); i++)
        if (tree->topLevelItem (i)->text (MODEL) == name)
            return tree->topLevelItem (i);
    return nullptr;
}

//-------------------------------------------------------------------------------
void DialogAvailability::refresh ()
{
    checker->stop ();
    nbChecked = 0;
    btRefresh->setEnabled (false);
    QStringList models;
    for (int i=0; i < tree->topLevelItemCount (); i++) {
        QTreeWidgetItem *row = tree->topLevelItem (i);
        models << row->text (MODEL);
        clearRow (row);
        row->setText (RUN, "...");
    }
    showState ();
    checker->check (models);
}

//-------------------------------------------------------------------------------
void DialogAvailability::clearRow (QTreeWidgetItem *row)
{
    qDeleteAll (row->takeChildren ());
    for (int column = RUN; column < NB_COLUMNS; column++) {
        row->setText (column, "");
        row->setToolTip (column, "");
    }
    row->setData (MODEL, ModelRole, QVariant ());
}

//-------------------------------------------------------------------------------
QString DialogAvailability::forecastText (int lastHour)
{
    if (lastHour <= 0)
        return QString (QChar (0x2014));
    if (lastHour % 24 == 0)
        return tr("to +%1 h (%2 days)").arg (lastHour).arg (lastHour/24);
    return tr("to +%1 h").arg (lastHour);
}

//-------------------------------------------------------------------------------
QString DialogAvailability::nextRunText (const ModelRun& next)
{
    const QString hour = next.time.toString ("HH:mm") + " UTC";
    if (next.published <= QDateTime::currentDateTimeUtc ())
        return next.state == ModelRun::Publishing
                    ? tr("%1, arriving: almost complete").arg (hour)
                    : tr("%1, expected at any moment").arg (hour);
    const QString when = Util::formatTime (next.published.toSecsSinceEpoch ());
    return next.state == ModelRun::Publishing
                    ? tr("%1, arriving: complete at about %2").arg (hour, when)
                    : tr("%1, at about %2").arg (hour, when);
}

//-------------------------------------------------------------------------------
void DialogAvailability::modelChecked (const QString& name, const QString& error)
{
    nbChecked ++;
    showState ();
    QTreeWidgetItem *row = rowOf (name);
    if (! row)
        return;
    clearRow (row);
    if (error.isEmpty ())
        showRuns (name, row);
    else {
        const bool needsKey = ! GribProvider::forModel (name)
                                    ->unavailableReason (name).isEmpty ();
        row->setText (RUN, needsKey ? tr("needs an API key") : error);
        row->setToolTip (RUN, error);
    }
    if (selected.contains (name)) {
        row->setExpanded (true);
        if (tree->selectedItems ().isEmpty ()) {
            tree->setCurrentItem (row);
            tree->scrollToItem (row, QAbstractItemView::PositionAtTop);
        }
    }
    selectionChanged ();
}

//-------------------------------------------------------------------------------
void DialogAvailability::showRuns (const QString& name, QTreeWidgetItem *row)
{
    const RunSchedule schedule = GribProvider::forModel (name)->runSchedule (name);
    const auto fill = [&name] (QTreeWidgetItem *item, const ModelRun& run,
                               const QString& cycle) {
        item->setText (RUN, runName (run.time));
        item->setText (FORECAST, forecastText (run.lastHour));
        item->setText (PUBLISHED, run.published.isValid ()
                            ? localTime (run.published) : QString (QChar (0x2014)));
        item->setData (MODEL, ModelRole, name);
        item->setData (MODEL, CycleRole, cycle);
    };

    row->setText (RUN, tr("no complete run"));
    ModelRun next;
    if (ModelRuns::nextRun (schedule, name, next))
        row->setText (NEXT, nextRunText (next));

    // The last run on the row of the model, the others below: only one for
    // each hour of the day, because it is the hour that is asked for.
    bool lastFound = false;
    QSet<int> hours;
    for (const ModelRun& run : ModelRuns::runs (name)) {
        const int hour = run.time.time ().hour ();
        if (run.state == ModelRun::Missing)
            continue;
        if (run.state == ModelRun::Publishing) {
            QTreeWidgetItem *item = new QTreeWidgetItem (row);
            item->setText (RUN, runName (run.time));
            item->setText (FORECAST, forecastText (run.lastHour));
            item->setText (PUBLISHED, tr("arriving"));
            item->setDisabled (true);
            continue;
        }
        if (hours.contains (hour))
            continue;
        hours << hour;
        if (! lastFound && schedule.cycles.contains (hour)) {
            lastFound = true;
            fill (row, run, "last");
        }
        else
            fill (new QTreeWidgetItem (row), run,
                  QString ("%1").arg (hour, 2, 10, QChar ('0')));
    }
}

//-------------------------------------------------------------------------------
void DialogAvailability::allChecked ()
{
    btRefresh->setEnabled (true);
    showState ();
}

void DialogAvailability::showState ()
{
    if (nbChecked < tree->topLevelItemCount ())
        lbState->setText (tr("Asking the servers: %1 of %2...")
                    .arg (nbChecked).arg (tree->topLevelItemCount ()));
    else
        lbState->setText (tr("Checked at %1.")
                    .arg (Util::formatTime (time (nullptr))));
}

//-------------------------------------------------------------------------------
void DialogAvailability::selectionChanged ()
{
    const QList<QTreeWidgetItem *> items = tree->selectedItems ();
    btUse->setEnabled (! items.isEmpty ()
                && items.first ()->data (MODEL, ModelRole).isValid ());
}

void DialogAvailability::useSelected ()
{
    const QList<QTreeWidgetItem *> items = tree->selectedItems ();
    if (items.isEmpty () || ! items.first ()->data (MODEL, ModelRole).isValid ())
        return;
    model = items.first ()->data (MODEL, ModelRole).toString ();
    cycle = items.first ()->data (MODEL, CycleRole).toString ();
    accept ();
}
