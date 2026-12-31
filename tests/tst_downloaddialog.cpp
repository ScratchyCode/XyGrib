#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTranslator>
#include <QTreeWidget>
#include <QtTest>

#include "DialogLoadGRIB.h"
#include "DialogUnits.h"
#include "FakeNetwork.h"
#include "Font.h"
#include "GribProvider.h"
#include "GribReader.h"
#include "Settings.h"
#include "Util.h"
#include "tst_downloaddialog.h"

namespace {

QCheckBox * cropBox (const QDialog *dialog)
{
    for (QCheckBox *box : dialog->findChildren<QCheckBox *> ())
        if (box->text ().startsWith ("After the download"))
            return box;
    return nullptr;
}

QComboBox * comboWith (const QDialog *dialog, const QString &item)
{
    for (QComboBox *combo : dialog->findChildren<QComboBox *> ())
        if (combo->findText (item) >= 0)
            return combo;
    return nullptr;
}

QByteArray contents (const QString &fileName)
{
    QFile file (fileName);
    return file.open (QIODevice::ReadOnly) ? file.readAll () : QByteArray ();
}

// Calls work for every window that waits for the user, until it is deleted.
class Visitor : public QTimer
{
    public:
        explicit Visitor (const std::function<void (QDialog *)> &work)
        {
            connect (this, &QTimer::timeout, this, [work] {
                QDialog *dialog = qobject_cast<QDialog *> (QApplication::activeModalWidget ());
                if (dialog)
                    work (dialog);
            });
            start (20);
        }
};

} // namespace

//-------------------------------------------------------------------------------
void TestDownloadDialog::initTestCase ()
{
    Settings::initializeSettingsDir ();
    QVERIFY2 (Settings::getSettingsDir ().startsWith (qEnvironmentVariable ("XDG_CONFIG_HOME"))
                || qEnvironmentVariableIsSet ("CI"),        // a computer without a user
              "the tests must not touch the settings of the user");
    Settings::setUserSetting ("appDataDir", QStringLiteral (XYGRIB_SOURCE_DIR));
    QVERIFY (Settings::findAppDataDir ());
    Font::loadAllFonts ();

    // ICON-EU, one day, only the temperature.
    for (const char *data : {"Wind", "Pressure", "Rain", "Cloud", "Humid", "Isotherm0",
                             "SnowDepth", "SnowCateg", "FrzRainCateg", "CAPEsfc",
                             "CINsfc", "Reflectivity", "GUSTsfc"})
        Util::setSetting (QString ("download") + data, false);
    Util::setSetting ("downloadIndModel", 8);
    Util::setSetting ("downloadIndNbDays", 0);
    Util::setSetting ("downloadIndInterval", 1);
}

//-------------------------------------------------------------------------------
void TestDownloadDialog::answer (QDialog *dialog, bool crop, const QString &target)
{
    if (QMessageBox *box = qobject_cast<QMessageBox *> (dialog)) {
        messages << box->text ();
        box->accept ();
    }
    else if (QFileDialog *save = qobject_cast<QFileDialog *> (dialog)) {
        save->findChild<QLineEdit *> ()->setText (target);
        QMetaObject::invokeMethod (save, "accept");
    }
    else if (qobject_cast<DialogLoadGRIB *> (dialog)) {
        QPushButton *ok = nullptr;
        for (QPushButton *button : dialog->findChildren<QPushButton *> ())
            if (button->text ().startsWith ("Download"))
                ok = button;
        QCheckBox *box = cropBox (dialog);
        QVERIFY (ok && box);
        if (! ok->isEnabled ())
            return;         // the download is going on
        box->setChecked (crop);
        ok->click ();
    }
}

void TestDownloadDialog::cropsAfterTheDownload_data ()
{
    QTest::addColumn<bool> ("crop");
    QTest::addColumn<QRectF> ("area");              // from the south-west corner
    QTest::addColumn<QStringList> ("before");       // files that exist already
    QTest::addColumn<QString> ("opened");
    QTest::addColumn<QString> ("message");
    const QRectF inside (7, 43.5, 1, 0.5);
    QTest::newRow ("box off") << false << inside << QStringList () << "eu.grb" << "";
    QTest::newRow ("box on") << true << inside << QStringList () << "eu_crop.grb" << "";
    QTest::newRow ("name already used") << true << inside
            << QStringList {"eu_crop.grb", "eu_crop_2.grb"} << "eu_crop_3.grb" << "";
    QTest::newRow ("nothing to crop") << true << QRectF (0, 30, 20, 20)
            << QStringList () << "eu.grb" << "nothing to crop";
    QTest::newRow ("no data there") << true << QRectF (20, 30, 5, 5)
            << QStringList () << "eu.grb" << "no data in the selected area";
}

