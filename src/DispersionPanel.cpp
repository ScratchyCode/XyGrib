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


#include "DispersionPanel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

#include "EnsembleDownloadBox.h"
#include "EnsembleLayer.h"
#include "PanelTools.h"
#include "TimeChart.h"
#include "Util.h"

using namespace PanelTools;
using namespace Dispersion;
using Ensemble::models;

//===========================================================================
DispersionPanel::DispersionPanel (EnsembleDownload *download, const Climate &climate, QWidget *parent)
    : QDockWidget (tr ("Dispersion matrix"), parent), download (download), climate (climate),
      curves (this), field (this)
{
    setObjectName ("dispersionPanel");
    setAllowedAreas (Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);

    box = new EnsembleDownloadBox (download);
    auto *contents = new QWidget;
    auto *layout = new QVBoxLayout (contents);
    layout->setContentsMargins (0, 0, 0, 0);
    layout->addWidget (controlsArea ({createAreaBox (), createChoiceBox (), box}));
    results = createResultsBox ();
    QScrollArea *below = scrollArea ({results});
    below->setSizePolicy (QSizePolicy::Preferred, QSizePolicy::Ignored);
    below->setMinimumHeight (12 * fontMetrics ().height ());
    layout->addWidget (below, 1);
    setWidget (contents);
    FieldKeys::install (contents);

    connect (box, &EnsembleDownloadBox::fieldsArrived, this, &DispersionPanel::compareAll);
    readSettings ();
    changed ();
}

// Its map is there only while the panel is open, also behind another one.
bool DispersionPanel::event (QEvent *event)
{
    const bool done = QDockWidget::event (event);
    if (event->type () == QEvent::ShowToParent || event->type () == QEvent::HideToParent) {
        if (! isHidden ()) {
            download->lookForRun ();
            changed ();
        }
        emit mapChanged ();
    }
    return done;
}

std::shared_ptr<const DispersionMap> DispersionPanel::map () const
{
    return ! isHidden () && cbShow->isChecked () ? shown : nullptr;
}

void DispersionPanel::showFile ()
{
    cbShow->setChecked (false);
}
int DispersionPanel::time () const
{
    return slTime->value ();
}

//===========================================================================
// Fields
//===========================================================================
QGroupBox *DispersionPanel::createAreaBox ()
{
    auto *group = new QGroupBox (tr ("Area"));
    auto *layout = new QVBoxLayout (group);
    lbArea = wrappedLabel ();
    layout->addWidget (lbArea);
    auto *btAll = new QPushButton (tr ("All Europe"));
    btAll->setToolTip (tr ("All the domain of ICON-EU"));
    auto *btMap = new QPushButton (tr ("As the map"));
    btMap->setToolTip (tr ("What the map shows now"));
    auto *btSelected = new QPushButton (tr ("Selection"));
    btSelected->setToolTip (tr ("The rectangle selected on the map with the mouse"));
    layout->addLayout (row ({btAll, btMap, btSelected}));
    connect (btAll, &QPushButton::clicked, this, [this] { setArea ({ -180, -90, 180, 90 }); });
    connect (btMap, &QPushButton::clicked, this, &DispersionPanel::areaOfTheMapAsked);
    connect (btSelected, &QPushButton::clicked, this, &DispersionPanel::selectedAreaAsked);
    return group;
}

QGroupBox *DispersionPanel::createChoiceBox ()
{
    auto *group = new QGroupBox (tr ("What to compare"));
    auto *layout = new QVBoxLayout (group);
    auto *grid = new QGridLayout;
    for (int k = 0; k < Dispersion::QUANTITIES; k++) {
        auto *check = new QCheckBox (Ensemble::name (k));
        grid->addWidget (check, k / 2, k % 2);
        connect (check, &QCheckBox::toggled, this, &DispersionPanel::changed);
        quantities.push_back (check);
    }
    sbDays = new QSpinBox;
    sbDays->setRange (1, Ensemble::MOST_DAYS);
    connect (sbDays, QOverload<int>::of (&QSpinBox::valueChanged), this, &DispersionPanel::changed);
    auto *period = new QHBoxLayout;
    period->addWidget (new QLabel (tr ("Period:")));
    period->addWidget (sbDays);
    period->addStretch ();
    grid->addLayout (period, 1, 1);
    layout->addLayout (grid);
    lbDays = wrappedLabel (tr ("After 5 days ICON-EU ends; after 6 days there is a value every 6 hours."));
    layout->addWidget (lbDays);
    return group;
}

