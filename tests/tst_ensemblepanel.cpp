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

#include "tst_ensemblepanel.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QMainWindow>
#include <QMouseEvent>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QTemporaryDir>
#include <algorithm>

#include "AngleSpinBox.h"
#include "DispersionPanel.h"
#include "EnsembleDownloadBox.h"
#include "EnsembleLayer.h"
#include "EnsemblePanel.h"
#include "EnsembleServers.h"
#include "Font.h"
#include "Projection.h"
#include "Settings.h"
#include "Stylesheet.h"
#include "TimeChart.h"
#include "Util.h"

using namespace Ensemble;
using namespace EnsembleServers;

namespace {

const int SLOW = 30000;                 // ms, for a computer with other things to do

// A panel with its servers, all in memory
struct Window
{
    FakeNetwork      network;
    EnsembleDownload download { &network, nullptr };
    std::unique_ptr<EnsemblePanel> panel;

    explicit Window (int days, const QString &silent = QString ())
    {
        fill (network, days, { PRESSURE, TEMPERATURE_850, GEOPOTENTIAL_500, PRECIPITATION });
        allHaveTheRun ({ "ECMWF", "GFS", "ICON-EU" });
        if (! silent.isEmpty ())
            network.silent << silent;
        download.setHurried (true);
        Util::setSetting ("ensemble_days", days);
        panel = std::make_unique<EnsemblePanel> (&download, nullptr);
        panel->resize (460, 900);
        panel->show ();
    }
    QPushButton *button () const
    {
        return panel->findChild<EnsembleDownloadBox *> ()->findChild<QPushButton *> ();
    }
    std::vector<TimeChart *> charts () const        // those shown
    {
        std::vector<TimeChart *> list;
        for (TimeChart *chart : panel->findChildren<TimeChart *> ())
            if (chart->isVisibleTo (panel.get ()))
                list.push_back (chart);
        return list;
    }
    // All the charts, with these lines, the mean up to the end: on a slow computer some are
    // drawn before the download ends
    bool hasAllTheLines (size_t lines = 4) const
    {
        const std::vector<TimeChart *> list = charts ();
        return list.size () == size_t (QUANTITIES)
            && std::all_of (list.begin (), list.end (), [lines] (const TimeChart *chart) {
                   const auto &series = chart->contents ().series;
                   return series.size () == lines && ! std::isnan (series.back ().values.back ());
               });
    }
    bool generate ()
    {
        QSignalSpy finished (&download, &EnsembleDownload::finished);
        button ()->click ();
        return ! finished.isEmpty () || finished.wait (20000);
    }
    bool hasText (const QString &text) const
    {
        for (const QLabel *label : panel->findChildren<QLabel *> ())
            if (label->isVisibleTo (panel.get ()) && label->text ().contains (text))
                return true;
        return false;
    }
};

} // namespace

//---------------------------------------------------------------------------
void TestEnsemblePanel::initTestCase ()
{
    Settings::initializeSettingsDir ();
    QVERIFY2 (Settings::getSettingsDir ().startsWith (qEnvironmentVariable ("XDG_CONFIG_HOME"))
                || qEnvironmentVariableIsSet ("CI"),        // a computer without a user
              "the tests must not touch the settings of the user");
    Settings::setUserSetting ("appDataDir", QStringLiteral (XYGRIB_SOURCE_DIR));
    QVERIFY (Settings::findAppDataDir ());
    Font::loadAllFonts ();
}
void TestEnsemblePanel::init ()
{
    ModelRuns::clear ();
    Util::setSettings ({ { "ensemble_hasPoint", true }, { "ensemble_lon", LON },
                         { "ensemble_lat", LAT }, { "ensemble_precipitation", 0 },
                         { "ensemble_P", true } });
}