void TestDownloadDialog::cropsAfterTheDownload ()
{
    QFETCH (bool, crop);
    QFETCH (QRectF, area);
    QFETCH (QStringList, before);
    QFETCH (QString, opened);
    QFETCH (QString, message);

    // Messages of iconeu.grb: CLAT, CLON, T_2M, HZEROCL, H_SNOW, T_2M...
    QList<QByteArray> grib;
    QByteArray body = contents (QStringLiteral (XYGRIB_SOURCE_DIR "/tests/data/iconeu.grb"));
    while (! body.isEmpty ()) {
        const qsizetype end = body.indexOf ("7777") + 4;
        grib << body.first (end);
        body.remove (0, end);
    }
    QCOMPARE (grib.size (), 9);
    FakeNetwork network;
    network.files = { {"/p/CLAT/", grib[0]}, {"/p/CLON/", grib[1]},
                      {"PT000H00M", grib[2]}, {"PT003H00M", grib[5]} };
    const QByteArray expected = grib[0] + grib[1] + grib[2] + grib[5];

    QTemporaryDir dir;
    for (const QString &name : before) {
        QFile file (dir.filePath (name));
        QVERIFY (file.open (QIODevice::WriteOnly) && file.write ("mine") == 4);
    }
    messages.clear ();
    const QString target = dir.filePath ("eu.grb");
    Visitor user ([&] (QDialog *dialog) { answer (dialog, crop, target); });
    int missing = -1;
    const QString file = DialogLoadGRIB::getFile (&network, nullptr, area.left (), area.top (),
                                                  area.right (), area.bottom (), &missing);
    user.stop ();

    QCOMPARE (file, dir.filePath (opened));
    // the grid and two hours, of all those asked
    QCOMPARE (missing, int (network.asked.size ()) - 4);
    QVERIFY (missing > 0);
    QCOMPARE (contents (target), expected);         // the whole file, untouched
    for (const QString &name : before)
        QCOMPARE (contents (dir.filePath (name)), QByteArray ("mine"));
    QCOMPARE (messages.size (), message.isEmpty () ? 0 : 1);
    QVERIFY (messages.join ("").contains (message));
    QStringList files = before;
    files << "eu.grb" << opened;
    files.removeDuplicates ();
    files.sort ();
    QCOMPARE (QDir (dir.path ()).entryList (QDir::Files, QDir::Name), files);
    QCOMPARE (Util::getSetting ("downloadCropToArea", false).toBool (), crop);

    GribReader reader;
    reader.openFile (file, 10);
    QVERIFY (reader.isOk ());
    QCOMPARE (reader.getTotalNumberOfGribRecords (), 2);
    double x0, y0, x1, y1;
    QVERIFY (reader.getZoneExtension (&x0, &y0, &x1, &y1));
    QCOMPARE (x1 - x0 < 1.5, opened != "eu.grb");
}

//-------------------------------------------------------------------------------
void TestDownloadDialog::tellsWhatTheServerDidNotHave ()
{
    const auto told = [] (const char *file) {
        GribReader reader;
        reader.openFile (QStringLiteral (XYGRIB_SOURCE_DIR "/tests/data/") + file, 100);
        return DialogLoadGRIB::missingDataText (7, &reader);
    };
    const QString hole = told ("sailing_hole.grb");
    QVERIFY2 (hole.contains ("did not have: 7."), qPrintable (hole));
    QCOMPARE (hole.count (QChar (0x2022)), 1);
    QVERIFY2 (hole.contains ("more than 6 hours apart"), qPrintable (hole));
    // the hour 6 of the wind is missing, but the route can do without
    const QString small = told ("sailing.grb");
    QCOMPARE (small.count (QChar (0x2022)), 1);
    QVERIFY2 (! small.contains ("hours apart"), qPrintable (small));
    // no wind asked
    const QString noWind = told ("icon2i.grb");
    QVERIFY2 (noWind.contains ("did not have: 7."), qPrintable (noWind));
    QCOMPARE (noWind.contains ("The wind"), false);
}