QWidget *DispersionPanel::createResultsBox ()
{
    auto *widget = new QWidget;
    auto *layout = new QVBoxLayout (widget);
    layout->setContentsMargins (0, 0, 0, 0);

    auto *mapBox = new QGroupBox (tr ("Map"));
    auto *form = new QVBoxLayout (mapBox);
    cbQuantity = new QComboBox;
    cbColors = new QComboBox;
    cbShow = new QCheckBox (tr ("On the map, in place of the file open"));
    form->addWidget (cbShow);
    form->addWidget (cbQuantity);
    form->addWidget (cbColors);
    btBefore = new QToolButton;
    btBefore->setArrowType (Qt::LeftArrow);
    btBefore->setToolTip (tr ("Time before"));
    btAfter = new QToolButton;
    btAfter->setArrowType (Qt::RightArrow);
    btAfter->setToolTip (tr ("Next time"));
    for (QToolButton *button : {btBefore, btAfter})
        button->setAutoRepeat (true);
    slTime = new QSlider (Qt::Horizontal);
    slTime->setPageStep (4);
    lbTime = new QLabel;
    form->addWidget (lbTime);
    form->addLayout (row ({btBefore, slTime, btAfter}));
    layout->addWidget (mapBox);

    lbNumber = wrappedLabel ();
    layout->addWidget (lbNumber);
    chart = new TimeChart;
    layout->addWidget (chart);
    lbModels = wrappedLabel ();
    layout->addWidget (lbModels);
    lbNotes = wrappedLabel ();
    layout->addWidget (lbNotes);
    layout->addStretch ();

    connect (cbShow, &QCheckBox::toggled, this, [this] {
        if (settingValues)
            return;
        saveSettings ();
        emit mapChanged (); });
    connect (cbQuantity, QOverload<int>::of (&QComboBox::currentIndexChanged), this, [this] {
        if (settingValues)
            return;
        saveSettings ();
        showCurves ();
        compareNow (); });
    connect (cbColors, QOverload<int>::of (&QComboBox::currentIndexChanged), this, [this] {
        if (! settingValues)
            compareNow (); });
    connect (slTime, &QSlider::valueChanged, this, [this] {
        if (! settingValues)
            compareNow (); });
    connect (btBefore, &QToolButton::clicked, this, [this] { slTime->setValue (slTime->value () - 1); });
    connect (btAfter, &QToolButton::clicked, this, [this] { slTime->setValue (slTime->value () + 1); });
    connect (chart, &TimeChart::clicked, this, [this] (int index) { slTime->setValue (index); });
    connect (chart, &TimeChart::left, this, [this] { chart->setCursor (slTime->value ()); });
    return widget;
}

//---------------------------------------------------------------------------
void DispersionPanel::readSettings ()
{
    settingValues = true;
    for (int k = 0; k < Dispersion::QUANTITIES; k++)
        quantities [size_t (k)]->setChecked (Util::getSetting (QString ("dispersion_")
                                        + Ensemble::quantity (k).request, true).toBool ());
    sbDays->setValue (Util::getSetting ("dispersion_days", 5).toInt ());
    cbShow->setChecked (Util::getSetting ("dispersion_show", true).toBool ());
    area = { Util::getSetting ("dispersion_west", -180).toDouble (),
             Util::getSetting ("dispersion_south", -90).toDouble (),
             Util::getSetting ("dispersion_east", 180).toDouble (),
             Util::getSetting ("dispersion_north", 90).toDouble () };
    settingValues = false;
}
void DispersionPanel::saveSettings () const
{
    QHash<QString, QVariant> values {
        { "dispersion_days", sbDays->value () },
        { "dispersion_show", cbShow->isChecked () },
        { "dispersion_west", area.west }, { "dispersion_south", area.south },
        { "dispersion_east", area.east }, { "dispersion_north", area.north } };
    for (int k = 0; k < Dispersion::QUANTITIES; k++)
        values [QString ("dispersion_") + Ensemble::quantity (k).request]
                                                    = quantities [size_t (k)]->isChecked ();
    Util::setSettings (values);
}

