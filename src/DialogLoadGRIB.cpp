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

#include <cmath>
#include <cassert>
#include <climits>

#include <filesystem>

#include <QFileInfo>
#include <QLocale>
#include <QMessageBox>
#include <QProgressDialog>
#include <QSaveFile>
#include <QScreen>
#include <QScrollArea>
#include <QTabWidget>

#include "DialogApiKeys.h"
#include "DialogAvailability.h"
#include "DialogLoadGRIB.h"
#include "DialogProxy.h"
#include "GribCropper.h"
#include "RouteWeather.h"
#include "Util.h"

DialogLoadGRIB *globalDial;

//-------------------------------------------------------------------------------
// What the window offers for each model. The data are the codes of the boxes
// (see createDataBoxes), and the runs are asked to the provider.
//-------------------------------------------------------------------------------
struct ModelChoices
{
    const char *model;
    const char *resolutions;
    int         days;
    const char *intervals;      // hours
    const char *data;
};
static const ModelChoices modelChoices [] = {
    { "GFS",          "0.25 0.5 1.0", 10, "3 6 12",
        "W G P T I c i r C H R s S Z 925 850 700 600 500 400 300 200 skewt" },
    { "ICON",         "0.125",        10, "3 6 12",
        "W G P T I c C H R S 850 700 500 300 skewt" },
    { "Arpege",       "0.25",          4, "3 6 12",
        "W G P T c C H R 925 850 700 600 500 400 300 200 skewt" },
    { "ECMWF",        "0.25",         10, "3 6 12 24",
        "W G P T c C H R S 925 850 700 600 500 400 300 200 skewt" },
    { "ICON-EU",      "0.06",          5, "1 3 6 12",
        "W G P T I c i C H R S 1000 925 850 700 600 500 400 300 250 200 skewt" },
    { "Arpege-EU",    "0.1",           3, "1 3 6 12", "W G P T C H R" },
    { "Arome 0.025°", "0.025",         2, "1 3 6 12", "W G P T C H R" },
    // no 925 hPa level: 850 jumps to 950
    { "ICON-D2",      "0.02",          2, "1 3 6 12",
        "W G P T c C H R S 850 700 600 500 400 300 200 skewt" },
    { "ICON-2I",      "0.025",         3, "1 3 6",
        "W G P T I c i C H R S 1000 925 850 700 500 250 skewt" },
    { "WW3",          "0.25",          8, "3 6 12", "sea swell windwaves" },
    { "EWAM",         "0.05",          4, "3 6 12", "sea swell windwaves" },
    { "CWAM",         "0.01",          3, "3 6 12", "sea swell windwaves" },
};

static const ModelChoices * choicesFor (const QString &model)
{
    for (const ModelChoices &choices : modelChoices)
        if (model == QString::fromUtf8 (choices.model))
            return &choices;
    return nullptr;
}

// Lines of the summary: enough for the usual requests, and the least there are
// on a small screen.
static const int SUMMARY_LINES = 8;
static const int SUMMARY_MIN_LINES = 5;

static QStringList wordsOf (const char *text)
{
    return QString::fromUtf8 (text).split (' ', Qt::SkipEmptyParts);
}

//-------------------------------------------------------------------------------
QString DialogLoadGRIB::getFile (QNetworkAccessManager *netManager, QWidget *parent,
                        double x0, double y0, double x1, double y1, int *missing)
{
    if (!globalDial)
    {
        globalDial = new DialogLoadGRIB(netManager,parent);
    }
    globalDial->networkManager = netManager;
    globalDial->setZone (x0, y0, x1, y1);
    const QString file = globalDial->run (parent);
    if (missing)
        *missing = globalDial->missingData;
    return file;
}
//-------------------------------------------------------------------------------
QString DialogLoadGRIB::getFileForRoute (QNetworkAccessManager *netManager, QWidget *parent,
                        double x0, double y0, double x1, double y1,
                        const QString &model, int days, bool isLight, int *missing)
{
    // Another window: the choices of the usual one stay as they are.
    DialogLoadGRIB dial (netManager, parent);
    dial.remembersChoices = false;
    // The waves are for the limits of the route. EWAM has more detail, but only from
    // 10.5 W to 42 E and from 30 N to 66 N.
    const bool inEurope = x0 > -10.5 && x1 < 42 && y0 > 30 && y1 < 66;
    if (isLight)
        dial.prepareLight (days);
    else
        dial.prepareForRoute (model, inEurope ? "EWAM" : "WW3", days);
    dial.setZone (x0, y0, x1, y1);
    const QString file = dial.run (parent);
    if (missing)
        *missing = dial.missingData;
    return file;
}
//-------------------------------------------------------------------------------
// The wind is what matters most: a hole in it is told hour by hour.
//-------------------------------------------------------------------------------
QString DialogLoadGRIB::missingDataText (int missing, GriddedReader *reader)
{
    QString text = tr("Fields or hours asked that the server did not have: %1.").arg (missing);
    time_t first = 0, last = 0;
    if (RouteWeather::windPeriod (reader, &first, &last)) {
        const std::vector<RouteWeather::Gap> gaps = RouteWeather::windGaps (reader);
        if (gaps.empty ())
            text += "\n\n" + tr("The wind has no holes.");
        else {
            const size_t MAX_LINES = 5;
            bool tooLong = false;
            text += "\n\n" + tr("The wind is missing between these times:");
            for (size_t i = 0; i < gaps.size (); i++) {
                tooLong = tooLong || gaps [i].isTooLong ();
                if (i < MAX_LINES)
                    text += "\n\u2022 " + tr("%1 and %2")
                                    .arg (Util::formatDateTimeShort (gaps [i].from),
                                          Util::formatDateTimeShort (gaps [i].to));
            }
            if (gaps.size () > MAX_LINES)
                text += "\n\u2022 ...";
            if (tooLong)
                text += "\n" + tr("Where they are more than %1 hours apart the projection of the "
                                  "route does not use the wind, and its line is grey.")
                                    .arg (RouteWeather::maxWindGap);
        }
        text += "\n" + tr("The wind of the file goes from %1 to %2.").arg (Util::formatDateTimeShort (first),
                                                  Util::formatDateTimeShort (last));
    }
    return text + "\n\n" + tr("Try again later, or choose another run with \"Availability\".");
}
//-------------------------------------------------------------------------------
// Only what a route needs, because the servers can be slow: the wind and the
// currents, with the isobars to understand them. The rest can be added.
//-------------------------------------------------------------------------------
void DialogLoadGRIB::prepareForRoute (const QString &model, const QString &waves, int days)
{
    wantedDays = days;
    wantedInterval = 3;
    cbModel->setCurrentText (model);
    slotAtmModelSettings ();
    cbWvModel->setCurrentText (waves);
    slotWaveModelSettings ();
    chooseData ([] (const DataBox &data) {
        return data.code == "W" || data.code == "P" || data.code == "sea" || data.group == CURRENTS; });
}
//-------------------------------------------------------------------------------
// GFS because its server cuts the area out and has a coarser mesh. With the wind every
// 3 hours at 0.5 degrees, instead of every hour at 0.25, the file is a twelfth, and the
// arrival after three days changes by 20 minutes on average.
//-------------------------------------------------------------------------------
void DialogLoadGRIB::prepareLight (int days)
{
    wantedDays = days;
    wantedInterval = 3;
    wantedResolution = "0.5";
    cbModel->setCurrentText ("GFS");
    slotAtmModelSettings ();
    cbWvModel->setCurrentText (tr("None"));
    slotWaveModelSettings ();
    chooseData ([] (const DataBox &data) {return data.code == "W" || data.code == "P";});
}
void DialogLoadGRIB::chooseData (const std::function<bool (const DataBox &)> &isWanted)
{
    for (DataBox &data : dataBoxes) {
        const QSignalBlocker blocker (data.box);
        data.box->setChecked (data.box->isEnabled () && isWanted (data));
    }
    slotParameterUpdated ();
}
//-------------------------------------------------------------------------------
QString DialogLoadGRIB::run (QWidget *parent)
{
    savedFileName = "";     // of the previous download
    missingData = 0;
    exec ();
    if (remembersChoices)
        saveParametersSettings ();
    if (savedFileName != "" && wholeDomain && chkCrop->isChecked ())
        return cropSavedFile (parent);
    return savedFileName;
}