//-------------------------------------------------------------------------------
void TestDownloadDialog::boxIsForServersThatCantCrop_data ()
{
    QTest::addColumn<QString> ("model");
    QTest::addColumn<QString> ("waveModel");
    QTest::addColumn<bool> ("offered");
    for (const char *model : {"ICON", "ICON-EU", "ICON-D2", "ICON-2I", "ECMWF"})
        QTest::newRow (model) << model << "None" << true;
    for (const char *model : {"GFS", "Arpege", "None"})
        QTest::newRow (model) << model << "None" << false;
    QTest::newRow ("waves") << "None" << "EWAM" << true;
    QTest::newRow ("waves of the other kind") << "GFS" << "WW3" << false;
}

void TestDownloadDialog::boxIsForServersThatCantCrop ()
{
    QFETCH (QString, model);
    QFETCH (QString, waveModel);
    QFETCH (bool, offered);
    FakeNetwork network;
    bool enabled = ! offered;
    Visitor user ([&] (QDialog *dialog) {
        for (const auto &choice : { std::make_pair (QString ("ICON-EU"), model),
                                    std::make_pair (QString ("EWAM"), waveModel) }) {
            QComboBox *combo = comboWith (dialog, choice.first);
            combo->setCurrentText (choice.second);
            emit combo->activated (combo->currentIndex ());
        }
        enabled = cropBox (dialog)->isEnabled ();
        dialog->reject ();
    });
    QCOMPARE (DialogLoadGRIB::getFile (&network, nullptr, 6, 36, 19, 47), QString ());
    QCOMPARE (enabled, offered);
    QVERIFY (network.asked.isEmpty ());
}

//-------------------------------------------------------------------------------
// Whatever is selected, nothing has to be resized by hand.
//-------------------------------------------------------------------------------
void TestDownloadDialog::windowKeepsItsSize ()
{
    FakeNetwork network;
    DialogLoadGRIB dialog (&network, nullptr);
    dialog.setZone (6, 36, 19, 47);
    dialog.show ();
    QVERIFY (QTest::qWaitForWindowExposed (&dialog));
    const QSize size = dialog.size ();
    const QSize smallest = dialog.minimumSizeHint ();
    QComboBox *models = comboWith (&dialog, "ICON-EU");
    QComboBox *waves = comboWith (&dialog, "EWAM");
    const QLabel *summary = nullptr;
    for (const QLabel *label : dialog.findChildren<QLabel *> ())
        if (label->textFormat () == Qt::RichText)
            summary = label;
    QVERIFY (summary);
    for (int i = 0; i < models->count (); i++)
        for (int k = 0; k < waves->count (); k++) {
            models->setCurrentIndex (i);
            emit models->activated (i);
            waves->setCurrentIndex (k);
            emit waves->activated (k);
            for (bool check : { false, true }) {
                for (QCheckBox *box : dialog.findChildren<QCheckBox *> ())
                    if (box->isEnabled ())
                        box->setChecked (check);
                QCoreApplication::processEvents ();
                const QString what = models->currentText () + " " + waves->currentText ();
                QVERIFY2 (dialog.size () == size, qPrintable (what));
                QVERIFY2 (dialog.minimumSizeHint () == smallest, qPrintable (what));
                // the whole text can be read, scrolling if it is long
                QVERIFY2 (summary->height () >= summary->heightForWidth (summary->width ()),
                          qPrintable (what));
                QVERIFY (! summary->text ().isEmpty ());
            }
        }
}

//-------------------------------------------------------------------------------
void TestDownloadDialog::choicesAreKeptForTheModelsThatHaveThem ()
{
    FakeNetwork network;
    DialogLoadGRIB dialog (&network, nullptr);
    QComboBox *models = comboWith (&dialog, "ICON-EU");
    QComboBox *intervals = comboWith (&dialog, "6");
    const auto choose = [] (QComboBox *combo, const QString &text) {
        combo->setCurrentText (text);
        emit combo->activated (combo->currentIndex ());
    };
    QCheckBox *level = nullptr;
    for (QCheckBox *box : dialog.findChildren<QCheckBox *> ())
        if (box->text ().startsWith ("600"))
            level = box;
    QVERIFY (models && intervals && level);

    choose (models, "ICON-EU");
    level->setChecked (true);
    choose (intervals, "1");
    choose (models, "ICON-2I");             // no 600 hPa
    QVERIFY (! level->isEnabled () && ! level->isChecked ());
    QCOMPARE (intervals->currentText (), "1");
    choose (models, "GFS");                 // no hourly data
    QVERIFY (level->isEnabled () && level->isChecked ());
    QCOMPARE (intervals->currentText (), "3");
    choose (models, "None");
    QVERIFY (! level->isEnabled () && ! level->isChecked ());
    choose (models, "ICON-EU");
    QVERIFY (level->isEnabled () && level->isChecked ());
    QCOMPARE (intervals->currentText (), "1");
}