void DispersionPanel::setArea (const GeoArea &newArea)
{
    // (the map can be a turn of the Earth away)
    const double turn = 360 * std::round ((newArea.west + newArea.east) / 720);
    area = newArea;
    area.west -= turn;
    area.east -= turn;
    changed ();
}

void DispersionPanel::updateTimeZone ()
{
    chart->update ();
    if (const Comparison *now = current ())
        showComparison (*now);
}

std::vector<int> DispersionPanel::wanted () const
{
    std::vector<int> list;
    for (int k = 0; k < Dispersion::QUANTITIES; k++)
        if (quantities [size_t (k)]->isChecked ())
            list.push_back (k);
    return list;
}

int DispersionPanel::quantity () const
{
    return cbQuantity->currentIndex () < 0 ? -1 : cbQuantity->currentData ().toInt ();
}

QDateTime DispersionPanel::timeOf (int hour) const
{
    return Util::applyTimeZone (time_t (download->store ().run ().toSecsSinceEpoch () + hour * 3600));
}

//---------------------------------------------------------------------------
void DispersionPanel::changed ()
{
    if (settingValues)
        return;
    saveSettings ();
    sbDays->setSuffix (" " + (sbDays->value () == 1 ? tr ("day") : tr ("days")));
    lbDays->setVisible (sbDays->value () > 5);
    const Grid grid = gridIn (area);
    if (grid.size () > 0) {
        const GeoArea a = grid.area ();
        lbArea->setText (positionText ({ a.west, a.south }) + "  –  " + positionText ({ a.east, a.north }));
    }
    else
        lbArea->setText (tr ("This area is outside Europe, or too small: choose another one."));

    EnsembleDownload::Request request;
    request.quantities = wanted ();
    request.days = sbDays->value ();
    // (all the domain, as for the comparison at a point: the same fields for both)
    request.area = gridIn ({ -180, -90, 180, 90 }).area ();
    if (grid.size () > 0 && ! request.quantities.empty ())
        box->setRequest (request);
    else
        box->setRequest (std::nullopt, request.quantities.empty ()
                                ? tr ("Choose at least one thing to compare.") : QString ());
    compareAll ();
}

//===========================================================================
// Results
//===========================================================================
void DispersionPanel::compareAll ()
{
    const std::shared_ptr<const EnsembleStore> store = download->sharedStore ();
    const QDateTime run = store->run ();
    const Grid grid = gridIn (area);
    std::vector<int> list = wanted ();
    if (! run.isValid () || isHidden () || grid.size () == 0)
        list.clear ();
    const std::vector<int> times = Ensemble::forecastHours (sbDays->value ());
    const std::vector<int> lastHours = download->lastHours (grid.area ());

    auto known = about.grid == grid && about.run == run ? comparisons
                                                        : std::map<int, std::vector<Comparison>> ();
    curves.run ([=, this, known = std::move (known)] () mutable -> std::function<void ()> {
        std::map<int, std::vector<Comparison>> found;
        for (int k : list) {
            auto all = compareInTime (*store, k, times, grid, lastHours, climate, known [k]);
            if (std::any_of (all.begin (), all.end (), [] (const Comparison &c) { return c.points > 0; }))
                found [k] = std::move (all);
        }
        return [this, found, times, grid, run] {
            const int before = quantity (), time = slTime->value ();
            const bool isFirst = comparisons.empty ();
            comparisons = found;
            about = { grid, run };
            hours = times;
            settingValues = true;
            cbQuantity->clear ();
            for (const auto &[k, all] : comparisons)
                cbQuantity->addItem (Ensemble::name (k), k);
            cbQuantity->setCurrentIndex (std::max (0, cbQuantity->findData (before)));
            slTime->setRange (0, int (hours.size ()) - 1);
            // (at the first time all the models are almost equal)
            slTime->setValue (isFirst ? std::min (8, int (hours.size ()) - 1) : time);
            settingValues = false;
            results->setVisible (! comparisons.empty ());
            showCurves ();
            compareNow ();
        };
    });
}