//-------------------------------------------------------------------------------
void DialogLoadGRIB::closeEvent (QCloseEvent *)
{
    stopDownload ();
}
void DialogLoadGRIB::slotFinished (int)
{
    stopDownload ();
}
//-------------------------------------------------------------------------------
void DialogLoadGRIB::stopDownload ()
{
    if (loadgrib) {
        loadgrib->abort ();
        loadgrib->deleteLater ();
        loadgrib = nullptr;
    }
    if (loadInProgress) {       // closed during a download
        setCursor (oldcursor);
        endDownload ();
    }
}

//-------------------------------------------------------------------------------
DialogLoadGRIB::DialogLoadGRIB (QNetworkAccessManager *netManager, QWidget *parent)
    : DialogBoxBase (parent)
{
    oldcursor = cursor();
    loadgrib = nullptr;
    networkManager = netManager;
    savedFileName = "";
    missingData = 0;
    wholeDomain = false;
    setWindowTitle(tr("Download - GRIB"));
    loadInProgress = false;

    QGridLayout  *lay = new QGridLayout(this);
    assert(lay);
    lay->addWidget (createFrameButtonsZone(this), 0, 0);
    connect(this, SIGNAL(finished(int)), this, SLOT(slotFinished(int)));

    connect(btCancel, SIGNAL(clicked()), this, SLOT(slotBtCancel()));
    connect(btOK, SIGNAL(clicked()), this, SLOT(slotBtOK()));
    connect(btAvailability, SIGNAL(clicked()), this, SLOT(slotBtAvailability()));
    connect(btProxy, SIGNAL(clicked()), this, SLOT(slotBtProxy()));
    connect(btApiKeys, SIGNAL(clicked()), this, SLOT(slotBtApiKeys()));

    //------------------------------------------------------
    for (QDoubleSpinBox *box : { sbNorth, sbSouth, sbWest, sbEast })
        connect(box, SIGNAL(valueChanged(double)), this,  SLOT(slotParameterUpdated()));
    connect(chkCrop, SIGNAL(stateChanged(int)), this,  SLOT(slotParameterUpdated()));

    connect(cbModel, SIGNAL(activated(int)), this,  SLOT(slotAtmModelSettings()));
    connect(cbWvModel, SIGNAL(activated(int)), this,  SLOT(slotWaveModelSettings()));

    for (QComboBox *box : { cbResolution, cbInterval, cbDays })
        connect(box, SIGNAL(activated(int)), this,  SLOT(slotPeriodChosen()));
    connect(cbRunCycle, SIGNAL(activated(int)), this,  SLOT(slotParameterUpdated()));

    for (const DataBox &data : dataBoxes) {
        if (data.group == ALTITUDE)
            connect(data.box, SIGNAL(stateChanged(int)), this, SLOT(slotAltSelections()));
        else if (data.group == SOUNDING)
            connect(data.box, SIGNAL(stateChanged(int)), this, SLOT(slotAltSkew()));
        else
            connect(data.box, SIGNAL(stateChanged(int)), this, SLOT(slotParameterUpdated()));
    }
    connect(chkAltitude_All, SIGNAL(clicked()), this, SLOT(slotAltitude_All()));
    connect(chkMoreData_All, SIGNAL(clicked()), this, SLOT(slotMoreData_All()));

    slotAtmModelSettings ();

    int height = sizeHint ().height () + lbSummary->fontMetrics ().lineSpacing ()
                                            * (SUMMARY_LINES - SUMMARY_MIN_LINES);
    height = qMin (height, screen ()->availableGeometry ().height () - 40);
    resize (sizeHint ().width (), height);
}
//-------------------------------------------------------------------------------
DialogLoadGRIB::~DialogLoadGRIB() = default;

//-------------------------------------------------------------------------------
QList<QCheckBox *> DialogLoadGRIB::boxesOf (DataGroup group) const
{
    QList<QCheckBox *> boxes;
    for (const DataBox &data : dataBoxes)
        if (data.group == group)
            boxes << data.box;
    return boxes;
}
//-------------------------------------------------------------------------------
void DialogLoadGRIB::slotAltitude_All ()
{
    const bool check = chkAltitude_All->isChecked ();
    for (QCheckBox *box : boxesOf (ALTITUDE))
        box->setChecked (check && box->isEnabled ());
}
//-------------------------------------------------------------------------------
void DialogLoadGRIB::slotMoreData_All ()
{
    const bool check = chkMoreData_All->isChecked ();
    for (QCheckBox *box : boxesOf (MORE))
        box->setChecked (check && box->isEnabled ());
}
//-------------------------------------------------------------------------------
// The altitude levels and the sounding exclude each other.
void DialogLoadGRIB::uncheckGroup (DataGroup group)
{
    for (DataBox &data : dataBoxes)
        if (data.group == group) {
            data.wanted = false;
            data.box->setChecked (false);
        }
}
//-------------------------------------------------------------------------------
void DialogLoadGRIB::slotAltSelections()
{
    for (QCheckBox *box : boxesOf (ALTITUDE))
        if (box->isChecked()) {
            uncheckGroup (SOUNDING);
            break;
        }
    slotParameterUpdated();
}
void DialogLoadGRIB::slotAltSkew()
{
    for (QCheckBox *box : boxesOf (SOUNDING))
        if (box->isChecked())
            uncheckGroup (ALTITUDE);
    slotParameterUpdated();
}

//-------------------------------------------------------------------------------
// The state of the download, on one line. The whole text is in the tooltip.
void DialogLoadGRIB::slotGribMessage(const QString& msg)
{
    labelMsg->setText (labelMsg->fontMetrics ().elidedText (msg, Qt::ElideRight,
                                                            labelMsg->width ()));
    labelMsg->setToolTip (msg);
}

//----------------------------------------------------
// Replaces the target. At once on the same disk, or else by copying: a part of
// a file is never left in its place.
static bool moveFile (const QString &source, const QString &target)
{
    const QFileInfo info (target);
    if (! info.isSymLink()) {
        std::error_code error;
        std::filesystem::rename (QFileInfo (source).filesystemFilePath(),
                                 info.filesystemFilePath(), error);
        if (! error) {
            // it was a temporary file, private
            QFile::setPermissions (target, QFile::ReadOwner | QFile::WriteOwner
                                         | QFile::ReadGroup | QFile::ReadOther);
            return true;
        }
    }
    QFile in (source);
    QSaveFile out (target);
    out.setDirectWriteFallback (true);
    if (! in.open(QIODevice::ReadOnly) || ! out.open(QIODevice::WriteOnly))
        return false;
    while (! in.atEnd()) {
        const QByteArray part = in.read (4*1024*1024);
        if (part.isEmpty() || out.write (part) != part.size())
            return false;
    }
    return out.commit();
}