//-------------------------------------------------------------------------------
void TestDownloadDialog::takesTheRunChosen ()
{
    // ICON-2I: every run is there. ICON-EU: only the short ones.
    FakeNetwork network;
    const QDateTime now = QDateTime::currentDateTimeUtc ();
    QDateTime other, eu;
    for (const char *model : { "ICON-2I", "ICON-EU" }) {
        const GribProvider *provider = GribProvider::forModel (model);
        const RunSchedule schedule = provider->runSchedule (model);
        const bool italy = QString (model) == "ICON-2I";
        const QList<QDateTime> runs = ModelRuns::startedRuns (
                    italy ? schedule.cycles : schedule.shortCycles, 24, now);
        (italy ? other : eu) = italy ? runs.at (1) : runs.first ();
        for (const QDateTime &run : runs)
            network.dates [QUrl (provider->fileOfRun (model, run,
                            provider->lastForecastHour (model, run))).toString ()] = now;
    }
    ModelRuns::clear ();

    int step = 0;
    QStringList texts;
    QString cycle, model;
    Visitor user ([&] (QDialog *dialog) {
        QTreeWidget *tree = dialog->findChild<QTreeWidget *> ();
        if (qobject_cast<DialogLoadGRIB *> (dialog)) {
            if (step++ == 0) {
                for (QPushButton *button : dialog->findChildren<QPushButton *> ())
                    if (button->text () == "Availability")      // after this visit
                        QMetaObject::invokeMethod (button, "click", Qt::QueuedConnection);
                return;
            }
            model = comboWith (dialog, "ICON-EU")->currentText ();
            cycle = comboWith (dialog, "Last")->currentData ().toString ();
            dialog->reject ();
        }
        else if (tree && ! dialog->findChild<RunChecker *> ()->isRunning ()) {
            QPushButton *use = nullptr;
            for (QPushButton *button : dialog->findChildren<QPushButton *> ())
                if (button->text () == "Use this run")
                    use = button;
            for (int i = 0; i < tree->topLevelItemCount (); i++) {
                QTreeWidgetItem *row = tree->topLevelItem (i);
                texts << row->text (0) + ": " + row->text (1);
                if (row->text (0) == "GFS") {       // nothing to choose
                    tree->setCurrentItem (row);
                    QVERIFY (! use->isEnabled ());
                }
                if (row->text (0) == "ICON-EU") {
                    QCOMPARE (row->text (1), "no complete run");
                    QVERIFY (row->childCount () > 0);
                    QVERIFY (row->child (0)->text (2).contains ("51"));
                }
                if (row->text (0) == "ICON-2I") {
                    QCOMPARE (row->childCount (), 1);
                    tree->setCurrentItem (row->child (0));
                }
            }
            QVERIFY (use->isEnabled ());
            use->click ();
        }
    });
    DialogLoadGRIB::getFile (&network, nullptr, 6, 36, 19, 47);
    user.stop ();
    QCOMPARE (texts.size (), 12);
    QCOMPARE (model, "ICON-2I");
    QCOMPARE (cycle, other.toString ("HH"));
    QVERIFY (texts.join ("|").contains ("Arpege: needs an API key"));
    ModelRuns::clear ();
}