const Comparison *DispersionPanel::current () const
{
    const auto all = comparisons.find (quantity ());
    const size_t index = size_t (slTime->value ());
    return all == comparisons.end () || index >= all->second.size () ? nullptr : &all->second [index];
}

void DispersionPanel::compareNow ()
{
    const Comparison *now = current ();
    if (now == nullptr) {
        field.forget ();
        shown.reset ();
        emit mapChanged ();
        return;
    }
    showComparison (*now);

    const std::shared_ptr<const EnsembleStore> store = download->sharedStore ();
    const Grid grid = gridIn (area);
    const int index = quantity (), hour = now->hour, model = cbColors->currentData ().toInt ();
    const std::vector<int> lastHours = download->lastHours (grid.area ());
    const QString title = model != DispersionMap::ALL_MODELS
                ? tr ("%1: %2 minus the mean").arg (Ensemble::name (index), models () [size_t (model)].name)
                : tr ("%1: dispersion of the models").arg (Ensemble::name (index));
    const QString subtitle = QString ("%1 (+%2 h)  –  %3 %4").arg (dayAndTime (timeOf (hour))).arg (hour)
                                .arg (tr ("run"), EnsembleDownloadBox::runText (store->run ()));
    field.run ([=, this] () -> std::function<void ()> {
        auto map = std::make_shared<DispersionMap> (index, grid,
                        compareAt (*store, index, hour, grid, lastHours, climate), model, title, subtitle);
        return [this, map] {
            shown = map;
            emit mapChanged ();
        };
    });
}

