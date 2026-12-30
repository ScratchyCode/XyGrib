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


#include "EnsemblePanel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QSpinBox>
#include <QVBoxLayout>
#include <algorithm>

#include "AngleSpinBox.h"
#include "EnsembleDownloadBox.h"
#include "PanelTools.h"
#include "TimeChart.h"
#include "Util.h"

using namespace PanelTools;
using namespace Ensemble;

//===========================================================================
EnsemblePanel::EnsemblePanel (EnsembleDownload *download, QWidget *parent)
    : QDockWidget (tr ("Comparison of models"), parent), download (download), task (this)
{
    setObjectName ("ensemblePanel");
    setAllowedAreas (Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);

    box = new EnsembleDownloadBox (download);
    auto *contents = new QWidget;
    auto *layout = new QVBoxLayout (contents);
    layout->setContentsMargins (0, 0, 0, 0);
    layout->addWidget (controlsArea ({createPointBox (), createChoiceBox (), box}));
    QScrollArea *results = scrollArea ({createChartsBox ()});
    results->setSizePolicy (QSizePolicy::Preferred, QSizePolicy::Ignored);
    results->setMinimumHeight (12 * fontMetrics ().height ());
    layout->addWidget (results, 1);
    setWidget (contents);
    FieldKeys::install (contents);

    connect (box, &EnsembleDownloadBox::fieldsArrived, this, &EnsemblePanel::drawCharts);
    readSettings ();
    changed ();
}

bool EnsemblePanel::event (QEvent *event)
{
    const bool done = QDockWidget::event (event);
    if (event->type () == QEvent::ShowToParent || event->type () == QEvent::HideToParent) {
        if (isHidden ())
            stopPicking ();
        else {
            download->lookForRun ();
            if (! hasPoint)
                btPick->turnOnFirst ();
            changed ();
        }
        emit pointChanged ();
    }
    return done;
}

//===========================================================================
// Fields
//===========================================================================
QGroupBox *EnsemblePanel::createPointBox ()
{
    auto *group = new QGroupBox (tr ("Point"));
    QFormLayout *form = formLayout (group);
    sbLat = new AngleSpinBox (AngleSpinBox::LATITUDE);
    sbLon = new AngleSpinBox (AngleSpinBox::LONGITUDE);
    btPick = new PickButton;
    form->addRow (row ({sbLat, sbLon}));
    form->addRow (btPick);
    for (AngleSpinBox *field : {sbLat, sbLon})
        connect (field, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, [this] {
            if (settingValues)
                return;
            hasPoint = true;
            changed (); });
    connect (btPick, &QPushButton::toggled, this, &EnsemblePanel::pickingPoint);
    return group;
}

QGroupBox *EnsemblePanel::createChoiceBox ()
{
    auto *group = new QGroupBox (tr ("What to compare"));
    auto *layout = new QVBoxLayout (group);
    auto *grid = new QGridLayout;
    for (int k = 0; k < QUANTITIES; k++) {
        auto *check = new QCheckBox (Ensemble::name (k));
        grid->addWidget (check, k / 2, k % 2);
        connect (check, &QCheckBox::toggled, this, &EnsemblePanel::changed);
        quantities.push_back (check);
    }
    layout->addLayout (grid);
    sbDays = new QSpinBox;
    sbDays->setRange (1, MOST_DAYS);
    connect (sbDays, QOverload<int>::of (&QSpinBox::valueChanged), this, &EnsemblePanel::changed);
    auto *period = new QHBoxLayout;
    period->addWidget (new QLabel (tr ("Period:")));
    period->addWidget (sbDays);
    period->addStretch ();
    layout->addLayout (period);
    lbDays = wrappedLabel (tr ("After 5 days ICON-EU ends; after 6 days there is a value every 6 hours."));
    layout->addWidget (lbDays);
    return group;
}