//-------------------------------------------------------------------------------
// The settings of the older versions have the positions in the lists.
//-------------------------------------------------------------------------------
void TestDownloadDialog::startsWithTheChoicesOfTheLastTime ()
{
    FakeNetwork network;
    for (const char *setting : { "downloadModel", "downloadWaveModel" })
        Util::setSetting (setting, "");
    Util::setSetting ("downloadDays", 0);
    Util::setSetting ("downloadInterval", 0);
    const auto choices = [&network] {
        DialogLoadGRIB dialog (&network, nullptr);
        QStringList list;
        for (const char *item : { "ICON-EU", "EWAM", "5", "12" }) {
            const QComboBox *combo = comboWith (&dialog, item);
            list << (combo ? combo->currentText () : QString ("-"));
        }
        return list.join (" ");
    };
    Util::setSetting ("downloadIndModel", 8);
    Util::setSetting ("downloadIndWaveModel", 2);
    Util::setSetting ("downloadIndNbDays", 1);
    Util::setSetting ("downloadIndInterval", 2);
    QCOMPARE (choices (), "ICON-EU EWAM 2 6");
    Util::setSetting ("downloadIndModel", 12);
    QVERIFY (choices ().startsWith ("ICON-2I EWAM"));
    // a model that is gone
    Util::setSetting ("downloadIndModel", 6);
    QVERIFY (choices ().startsWith ("None EWAM"));
    // the names of this version
    Util::setSetting ("downloadModel", "ICON-D2");
    Util::setSetting ("downloadWaveModel", "None");
    Util::setSetting ("downloadDays", 1);
    Util::setSetting ("downloadInterval", 3);
    QCOMPARE (choices (), "ICON-D2 None - 3");
}

//-------------------------------------------------------------------------------
// The wind for a route: the usual choices are not touched.
//-------------------------------------------------------------------------------
void TestDownloadDialog::routeHasItsOwnChoices ()
{
    FakeNetwork network;
    Util::setSetting ("downloadModel", "ICON-D2");
    Util::setSetting ("downloadWaveModel", "EWAM");
    Util::setSetting ("downloadTemp", true);
    Util::setSetting ("downloadWind", false);
    Util::setSetting ("downloadSeaCurrents", false);
    const auto checked = [] (const QDialog *dialog) {
        QStringList list;
        for (const QCheckBox *box : dialog->findChildren<QCheckBox *> ())
            if (box->isChecked () && box != cropBox (dialog))
                list << box->text ().section (" (", 0, 0);
        list.sort ();
        return list.join (", ");
    };
    QString data, models;
    Visitor user ([&] (QDialog *dialog) {
        data = checked (dialog);
        models = comboWith (dialog, "ICON-EU")->currentText () + " "
                    + comboWith (dialog, "EWAM")->currentText ();
        dialog->reject ();
    });
    QCOMPARE (DialogLoadGRIB::getFileForRoute (&network, nullptr, 2, 38, 12, 45,
                                               "ICON-EU", 3), QString ());
    user.stop ();
    QCOMPARE (data, "Mean sea level pressure, Sea currents, Significant height, Wind");
    QCOMPARE (models, "ICON-EU EWAM");

    // For a slow connection: only the wind and the pressure, from the server that cuts
    QString mesh, hours;
    Visitor slowUser ([&] (QDialog *dialog) {
        data = checked (dialog);
        models = comboWith (dialog, "ICON-EU")->currentText () + " "
                    + comboWith (dialog, "EWAM")->currentText ();
        mesh = comboWith (dialog, "0.5")->currentText ();
        hours = comboWith (dialog, "3")->currentText ();
        dialog->reject ();
    });
    QCOMPARE (DialogLoadGRIB::getFileForRoute (&network, nullptr, -30, 35, -5, 50,
                                               "ECMWF", 6, true), QString ());
    slowUser.stop ();
    QCOMPARE (data, "Mean sea level pressure, Wind");
    QCOMPARE (models, "GFS None");
    QCOMPARE (mesh, "0.5");
    QCOMPARE (hours, "3");

    const DialogLoadGRIB dialog (&network, nullptr);
    QCOMPARE (comboWith (&dialog, "ICON-EU")->currentText (), "ICON-D2");
    QCOMPARE (comboWith (&dialog, "EWAM")->currentText (), "EWAM");
    data = checked (&dialog);
    QVERIFY2 (data.contains ("Temperature") && ! data.contains ("Wind")
              && ! data.contains ("Sea currents"), qPrintable (data));
}