//----------------------------------------------------
void DialogLoadGRIB::slotGribDataReceived (QString receivedFile, QString fileName)
{
    setCursor(oldcursor);
    QString path = Util::getSetting("gribFilePath", "").toString();
    if (path == "")
        path = "./";
    else
        path += "/";
    savedFileName = "";
    QString target = path + QFileInfo (fileName).fileName();
    // Another place can be chosen if it can't be written: the download took
    // time and must not be lost.
    while (true)
    {
        target = Util::getSaveFileName (nullptr, tr("Save GRIB file"), target);
        if (target == "") {
            endDownload ();
            return;
        }
        setCursor(Qt::WaitCursor);
        const bool ok = moveFile (receivedFile, target);
        setCursor(oldcursor);
        if (ok)
            break;
        QMessageBox::critical (this,
                    tr("Error"),
                    tr("Can't write file."));
    }
    Util::setSetting("gribFilePath", QFileInfo (target).absolutePath() );
    endDownload ();
    savedFileName = target;
    missingData = loadgrib ? loadgrib->skipped () : 0;
    accept();
}

//----------------------------------------------------
// A new name, next to the whole file.
static QString croppedFileName (const QString &wholeFile)
{
    const QFileInfo info (wholeFile);
    QString base = info.fileName();
    QString extension;
    const QString suffix = info.suffix().toLower();
    if (suffix == "grb" || suffix == "grib" || suffix == "grb2" || suffix == "grib2") {
        extension = "." + info.suffix();
        base.chop (extension.size());
    }
    base = info.absolutePath() + "/" + base + DialogLoadGRIB::tr("_crop");
    QString name = base + extension;
    for (int i = 2; QFileInfo::exists (name) || QFileInfo (name).isSymLink(); i++)
        name = base + QString("_%1").arg (i) + extension;
    return name;
}

//----------------------------------------------------
// Puts the part of the file just saved that covers the area in a new file.
// Returns the file to open: the new one or, if there is none, the whole one.
QString DialogLoadGRIB::cropSavedFile (QWidget *parent) const
{
    const QString target = croppedFileName (savedFileName);
    GribCropper cropper (GeoArea { xmin, ymin, xmax, ymax });

    QProgressDialog progress (tr("Cropping the file to the selected area..."),
                              tr("Cancel"), 0, 100, parent);
    progress.setWindowTitle (tr("Download - GRIB"));
    progress.setWindowModality (Qt::WindowModal);
    progress.setMinimumDuration (500);
    const GribCropper::Result result = cropper.cropFile (savedFileName, target,
        [&progress] (int percent) {
            progress.setValue (percent);
            return ! progress.wasCanceled ();
        });
    progress.reset ();

    const QString wholeFileOpened = "\n\n" + tr("The whole file is opened.");
    switch (result) {
        case GribCropper::CROPPED:
            if (cropper.unreadableFields () > 0)
                QMessageBox::warning (parent, tr("Download - GRIB"),
                    tr("Data that can't be read, not in the cropped file: %1 fields.")
                        .arg (cropper.unreadableFields ()));
            return target;
        case GribCropper::CANCELLED:
            break;
        case GribCropper::NOTHING_TO_CROP:
            QMessageBox::information (parent, tr("Download - GRIB"),
                tr("The selected area holds all the data: there is nothing to crop.")
                    + wholeFileOpened);
            break;
        case GribCropper::OUTSIDE:
            QMessageBox::warning (parent, tr("Download - GRIB"),
                tr("The model has no data in the selected area: the file can't be cropped.")
                    + wholeFileOpened);
            break;
        case GribCropper::CANT_READ:
            QMessageBox::critical (parent, tr("Error"),
                tr("The data can't be read: the file can't be cropped.")
                    + wholeFileOpened);
            break;
        case GribCropper::CANT_WRITE:
            QMessageBox::critical (parent, tr("Error"),
                tr("Can't write file.") + "\n" + target + wholeFileOpened);
            break;
    }
    return savedFileName;
}

//----------------------------------------------------
// The dialog is kept for the next time: ready for another download.
void DialogLoadGRIB::endDownload ()
{
    loadInProgress = false;
    btCancel->setText(tr("Cancel"));
    btAvailability->setEnabled(true);
    resetProgressBars();
    slotGribMessage("");
    slotParameterUpdated();
}

//----------------------------------------------------
void DialogLoadGRIB::slotGribLoadError (const QString& error)
{
    setCursor(oldcursor);
    if (! loadInProgress)
        return;
    QMessageBox::critical (this,
                    tr("Error"),
                    tr("Error: ") + error );
    
    endDownload ();
}

//----------------------------------------------------
void DialogLoadGRIB::slotGribStartLoadData()
{
    timeLoad.start();
}

//----------------------------------------------------
void DialogLoadGRIB::resetProgressBars ()
{
    progressBar->setRange (0, 100);
    progressBar->setValue (0);
    progressBarOverall->setRange (0, 100);
    progressBarOverall->setValue (0);
}

//----------------------------------------------------
void DialogLoadGRIB::slotGribDownloadProgress (int fileDone, int fileTotal,
        qint64 fileBytesDone, qint64 fileBytesTotal, qint64 allBytesDone)
{
    // Overall bar: files fetched out of files total. The denominator is known
    // up front, so this bar only ever moves forward.
    progressBarOverall->setRange (0, qMax (fileTotal, 1));
    progressBarOverall->setValue (fileDone);

    // Per-file bar: bytes of the file currently in flight. While its size is
    // still unknown the bar sits at zero.
    if (fileBytesTotal > 0) {
        progressBar->setRange (0, (int) qMin (fileBytesTotal, (qint64) INT_MAX));
        progressBar->setValue ((int) qMin (fileBytesDone, fileBytesTotal));
    }
    else {
        progressBar->setRange (0, 100);
        progressBar->setValue (0);
    }

    QString speedunit = tr("kb/s");
    double elapsed = timeLoad.elapsed () / 1000.0;
    double speed = elapsed > 0.0 ? allBytesDone / 1024.0 / elapsed : 0.0;
    if (speed > 1024) {
        speed = speed / 1024;
        speedunit = tr("Mb/s");
    }

    slotGribMessage (tr("File %1 of %2      Done: %3 ko at %4 %5")
            .arg (fileDone).arg (fileTotal)
            .arg (allBytesDone / 1024)
            .arg (speed, 0, 'f', 1)
            .arg (speedunit));
}
//-------------------------------------------------------------------------------
void DialogLoadGRIB::saveParametersSettings ()
{
    QHash <QString, QVariant> h;

    h.insert("downloadCropToArea", chkCrop->isChecked());
    h.insert("downloadModel", atmosphericModel);
    h.insert("downloadWaveModel", waveModel);
    h.insert("downloadResolution", wantedResolution);
    h.insert("downloadInterval", wantedInterval);
    h.insert("downloadDays", wantedDays);
    for (const DataBox &data : dataBoxes)
        h.insert (data.setting, data.box->isEnabled() ? data.box->isChecked()
                                                      : data.wanted);
    Util::setSettings(h);
}
//-------------------------------------------------------------------------------
// The choices of the last time. They were saved as positions in the lists,
// which change with the models: read once, if there is nothing newer.
//-------------------------------------------------------------------------------
void DialogLoadGRIB::readSettings ()
{
    const QStringList oldModels { "None", "GFS", "ICON", "Arpege", "ECMWF",
            "NAM CONUS", "NAM CACBN", "NAM PACIFIC", "ICON-EU", "Arpege-EU",
            "Arome 0.025°", "ICON-D2", "ICON-2I" };
    const QStringList oldWaveModels { "None", "WW3", "EWAM", "CWAM" };
    const auto oldChoice = [] (const char *setting, int defaultChoice,
                               const QStringList &list) {
        return list.value (Util::getSetting (setting, defaultChoice).toInt (),
                           list.last ());
    };
    QString model = Util::getSetting ("downloadModel", "").toString ();
    if (model == "")
        model = oldChoice ("downloadIndModel", 0, oldModels);
    cbModel->setCurrentIndex (qMax (0, cbModel->findText (model)));
    model = Util::getSetting ("downloadWaveModel", "").toString ();
    if (model == "")
        model = oldChoice ("downloadIndWaveModel", 0, oldWaveModels);
    cbWvModel->setCurrentIndex (qMax (0, cbWvModel->findText (model)));

    const ModelChoices *choices = choicesFor (cbModel->currentText ());
    if (! choices)
        choices = &modelChoices [0];
    wantedResolution = Util::getSetting ("downloadResolution", "").toString ();
    if (wantedResolution == "")
        wantedResolution = oldChoice ("downloadIndResolution", 0,
                                      wordsOf (choices->resolutions));
    wantedInterval = Util::getSetting ("downloadInterval", 0).toInt ();
    if (wantedInterval <= 0)
        wantedInterval = oldChoice ("downloadIndInterval", 0,
                                    wordsOf (choices->intervals)).toInt ();
    wantedDays = Util::getSetting ("downloadDays", 0).toInt ();
    if (wantedDays <= 0)
        wantedDays = Util::getSetting ("downloadIndNbDays", 7).toInt () + 1;
}
//-------------------------------------------------------------------------------
void DialogLoadGRIB::updateParameters ()
{
    double tmp, xm, ym;

    // use locale to extract values - helps deal with comma as decimal symbol
    QLocale l =  QLocale();
    ymax = l.toDouble(sbNorth->cleanText());
    ymin = l.toDouble(sbSouth->cleanText());
    xmin = l.toDouble(sbWest->cleanText());
    xmax = l.toDouble(sbEast->cleanText());


    if (cbModel->currentIndex() == 0)
        atmosphericModel = "None";
    else
        atmosphericModel = cbModel->currentText();

    if (cbWvModel->currentIndex() == 0)
        waveModel = "None";
    else
        waveModel = cbWvModel->currentText();

    resolution = cbResolution->currentText().toDouble();
    interval   = cbInterval->currentText().toInt();
    days       = cbDays->currentText().toInt();
    cycle      = cbRunCycle->currentData().toString();

    if (xmin > xmax) {
        tmp = xmin;   xmin = xmax;   xmax = tmp;
    }
    if (ymin > ymax) {    // inverted Y scale (90 = north) ???
        tmp = ymin;   ymin = ymax;   ymax = tmp;
    }
    // too big ?
    if (fabs(xmax-xmin) >=360)
        xmax = xmin+359.9;
    if (fabs(ymin-ymax) >=180)
        ymin = ymax+179.9;
    
    // too small ?
    if (fabs(xmax-xmin) < 2*resolution) {
        xm = (xmin+xmax)/2;
        xmin = xm - 2*resolution;
        xmax = xm + 2*resolution;
    }
    if (fabs(ymin-ymax) < 2*resolution) {
        ym = (ymin+ymax)/2;
        ymin = ym - 2*resolution;
        ymax = ym + 2*resolution;
    }
}