QWidget *EnsemblePanel::createChartsBox ()
{
    auto *widget = new QWidget;
    auto *layout = new QVBoxLayout (widget);
    layout->setContentsMargins (0, 0, 0, 0);
    layout->setSpacing (10);
    lbRun = wrappedLabel ();
    layout->addWidget (lbRun);
    cbPrecipitation = new QComboBox;
    cbPrecipitation->addItem (tr ("Precipitation: total since the start"), SINCE_START);
    cbPrecipitation->addItem (tr ("Precipitation: in each interval"), EACH_INTERVAL);
    connect (cbPrecipitation, QOverload<int>::of (&QComboBox::currentIndexChanged),
             this, &EnsemblePanel::changed);
    for (int k = 0; k < QUANTITIES; k++) {
        if (k == PRECIPITATION)
            layout->addWidget (cbPrecipitation);
        auto *chart = new TimeChart;
        chart->hide ();
        layout->addWidget (chart);
        charts.push_back (chart);
    }
    // the same moment in all of them
    for (TimeChart *chart : charts)
        connect (chart, &TimeChart::cursorMoved, this, &EnsemblePanel::showTime);
    lbNotes = wrappedLabel ();
    layout->addWidget (lbNotes);
    layout->addStretch ();
    return widget;
}

//---------------------------------------------------------------------------
void EnsemblePanel::readSettings ()
{
    settingValues = true;
    hasPoint = Util::getSetting ("ensemble_hasPoint", false).toBool ();
    sbLon->setValue (Util::getSetting ("ensemble_lon", 0).toDouble ());
    sbLat->setValue (Util::getSetting ("ensemble_lat", 0).toDouble ());
    sbDays->setValue (Util::getSetting ("ensemble_days", 5).toInt ());
    for (int k = 0; k < QUANTITIES; k++)
        quantities [size_t (k)]->setChecked (Util::getSetting (QString ("ensemble_")
                                                + quantity (k).request, true).toBool ());
    cbPrecipitation->setCurrentIndex (Util::getSetting ("ensemble_precipitation", 0).toInt () == 1);
    settingValues = false;
}
void EnsemblePanel::saveSettings () const
{
    QHash<QString, QVariant> values {
        { "ensemble_hasPoint", hasPoint },
        { "ensemble_lon", sbLon->value () },
        { "ensemble_lat", sbLat->value () },
        { "ensemble_days", sbDays->value () },
        { "ensemble_precipitation", cbPrecipitation->currentIndex () } };
    for (int k = 0; k < QUANTITIES; k++)
        values [QString ("ensemble_") + quantity (k).request] = quantities [size_t (k)]->isChecked ();
    Util::setSettings (values);
}

//---------------------------------------------------------------------------
std::optional<SailRoute::Position> EnsemblePanel::markedPoint () const
{
    if (isHidden () || ! hasPoint)
        return std::nullopt;
    return SailRoute::Position { sbLon->value (), sbLat->value () };
}

void EnsemblePanel::showPoint (double lon, double lat)
{
    settingValues = true;
    sbLat->setValue (lat);
    sbLon->setValue (SailRoute::normalized180 (lon));
    settingValues = false;
    hasPoint = true;
    changed ();
}

void EnsemblePanel::showTime (int index)
{
    time = index;
    // (the map of the dispersion can be at a time beyond the period of the charts)
    const std::vector<int> hours = forecastHours (MOST_DAYS);
    if (index > 0 && index < int (hours.size ()))
        sbDays->setValue (std::max (sbDays->value (), (hours [size_t (index)] + 23) / 24));
    for (TimeChart *chart : charts)
        chart->setCursor (index);
}

void EnsemblePanel::pointPicked (double lon, double lat)
{
    if (! btPick->isChecked ())
        return;
    stopPicking ();
    showPoint (lon, lat);
}

void EnsemblePanel::stopPicking ()
{
    btPick->setChecked (false);
}

void EnsemblePanel::updateTimeZone ()
{
    for (TimeChart *chart : charts)
        chart->update ();
}

//---------------------------------------------------------------------------
void EnsemblePanel::changed ()
{
    if (settingValues)
        return;
    saveSettings ();
    sbDays->setSuffix (" " + (sbDays->value () == 1 ? tr ("day") : tr ("days")));
    lbDays->setVisible (sbDays->value () > 5);
    EnsembleDownload::Request request;
    for (int k = 0; k < QUANTITIES; k++)
        if (quantities [size_t (k)]->isChecked ())
            request.quantities.push_back (k);
    request.days = sbDays->value ();
    request.area = EnsembleDownload::areaAround (sbLon->value (), sbLat->value ());
    if (hasPoint && ! request.quantities.empty ())
        box->setRequest (request);
    else
        box->setRequest (std::nullopt, ! hasPoint ? tr ("Choose a point on the map, or write its position.")
                                                  : tr ("Choose at least one thing to compare."));
    drawCharts ();
    emit pointChanged ();
}