//---------------------------------------------------------------------------
void TestEnsemblePanel::generateDrawsTheCharts ()
{
    Window w (6);
    QVERIFY (w.charts ().empty ());
    QVERIFY (w.hasText ("30/12/2026 00 UTC") && w.button ()->isEnabled ());
    QVERIFY (w.generate ());
    QTRY_VERIFY_WITH_TIMEOUT (w.hasAllTheLines (), SLOW);
    QVERIFY (w.hasText ("Nothing to download") && ! w.button ()->isEnabled ());
    QVERIFY (w.hasText ("can still be wrong together"));

    const TimeChart::Contents &pressure = w.charts () [0]->contents ();
    QCOMPARE (pressure.times.size (), size_t (49));
    QCOMPARE (pressure.series.size (), size_t (4));             // and the mean
    QCOMPARE (pressure.series [1].name, QString ("GFS"));
    QVERIFY (near (pressure.series [1].values [2],
                   weather (M_GFS, PRESSURE, 6, 6, LON, LAT) / 100, 0.02));
    QCOMPARE (pressure.start, RUN.toSecsSinceEpoch ());
    QCOMPARE (pressure.times [2], RUN.toSecsSinceEpoch () + 6*3600);
    // ICON-EU ends at 120 h
    QCOMPARE (pressure.change, 41);
    QVERIFY (pressure.changeText.contains ("2"));
    QVERIFY (! pressure.series [3].joined [41] && pressure.series [3].joined [42]);
    // the lines are not told by the colour only
    QVERIFY (pressure.series [0].dashes != pressure.series [1].dashes
             && pressure.series [1].dashes != pressure.series [2].dashes);

    // Millimetres since the start, or of each interval
    const auto rain = [&w] { return w.charts () [3]->contents ().series [0].values; };
    const double amount = weather (M_ECMWF, PRECIPITATION, 0, 6, LON, LAT);
    QVERIFY (near (rain () [2], amount, 0.02));
    w.panel->findChild<QComboBox *> ()->setCurrentIndex (1);
    QTRY_VERIFY (near (rain () [2], amount / 2, 0.02));

    // What is not wanted any more is not drawn
    w.panel->findChildren<QCheckBox *> () [0]->setChecked (false);
    QTRY_COMPARE (w.charts ().size (), size_t (QUANTITIES - 1));
}

void TestEnsemblePanel::anotherPointNeedsNoDownload ()
{
    Window w (1);
    QVERIFY (w.generate ());
    QTRY_VERIFY_WITH_TIMEOUT (w.hasAllTheLines (), SLOW);
    QSignalSpy marked (w.panel.get (), &EnsemblePanel::pointChanged);
    w.panel->findChildren<QPushButton *> () [0]->click ();      // choose on the map
    w.panel->pointPicked (14.5, 44.5);
    QVERIFY (! marked.isEmpty () && w.panel->markedPoint ());
    QVERIFY (near (w.panel->markedPoint ()->lon, 14.5, 1e-6));
    QTRY_VERIFY (near (w.charts () [0]->contents ().series [2].values [1],
                       weather (M_ICON, PRESSURE, 3, 3, 14.5, 44.5) / 100, 0.02));
    QVERIFY (w.hasText ("Nothing to download"));
    // a click when it is not waiting for one is not for this panel
    w.panel->pointPicked (0, 50);
    QVERIFY (near (w.panel->markedPoint ()->lon, 14.5, 1e-6));
    // closed: nothing on the map
    w.panel->hide ();
    QVERIFY (! w.panel->markedPoint ());
}

void TestEnsemblePanel::aModelThatIsMissingIsTold ()
{
    Window w (1, "nomads");
    QVERIFY (w.generate ());
    QTRY_VERIFY_WITH_TIMEOUT (w.hasAllTheLines (3), SLOW);
    QCOMPARE (w.charts () [0]->contents ().series.size (), size_t (3));
    QVERIFY (w.hasText ("GFS is missing"));
    QVERIFY (w.button ()->isEnabled ());                        // it can be asked for again
    // the colour is that of the model, not of its place
    TimeChart::Series icon;
    TimeChart::setStyleOfModel (icon, M_ICON);
    QCOMPARE (w.charts () [0]->contents ().series [1].light, icon.light);
}