//-------------------------------------------------------------------------------
// The choices of the dialog, for the providers (codes: see GribRequestParams).
//-------------------------------------------------------------------------------
GribRequestParams DialogLoadGRIB::requestParams () const
{
    // The levels and the waves have shorter codes there.
    static const QHash<QString, QStringList> codes {
        { "200", {"2"} }, { "300", {"3"} }, { "400", {"4"} }, { "500", {"5"} },
        { "600", {"6"} }, { "700", {"7"} }, { "850", {"8"} }, { "925", {"9"} },
        { "sea", {"s"} }, { "swell", {"H", "D", "P"} },
        { "windwaves", {"h", "d", "p"} } };

    GribRequestParams p;
    p.model      = atmosphericModel;
    p.waveModel  = waveModel;
    p.cycle      = cycle;
    p.x0 = xmin;  p.x1 = xmax;
    p.y0 = ymin;  p.y1 = ymax;
    p.resolution = resolution;
    p.interval   = interval;
    p.days       = days;
    for (const DataBox &data : dataBoxes) {
        if (! data.box->isChecked ())
            continue;
        if (data.group == CURRENTS)
            p.currents = true;
        else
            (data.group == WAVES ? p.waveParams : p.atmParams)
                    << codes.value (data.code, QStringList (data.code));
    }
    return p;
}

//-------------------------------------------------------------------------------
// Native unstructured grids and global files can't be cropped on the server:
// the whole domain is downloaded.
//-------------------------------------------------------------------------------
QStringList DialogLoadGRIB::modelsIgnoringArea () const
{
    QStringList models;
    for (const QString &model : { atmosphericModel, waveModel }) {
        const GribProvider *provider = GribProvider::forModel (model);
        if (provider && ! provider->supportsCrop ())
            models << model;
    }
    return models;
}

//-------------------------------------------------------------------------------
// The lists for the model chosen, with the choices made before when they are
// among them.
//-------------------------------------------------------------------------------
void DialogLoadGRIB::fillChoices ()
{
    const bool nothing = atmosphericModel == "None" && waveModel == "None";
    const QString model = atmosphericModel != "None" ? atmosphericModel : waveModel;
    const ModelChoices *choices = nothing ? &modelChoices [0] : choicesFor (model);

    cbResolution->clear ();
    cbResolution->addItems (wordsOf (choices->resolutions));
    cbResolution->setCurrentIndex (qMax (0, cbResolution->findText (wantedResolution)));
    cbResolution->setEnabled (! nothing && cbResolution->count () > 1);

    cbInterval->clear ();
    cbInterval->addItems (wordsOf (choices->intervals));
    int ind = 0;
    while (ind < cbInterval->count ()-1
                && cbInterval->itemText (ind).toInt () < wantedInterval)
        ind ++;
    cbInterval->setCurrentIndex (ind);
    cbInterval->setEnabled (! nothing);

    cbDays->clear ();
    for (int day = 1; day <= choices->days; day++)
        cbDays->addItem (QString::number (day));
    cbDays->setCurrentIndex (qBound (1, wantedDays, choices->days) - 1);
    cbDays->setEnabled (! nothing);

    cbRunCycle->clear ();
    cbRunCycle->addItem (tr("Last"), "last");
    if (! nothing)
        for (int hour : GribProvider::forModel (model)->runSchedule (model).allCycles ())
            cbRunCycle->addItem (runHourLabel (hour),
                                 QString ("%1").arg (hour, 2, 10, QChar ('0')));
    cbRunCycle->setEnabled (! nothing);
}

//-------------------------------------------------------------------------------
QString DialogLoadGRIB::runHourLabel (int hour)
{
    static const char* const labels [] = {
        QT_TR_NOOP("0 hr"), QT_TR_NOOP("3 hr"), QT_TR_NOOP("6 hr"),
        QT_TR_NOOP("9 hr"), QT_TR_NOOP("12 hr"), QT_TR_NOOP("15 hr"),
        QT_TR_NOOP("18 hr"), QT_TR_NOOP("21 hr") };
    return tr (labels [hour/3]);
}

//-------------------------------------------------------------------------------
// Only the data of the models chosen can be selected.
//-------------------------------------------------------------------------------
void DialogLoadGRIB::updateDataBoxes ()
{
    QStringList available;
    for (const QString &model : { atmosphericModel, waveModel }) {
        const ModelChoices *choices = choicesFor (model);
        if (choices)
            available << wordsOf (choices->data)
                      << GribProvider::forModel (model)->moreData (model)
                      << "current";     // from another server, if need be
    }
    // The choice made is kept for the models that have the data.
    for (DataBox &data : dataBoxes)
        if (data.box->isEnabled ())
            data.wanted = data.box->isChecked ();
    for (DataBox &data : dataBoxes) {
        const QSignalBlocker blocker (data.box);
        data.box->setEnabled (available.contains (data.code));
        data.box->setChecked (data.box->isEnabled () && data.wanted);
    }
    const auto anyEnabled = [] (const QList<QCheckBox *> &boxes) {
        for (const QCheckBox *box : boxes)
            if (box->isEnabled ())
                return true;
        return false;
    };
    chkAltitude_All->setEnabled (anyEnabled (boxesOf (ALTITUDE)));
    chkMoreData_All->setEnabled (anyEnabled (boxesOf (MORE)));
}