//---------------------------------------------------------------------------
// The number, and the table of the models
void DispersionPanel::showComparison (const Comparison &c)
{
    const int index = quantity ();
    chart->setCursor (slTime->value ());
    btBefore->setEnabled (slTime->value () > 0);
    btAfter->setEnabled (slTime->value () < slTime->maximum ());
    lbTime->setText (QString ("<b>%1</b>  (+%2 h)").arg (dayAndTime (timeOf (c.hour))).arg (c.hour));

    // The models of this time, for the colours
    settingValues = true;
    const QVariant before = cbColors->currentIndex () < 0 ? QVariant (DispersionMap::ALL_MODELS)
                                                          : cbColors->currentData ();
    cbColors->clear ();
    cbColors->addItem (tr ("Dispersion of the models"), DispersionMap::ALL_MODELS);
    for (int m : c.models)
        cbColors->addItem (tr ("%1 minus the mean").arg (models () [size_t (m)].name), m);
    cbColors->setCurrentIndex (std::max (0, cbColors->findData (before)));
    settingValues = false;

    // Without the natural variability: differences in the unit shown, not squares
    const QString unit = QString (" ") + Ensemble::quantity (index).unit;
    const auto text = [&] (double squared) {
        return std::isnan (squared) ? QStringLiteral ("–")
             : c.isNormalized ? number (squared, 3) : number (std::sqrt (squared), 1) + unit; };
    Sheet sheet;
    sheet.section (c.isNormalized ? tr ("Total dispersion (chi²)") : tr ("Total dispersion"));
    sheet.row (Ensemble::name (index), Sheet::bold (text (c.chiSquare)));
    lbNumber->setText (sheet.html ());

    Sheet table;
    table.section (c.isNormalized ? tr ("Distance² of each model from the mean")
                                  : tr ("Distance of each model from the mean"));
    // The one that goes away from the others, if there is one
    std::vector<double> ordered = c.fromMean;
    std::sort (ordered.rbegin (), ordered.rend ());
    const bool isOneFar = ordered.size () > 2 && ordered [0] > 1.5 * ordered [1];
    for (size_t m = 0; m < c.models.size (); m++) {
        const bool isFarthest = isOneFar && c.fromMean [m] == ordered [0];
        table.row (models () [size_t (c.models [m])].name,
                   isFarthest ? Sheet::bold (text (c.fromMean [m])) + "  " + tr ("the farthest")
                              : text (c.fromMean [m]));
    }
    table.section (c.isNormalized ? tr ("Distance² between two models")
                                  : tr ("Distance between two models"));
    for (size_t a = 0; a < c.models.size (); a++)
        for (size_t b = a + 1; b < c.models.size (); b++)
            table.row (QString ("%1 – %2").arg (models () [size_t (c.models [a])].name,
                                                models () [size_t (c.models [b])].name),
                       text (c.distance (a, b)));
    lbModels->setText (table.html ());

    QStringList notes;
    if (c.models.size () < 2)
        notes << tr ("At this time there are not two models to compare.");
    else if (c.isNormalized)
        notes << tr ("0: equal models. 1: as different as days of this season taken at random "
                     "(2 for the distance² between two models).");
    else
        notes << tr ("The file with the natural variability is missing: the differences are in %1.")
                    .arg (Ensemble::quantity (index).unit);
    if (c.models.size () == 2)
        notes << tr ("Two models at this time: not to be compared with the times when they are three.");
    if (Climate::highestGround (index) > 0 && climate.hasGround ())
        notes << tr ("Left out: ground above %1 m.").arg (Climate::highestGround (index));
    notes << tr ("It measures how much the models agree, not how good they are: they can be wrong together.");
    lbNotes->setText (notes.join ("\n"));
}

// One line for each quantity: they have the same unit. Otherwise only the one shown.
void DispersionPanel::showCurves ()
{
    static const struct { const char *light{}, *dark{}; QVector<qreal> dashes; } styles [] = {
        { "#6a4ce2", "#9887ef", {} },
        { "#d6409f", "#e058ae", { 6, 3 } },
        { "#7a8a00", "#96a800", { 1.5, 2 } } };
    static_assert (std::size (styles) == Dispersion::QUANTITIES);
    TimeChart::Contents contents;
    contents.start = download->store ().run ().toSecsSinceEpoch ();
    contents.fromZero = true;
    for (int hour : hours)
        contents.times.push_back (contents.start + hour * 3600);
    contents.title = tr ("Total dispersion in time (chi²)");
    contents.decimals = 3;
    for (const auto &[k, all] : comparisons) {
        const bool isNormalized = climate.hasVariability ();
        if (! isNormalized) {
            if (k != quantity ())
                continue;
            contents.title = tr ("Total dispersion in time");
            contents.unit = Ensemble::quantity (k).unit;
            contents.decimals = 1;
        }
        TimeChart::Series series;
        series.name = Ensemble::name (k);
        series.light = QColor (styles [k].light);
        series.dark = QColor (styles [k].dark);
        series.dashes = styles [k].dashes;
        series.isThick = k == quantity ();
        for (size_t i = 0; i < all.size (); i++) {
            series.values.push_back (isNormalized ? all [i].chiSquare : std::sqrt (all [i].chiSquare));
            series.joined.push_back (isJoined (all, i));
            if (i > 0 && contents.change < 0 && all [i-1].models.size () > all [i].models.size ()
                    && all [i].models.size () >= 2) {
                contents.change = int (i);
                contents.changeText = tr ("from here %1 models").arg (all [i].models.size ());
            }
        }
        contents.series.push_back (series);
    }
    chart->setVisible (! contents.series.empty ());
    chart->setContents (contents);
}