void TestEnsemblePanel::theCursorIsTheSameInAllTheCharts ()
{
    Window w (1);
    QVERIFY (w.generate ());
    QTRY_VERIFY_WITH_TIMEOUT (w.hasAllTheLines (), SLOW);
    TimeChart *chart = w.charts () [0];
    QTRY_VERIFY (chart->width () > 200 && chart->height () > 100);      // it has its place
    const QPointF right (chart->width () - 10, chart->height () / 2);
    QMouseEvent move (QEvent::MouseMove, right, chart->mapToGlobal (right), Qt::NoButton,
                      Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent (chart, &move);
    QCOMPARE (chart->cursor (), int (chart->contents ().times.size ()) - 1);
    for (const TimeChart *other : w.charts ())
        QCOMPARE (other->cursor (), chart->cursor ());
    QTest::keyClick (chart, Qt::Key_Left);
    for (const TimeChart *other : w.charts ())
        QCOMPARE (other->cursor (), int (chart->contents ().times.size ()) - 2);

    // From the map of the dispersion, that can be later: the period reaches that time (30 h)
    w.panel->showTime (10);
    QCOMPARE (Util::getSetting ("ensemble_days", 0).toInt (), 2);
    QTRY_COMPARE (chart->cursor (), 10);
    w.panel->showTime (3);
    QCOMPARE (Util::getSetting ("ensemble_days", 0).toInt (), 2);
}

//===========================================================================
// Dispersion matrix
//===========================================================================
namespace {

struct DispersionWindow
{
    FakeNetwork      network;
    EnsembleDownload download { &network, nullptr };
    Dispersion::Climate climate;
    std::unique_ptr<DispersionPanel> panel;

    DispersionWindow (int days, const QString &dataDirectory) : climate (dataDirectory)
    {
        fill (network, days, { PRESSURE, TEMPERATURE_850, GEOPOTENTIAL_500 });
        allHaveTheRun ({ "ECMWF", "GFS", "ICON-EU" });
        download.setHurried (true);
        Util::setSetting ("dispersion_days", days);
        panel = std::make_unique<DispersionPanel> (&download, climate, nullptr);
        panel->resize (460, 1000);
        panel->show ();
    }
    bool generate ()
    {
        QSignalSpy finished (&download, &EnsembleDownload::finished);
        panel->findChild<EnsembleDownloadBox *> ()->findChild<QPushButton *> ()->click ();
        return ! finished.isEmpty () || finished.wait (20000);
    }
    const TimeChart::Contents &curves () const
    {
        return panel->findChild<TimeChart *> ()->contents ();
    }
    QSlider *slider () const                        {return panel->findChild<QSlider *> ();}
    QComboBox *combo (int k) const                  {return panel->findChildren<QComboBox *> () [k];}
    bool hasText (const QString &text) const
    {
        for (const QLabel *label : panel->findChildren<QLabel *> ())
            if (label->isVisibleTo (panel.get ()) && label->text ().contains (text))
                return true;
        return false;
    }
};
const QString OF_THE_PROGRAM = XYGRIB_SOURCE_DIR "/data/ensemble";

} // namespace

void TestEnsemblePanel::dispersionOnTheMap ()
{
    DispersionWindow w (6, OF_THE_PROGRAM);
    QVERIFY (! w.panel->map ());
    QSignalSpy changed (w.panel.get (), &DispersionPanel::mapChanged);
    QVERIFY (w.generate ());
    QTRY_VERIFY_WITH_TIMEOUT (w.curves ().series.size () == 3
                              && ! std::isnan (w.curves ().series [2].values.back ()), SLOW);
    QTRY_VERIFY (w.panel->map () && ! changed.isEmpty ());
    QCOMPARE (w.panel->time (), 8);

    // The models are one hPa apart: 1 / sigma, about 0.1 there in winter
    const Dispersion::Grid all = Dispersion::gridIn ({ -180, -90, 180, 90 });
    const double ratio = w.panel->map ()->value (all.indexOf (10, 40));
    QVERIFY2 (ratio > 0.05 && ratio < 0.25, qPrintable (QString::number (ratio)));
    QCOMPARE (w.panel->map ()->last (), 1.0);
    QVERIFY (w.hasText ("chi²") && w.hasText ("ECMWF – GFS") && w.hasText ("wrong together"));

    // The curves are not joined where ICON-EU ends
    const TimeChart::Contents &curves = w.curves ();
    QCOMPARE (curves.change, 41);
    QVERIFY (! curves.series [0].joined [41] && curves.series [0].joined [42]);

    // Another time, another map
    const auto before = w.panel->map ();
    w.slider ()->setValue (45);
    QTRY_VERIFY (w.panel->map () != before);
    QCOMPARE (w.panel->findChild<TimeChart *> ()->cursor (), 45);
    QCOMPARE (w.combo (1)->count (), 3);                            // two models are left
    w.slider ()->setValue (10);
    QCOMPARE (w.combo (1)->count (), 4);

    // One model minus the mean, in hPa
    w.combo (1)->setCurrentIndex (3);
    QTRY_VERIFY (w.panel->map ()->isDifference ());
    QVERIFY (near (w.panel->map ()->value (all.indexOf (10, 40)), 1, 0.03));
    QCOMPARE (w.panel->map ()->last (), 10.0);

    // Closed, or switched off: the map goes back to the file
    w.panel->hide ();
    QVERIFY (! w.panel->map ());
    w.panel->show ();
    QTRY_VERIFY (w.panel->map ());
    QCheckBox *show = w.panel->findChildren<QCheckBox *> ().last ();
    w.panel->showFile ();
    QVERIFY (! w.panel->map () && ! show->isChecked ());
    show->setChecked (true);
    QVERIFY (w.panel->map ());
}

void TestEnsemblePanel::dispersionOfAnArea ()
{
    DispersionWindow w (1, OF_THE_PROGRAM);
    QVERIFY (w.generate ());
    QTRY_VERIFY (w.panel->map ());
    QVERIFY (w.panel->map ()->contains (30, 60));
    // (a map that has gone around the Earth)
    w.panel->setArea ({ 365, 38, 375, 44 });
    QTRY_VERIFY (w.panel->map () && ! w.panel->map ()->contains (30, 60));
    QVERIFY (w.panel->map ()->contains (10, 40));
    QVERIFY (w.hasText ("Nothing to download"));
    // out of Europe there are not three models
    w.panel->setArea ({ -80, 10, -60, 20 });
    QVERIFY (w.hasText ("outside Europe"));
    QTRY_VERIFY (! w.panel->map ());
    w.panel->setArea ({ -180, -90, 180, 90 });
}

void TestEnsemblePanel::dispersionWithoutTheVariability ()
{
    QTemporaryDir empty;
    DispersionWindow w (1, empty.path ());
    QVERIFY (w.generate ());
    QTRY_VERIFY (w.panel->map ());
    QVERIFY (! w.hasText ("chi²") && w.hasText ("natural variability is missing"));
    QCOMPARE (w.curves ().unit, QString ("hPa"));
    QCOMPARE (w.curves ().series.size (), size_t (1));          // they have different units
    // The models are at -1, 0 and 1 hPa from their mean
    QTRY_VERIFY (near (w.curves ().series [0].values [4], 1, 0.03));
    const Dispersion::Grid all = Dispersion::gridIn ({ -180, -90, 180, 90 });
    QVERIFY (near (w.panel->map ()->value (all.indexOf (10, 40)), 1, 0.03));
    QCOMPARE (w.panel->map ()->last (), 10.0);
}

void TestEnsemblePanel::colorsOfTheMap ()
{
    // Two models that agree in the west and not in the east; one has no data in a corner
    const Dispersion::Grid grid = Dispersion::gridIn ({ 0, 40, 20, 50 });
    std::vector<float> one (size_t (grid.size ()), 1010), two = one;
    for (int j = 0; j < grid.rows; j++)
        for (int i = 0; i < grid.columns; i++) {
            float &value = two [size_t (j * grid.columns + i)];
            if (grid.lon (i) >= 10)
                value = 1050;
            if (grid.lon (i) < 4 && grid.lat (j) < 44)
                value = std::numeric_limits<float>::quiet_NaN ();
        }
    const Dispersion::Comparison c = Dispersion::compare ({ 0, 1 }, { one, two }, grid, {}, {});
    const DispersionMap spread (PRESSURE, grid, c, DispersionMap::ALL_MODELS, "title", "subtitle");
    const DispersionMap less (PRESSURE, grid, c, 0, "title", "subtitle");
    const DispersionMap more (PRESSURE, grid, c, 1, "title", "subtitle");

    Projection_ZYGRIB proj (600, 400, 10, 45, 2);
    proj.setVisibleArea (-2, 38, 22, 52);
    const auto drawn = [&proj] (const DispersionMap &map, double lon, double lat) {
        QImage image (600, 400, QImage::Format_RGB32);
        image.fill (Qt::green);
        QPainter painter (&image);
        map.draw (painter, &proj);
        int x = 0, y = 0;
        proj.map2screen (lon, lat, &x, &y);
        return image.pixelColor (x, y);
    };
    const auto isBlue = [] (const QColor &c) { return c.blue () > c.red () + 60; };
    QVERIFY (drawn (spread, 5, 48).lightness () > 180);             // equal: light
    QVERIFY (drawn (spread, 15, 48).lightness () < 110 && isBlue (drawn (spread, 15, 48)));
    const QColor grey = drawn (spread, 2, 42);
    QVERIFY (std::abs (grey.red () - grey.blue ()) < 20 && grey.lightness () < 180);
    QCOMPARE (drawn (spread, 21, 51), QColor (Qt::green));          // outside: the map below
    const QColor red = drawn (more, 15, 48);
    QVERIFY (red.red () > red.blue () + 60);                        // more than the mean
    QVERIFY (isBlue (drawn (less, 15, 48)));

    QVERIFY (spread.textAt (15, 48).contains ("GFS"));
    QVERIFY (spread.textAt (2, 42).contains ("Not compared"));
    QVERIFY (spread.textAt (25, 48).isEmpty ());
}

void TestEnsemblePanel::theLegendFitsTheMap ()
{
    const Dispersion::Grid grid = Dispersion::gridIn ({ 0, 40, 20, 50 });
    const std::vector<float> one (size_t (grid.size ()), 1010), two (size_t (grid.size ()), 1020);
    const Dispersion::Comparison c = Dispersion::compare ({ 0, 1 }, { one, two }, grid, {}, {});
    const DispersionMap map (PRESSURE, grid, c, 0, "A title that is much longer than the map is wide",
                             "subtitle");
    const auto widthIn = [&map] (int mapWidth) {
        QImage image (900, 900, QImage::Format_RGB32);
        image.fill (Qt::green);
        QPainter painter (&image);
        map.drawLegend (painter, mapWidth);
        for (int x = image.width () - 1; x >= 0; x--)
            for (int y = 0; y < image.height (); y++)
                if (image.pixelColor (x, y) != QColor (Qt::green))
                    return x + 1;
        return 0;
    };
    const int normal = widthIn (900);
    QVERIFY (normal > 250);
    QVERIFY (widthIn (240) <= 240);
    Font::setTextSize (150);
    const int large = widthIn (900);
    const int narrow = widthIn (320);
    Font::setTextSize (100);
    QVERIFY2 (large > normal * 5/4, qPrintable (QString ("%1 %2").arg (normal).arg (large)));
    QVERIFY (narrow <= 320);
}

// The size of the text changed while the panel is closed, as MainWindow::updateFonts () does
void TestEnsemblePanel::aLargerTextIsNotCut ()
{
    FakeNetwork network;
    EnsembleDownload download (&network, nullptr);
    QMainWindow window;
    applySkin (qApp, &window);
    auto *panel = new EnsemblePanel (&download, &window);
    auto *map = new QWidget;
    map->setSizePolicy (QSizePolicy::Expanding, QSizePolicy::Expanding);
    window.setCentralWidget (map);
    window.addDockWidget (Qt::RightDockWidgetArea, panel);
    window.resize (1500, 900);
    window.show ();
    QTest::qWait (50);
    const int before = panel->width ();
    panel->hide ();
    const QFont font = qApp->font ();
    QFont larger = font;
    larger.setPointSizeF (font.pointSizeF () * 1.5);
    qApp->setFont (larger);
    window.setStyleSheet ("");
    applySkin (qApp, &window);
    QTest::qWait (50);
    panel->show ();
    QTest::qWait (100);
    const int after = panel->width ();
    qApp->setFont (font);
    QVERIFY2 (after > before * 5/4, qPrintable (QString ("%1 %2").arg (before).arg (after)));
}

// The window deletes the network first
void TestEnsemblePanel::closingWhileTheServersAnswer ()
{
    auto network = std::make_unique<FakeNetwork> ();
    fill (*network, 5, { PRESSURE });
    EnsembleDownload download (network.get (), nullptr);
    QSignalSpy finished (&download, &EnsembleDownload::finished);
    download.lookForRun ();
    QVERIFY (download.isLookingForRun ());
    download.stopAll ();
    QVERIFY (! download.isLookingForRun ());
    network.reset ();
    QCoreApplication::processEvents ();
    QCOMPARE (finished.count (), 0);
}

//---------------------------------------------------------------------------
int main (int argc, char **argv)
{
    QTemporaryDir home;
    for (const char *dir : {"XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME"})
        qputenv (dir, home.path ().toUtf8 ());
    qputenv ("TZ", "UTC");
    QApplication app (argc, argv);
    TestEnsemblePanel test;
    return QTest::qExec (&test, argc, argv);
}