//-------------------------------------------------------------------------------
void DialogLoadGRIB::slotAtmModelSettings()
{
    updateParameters ();
    fillChoices ();
    updateDataBoxes ();
    slotParameterUpdated ();
}
//-------------------------------------------------------------------------------
void DialogLoadGRIB::slotWaveModelSettings()
{
    updateParameters ();
    if (atmosphericModel == "None")
        fillChoices ();
    updateDataBoxes ();
    slotParameterUpdated ();
}
//-------------------------------------------------------------------------------
void DialogLoadGRIB::slotPeriodChosen ()
{
    wantedResolution = cbResolution->currentText ();
    wantedInterval   = cbInterval->currentText ().toInt ();
    wantedDays       = cbDays->currentText ().toInt ();
    slotParameterUpdated ();
}

//-------------------------------------------------------------------------------
// "All" is checked when every box available is.
static void updateAllBox (QCheckBox *all, const QList<QCheckBox *> &boxes)
{
    int available = 0, checked = 0;
    for (const QCheckBox *box : boxes) {
        if (box->isEnabled ()) {
            available ++;
            if (box->isChecked ())
                checked ++;
        }
    }
    all->setChecked (available > 0 && checked == available);
}
//-------------------------------------------------------------------------------
static QString formatSize (double bytes)
{
    const double kb = bytes / 1024.0;
    if (kb <= 100)
        return QString("%1 KB").arg(kb,0,'f',2);
    if (kb <= 1024)
        return QString("%1 KB").arg(kb,0,'f',1);
    if (kb <= 1024*1024)
        return QString("%1 MB").arg(kb/1024.0,0,'f',1);
    return QString("%1 GB").arg(kb/1024.0/1024.0,0,'f',1);
}
//-------------------------------------------------------------------------------
// For the servers that cut the area out: from the points in the area and from
// the average number of bits of a value, which changes with the data.
//-------------------------------------------------------------------------------
static GribSizeEstimate guessSize (const GribRequestParams &p)
{
    static const struct {
        const char *code; int fields; int bits; bool accumulated;
    } fields [] = {
        { "W", 2, 12, false },  { "T", 1,  9, false },  { "R", 1,  9, true },
        { "P", 1, 14, false },  { "C", 1,  7, true },   { "S", 1,  8, false },
        { "s", 1,  8, true },   { "Z", 1,  8, true },   { "H", 1, 10, false },
        { "I", 1, 14, false },  { "c", 1, 12, false },  { "i", 1, 11, false },
        { "r", 1, 11, false },  { "G", 1,  9, false },
        // temperature, altitude, wind and humidity on a level
        { "2", 5, 12, false },  { "3", 5, 12, false },  { "4", 5, 12, false },
        { "5", 5, 12, false },  { "6", 5, 12, false },  { "7", 5, 12, false },
        { "8", 5, 12, false },  { "9", 5, 12, false },  { "skewt", 40, 12, false },
    };
    const double packing = 0.65;
    const int header = 181;             // of a GRIB message
    const bool waves = (p.model == "None");
    const double resolution = waves ? 0.25 : p.resolution;
    const qint64 points = qint64 (ceil ((p.x1 - p.x0) / resolution)
                                * ceil ((p.y1 - p.y0) / resolution));
    const qint64 steps = p.days*24 / qMax (1, p.interval) + 1;

    double bytes = 0;
    qint64 count = 0;
    const auto add = [&] (qint64 n, int bits, int more) {
        count += n;
        bytes += double (n) * (header + more + bits*points/8);
    };
    if (waves) {
        // height, direction and period; 40 % less because of the land
        for (int i = 0; i < p.waveParams.size (); i++)
            add (p.waveParams.at (i) == "s" ? 3*steps : steps, 11, 0);
        bytes *= 0.6;
    }
    else {
        for (const auto &f : fields)
            if (p.atmParams.contains (f.code))
                add (f.fields * (f.accumulated ? steps-1 : steps), f.bits,
                     f.accumulated ? 24 : 0);
    }
    GribSizeEstimate size;
    size.download = size.file = size.croppedFile = qint64 (bytes * packing);
    size.memory = size.croppedMemory = count * points * qint64 (sizeof (float));
    return size;
}

//-------------------------------------------------------------------------------
void DialogLoadGRIB::slotParameterUpdated ()
{
    updateParameters();
    updateAllBox (chkAltitude_All, boxesOf (ALTITUDE));
    updateAllBox (chkMoreData_All, boxesOf (MORE));
    chkCrop->setEnabled (! modelsIgnoringArea ().isEmpty ());

    const QList<GribRequestParams> parts = requestParams ().parts ();
    GribSizeEstimate size;
    for (const GribRequestParams &part : parts) {
        const GribProvider *provider = GribProvider::forModel (part.modelOfPart ());
        GribSizeEstimate s;
        if (! provider->estimateSize (part, s))
            s = guessSize (part);
        size.download      += s.download;
        size.file          += s.file;
        size.memory        += s.memory;
        size.croppedFile   += s.croppedFile;
        size.croppedMemory += s.croppedMemory;
        size.adaptsToMemory = size.adaptsToMemory || s.adaptsToMemory;
    }
    updateSummary (size);

    // No size cap: the data of ICON easily take gigabytes. Only a request with
    // nothing selected is refused.
    btOK->setEnabled (! parts.isEmpty () && ! loadInProgress);
}

//-------------------------------------------------------------------------------
// Those of the lists, and the one with the currents.
//-------------------------------------------------------------------------------
QStringList DialogLoadGRIB::modelsChosen () const
{
    QStringList models;
    for (const QString &model : { atmosphericModel, waveModel })
        if (model != "None")
            models << model;
    if (requestParams ().currents && ! models.contains (GribProvider::currentsModel ()))
        models << GribProvider::currentsModel ();
    return models;
}

//-------------------------------------------------------------------------------
// The run of a model that will be downloaded: the currents that go with another
// model are always of the last one.
//-------------------------------------------------------------------------------
QDateTime DialogLoadGRIB::runOf (const QString &model) const
{
    const bool chosen = (model == atmosphericModel || model == waveModel);
    return GribProvider::forModel (model)->run (model, chosen ? cycle : "last");
}

//-------------------------------------------------------------------------------
QString DialogLoadGRIB::describeRun (const QString &model) const
{
    const GribProvider *provider = GribProvider::forModel (model);
    const QDateTime run = runOf (model);
    QString text = model + ", " + DialogAvailability::runName (run);
    const int lastHour = provider->lastForecastHour (model, run);
    if (lastHour > 0)
        text += ", " + tr("forecast to +%1 h").arg (lastHour);
    for (const ModelRun &r : ModelRuns::runs (model))
        if (r.time == run && r.state == ModelRun::Complete)
            return r.published.isValid ()
                ? tr("%1 (complete since %2)")
                        .arg (text, DialogAvailability::localTime (r.published))
                : text;
    return tr("%1 (expected, checked at the start)").arg (text);
}