//===========================================================================
// Charts
//===========================================================================
// What is already here is drawn at once, also while the rest is still to download.
void EnsemblePanel::drawCharts ()
{
    std::vector<int> wanted;
    for (int k = 0; k < QUANTITIES; k++)
        if (hasPoint && quantities [size_t (k)]->isChecked ())
            wanted.push_back (k);
    const QDateTime run = download->store ().run ();
    if (! run.isValid () || isHidden ())
        wanted.clear ();
    const double lon = sbLon->value (), lat = sbLat->value ();
    const int days = sbDays->value ();
    const auto kind = Precipitation (cbPrecipitation->currentData ().toInt ());
    const std::vector<int> lastHours = download->lastHours ({ lon, lat, lon, lat });
    const std::shared_ptr<const EnsembleStore> store = download->sharedStore ();

    task.run ([=, this] () -> std::function<void ()> {
        std::vector<Chart> results;
        for (int k : wanted) {
            Chart chart = store->chart (k, lon, lat, days, lastHours, kind);
            if (! chart.lines.empty ())
                results.push_back (chart);
        }
        return [this, results, run, lastHours] {
            for (int k = 0; k < QUANTITIES; k++)
                charts [size_t (k)]->hide ();
            cbPrecipitation->hide ();
            std::vector<bool> isThere (models ().size (), false);
            for (const Chart &chart : results) {
                showChart (chart, run);
                for (const Line &line : chart.lines)
                    isThere [size_t (line.model)] = true;
            }
            lbRun->setVisible (! results.empty ());
            lbRun->setText (tr ("Run: <b>%1</b>").arg (EnsembleDownloadBox::runText (run)));
            QStringList notes;
            for (size_t m = 0; m < isThere.size (); m++)
                if (! isThere [m])
                    notes << (lastHours [m] > 0
                        ? tr ("%1 is missing: its data are not here.")
                        : tr ("%1 does not reach this point.")).arg (models () [m].name);
            notes << tr ("Models that agree can still be wrong together.");
            lbNotes->setVisible (! results.empty ());
            lbNotes->setText (notes.join ("\n"));
        };
    });
}

void EnsemblePanel::showChart (const Chart &chart, const QDateTime &run)
{
    const Quantity &quantity = Ensemble::quantity (chart.quantity);
    TimeChart::Contents contents;
    contents.title = Ensemble::name (chart.quantity);
    contents.unit = quantity.unit;
    contents.decimals = quantity.decimals;
    contents.fromZero = quantity.isAccumulated;
    contents.start = run.toSecsSinceEpoch ();
    for (int hour : chart.hours)
        contents.times.push_back (contents.start + hour * 3600);
    for (const Line &line : chart.lines) {
        TimeChart::Series series;
        series.name = models () [size_t (line.model)].name;
        series.values = line.values;
        TimeChart::setStyleOfModel (series, line.model);
        contents.series.push_back (series);
    }
    if (chart.lines.size () > 1) {
        TimeChart::Series mean;
        mean.name = tr ("Mean");
        mean.values = chart.mean;
        mean.isThick = true;
        for (size_t k = 0; k < chart.hours.size (); k++)
            mean.joined.push_back (chart.isMeanJoined (k));
        contents.series.push_back (mean);
    }
    for (size_t k = 1; k < chart.expected.size () && contents.change < 0; k++)
        if (chart.expected [k] != chart.expected [k-1]) {
            contents.change = int (k);
            contents.changeText = chart.expected [k] == 1 ? tr ("from here 1 model")
                                    : tr ("from here %1 models").arg (chart.expected [k]);
        }
    TimeChart *widget = charts [size_t (chart.quantity)];
    widget->setContents (contents);
    widget->setCursor (time);
    widget->show ();
    if (chart.quantity == PRECIPITATION)
        cbPrecipitation->show ();
}