//-------------------------------------------------------------------------------
//-------------------------------------------------------------------------------
// The defaults are those of a sailor, in every language, and their names are shown.
static void forgetTheUnits ()
{
    for (const char *setting : { "unitsWindSpeed", "unitsCurrentSpeed", "unitsTemp", "unitsDistance",
                                 "unitsPosition", "longitudeDirection", "latitudeDirection", "timeZone",
                                 "geopotAltitudeUnit", "isotherm0Unit" })
        Util::setSetting (setting, "", false);
}
void TestDownloadDialog::unitsOfANewInstall_data ()
{
    QTest::addColumn<QString> ("language");
    for (const char *language : {"en", "it", "de", "es", "fr"})
        QTest::newRow (language) << language;
}
void TestDownloadDialog::unitsOfANewInstall ()
{
    QFETCH (QString, language);
    QTranslator translator;
    if (language != "en") {
        QVERIFY (translator.load (XYGRIB_SOURCE_DIR "/data/tr/xyGrib_" + language + ".qm"));
        QCoreApplication::installTranslator (&translator);
    }
    forgetTheUnits ();
    const DialogUnits window;                           // it must not change them
    const float knot = 1.852f / 3.6f;
    const QString knots = Util::tr ("kts");
    QVERIFY (! knots.isEmpty ());
    QCOMPARE (Util::getDataUnit (GRB_WIND_SPEED), knots);
    QCOMPARE (Util::getDataUnit (GRB_CUR_SPEED), knots);
    QCOMPARE (Util::formatSpeed_Wind (10*knot).simplified (), "10.0 " + knots);
    QCOMPARE (Util::formatSpeed_Current (2*knot).simplified (), "2.0 " + knots);
    QCOMPARE (Util::formatTemperature (293.15f), "20.0" + Util::tr ("°C"));
    QCOMPARE (Util::formatDistance (120).simplified (), QString ("120 NM"));
    QCOMPARE (Util::formatPosition (12.25f, 41.5f).simplified (), QString ("41°30.00'N 012°15.00'E"));
    QCOMPARE (Util::formatLatitude (-41.99999f).simplified (), QString ("42°00.00'S"));
    const QString decameters = Util::tr ("dam");
    QCOMPARE (Util::getDataUnit (DataCode (GRB_GEOPOT_HGT, LV_ISOBARIC, 500)), decameters);
    QCOMPARE (Util::formatGeopotAltitude (5520, true), "552 " + decameters);
    QCOMPARE (Util::formatIsotherm0HGT (2500, true), "2500 " + Util::tr ("m"));
    QCOMPARE (Util::formatDateTimeShort (0).right (3), QString ("UTC"));
}
// What is chosen in the window is what is used. Ok without a change changes nothing.
void TestDownloadDialog::unitsInTheWindow ()
{
    QTranslator translator;                             // "dd°mm,mm'" is "gg°mm,mm'"
    QVERIFY (translator.load (XYGRIB_SOURCE_DIR "/data/tr/xyGrib_es.qm"));
    QCoreApplication::installTranslator (&translator);
    forgetTheUnits ();
    const QString position = Util::formatPosition (12.25f, 41.5f), wind = Util::formatSpeed_Wind (10);
    DialogUnits (nullptr).slotBtOK ();
    QCOMPARE (Util::getSetting ("unitsWindSpeed", "").toString (), QString ("kts"));
    QCOMPARE (Util::getSetting ("unitsPosition", "").toString (), QString ("dd°mm,mm'"));
    QCOMPARE (Util::getSetting ("geopotAltitudeUnit", "").toString (), QString ("gpdm"));
    QCOMPARE (Util::formatPosition (12.25f, 41.5f), position);
    QCOMPARE (Util::formatSpeed_Wind (10), wind);

    Util::setSetting ("unitsWindSpeed", "km/h", false);
    Util::setSetting ("unitsPosition", "dd°mm'ss\"", false);
    DialogUnits (nullptr).slotBtOK ();                  // who has chosen keeps the choice
    QCOMPARE (Util::formatSpeed_Wind (10).simplified (), QString ("36.0 km/h"));
    QCOMPARE (Util::formatPosition (12.25f, 41.5f).simplified (), QString ("41°30'00\"N 012°15'00\"E"));
    forgetTheUnits ();
}

int main (int argc, char **argv)
{
    // An empty home for the settings, before anything reads them.
    QTemporaryDir home;
    for (const char *dir : {"XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME"})
        qputenv (dir, home.path ().toUtf8 ());
    QCoreApplication::setAttribute (Qt::AA_DontUseNativeDialogs);
    QApplication app (argc, argv);
    TestDownloadDialog test;
    return QTest::qExec (&test, argc, argv);
}