//-------------------------------------------------------------------------------
// When the period asked goes beyond the end of the run.
//-------------------------------------------------------------------------------
QString DialogLoadGRIB::shortRunNote (const QString &model) const
{
    const GribProvider *provider = GribProvider::forModel (model);
    const QDateTime run = runOf (model);
    const int lastHour = provider->lastForecastHour (model, run);
    if (lastHour <= 0 || days*24 <= lastHour)
        return "";
    int longest = 0;
    QStringList hours;
    for (int hour : provider->runSchedule (model).cycles) {
        const int last = provider->lastForecastHour (model,
                                    QDateTime (run.date (), QTime (hour, 0), Qt::UTC));
        if (last > longest) {
            longest = last;
            hours.clear ();
        }
        if (last == longest)
            hours << QString ("%1").arg (hour, 2, 10, QChar ('0'));
    }
    if (longest <= lastHour)
        return tr("%1 ends at +%2 h.").arg (model).arg (lastHour);
    return tr("This run of %1 ends at +%2 h, those of %3 UTC at +%4 h.")
                .arg (model).arg (lastHour).arg (hours.join (", ")).arg (longest);
}

//-------------------------------------------------------------------------------
// The summary has a place of its own, always of the same height: whatever is
// chosen, the window keeps its size.
//-------------------------------------------------------------------------------
void DialogLoadGRIB::updateSummary (const GribSizeEstimate &size)
{
    const QStringList models = modelsChosen ();
    const QStringList wholeModels = modelsIgnoringArea ();
    const bool wholeArea = fabs (xmax - xmin) >= 359.9 && fabs (ymax - ymin) >= 179.9;
    const bool cropWanted = ! wholeModels.isEmpty () && chkCrop->isChecked ();

    const auto line = [] (const QString &title, const QString &text) {
        return "<b>" + title.toHtmlEscaped () + "</b> " + text.toHtmlEscaped ();
    };
    QStringList lines;
    QStringList notes;
    if (models.isEmpty ())
        lines << tr("Choose a model.").toHtmlEscaped ();
    for (const QString &model : models) {
        const QString why = GribProvider::forModel (model)->unavailableReason (model);
        if (! why.isEmpty ())
            notes << why;
        else
            lines << line (tr("Run:"), describeRun (model));
    }

    if (size.download > 0) {
        QString text = tr("≃ %1 to download").arg (formatSize (size.download));
        if (size.file < size.download*0.95 || size.file > size.download*1.05)
            text += ", " + tr("≃ %1 saved").arg (formatSize (size.file));
        if (cropWanted)
            text += ", " + tr("≃ %1 for the area alone")
                                .arg (formatSize (size.croppedFile));
        lines << line (tr("Size:"), text);

        // The reader makes the grid coarser beyond this.
        const qint64 memory = cropWanted ? size.croppedMemory : size.memory;
        if (memory > Util::memoryForData ())
            notes << (size.adaptsToMemory
                ? tr("Too much for the memory of this computer in full detail "
                     "(%1 once open): the grid will be coarser.")
                : tr("%1 of memory needed once open, a lot for this computer: "
                     "select fewer data or days."))
                        .arg (formatSize (memory));
    }
    else if (! models.isEmpty ())
        notes << tr("Select at least one of the data above.");

    for (const QString &model : models) {
        const QString note = shortRunNote (model);
        if (! note.isEmpty ())
            notes << note;
    }
    if (cropWanted)
        notes << tr("The whole domain is saved, then the area goes in a second "
                    "file, the one opened.");
    else if (! wholeModels.isEmpty () && ! wholeArea)
        notes << tr("%1: the server gives the whole domain. The box under the "
                    "area makes a second file with the area only.")
                    .arg (wholeModels.join (", "));
    // Research in 2026-12 found no unthrottled mirror of ICON to offer instead
    // (see SVILUPPO.md): the note is the honest answer.
    if (atmosphericModel == "ICON" || atmosphericModel == "ICON-EU"
            || atmosphericModel == "ICON-D2")
        notes << tr("DWD slows the long downloads of ICON down, to about 320 kbit/s.");
    else if (atmosphericModel == "ICON-2I")
        notes << tr("ItaliaMeteo has a file of about 85 MB for each of the data, "
                    "five for a level: only the days and the interval selected "
                    "are kept.");

    for (const QString &note : notes)
        lines << "• " + note.toHtmlEscaped ();
    lbSummary->setText (lines.join ("<br>"));
}
//-------------------------------------------------------------------------------
void DialogLoadGRIB::slotBtOK()
{
    setCursor(Qt::WaitCursor);
    btCancel->setText(tr("Stop"));
    loadInProgress = true;
    btOK->setEnabled(false);
    btAvailability->setEnabled(false);
    if (loadgrib) {
        loadgrib->abort();
        loadgrib->deleteLater ();
    }
    loadgrib = new FileLoaderGRIB (networkManager, this);
    connect(loadgrib, SIGNAL(signalGribDataReceived(QString, QString)),
            this,  SLOT(slotGribDataReceived(QString, QString)));
    connect(loadgrib, SIGNAL(signalGribDownloadProgress(int, int, qint64, qint64, qint64)),
            this,  SLOT(slotGribDownloadProgress(int, int, qint64, qint64, qint64)));
    connect(loadgrib, SIGNAL(signalGribLoadError(QString)),
            this,  SLOT(slotGribLoadError(QString)));
    connect(loadgrib, SIGNAL(signalGribSendMessage(QString)),
            this,  SLOT(slotGribMessage(QString)));
    connect(loadgrib, SIGNAL(signalGribStartLoadData()),
            this,  SLOT(slotGribStartLoadData()));
    wholeDomain = ! modelsIgnoringArea ().isEmpty ();
    loadgrib->getGribFile (requestParams ());
}

//-------------------------------------------------------------------------------
void DialogLoadGRIB::slotBtAvailability ()
{
    DialogAvailability dial (networkManager,
                             QStringList () << atmosphericModel << waveModel, this);
    if (dial.exec () == QDialog::Accepted) {
        const QString model = dial.chosenModel ();
        const bool waves = GribProvider::waveModels ().contains (model);
        QComboBox *combo = waves ? cbWvModel : cbModel;
        if (combo->currentText () != model) {
            combo->setCurrentText (model);
            if (waves)
                slotWaveModelSettings ();
            else
                slotAtmModelSettings ();
        }
        // (the runs offered are those of the atmospheric model, if there is one)
        const int ind = cbRunCycle->findData (dial.chosenCycle ());
        if (ind >= 0)
            cbRunCycle->setCurrentIndex (ind);
    }
    slotParameterUpdated ();
}
//-------------------------------------------------------------------------------
void DialogLoadGRIB::slotBtProxy ()
{
    DialogProxy dial (this);
    dial.exec ();
}
//-------------------------------------------------------------------------------
void DialogLoadGRIB::slotBtApiKeys ()
{
    DialogApiKeys dial (this);
    dial.exec ();
    slotParameterUpdated ();
}
//-------------------------------------------------------------------------------
void DialogLoadGRIB::slotBtCancel()
{
    setCursor(oldcursor);
    if (loadInProgress)
    {
        stopDownload ();
    }
    else {
        reject();
    }
}
//-------------------------------------------------------------------------------
void DialogLoadGRIB::setZone (double x0, double y0, double x1, double y1)
{
    double tmp;
    if (x0 > x1)  { tmp=x0; x0=x1; x1=tmp; }
    if (y0 > y1)  { tmp=y0; y0=y1; y1=tmp; }

    sbNorth->setValue ( y1 );
    sbSouth->setValue ( y0 );
    sbWest->setValue  ( x0 );
    sbEast->setValue  ( x1 );

    resetProgressBars ();
    slotParameterUpdated ();
}
//-------------------------------------------------------------------------------
// All the data that can be selected, whatever the model.
//-------------------------------------------------------------------------------
void DialogLoadGRIB::createDataBoxes ()
{
    const auto add = [this] (DataGroup group, const char *code, const QString &setting,
                             const QString &label, bool wanted) {
        DataBox data;
        data.group   = group;
        data.code    = code;
        data.setting = setting;
        data.box     = new QCheckBox (label);
        data.wanted  = Util::getSetting (setting, wanted).toBool ();
        data.box->setEnabled (false);           // see updateDataBoxes()
        dataBoxes << data;
    };
    add (SURFACE, "W", "downloadWind", tr("Wind (10 m)"), true);
    add (SURFACE, "G", "downloadGUSTsfc", tr("Wind gust (surface)"), true);
    add (SURFACE, "P", "downloadPressure", tr("Mean sea level pressure"), true);
    add (SURFACE, "T", "downloadTemp", tr("Temperature (2 m)"), true);
    add (SURFACE, "I", "downloadIsotherm0", tr("Isotherm 0°C"), true);
    add (SURFACE, "c", "downloadCAPEsfc", tr("CAPE")+" ("+tr("surface")+")", true);
    add (SURFACE, "i", "downloadCINsfc", tr("CIN")+" ("+tr("surface")+")", true);
    add (SURFACE, "r", "downloadReflectivity", tr("Reflectivity")+" ("+tr("atmosphere")+")", true);
    add (SURFACE, "C", "downloadCloud", tr("Cloud cover")+" ("+tr("total")+")", true);
    add (SURFACE, "H", "downloadHumid", tr("Relative humidity (2 m)"), true);
    add (SURFACE, "R", "downloadRain", tr("Total precipitation"), true);
    add (SURFACE, "s", "downloadSnowCateg", tr("Snow (snowfall possible)"), true);
    add (SURFACE, "S", "downloadSnowDepth", tr("Snow (depth)"), true);
    add (SURFACE, "Z", "downloadFrzRainCateg", tr("Frozen rain (rainfall possible)"), true);

    // see GribProvider::moreData
    add (MORE, "weather", "downloadMore_weather", tr("Weather type"), false);
    add (MORE, "cloudlayers", "downloadMore_cloudlayers", tr("Low, middle and high clouds"), false);
    add (MORE, "ceiling", "downloadMore_ceiling", tr("Cloud ceiling"), false);
    add (MORE, "dew", "downloadMore_dew", tr("Dew point (2 m)"), false);
    add (MORE, "tminmax", "downloadMore_tminmax", tr("Minimum and maximum temperature"), false);
    add (MORE, "tground", "downloadMore_tground", tr("Surface temperature"), false);
    add (MORE, "sun", "downloadMore_sun", tr("Solar radiation"), false);
    add (MORE, "snowlimit", "downloadMore_snowlimit", tr("Snow limit"), false);
    add (MORE, "snowfall", "downloadMore_snowfall", tr("Snowfall (water)"), false);
    add (MORE, "graupel", "downloadMore_graupel", tr("Snow pellets (water)"), false);
    add (MORE, "lightning", "downloadMore_lightning", tr("Lightning potential"), false);
    add (MORE, "supercell", "downloadMore_supercell", tr("Supercells (index, updraft helicity)"), false);
    add (MORE, "shear", "downloadMore_shear", tr("Wind shear (0-6 km)"), false);
    add (MORE, "vapour", "downloadMore_vapour", tr("Water vapour (column)"), false);

    for (const char *level : { "1000", "925", "850", "700", "600",
                               "500", "400", "300", "250", "200" })
        add (ALTITUDE, level, QString ("downloadAltitudeData") + level,
             QString (level) + " " + tr("mb"), false);
    add (SOUNDING, "skewt", "downloadSkewtData", tr("Skewt-T"), false);

    // (the first name has always been written like this in the settings)
    add (WAVES, "sea", "downoadWaveSig", tr("Significant height"), false);
    add (WAVES, "swell", "downloadWaveSwell", tr("Swell"), false);
    add (WAVES, "windwaves", "downloadWaveWind", tr("Wind waves"), false);
    add (CURRENTS, "current", "downloadSeaCurrents",
         tr("Sea currents (from ECMWF, with any model)"), false);
}

//-------------------------------------------------------------------------------
// A list whose width does not follow its contents.
//-------------------------------------------------------------------------------
static QComboBox * newComboBox (int nbChars)
{
    QComboBox *box = new QComboBox;
    box->setSizeAdjustPolicy (QComboBox::AdjustToMinimumContentsLengthWithIcon);
    box->setMinimumContentsLength (nbChars);
    return box;
}

static QDoubleSpinBox * newDegreesBox (double limit)
{
    QDoubleSpinBox *box = new QDoubleSpinBox;
    box->setDecimals (2);
    box->setRange (-limit, limit);
    return box;
}

static void addTitle (QGridLayout *grid, const QString &text, int col)
{
    QLabel *label = new QLabel (text);
    label->setStyleSheet ("font-weight: bold; color: " + Util::titleColor ());
    grid->addWidget (label, 0, col, Qt::AlignRight);
}

//-------------------------------------------------------------------------------
QFrame *DialogLoadGRIB::createFrameButtonsZone(QWidget *parent)
{
    QFrame * frm = new QFrame(parent);
    QVBoxLayout  *lay = new QVBoxLayout(frm);
    lay->setContentsMargins (0,0,0,0);
    lay->setSpacing (3);

    //------------------------------------------------
    // Geographic area
    //------------------------------------------------
    sbSouth = newDegreesBox (90);
    sbNorth = newDegreesBox (90);
    sbWest  = newDegreesBox (360);
    sbEast  = newDegreesBox (360);
    chkCrop = new QCheckBox(tr("After the download, crop to this area in a new file"));
    chkCrop->setToolTip (tr("For the models whose server always gives the whole domain: ICON, ICON-EU, ICON-D2, ICON-2I, ECMWF, EWAM and CWAM.\nThe whole file is kept; the new one has only the selected area, and is the one opened."));
    chkCrop->setChecked (Util::getSetting("downloadCropToArea", false).toBool());

    QGridLayout *tgrid = new QGridLayout;
        tgrid->addWidget( new QLabel(tr("Latitude min :")), 0, 0, Qt::AlignRight);
        tgrid->addWidget( sbSouth, 0, 1);
        tgrid->addWidget( new QLabel(tr("Latitude max :")), 0, 2, Qt::AlignRight);
        tgrid->addWidget( sbNorth, 0, 3);
        tgrid->addWidget( new QLabel(tr("Longitude min :")), 1, 0, Qt::AlignRight);
        tgrid->addWidget( sbWest, 1, 1);
        tgrid->addWidget( new QLabel(tr("Longitude max :")), 1, 2, Qt::AlignRight);
        tgrid->addWidget( sbEast, 1, 3);
        tgrid->addWidget( chkCrop, 2, 0, 1, 4);
    lay->addLayout (tgrid);
    addSeparator (lay, 'H');

    //------------------------------------------------
    // Models
    //------------------------------------------------
    cbModel = new QComboBox;
    cbModel->addItem (tr("None"));
    cbModel->addItems (GribProvider::atmosphericModels ());
    cbModel->setMaxVisibleItems(15);
    cbWvModel = new QComboBox;
    cbWvModel->addItem (tr("None"));
    cbWvModel->addItems (GribProvider::waveModels ());

    tgrid = new QGridLayout;
        addTitle (tgrid, tr("Atmospheric Model :"), 0);
        tgrid->addWidget (cbModel, 0, 1);
        addTitle (tgrid, tr("Wave Model :"), 2);
        tgrid->addWidget (cbWvModel, 0, 3);
    lay->addLayout (tgrid);
    addSeparator (lay, 'H');

    //------------------------------------------------
    // Resolution, interval, period, run
    //------------------------------------------------
    cbResolution = newComboBox (5);
    cbInterval   = newComboBox (2);
    cbDays       = newComboBox (2);
    cbRunCycle   = newComboBox (qMax (tr("Last").size (), tr("12 hr").size ()));

    QHBoxLayout *tlay = new QHBoxLayout;
        tlay->addWidget( new QLabel(tr("Resolution:")));
        tlay->addWidget( cbResolution);
        tlay->addWidget( new QLabel(tr("°")));
        addSeparator (tlay, 'V');
        tlay->addWidget( new QLabel(tr("Interval:")));
        tlay->addWidget( cbInterval);
        tlay->addWidget( new QLabel(tr("hours")));
        addSeparator (tlay, 'V');
        tlay->addWidget( new QLabel(tr("Period:")));
        tlay->addWidget( cbDays);
        tlay->addWidget( new QLabel(tr("days")));
        addSeparator (tlay, 'V');
        tlay->addWidget( new QLabel(tr("Run cycle:")));
        tlay->addWidget( cbRunCycle);
    lay->addLayout (tlay);
    addSeparator (lay, 'H');

    //------------------------------------------------
    // Choice of weather data
    //------------------------------------------------
    createDataBoxes ();
    chkAltitude_All = new QCheckBox (tr("All"));
    chkMoreData_All = new QCheckBox (tr("All"));
    const auto addColumns = [] (QGridLayout *grid, const QList<QCheckBox *> &boxes,
                                int row) {
        const int nbrows = (int (boxes.size ()) + 1) / 2;
        for (int i=0; i < boxes.size(); i++)
            grid->addWidget (boxes.at(i), row + i%nbrows, i/nbrows, Qt::AlignLeft);
        return row + nbrows;
    };
    QTabWidget *tabWidget = new QTabWidget;
    lay->addWidget (tabWidget);
    //-------------------------------------------
    // Standard TAB
    //-------------------------------------------
    QWidget *tab = new QWidget;
    tgrid = new QGridLayout (tab);
    tgrid->setContentsMargins (4,2,4,2);
    tgrid->setSpacing (2);
    addColumns (tgrid, boxesOf (SURFACE), 0);
    tabWidget->addTab (tab, tr("Surface Data"));
    //-------------------------------------------
    // More data TAB
    //-------------------------------------------
    tab = new QWidget;
    tgrid = new QGridLayout (tab);
    tgrid->setContentsMargins (4,2,4,2);
    tgrid->setSpacing (2);
    tgrid->addWidget (new QLabel (
            tr("Published by ICON-EU and ICON-2I, not all of them by both models.")),
            0, 0, 1, 2);
    tgrid->addWidget (chkMoreData_All, addColumns (tgrid, boxesOf (MORE), 1), 0,
                      Qt::AlignLeft);
    tabWidget->addTab (tab, tr("More Data"));
    //-------------------------------------------
    // Altitude TAB
    //-------------------------------------------
    tab = new QWidget;
    QVBoxLayout *vlay = new QVBoxLayout (tab);
    vlay->addWidget (new QLabel (
            tr("Atmosphere: geopotential altitude, wind, temperature, theta-e, relative humidity.") 
            +"\n"+
            tr("Warning: Selecting this data significantly increases the size of the GRIB file.")
        ));
    tlay = new QHBoxLayout;
        tgrid = new QGridLayout;
        const QList<QCheckBox *> levels = boxesOf (ALTITUDE);
        for (int i=0; i < levels.size(); i++)
            tgrid->addWidget (levels.at(i), i/5, i%5);
        tlay->addLayout (tgrid);
        addSeparator (tlay, 'V');
        tlay->addWidget (chkAltitude_All);
        addSeparator (tlay, 'V');
        for (QCheckBox *box : boxesOf (SOUNDING))
            tlay->addWidget (box);
    vlay->addLayout (tlay);
    tabWidget->addTab (tab, tr("Altitude Data"));
    //-------------------------------------------
    // Waves TAB
    //-------------------------------------------
    tab = new QWidget;
    vlay = new QVBoxLayout (tab);
    vlay->setContentsMargins (4,2,4,2);
    vlay->setSpacing (1);
    for (QCheckBox *box : boxesOf (WAVES))
        vlay->addWidget (box);
    vlay->addSpacing (6);
    for (QCheckBox *box : boxesOf (CURRENTS)) {
        box->setToolTip (tr("Speed and direction at the surface, every 3 hours, for the selected area.\nThe grid is of about 25 km: good offshore, too coarse for the straits and along the coast."));
        vlay->addWidget (box);
    }
    tabWidget->addTab (tab, tr("Waves and Currents"));

    //------------------------------------------------
    // Summary of the request: run, size and notes. A longer text scrolls, it
    // does not change the window; a taller window shows more of it.
    //------------------------------------------------
    lbSummary = new QLabel;
    lbSummary->setWordWrap (true);
    lbSummary->setTextFormat (Qt::RichText);
    lbSummary->setAlignment (Qt::AlignLeft | Qt::AlignTop);
    lbSummary->setMargin (3);
    QScrollArea *area = new QScrollArea;
    area->setWidget (lbSummary);
    area->setWidgetResizable (true);
    area->setHorizontalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
    area->setMinimumHeight (lbSummary->fontMetrics ().lineSpacing () * SUMMARY_MIN_LINES
                            + 2*(lbSummary->margin () + area->frameWidth ()));
    lay->addWidget (area, 1);

    //------------------------------------------------
    // Two bars: overall progress counts files, the lower one tracks the bytes
    // of the file currently in flight.
    //------------------------------------------------
    progressBar = new QProgressBar();
    progressBarOverall = new QProgressBar();
    resetProgressBars ();
    tgrid = new QGridLayout;
        tgrid->addWidget (new QLabel (tr("Overall :")),  0, 0, Qt::AlignRight);
        tgrid->addWidget (progressBarOverall,            0, 1);
        tgrid->addWidget (new QLabel (tr("This file :")), 1, 0, Qt::AlignRight);
        tgrid->addWidget (progressBar,                   1, 1);
    lay->addLayout (tgrid);
    labelMsg = new QLabel();
    labelMsg->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Fixed);
    labelMsg->setFixedHeight (labelMsg->fontMetrics ().lineSpacing () + 4);
    lay->addWidget( labelMsg );
    addSeparator (lay, 'H');

    //------------------------------------------------
    btOK           = new QPushButton(tr("Download"));
    btAvailability = new QPushButton(tr("Availability"));
    btAvailability->setToolTip (tr("Which runs of each model can be downloaded now, and when the next ones arrive"));
    btProxy        = new QPushButton(tr("Connection"));
    btApiKeys      = new QPushButton(tr("API keys..."));
    btCancel       = new QPushButton(tr("Stop"));
    const int width = btCancel->sizeHint ().width ();
    btCancel->setText (tr("Cancel"));
    btCancel->setMinimumWidth (qMax (width, btCancel->sizeHint ().width ()));
    tlay = new QHBoxLayout;
    for (QPushButton *button : { btOK, btAvailability, btProxy, btApiKeys, btCancel })
        tlay->addWidget (button);
    lay->addLayout (tlay);

    readSettings ();
    return frm;
}
//----------------------------------------------------------------------------
void DialogLoadGRIB::addSeparator (QLayout *layout, char orientation)
{
    QFrame *ftmp = newSeparator (orientation);
    layout->addWidget(ftmp);
}
//----------------------------------------------------------------------------
QFrame *DialogLoadGRIB::newSeparator (char orientation)
{
    QFrame *ftmp = new QFrame ();
    if (orientation == 'H') {
        ftmp->setFrameShape(QFrame::HLine);
    }
    else {
        ftmp->setFrameShape(QFrame::VLine);
    }
    ftmp->setStyleSheet ("color:#AAAAAA");
    return ftmp;
}
