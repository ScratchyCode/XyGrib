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
#include <QMessageBox>
#include <QProgressDialog>
#include <QSaveFile>
#include <QTabWidget>

#include "DialogLoadGRIB.h"
#include "DialogProxy.h"
#include "DialogApiKeys.h"
#include "GribCropper.h"
#include "Util.h"

DialogLoadGRIB *globalDial;

// Tab "More data", in this order. Codes: see GribProvider::moreData().
static const struct { const char *code; const char *label; } moreDataLabels [] = {
    { "weather",     QT_TRANSLATE_NOOP("DialogLoadGRIB", "Weather type") },
    { "cloudlayers", QT_TRANSLATE_NOOP("DialogLoadGRIB", "Low, middle and high clouds") },
    { "ceiling",     QT_TRANSLATE_NOOP("DialogLoadGRIB", "Cloud ceiling") },
    { "dew",         QT_TRANSLATE_NOOP("DialogLoadGRIB", "Dew point (2 m)") },
    { "tminmax",     QT_TRANSLATE_NOOP("DialogLoadGRIB", "Minimum and maximum temperature") },
    { "tground",     QT_TRANSLATE_NOOP("DialogLoadGRIB", "Surface temperature") },
    { "sun",         QT_TRANSLATE_NOOP("DialogLoadGRIB", "Solar radiation") },
    { "snowlimit",   QT_TRANSLATE_NOOP("DialogLoadGRIB", "Snow limit") },
    { "snowfall",    QT_TRANSLATE_NOOP("DialogLoadGRIB", "Snowfall (water)") },
    { "graupel",     QT_TRANSLATE_NOOP("DialogLoadGRIB", "Snow pellets (water)") },
    { "lightning",   QT_TRANSLATE_NOOP("DialogLoadGRIB", "Lightning potential") },
    { "supercell",   QT_TRANSLATE_NOOP("DialogLoadGRIB", "Supercells (index, updraft helicity)") },
    { "shear",       QT_TRANSLATE_NOOP("DialogLoadGRIB", "Wind shear (0-6 km)") },
    { "vapour",      QT_TRANSLATE_NOOP("DialogLoadGRIB", "Water vapour (column)") },
};

//-------------------------------------------------------------------------------
QString DialogLoadGRIB::getFile (QNetworkAccessManager *netManager, QWidget *parent,
                        double x0, double y0, double x1, double y1)
{
    if (!globalDial)
    {
        qDebug() << "creating first globalDial";
        globalDial = new DialogLoadGRIB(netManager,parent);
        globalDial->slotAtmModelSettings();
        globalDial->slotWaveModelSettings();
    }
    globalDial->setZone (x0, y0, x1, y1);
    globalDial->savedFileName = "";     // of the previous download
    globalDial->exec ();
    globalDial->saveParametersSettings ();
    if (globalDial->savedFileName != "" && globalDial->wholeDomain
                                        && globalDial->chkCrop->isChecked ())
        return globalDial->cropSavedFile (parent);
    return globalDial->savedFileName;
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
    wholeDomain = false;
    setWindowTitle(tr("Download - GRIB"));
    loadInProgress = false;
    QFrame * frameButtonsZone = createFrameButtonsZone(this);

    rain  = true;
    cloud = true;
    pressure = true;
    wind  = true;
    temp  = true;
    humid = true;
    isotherm0 = true;
//    tempMin = true;
//    tempMax = true;
    snowDepth = true;
    snowCateg = true;
    CAPEsfc = true;
    CINsfc = true;
    reflectivity = true;
    GUSTsfc = true;
//    SUNSDsfc = false;

    QGridLayout  *lay = new QGridLayout(this);
    assert(lay);
    lay->addWidget( frameButtonsZone,1,0, Qt::AlignLeft);
    connect(this, SIGNAL(finished(int)), this, SLOT(slotFinished(int)));

    connect(btCancel, SIGNAL(clicked()), this, SLOT(slotBtCancel()));
    connect(btOK, SIGNAL(clicked()), this, SLOT(slotBtOK()));
    connect(btProxy, SIGNAL(clicked()), this, SLOT(slotBtProxy()));
    connect(btApiKeys, SIGNAL(clicked()), this, SLOT(slotBtApiKeys()));

    //------------------------------------------------------
    connect(sbNorth, SIGNAL(valueChanged(double)), this,  SLOT(slotParameterUpdated()));
    connect(sbSouth, SIGNAL(valueChanged(double)), this,  SLOT(slotParameterUpdated()));
    connect(sbWest, SIGNAL(valueChanged(double)), this,  SLOT(slotParameterUpdated()));
    connect(sbEast, SIGNAL(valueChanged(double)), this,  SLOT(slotParameterUpdated()));
    connect(chkCrop, SIGNAL(stateChanged(int)), this,  SLOT(slotParameterUpdated()));

    connect(cbModel, SIGNAL(activated(int)), this,  SLOT(slotAtmModelSettings()));
    connect(cbWvModel, SIGNAL(activated(int)), this,  SLOT(slotWaveModelSettings()));

    connect(cbResolution, SIGNAL(activated(int)), this,  SLOT(slotParameterUpdated()));
    connect(cbInterval, SIGNAL(activated(int)), this,  SLOT(slotParameterUpdated()));
    connect(cbDays, SIGNAL(activated(int)), this,  SLOT(slotParameterUpdated()));
    connect(cbRunCycle, SIGNAL(activated(int)), this,  SLOT(slotParameterUpdated()));
    
    connect(chkWind, SIGNAL(stateChanged(int)), 	this,  SLOT(slotParameterUpdated()));
    connect(chkPressure, SIGNAL(stateChanged(int)), this,  SLOT(slotParameterUpdated()));
    connect(chkRain, SIGNAL(stateChanged(int)), 	this,  SLOT(slotParameterUpdated()));
    connect(chkCloud, SIGNAL(stateChanged(int)), 	this,  SLOT(slotParameterUpdated()));
    connect(chkTemp, SIGNAL(stateChanged(int)), 	this,  SLOT(slotParameterUpdated()));
    connect(chkHumid, SIGNAL(stateChanged(int)), 	this,  SLOT(slotParameterUpdated()));
    connect(chkIsotherm0, SIGNAL(stateChanged(int)), this,  SLOT(slotParameterUpdated()));
                
//    connect(chkTempMin, SIGNAL(stateChanged(int)), 	this, SLOT(slotParameterUpdated()));
//    connect(chkTempMax, SIGNAL(stateChanged(int)), 	this, SLOT(slotParameterUpdated()));
    connect(chkSnowCateg, SIGNAL(stateChanged(int)), 	this, SLOT(slotParameterUpdated()));
    connect(chkFrzRainCateg, SIGNAL(stateChanged(int)), this, SLOT(slotParameterUpdated()));
    connect(chkSnowDepth, SIGNAL(stateChanged(int)), 	this, SLOT(slotParameterUpdated()));
    connect(chkCAPEsfc, SIGNAL(stateChanged(int)), 	this, SLOT(slotParameterUpdated()));
    connect(chkCINsfc, SIGNAL(stateChanged(int)), 	this, SLOT(slotParameterUpdated()));
    connect(chkReflectivity, SIGNAL(stateChanged(int)), 	this, SLOT(slotParameterUpdated()));
    connect(chkGUSTsfc, SIGNAL(stateChanged(int)), 	this, SLOT(slotParameterUpdated()));
    
    connect(chkAltitude_All, SIGNAL(clicked()), this, SLOT(slotAltitude_All()));
    for (QCheckBox *box : altitudeBoxes)
        connect(box, SIGNAL(stateChanged(int)), this, SLOT(slotAltSelections()));
    connect(chkAltitude_SkewT, SIGNAL(stateChanged(int)), this, SLOT(slotAltSkew()));

    connect(chkMoreData_All, SIGNAL(clicked()), this, SLOT(slotMoreData_All()));
    for (const MoreData &data : moreData)
        connect(data.box, SIGNAL(stateChanged(int)), this, SLOT(slotParameterUpdated()));
    
    connect(chkWaveSig, SIGNAL(stateChanged(int)),this, SLOT(slotParameterUpdated()));
    connect(chkWaveSwell, SIGNAL(stateChanged(int)),this, SLOT(slotParameterUpdated()));
    connect(chkWaveWind, SIGNAL(stateChanged(int)),this, SLOT(slotParameterUpdated()));
}
//-------------------------------------------------------------------------------
void DialogLoadGRIB::slotAltitude_All ()
{
    const bool check = chkAltitude_All->isChecked ();
    for (QCheckBox *box : altitudeBoxes)
        box->setChecked (check && box->isEnabled ());
}
//-------------------------------------------------------------------------------
void DialogLoadGRIB::slotMoreData_All ()
{
    const bool check = chkMoreData_All->isChecked ();
    for (const MoreData &data : moreData)
        data.box->setChecked (check && data.box->isEnabled ());
}
//-------------------------------------------------------------------------------
// Offers the data of the selected model, with the choice made for them before.
void DialogLoadGRIB::updateMoreData ()
{
    const QStringList available = FileLoaderGRIB::moreData (cbModel->currentText ());
    for (MoreData &data : moreData) {
        if (data.box->isEnabled ())
            data.wanted = data.box->isChecked ();
        const bool enable = available.contains (data.code);
        const bool wanted = data.wanted;
        data.box->setEnabled (enable);
        data.box->setChecked (enable && wanted);
    }
    chkMoreData_All->setEnabled (! available.isEmpty ());
}
//-------------------------------------------------------------------------------
void DialogLoadGRIB::slotAltSelections()
// individual altitude selection boxes need to be mutually exclusive
// with skewt selection box
{
    for (QCheckBox *box : altitudeBoxes) {
        if (box->isChecked())
            chkAltitude_SkewT->setChecked(false);
    }
    slotParameterUpdated();

}
void DialogLoadGRIB::slotAltSkew()
// individual altitude selection boxes need to be mutually exclusive
// with skewt selection box
{
    if (chkAltitude_SkewT->isChecked())
    {
        for (QCheckBox *box : altitudeBoxes)
            box->setChecked(false);
    }
    slotParameterUpdated();

}

//-------------------------------------------------------------------------------
DialogLoadGRIB::~DialogLoadGRIB() = default;

//----------------------------------------------------
void DialogLoadGRIB::slotGribMessage(const QString& msg)
{
    labelMsg->setText(msg);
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
    btOK->setEnabled(true);
    resetProgressBars();
}

//----------------------------------------------------
void DialogLoadGRIB::slotGribLoadError (const QString& error)
{
    setCursor(oldcursor);
    if (! loadInProgress)
        return;
    QString s;
    QMessageBox::critical (this,
                    tr("Error"),
                    tr("Error: ") + error );
    
    endDownload ();
    labelMsg->setText("");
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
    h.insert("downloadIndModel", cbModel->currentIndex());
    h.insert("downloadIndWaveModel", cbWvModel->currentIndex());

    h.insert("downloadIndResolution", cbResolution->currentIndex());
    h.insert("downloadIndInterval",  cbInterval->currentIndex());
    h.insert("downloadIndNbDays",  cbDays->currentIndex());
    h.insert("downloadRunCycle",  cbRunCycle->itemData(cbRunCycle->currentIndex()));
    
    h.insert("downloadWind",  wind);
    h.insert("downloadPressure", pressure);
    h.insert("downloadRain",  rain);
    h.insert("downloadCloud", cloud);
    h.insert("downloadTemp",  temp);
    h.insert("downloadHumid", humid);
    h.insert("downloadIsotherm0", isotherm0);
    
//	Util::setSetting("downloadTempMin",  tempMin);
//	Util::setSetting("downloadTempMax",  tempMax);
    h.insert("downloadSnowDepth", snowDepth);
    h.insert("downloadSnowCateg", snowCateg);
    h.insert("downloadFrzRainCateg", frzRainCateg);
    h.insert("downloadCAPEsfc", CAPEsfc);
    h.insert("downloadCINsfc", CINsfc);
    h.insert("downloadReflectivity", reflectivity);
    h.insert("downloadGUSTsfc", GUSTsfc);
//	Util::setSetting("downloadSUNSDsfc", SUNSDsfc);
    
    h.insert("downloadAltitudeData200",  chkAltitude200->isChecked());
    h.insert("downloadAltitudeData250",  chkAltitude250->isChecked());
    h.insert("downloadAltitudeData300",  chkAltitude300->isChecked());
    h.insert("downloadAltitudeData400",  chkAltitude400->isChecked());
    h.insert("downloadAltitudeData500",  chkAltitude500->isChecked());
    h.insert("downloadAltitudeData600",  chkAltitude600->isChecked());
    h.insert("downloadAltitudeData700",  chkAltitude700->isChecked());
    h.insert("downloadAltitudeData850",  chkAltitude850->isChecked());
    h.insert("downloadAltitudeData925",  chkAltitude925->isChecked());
    h.insert("downloadAltitudeData1000",  chkAltitude1000->isChecked());
    h.insert("downloadSkewtData",  chkAltitude_SkewT->isChecked());

    for (const MoreData &data : moreData)
        h.insert("downloadMore_"+data.code,
                 data.box->isEnabled() ? data.box->isChecked() : data.wanted);
    
    h.insert("downoadWaveSig",  chkWaveSig->isChecked());
    h.insert("downloadWaveSwell",  chkWaveSwell->isChecked());
    h.insert("downloadWaveWind",  chkWaveWind->isChecked());
    Util::setSettings(h);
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

//    DBG("Language is: %d", l.language());
//    DBG("Dialog ymax etc are set to: %f,%f   %f,%f", xmin, ymin, xmax, ymax);

    if (cbModel->currentIndex() == 0)
        atmosphericModel = "None";
    else
        atmosphericModel = cbModel->currentText();

    if (cbWvModel->currentIndex() == 0)
        waveModel = "None";
    else
        waveModel = cbWvModel->currentText();

    resolution = cbResolution->currentText().toDouble();
//    DBG("Resolution is: %d", resolution);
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
//    DBG("Dialog ymax etc after manipulations: %f,%f   %f,%f", xmin, ymin, xmax, ymax);

    wind     = chkWind->isChecked();
    pressure = chkPressure->isChecked();
    rain     = chkRain->isChecked();
    cloud    = chkCloud->isChecked();
    temp     = chkTemp->isChecked();
    humid    = chkHumid->isChecked();
    isotherm0    = chkIsotherm0->isChecked();
    
//    tempMin     = chkTempMin->isChecked();
//    tempMax     = chkTempMax->isChecked();
    snowDepth   = chkSnowDepth->isChecked();
    snowCateg   = chkSnowCateg->isChecked();
    frzRainCateg = chkFrzRainCateg->isChecked();
    CAPEsfc      = chkCAPEsfc->isChecked();
    CINsfc      = chkCINsfc->isChecked();
    reflectivity      = chkReflectivity->isChecked();
    GUSTsfc      = chkGUSTsfc->isChecked();
//    SUNSDsfc     = chkSUNSDsfc->isChecked();
    
    
}

//-------------------------------------------------------------------------------
// The choices of the dialog, for the providers (codes: see GribRequestParams).
//-------------------------------------------------------------------------------
GribRequestParams DialogLoadGRIB::requestParams () const
{
    GribRequestParams p;
    p.model      = atmosphericModel;
    p.waveModel  = waveModel;
    p.cycle      = cycle;
    p.x0 = xmin;  p.x1 = xmax;
    p.y0 = ymin;  p.y1 = ymax;
    p.resolution = resolution;
    p.interval   = interval;
    p.days       = days;

    const auto addAtm = [&p] (bool selected, const QString &code) {
        if (selected)
            p.atmParams << code;
    };
    addAtm (wind,         "W");
    addAtm (pressure,     "P");
    addAtm (rain,         "R");
    addAtm (cloud,        "C");
    addAtm (temp,         "T");
    addAtm (humid,        "H");
    addAtm (isotherm0,    "I");
    addAtm (snowDepth,    "S");
    addAtm (snowCateg,    "s");
    addAtm (frzRainCateg, "Z");
    addAtm (CAPEsfc,      "c");
    addAtm (CINsfc,       "i");
    addAtm (reflectivity, "r");
    addAtm (GUSTsfc,      "G");
    addAtm (chkAltitude200->isChecked(),  "2");
    addAtm (chkAltitude250->isChecked(),  "250");
    addAtm (chkAltitude300->isChecked(),  "3");
    addAtm (chkAltitude400->isChecked(),  "4");
    addAtm (chkAltitude500->isChecked(),  "5");
    addAtm (chkAltitude600->isChecked(),  "6");
    addAtm (chkAltitude700->isChecked(),  "7");
    addAtm (chkAltitude850->isChecked(),  "8");
    addAtm (chkAltitude925->isChecked(),  "9");
    addAtm (chkAltitude1000->isChecked(), "1000");
    addAtm (chkAltitude_SkewT->isChecked(), "skewt");
    for (const MoreData &data : moreData)
        addAtm (data.box->isChecked(), data.code);

    if (chkWaveSig->isChecked())    p.waveParams << "s";
    if (chkWaveSwell->isChecked())  p.waveParams << "H" << "D" << "P";
    if (chkWaveWind->isChecked())   p.waveParams << "h" << "d" << "p";
    return p;
}

//-------------------------------------------------------------------------------
// Native unstructured grids and global files can't be cropped on the server:
// the whole domain is downloaded.
//-------------------------------------------------------------------------------
bool DialogLoadGRIB::serverIgnoresArea () const
{
    return (atmosphericModel != "None"
                && ! FileLoaderGRIB::atmModelSupportsCrop (atmosphericModel))
        || (waveModel != "None"
                && ! FileLoaderGRIB::waveModelSupportsCrop (waveModel));
}

//-------------------------------------------------------------------------------
// sets allowed meta data values in dialog and activates relevent parameter choices
//-------------------------------------------------------------------------------
// Shows the source-specific note for the selected atmospheric model. DWD
// throttles long-running ICON downloads server-side (~320 kbit/s after a
// while); research in 2026-12 found no unthrottled GRIB mirror of ICON to
// offer instead (see SVILUPPO.md), so the note is the honest answer.
//-------------------------------------------------------------------------------
void DialogLoadGRIB::updateSourceNote ()
{
    if (! lblSourceNote)
        return;
    const QString m = cbModel->currentText ();
    const bool dwdIcon = (m == "ICON" || m == "ICON-EU" || m == "ICON-D2");
    const bool icon2i  = (m == "ICON-2I");
    lblSourceNote->setVisible (dwdIcon || icon2i);
    if (icon2i)
        lblSourceNote->setText (tr("Note: ItaliaMeteo publishes one file of about 85 MB, with the whole area and every hour to +72 h, for each parameter and level; an altitude level takes five of them. They are downloaded whole, then only the days and the interval selected here are kept."));
    else if (dwdIcon)
        lblSourceNote->setText (tr("Note: DWD throttles ICON downloads to about 320 kbit/s after a while, and serves ICON as whole-grid files (no server-side cropping), so downloads always fetch the full grid for the selected parameters - many parameters or long horizons simply take longer. The box under the area makes a second file with the area only, once the download is over."));
}

//-------------------------------------------------------------------------------
void DialogLoadGRIB::slotAtmModelSettings()
{
    updateSourceNote ();
    QString amod = cbModel->currentText();
    int ind = 0;

    cbInterval->setEnabled(true);
    cbResolution->setEnabled(true);
    if (amod == "GFS")
    {
        // set res, days, cyc options

        cbResolution->clear();
        cbResolution->addItems(QStringList()<< "0.25"<< "0.5" << "1.0");
        cbDays->clear();
        cbDays->addItems(QStringList()<< "1"<<"2"<<"3"<<"4"<<"5"<<"6"<<"7"<<"8"<<"9"<<"10");
        ind = Util::getSetting("downloadIndNbDays", 9).toInt();
        ind = Util::inRange(ind, 0, cbDays->count()-1);
        cbDays->setCurrentIndex(ind);
        ind = 0;
        cbInterval->clear();
        cbInterval->addItems(QStringList()<< "3"<<"6"<<"12");
        cbInterval->setMinimumWidth (0);
        ind = Util::getSetting("downloadIndInterval", 0).toInt();
        if (ind == 24 || ind == 1) ind = 3;
        ind = Util::inRange(ind, 0, cbInterval->count()-1);
        cbInterval->setCurrentIndex(ind);
        ind = 0;
        cbRunCycle->clear();
        cbRunCycle->insertItem (ind++, tr("Last"), "last");
        cbRunCycle->insertItem (ind++, tr("0 hr"), "00");
        cbRunCycle->insertItem (ind++, tr("6 hr"), "06");
        cbRunCycle->insertItem (ind++, tr("12 hr"), "12");
        cbRunCycle->insertItem (ind++, tr("18 hr"), "18");

        // reactivate parameters that may have been disabled
        chkWind->setEnabled(true);
        chkGUSTsfc->setEnabled(true);
        chkPressure->setEnabled(true);
        chkTemp->setEnabled(true);
        chkIsotherm0->setEnabled(true);
        chkCAPEsfc->setEnabled(true);
        chkCINsfc->setEnabled(true);
        chkReflectivity->setEnabled(true);
        chkCloud->setEnabled(true);
        chkHumid->setEnabled(true);
        chkRain->setEnabled(true);
        chkSnowCateg->setEnabled(true);
        chkSnowDepth->setEnabled(true);
        chkFrzRainCateg->setEnabled(true);

        chkAltitude200->setEnabled(true);
        chkAltitude300->setEnabled(true);
        chkAltitude400->setEnabled(true);
        chkAltitude500->setEnabled(true);
        chkAltitude600->setEnabled(true);
        chkAltitude700->setEnabled(true);
        chkAltitude850->setEnabled(true);
        chkAltitude925->setEnabled(true);

        chkAltitude_All->setEnabled(true);
        chkAltitude_SkewT->setEnabled(true);

        // deactivate unvalid parameters
    }
    else if (amod == "ICON")
    {
        cbResolution->clear();
        cbResolution->addItem("0.125");
        cbResolution->setEnabled(false);
        cbDays->clear();
        cbDays->addItems(QStringList()<< "1"<<"2"<<"3"<<"4"<<"5"<<"6"<<"7"<<"8"<<"9"<<"10");
        ind = Util::getSetting("downloadIndNbDays", 7).toInt();
        ind = Util::inRange(ind, 0, cbDays->count()-1);
        cbDays->setCurrentIndex(ind);
        ind = 0;
        cbInterval->clear();
        cbInterval->addItems(QStringList()<< "3"<<"6"<<"12");
        cbInterval->setMinimumWidth (0);
        ind = Util::getSetting("downloadIndInterval", 0).toInt();
        if (ind == 24 || ind == 1) ind = 3;
        ind = Util::inRange(ind, 0, cbInterval->count()-1);
        cbInterval->setCurrentIndex(ind);
        ind = 0;
        cbRunCycle->clear();
        cbRunCycle->insertItem (ind++, tr("Last"), "last");
        cbRunCycle->insertItem (ind++, tr("0 hr"), "00");
        cbRunCycle->insertItem (ind++, tr("6 hr"), "06");
        cbRunCycle->insertItem (ind++, tr("12 hr"), "12");
        cbRunCycle->insertItem (ind++, tr("18 hr"), "18");

        // activate what might have been off
        chkWind->setEnabled(true);
        chkGUSTsfc->setEnabled(true);
        chkPressure->setEnabled(true);
        chkTemp->setEnabled(true);
        chkIsotherm0->setEnabled(true);
        chkCAPEsfc->setEnabled(true);
        chkCloud->setEnabled(true);
        chkHumid->setEnabled(true);
        chkRain->setEnabled(true);
        chkSnowDepth->setEnabled(true);

        chkAltitude300->setEnabled(true);
        chkAltitude500->setEnabled(true);
        chkAltitude700->setEnabled(true);
        chkAltitude850->setEnabled(true);

        chkAltitude_All->setEnabled(true);
        chkAltitude_SkewT->setEnabled(true);


        // deactivate unvalid parameters
        chkSnowCateg->setEnabled(false); chkSnowCateg->setChecked(false);
        chkFrzRainCateg->setEnabled(false); chkFrzRainCateg->setChecked(false);
        chkCINsfc->setEnabled(false); chkCINsfc->setChecked(false);
        chkReflectivity->setEnabled(false); chkReflectivity->setChecked(false);
        chkAltitude200->setEnabled(false); chkAltitude200->setChecked(false);
        chkAltitude400->setEnabled(false); chkAltitude400->setChecked(false);
        chkAltitude600->setEnabled(false); chkAltitude600->setChecked(false);
        chkAltitude925->setEnabled(false); chkAltitude925->setChecked(false);

    }
    else if (amod == "Arpege")
    {
        cbResolution->clear();
        cbResolution->addItem("0.25");
        cbResolution->setEnabled(false);
        cbDays->clear();
        cbDays->addItems(QStringList()<< "1"<<"2"<<"3"<<"4");
        ind = Util::getSetting("downloadIndNbDays", 3).toInt();
        ind = Util::inRange(ind, 0, cbDays->count()-1);
        cbDays->setCurrentIndex(ind);
        ind = 0;
        cbInterval->clear();
        cbInterval->addItems(QStringList()<< "3"<<"6"<<"12");
        cbInterval->setMinimumWidth (0);
        ind = Util::getSetting("downloadIndInterval", 0).toInt();
        if (ind == 24 || ind == 1) ind = 3;
        ind = Util::inRange(ind, 0, cbInterval->count()-1);
        cbInterval->setCurrentIndex(ind);
        ind = 0;
        cbRunCycle->clear();
        cbRunCycle->insertItem (ind++, tr("Last"), "last");
        cbRunCycle->insertItem (ind++, tr("0 hr"), "00");
        cbRunCycle->insertItem (ind++, tr("12 hr"), "12");

        // reactivate what might have been off
        chkWind->setEnabled(true);
        chkGUSTsfc->setEnabled(true);
        chkPressure->setEnabled(true);
        chkTemp->setEnabled(true);
        chkCAPEsfc->setEnabled(true);
        chkCloud->setEnabled(true);
        chkHumid->setEnabled(true);
        chkRain->setEnabled(true);

        chkAltitude200->setEnabled(true);
        chkAltitude300->setEnabled(true);
        chkAltitude400->setEnabled(true);
        chkAltitude500->setEnabled(true);
        chkAltitude600->setEnabled(true);
        chkAltitude700->setEnabled(true);
        chkAltitude850->setEnabled(true);
        chkAltitude925->setEnabled(true);

        chkAltitude_All->setEnabled(true);
        chkAltitude_SkewT->setEnabled(true);

        // deactivate unvalid parameters
        chkSnowCateg->setEnabled(false); chkSnowCateg->setChecked(false);
        chkFrzRainCateg->setEnabled(false); chkFrzRainCateg->setChecked(false);
        chkCINsfc->setEnabled(false); chkCINsfc->setChecked(false);
        chkReflectivity->setEnabled(false); chkReflectivity->setChecked(false);
        chkIsotherm0->setEnabled(false); chkIsotherm0->setChecked(false);
        chkSnowDepth->setEnabled(false); chkSnowDepth->setChecked(false);

    }

    else if (amod == "ECMWF")
    {
        // ECMWF open data: IFS 0.25 deg, runs 00/06/12/18Z. 00/12Z publish
        // 3-hourly steps to +144 h then 6-hourly to +360 h; 06/18Z stop at
        // +144 h - later steps 404 and are skipped by the loader.
        cbResolution->clear();
        cbResolution->addItem("0.25");
        cbResolution->setEnabled(false);
        cbDays->clear();
        cbDays->addItems(QStringList()<<"1"<<"2"<<"3"<<"4"<<"5"<<"6"<<"7"<<"8"<<"9"<<"10");
        ind = Util::getSetting("downloadIndNbDays", 3).toInt();
        ind = Util::inRange(ind, 0, cbDays->count()-1);
        cbDays->setCurrentIndex(ind);
        ind = 0;
        cbInterval->clear();
        cbInterval->addItems(QStringList()<<"3"<<"6"<<"12"<<"24");
        cbInterval->setMinimumWidth (0);
        ind = Util::getSetting("downloadIndInterval", 0).toInt();
        ind = Util::inRange(ind, 0, cbInterval->count()-1);
        cbInterval->setCurrentIndex(ind);
        ind = 0;
        cbRunCycle->clear();
        cbRunCycle->insertItem (ind++, tr("Last"), "last");
        cbRunCycle->insertItem (ind++, tr("0 hr"), "00");
        cbRunCycle->insertItem (ind++, tr("6 hr"), "06");
        cbRunCycle->insertItem (ind++, tr("12 hr"), "12");
        cbRunCycle->insertItem (ind++, tr("18 hr"), "18");

        // reactivate parameters that may have been disabled
        chkWind->setEnabled(true);
        chkGUSTsfc->setEnabled(true);
        chkPressure->setEnabled(true);
        chkTemp->setEnabled(true);
        chkCAPEsfc->setEnabled(true);
        chkCloud->setEnabled(true);
        chkHumid->setEnabled(true);
        chkRain->setEnabled(true);
        chkSnowDepth->setEnabled(true);

        chkAltitude200->setEnabled(true);
        chkAltitude300->setEnabled(true);
        chkAltitude400->setEnabled(true);
        chkAltitude500->setEnabled(true);
        chkAltitude600->setEnabled(true);
        chkAltitude700->setEnabled(true);
        chkAltitude850->setEnabled(true);
        chkAltitude925->setEnabled(true);

        chkAltitude_All->setEnabled(true);
        chkAltitude_SkewT->setEnabled(true);

        // deactivate unvalid parameters (no open-data equivalent)
        chkSnowCateg->setEnabled(false); chkSnowCateg->setChecked(false);
        chkFrzRainCateg->setEnabled(false); chkFrzRainCateg->setChecked(false);
        chkCINsfc->setEnabled(false); chkCINsfc->setChecked(false);
        chkReflectivity->setEnabled(false); chkReflectivity->setChecked(false);
        chkIsotherm0->setEnabled(false); chkIsotherm0->setChecked(false);

    }
    else if (amod == "NAM CONUS")
    {
        // set res, days, cyc options

        cbResolution->clear();
        cbResolution->addItems(QStringList()<< "0.11");
        cbResolution->setEnabled(false);
        cbDays->clear();
        cbDays->addItems(QStringList()<< "1"<<"2");
        ind = Util::getSetting("downloadIndNbDays", 1).toInt();
        ind = Util::inRange(ind, 0, cbDays->count()-1);
        cbDays->setCurrentIndex(ind);
        ind = 0;
        cbInterval->clear();
        cbInterval->addItems(QStringList()<<"1"<<"3"<<"6"<<"12");
        cbInterval->setMinimumWidth (0);
        ind = Util::getSetting("downloadIndInterval", 0).toInt();
        if (ind == 24) ind = 1;
        ind = Util::inRange(ind, 0, cbInterval->count()-1);
        cbInterval->setCurrentIndex(ind);
        ind = 0;
        cbRunCycle->clear();
        cbRunCycle->insertItem (ind++, tr("Last"), "last");
        cbRunCycle->insertItem (ind++, tr("0 hr"), "00");
        cbRunCycle->insertItem (ind++, tr("6 hr"), "06");
        cbRunCycle->insertItem (ind++, tr("12 hr"), "12");
        cbRunCycle->insertItem (ind++, tr("18 hr"), "18");

        // reactivate parameters that may have been disabled
        chkWind->setEnabled(true);
        chkGUSTsfc->setEnabled(true);
        chkPressure->setEnabled(true);
        chkTemp->setEnabled(true);
        chkCAPEsfc->setEnabled(true);
        chkCINsfc->setEnabled(true);
        chkReflectivity->setEnabled(true);
        chkCloud->setEnabled(true);
        chkHumid->setEnabled(true);
        chkRain->setEnabled(true);
        chkSnowDepth->setEnabled(true);

        chkAltitude200->setEnabled(true);
        chkAltitude300->setEnabled(true);
        chkAltitude400->setEnabled(true);
        chkAltitude500->setEnabled(true);
        chkAltitude600->setEnabled(true);
        chkAltitude700->setEnabled(true);
        chkAltitude850->setEnabled(true);
        chkAltitude925->setEnabled(true);

        chkAltitude_All->setEnabled(true);
        chkAltitude_SkewT->setEnabled(true);

        // deactivate unvalid parameters
        chkSnowCateg->setEnabled(false); chkSnowCateg->setChecked(false);
        chkFrzRainCateg->setEnabled(false); chkFrzRainCateg->setChecked(false);
        chkIsotherm0->setEnabled(false); chkIsotherm0->setChecked(false);

        chkAltitude200->setEnabled(false); chkAltitude200->setChecked(false);
        chkAltitude300->setEnabled(false); chkAltitude300->setChecked(false);
        chkAltitude400->setEnabled(false); chkAltitude400->setChecked(false);
        chkAltitude500->setEnabled(false); chkAltitude500->setChecked(false);
        chkAltitude600->setEnabled(false); chkAltitude600->setChecked(false);
        chkAltitude700->setEnabled(false); chkAltitude700->setChecked(false);
        chkAltitude850->setEnabled(false); chkAltitude850->setChecked(false);
        chkAltitude925->setEnabled(false); chkAltitude925->setChecked(false);

        chkAltitude_All->setEnabled(false); chkAltitude_All->setChecked(false);
        chkAltitude_SkewT->setEnabled(false); chkAltitude_SkewT->setChecked(false);

    }
    else if (amod == "NAM CACBN" || amod == "NAM PACIFIC")
    {
        // set res, days, cyc options

        cbResolution->clear();
        cbResolution->addItems(QStringList()<< "0.11");
        cbResolution->setEnabled(false);
        cbDays->clear();
        cbDays->addItems(QStringList()<< "1"<<"2"<<"3"<<"4");
        ind = Util::getSetting("downloadIndNbDays", 3).toInt();
        ind = Util::inRange(ind, 0, cbDays->count()-1);
        cbDays->setCurrentIndex(ind);
        ind = 0;
        cbInterval->clear();
        cbInterval->addItems(QStringList()<<"3");
        cbInterval->setEnabled(false);
        cbInterval->setMinimumWidth (0);
        ind = Util::getSetting("downloadIndInterval", 0).toInt();
        if (ind == 24) ind = 1;
        ind = Util::inRange(ind, 0, cbInterval->count()-1);
        cbInterval->setCurrentIndex(ind);
        ind = 0;
        cbRunCycle->clear();
        cbRunCycle->insertItem (ind++, tr("Last"), "last");
        cbRunCycle->insertItem (ind++, tr("0 hr"), "00");
        cbRunCycle->insertItem (ind++, tr("6 hr"), "06");
        cbRunCycle->insertItem (ind++, tr("12 hr"), "12");
        cbRunCycle->insertItem (ind++, tr("18 hr"), "18");

        // reactivate parameters that may have been disabled
        chkWind->setEnabled(true);
        chkPressure->setEnabled(true);
        chkTemp->setEnabled(true);
        chkCAPEsfc->setEnabled(true);
        chkCINsfc->setEnabled(true);
        chkReflectivity->setEnabled(true);
        chkCloud->setEnabled(true);
        chkHumid->setEnabled(true);
        chkRain->setEnabled(true);

        chkAltitude200->setEnabled(true);
        chkAltitude300->setEnabled(true);
        chkAltitude400->setEnabled(true);
        chkAltitude500->setEnabled(true);
        chkAltitude600->setEnabled(true);
        chkAltitude700->setEnabled(true);
        chkAltitude850->setEnabled(true);
        chkAltitude925->setEnabled(true);

        chkAltitude_All->setEnabled(true);
        chkAltitude_SkewT->setEnabled(true);

        // deactivate unvalid parameters
        chkSnowCateg->setEnabled(false); chkSnowCateg->setChecked(false);
        chkFrzRainCateg->setEnabled(false); chkFrzRainCateg->setChecked(false);
        chkIsotherm0->setEnabled(false); chkIsotherm0->setChecked(false);
        chkGUSTsfc->setEnabled(false); chkGUSTsfc->setChecked(false);
        chkSnowDepth->setEnabled(false); chkSnowDepth->setChecked(false);

        chkAltitude200->setEnabled(false); chkAltitude200->setChecked(false);
        chkAltitude300->setEnabled(false); chkAltitude300->setChecked(false);
        chkAltitude400->setEnabled(false); chkAltitude400->setChecked(false);
        chkAltitude500->setEnabled(false); chkAltitude500->setChecked(false);
        chkAltitude600->setEnabled(false); chkAltitude600->setChecked(false);
        chkAltitude700->setEnabled(false); chkAltitude700->setChecked(false);
        chkAltitude850->setEnabled(false); chkAltitude850->setChecked(false);
        chkAltitude925->setEnabled(false); chkAltitude925->setChecked(false);

        chkAltitude_All->setEnabled(false); chkAltitude_All->setChecked(false);
        chkAltitude_SkewT->setEnabled(false); chkAltitude_SkewT->setChecked(false);

    }
    else if (amod == "ICON-EU")
    {
        // set res, days, cyc options

        cbResolution->clear();
        cbResolution->addItems(QStringList()<< "0.06");
        cbResolution->setEnabled(false);
        cbDays->clear();
        cbDays->addItems(QStringList()<< "1"<<"2"<<"3"<<"4"<<"5");
        ind = Util::getSetting("downloadIndNbDays", 4).toInt();
        ind = Util::inRange(ind, 0, cbDays->count()-1);
        cbDays->setCurrentIndex(ind);
        ind = 0;
        cbInterval->clear();
        cbInterval->addItems(QStringList()<<"1"<<"3"<<"6"<<"12");
        cbInterval->setMinimumWidth (0);
        ind = Util::getSetting("downloadIndInterval", 0).toInt();
        if (ind == 24) ind = 1;
        ind = Util::inRange(ind, 0, cbInterval->count()-1);
        cbInterval->setCurrentIndex(ind);
        ind = 0;
        cbRunCycle->clear();
        cbRunCycle->insertItem (ind++, tr("Last"), "last");
        cbRunCycle->insertItem (ind++, tr("0 hr"), "00");
        cbRunCycle->insertItem (ind++, tr("6 hr"), "06");
        cbRunCycle->insertItem (ind++, tr("12 hr"), "12");
        cbRunCycle->insertItem (ind++, tr("18 hr"), "18");

        // reactivate parameters that may have been disabled
        chkWind->setEnabled(true);
        chkGUSTsfc->setEnabled(true);
        chkPressure->setEnabled(true);
        chkTemp->setEnabled(true);
        chkCAPEsfc->setEnabled(true);
        chkCloud->setEnabled(true);
        chkHumid->setEnabled(true);
        chkRain->setEnabled(true);
        chkSnowDepth->setEnabled(true);
        chkIsotherm0->setEnabled(true);
        chkCINsfc->setEnabled(true);

        chkAltitude200->setEnabled(true);
        chkAltitude300->setEnabled(true);
        chkAltitude400->setEnabled(true);
        chkAltitude500->setEnabled(true);
        chkAltitude600->setEnabled(true);
        chkAltitude700->setEnabled(true);
        chkAltitude850->setEnabled(true);
        chkAltitude925->setEnabled(true);

        chkAltitude_All->setEnabled(true);
        chkAltitude_SkewT->setEnabled(true);

        // deactivate unvalid parameters
        chkSnowCateg->setEnabled(false); chkSnowCateg->setChecked(false);
        chkFrzRainCateg->setEnabled(false); chkFrzRainCateg->setChecked(false);
        chkReflectivity->setEnabled(false); chkReflectivity->setChecked(false);
    }
    else if (amod == "ICON-D2")
    {
        // ICON-D2: 2.2 km over central Europe, runs every three hours,
        // hourly steps to +48 h. It does not publish a 925 hPa level
        // (850 jumps to 950), so that checkbox stays off.
        cbResolution->clear();
        cbResolution->addItems(QStringList()<< "0.02");
        cbResolution->setEnabled(false);
        cbDays->clear();
        cbDays->addItems(QStringList()<< "1"<<"2");
        ind = Util::getSetting("downloadIndNbDays", 2).toInt();
        ind = Util::inRange(ind, 0, cbDays->count()-1);
        cbDays->setCurrentIndex(ind);
        ind = 0;
        cbInterval->clear();
        cbInterval->addItems(QStringList()<<"1"<<"3"<<"6"<<"12");
        cbInterval->setMinimumWidth (0);
        ind = Util::getSetting("downloadIndInterval", 0).toInt();
        if (ind == 24) ind = 1;
        ind = Util::inRange(ind, 0, cbInterval->count()-1);
        cbInterval->setCurrentIndex(ind);
        ind = 0;
        cbRunCycle->clear();
        cbRunCycle->insertItem (ind++, tr("Last"), "last");
        cbRunCycle->insertItem (ind++, tr("0 hr"), "00");
        cbRunCycle->insertItem (ind++, tr("3 hr"), "03");
        cbRunCycle->insertItem (ind++, tr("6 hr"), "06");
        cbRunCycle->insertItem (ind++, tr("9 hr"), "09");
        cbRunCycle->insertItem (ind++, tr("12 hr"), "12");
        cbRunCycle->insertItem (ind++, tr("15 hr"), "15");
        cbRunCycle->insertItem (ind++, tr("18 hr"), "18");
        cbRunCycle->insertItem (ind++, tr("21 hr"), "21");

        // reactivate parameters that may have been disabled
        chkWind->setEnabled(true);
        chkGUSTsfc->setEnabled(true);
        chkPressure->setEnabled(true);
        chkTemp->setEnabled(true);
        chkCAPEsfc->setEnabled(true);
        chkCloud->setEnabled(true);
        chkHumid->setEnabled(true);
        chkRain->setEnabled(true);
        chkSnowDepth->setEnabled(true);

        chkAltitude200->setEnabled(true);
        chkAltitude300->setEnabled(true);
        chkAltitude400->setEnabled(true);
        chkAltitude500->setEnabled(true);
        chkAltitude600->setEnabled(true);
        chkAltitude700->setEnabled(true);
        chkAltitude850->setEnabled(true);

        chkAltitude_All->setEnabled(true);
        chkAltitude_SkewT->setEnabled(true);

        // deactivate unvalid parameters
        chkSnowCateg->setEnabled(false); chkSnowCateg->setChecked(false);
        chkFrzRainCateg->setEnabled(false); chkFrzRainCateg->setChecked(false);
        chkIsotherm0->setEnabled(false); chkIsotherm0->setChecked(false);
        chkCINsfc->setEnabled(false); chkCINsfc->setChecked(false);
        chkReflectivity->setEnabled(false); chkReflectivity->setChecked(false);
        // no 925 hPa level in the D2 output
        chkAltitude925->setEnabled(false); chkAltitude925->setChecked(false);
    }
    else if (amod == "ICON-2I")
    {
        // ItaliaMeteo/ARPAE ICON-2I: regular 0.025 x 0.02 deg domain over
        // Italy, runs 00/12Z, hourly to +72 h. Upstream serves one whole-
        // domain file per parameter/level with all hourly steps inside.
        cbResolution->clear();
        cbResolution->addItem("0.025");
        cbResolution->setEnabled(false);
        cbDays->clear();
        cbDays->addItems(QStringList()<< "1"<<"2"<<"3");
        ind = Util::getSetting("downloadIndNbDays", 2).toInt();
        ind = Util::inRange(ind, 0, cbDays->count()-1);
        cbDays->setCurrentIndex(ind);
        ind = 0;
        cbInterval->clear();
        cbInterval->addItems(QStringList()<<"1"<<"3"<<"6");
        cbInterval->setMinimumWidth(0);
        ind = Util::getSetting("downloadIndInterval", 0).toInt();
        ind = Util::inRange(ind, 0, cbInterval->count()-1);
        cbInterval->setCurrentIndex(ind);
        ind = 0;
        cbRunCycle->clear();
        cbRunCycle->insertItem(ind++, tr("Last"), "last");
        cbRunCycle->insertItem(ind++, tr("0 hr"), "00");
        cbRunCycle->insertItem(ind++, tr("12 hr"), "12");

        // reactivate supported parameters
        chkWind->setEnabled(true);
        chkGUSTsfc->setEnabled(true);
        chkPressure->setEnabled(true);
        chkTemp->setEnabled(true);
        chkCAPEsfc->setEnabled(true);
        chkCINsfc->setEnabled(true);
        chkCloud->setEnabled(true);
        chkHumid->setEnabled(true);
        chkRain->setEnabled(true);
        chkIsotherm0->setEnabled(true);
        chkSnowDepth->setEnabled(true);

        // ICON-2I publishes 250/500/700/850/925/1000 hPa (250 and 1000: below)
        chkAltitude200->setEnabled(false); chkAltitude200->setChecked(false);
        chkAltitude300->setEnabled(false); chkAltitude300->setChecked(false);
        chkAltitude400->setEnabled(false); chkAltitude400->setChecked(false);
        chkAltitude500->setEnabled(true);
        chkAltitude600->setEnabled(false); chkAltitude600->setChecked(false);
        chkAltitude700->setEnabled(true);
        chkAltitude850->setEnabled(true);
        chkAltitude925->setEnabled(true);
        chkAltitude_All->setEnabled(true);
        chkAltitude_SkewT->setEnabled(true);

        // deactivate unsupported parameters
        chkSnowCateg->setEnabled(false); chkSnowCateg->setChecked(false);
        chkFrzRainCateg->setEnabled(false); chkFrzRainCateg->setChecked(false);
        chkReflectivity->setEnabled(false); chkReflectivity->setChecked(false);
    }
    else if (amod == "Arpege-EU")
    {
        // set res, days, cyc options

        cbResolution->clear();
        cbResolution->addItems(QStringList()<< "0.1");
        cbResolution->setEnabled(false);
        cbDays->clear();
        cbDays->addItems(QStringList()<< "1"<<"2"<<"3");
        ind = Util::getSetting("downloadIndNbDays", 2).toInt();
        ind = Util::inRange(ind, 0, cbDays->count()-1);
        cbDays->setCurrentIndex(ind);
        ind = 0;
        cbInterval->clear();
        cbInterval->addItems(QStringList()<<"1"<<"3"<<"6"<<"12");
        cbInterval->setMinimumWidth (0);
        ind = Util::getSetting("downloadIndInterval", 0).toInt();
        if (ind == 24) ind = 1;
        ind = Util::inRange(ind, 0, cbInterval->count()-1);
        cbInterval->setCurrentIndex(ind);
        ind = 0;
        cbRunCycle->clear();
        cbRunCycle->insertItem (ind++, tr("Last"), "last");
        cbRunCycle->insertItem (ind++, tr("0 hr"), "00");
        cbRunCycle->insertItem (ind++, tr("6 hr"), "06");
        cbRunCycle->insertItem (ind++, tr("12 hr"), "12");
        cbRunCycle->insertItem (ind++, tr("18 hr"), "18");

        // reactivate parameters that may have been disabled
        chkWind->setEnabled(true);
        chkGUSTsfc->setEnabled(true);
        chkPressure->setEnabled(true);
        chkTemp->setEnabled(true);
        chkCloud->setEnabled(true);
        chkHumid->setEnabled(true);
        chkRain->setEnabled(true);

        chkAltitude200->setEnabled(true);
        chkAltitude300->setEnabled(true);
        chkAltitude400->setEnabled(true);
        chkAltitude500->setEnabled(true);
        chkAltitude600->setEnabled(true);
        chkAltitude700->setEnabled(true);
        chkAltitude850->setEnabled(true);
        chkAltitude925->setEnabled(true);

        chkAltitude_All->setEnabled(true);
        chkAltitude_SkewT->setEnabled(true);

        // deactivate unvalid parameters
        chkSnowCateg->setEnabled(false); chkSnowCateg->setChecked(false);
        chkFrzRainCateg->setEnabled(false); chkFrzRainCateg->setChecked(false);
        chkIsotherm0->setEnabled(false); chkIsotherm0->setChecked(false);
        chkCINsfc->setEnabled(false); chkCINsfc->setChecked(false);
        chkReflectivity->setEnabled(false); chkReflectivity->setChecked(false);
        chkSnowDepth->setEnabled(false); chkSnowDepth->setChecked(false);
        chkCAPEsfc->setEnabled(false); chkCAPEsfc->setChecked(false);

        chkAltitude200->setEnabled(false); chkAltitude200->setChecked(false);
        chkAltitude300->setEnabled(false); chkAltitude300->setChecked(false);
        chkAltitude400->setEnabled(false); chkAltitude400->setChecked(false);
        chkAltitude500->setEnabled(false); chkAltitude500->setChecked(false);
        chkAltitude600->setEnabled(false); chkAltitude600->setChecked(false);
        chkAltitude700->setEnabled(false); chkAltitude700->setChecked(false);
        chkAltitude850->setEnabled(false); chkAltitude850->setChecked(false);
        chkAltitude925->setEnabled(false); chkAltitude925->setChecked(false);

        chkAltitude_All->setEnabled(false); chkAltitude_All->setChecked(false);
        chkAltitude_SkewT->setEnabled(false); chkAltitude_SkewT->setChecked(false);


    }
    else if (amod == "Arome 0.025°")
    {
        // set res, days, cyc options

        cbResolution->clear();
        cbResolution->addItems(QStringList()<< "0.025");
        cbResolution->setEnabled(false);
        cbDays->clear();
        cbDays->addItems(QStringList()<< "1"<<"2");
        ind = Util::getSetting("downloadIndNbDays", 2).toInt();
        ind = Util::inRange(ind, 0, cbDays->count()-1);
        cbDays->setCurrentIndex(ind);
        ind = 0;
        cbInterval->clear();
        cbInterval->addItems(QStringList()<<"1"<<"3"<<"6"<<"12");
        cbInterval->setMinimumWidth (0);
        ind = Util::getSetting("downloadIndInterval", 0).toInt();
        if (ind == 24) ind = 1;
        ind = Util::inRange(ind, 0, cbInterval->count()-1);
        cbInterval->setCurrentIndex(ind);
        ind = 0;
        cbRunCycle->clear();
        cbRunCycle->insertItem (ind++, tr("Last"), "last");
        cbRunCycle->insertItem (ind++, tr("0 hr"), "00");
        cbRunCycle->insertItem (ind++, tr("6 hr"), "06");
        cbRunCycle->insertItem (ind++, tr("12 hr"), "12");
        cbRunCycle->insertItem (ind++, tr("18 hr"), "18");

        // reactivate parameters that may have been disabled
        chkWind->setEnabled(true);
        chkGUSTsfc->setEnabled(true);
        chkPressure->setEnabled(true);
        chkTemp->setEnabled(true);
        chkCloud->setEnabled(true);
        chkHumid->setEnabled(true);
        chkRain->setEnabled(true);

        chkAltitude200->setEnabled(true);
        chkAltitude300->setEnabled(true);
        chkAltitude400->setEnabled(true);
        chkAltitude500->setEnabled(true);
        chkAltitude600->setEnabled(true);
        chkAltitude700->setEnabled(true);
        chkAltitude850->setEnabled(true);
        chkAltitude925->setEnabled(true);

        chkAltitude_All->setEnabled(true);
        chkAltitude_SkewT->setEnabled(true);

        // deactivate unvalid parameters
        chkSnowCateg->setEnabled(false); chkSnowCateg->setChecked(false);
        chkFrzRainCateg->setEnabled(false); chkFrzRainCateg->setChecked(false);
        chkIsotherm0->setEnabled(false); chkIsotherm0->setChecked(false);
        chkCINsfc->setEnabled(false); chkCINsfc->setChecked(false);
        chkReflectivity->setEnabled(false); chkReflectivity->setChecked(false);
        chkSnowDepth->setEnabled(false); chkSnowDepth->setChecked(false);
        chkCAPEsfc->setEnabled(false); chkCAPEsfc->setChecked(false);

        chkAltitude200->setEnabled(false); chkAltitude200->setChecked(false);
        chkAltitude300->setEnabled(false); chkAltitude300->setChecked(false);
        chkAltitude400->setEnabled(false); chkAltitude400->setChecked(false);
        chkAltitude500->setEnabled(false); chkAltitude500->setChecked(false);
        chkAltitude600->setEnabled(false); chkAltitude600->setChecked(false);
        chkAltitude700->setEnabled(false); chkAltitude700->setChecked(false);
        chkAltitude850->setEnabled(false); chkAltitude850->setChecked(false);
        chkAltitude925->setEnabled(false); chkAltitude925->setChecked(false);

        chkAltitude_All->setEnabled(false); chkAltitude_All->setChecked(false);
        chkAltitude_SkewT->setEnabled(false); chkAltitude_SkewT->setChecked(false);


    }

    // check also for "None" by index (translatable text)
    else if (cbModel->currentIndex() == 0)
    {
        //set all atmos chkboxes off
        chkWind->setEnabled(false); chkWind->setChecked(false);
        chkGUSTsfc->setEnabled(false); chkGUSTsfc->setChecked(false);
        chkPressure->setEnabled(false); chkPressure->setChecked(false);
        chkTemp->setEnabled(false); chkTemp->setChecked(false);
        chkIsotherm0->setEnabled(false); chkIsotherm0->setChecked(false);
        chkCAPEsfc->setEnabled(false); chkCAPEsfc->setChecked(false);
        chkCINsfc->setEnabled(false); chkCINsfc->setChecked(false);
        chkReflectivity->setEnabled(false); chkReflectivity->setChecked(false);
        chkCloud->setEnabled(false); chkCloud->setChecked(false);
        chkHumid->setEnabled(false); chkHumid->setChecked(false);
        chkRain->setEnabled(false); chkRain->setChecked(false);
        chkSnowCateg->setEnabled(false); chkSnowCateg->setChecked(false);
        chkSnowDepth->setEnabled(false); chkSnowDepth->setChecked(false);
        chkFrzRainCateg->setEnabled(false); chkFrzRainCateg->setChecked(false);

        chkAltitude200->setEnabled(false); chkAltitude200->setChecked(false);
        chkAltitude300->setEnabled(false); chkAltitude300->setChecked(false);
        chkAltitude400->setEnabled(false); chkAltitude400->setChecked(false);
        chkAltitude500->setEnabled(false); chkAltitude500->setChecked(false);
        chkAltitude600->setEnabled(false); chkAltitude600->setChecked(false);
        chkAltitude700->setEnabled(false); chkAltitude700->setChecked(false);
        chkAltitude850->setEnabled(false); chkAltitude850->setChecked(false);
        chkAltitude925->setEnabled(false); chkAltitude925->setChecked(false);

        chkAltitude_All->setEnabled(false); chkAltitude_All->setChecked(false);
        chkAltitude_SkewT->setEnabled(false); chkAltitude_SkewT->setChecked(false);

        // set appropriate settings for wave mode if selected
        setWaveSelectors();
    }

    const bool has1000and250 = (amod == "ICON-EU" || amod == "ICON-2I");
    for (QCheckBox *box : { chkAltitude1000, chkAltitude250 }) {
        box->setEnabled(has1000and250);
        if (! has1000and250)
            box->setChecked(false);
    }
    updateMoreData ();

    // propagate the change
    slotParameterUpdated ();

}

//-------------------------------------------------------------------------------
// activates or deactivates wave parameter options
void DialogLoadGRIB::slotWaveModelSettings()
{

    if (cbWvModel->currentIndex() == 0) // none
    {
        // deactivate the parameter check boxes
        chkWaveSig->setEnabled(false); chkWaveSig->setChecked(false);
        chkWaveSwell->setEnabled(false); chkWaveSwell->setChecked(false);
        chkWaveWind->setEnabled(false); chkWaveWind->setChecked(false);
    }
    else
    {
        // activate all of them
        chkWaveSig->setEnabled(true);
        chkWaveSwell->setEnabled(true);
        chkWaveWind->setEnabled(true);

        // if we are wave only then set selectors according to wave models
        if (cbModel->currentIndex() == 0) // none for atm model
        {
            // set appropriate settings for wave mode if selected
            setWaveSelectors();
        }
    }
    // propagate the change
    slotParameterUpdated ();
}
//-------------------------------------------------------------------------------
void DialogLoadGRIB::setWaveSelectors ()
{
    if (cbWvModel->currentIndex() == 0) // none
        return;

    int ind = 0;

    cbResolution->setEnabled(false);
    cbResolution->clear();
    cbDays->clear();
    cbRunCycle->clear();
    if (cbWvModel->currentText() == "EWAM")
    {
        cbResolution->addItem("0.05");
        cbDays->addItems(QStringList()<< "1"<<"2"<<"3"<<"4");
        ind = Util::getSetting("downloadIndNbDays", 3).toInt();
        ind = Util::inRange(ind, 0, cbDays->count()-1);
        cbDays->setCurrentIndex(ind);
        ind = 0;
        cbRunCycle->insertItem (ind++, tr("Last"), "last");
        cbRunCycle->insertItem (ind++, tr("0 hr"), "00");
        cbRunCycle->insertItem (ind++, tr("12 hr"), "12");
    }
    else if (cbWvModel->currentText() == "CWAM")
    {
        // German Bight coastal model, ~900 m, hourly to +78 h, runs 00/12Z
        cbResolution->addItem("0.01");
        cbDays->addItems(QStringList()<< "1"<<"2"<<"3");
        ind = Util::getSetting("downloadIndNbDays", 2).toInt();
        ind = Util::inRange(ind, 0, cbDays->count()-1);
        cbDays->setCurrentIndex(ind);
        ind = 0;
        cbRunCycle->insertItem (ind++, tr("Last"), "last");
        cbRunCycle->insertItem (ind++, tr("0 hr"), "00");
        cbRunCycle->insertItem (ind++, tr("12 hr"), "12");
    }
    else if (cbWvModel->currentText() == "WW3")
    {
        cbResolution->addItem("0.5");
        cbDays->addItems(QStringList()<< "1"<<"2"<<"3"<<"4"<<"5"<<"6"<<"7"<<"8");
        ind = Util::getSetting("downloadIndNbDays", 7).toInt();
        ind = Util::inRange(ind, 0, cbDays->count()-1);
        cbDays->setCurrentIndex(ind);
        ind = 0;
        cbRunCycle->insertItem (ind++, tr("Last"), "last");
        cbRunCycle->insertItem (ind++, tr("0 hr"), "00");
        cbRunCycle->insertItem (ind++, tr("6 hr"), "06");
        cbRunCycle->insertItem (ind++, tr("12 hr"), "12");
        cbRunCycle->insertItem (ind++, tr("18 hr"), "18");
    }
    cbInterval->clear();
    cbInterval->addItems(QStringList()<<"3"<<"6"<<"12");
    cbInterval->setMinimumWidth (0);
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
void DialogLoadGRIB::slotParameterUpdated ()
{
    // propage the change
    updateParameters();

    const bool cropWanted = serverIgnoresArea () && chkCrop->isChecked ();
    chkCrop->setEnabled (serverIgnoresArea ());

    updateAllBox (chkAltitude_All, altitudeBoxes);
    QList<QCheckBox *> moreDataBoxes;
    for (const MoreData &data : moreData)
        moreDataBoxes << data.box;
    updateAllBox (chkMoreData_All, moreDataBoxes);

    // then start to calculate the size of the request

    // number of points according to atmospheric resolution
    qint64 npts = (qint64) (  ceil(fabs(xmax-xmin)/resolution)
                       * ceil(fabs(ymax-ymin)/resolution) );


    // Number of GribRecords
    int nbrec = (int) days*24/interval +1;
    
    int nbPress = pressure ?  nbrec   : 0;
    int nbWind  = wind     ?  2*nbrec : 0;
    int nbRain  = rain     ?  nbrec-1 : 0;
    int nbCloud = cloud    ?  nbrec-1 : 0;
    int nbTemp  = temp     ?  nbrec   : 0;
    int nbHumid = humid    ?  nbrec   : 0;
    int nbIsotherm0 = isotherm0    ?  nbrec   : 0;
    
//    int nbTempMin  = tempMin ?  nbrec-1  : 0;
//    int nbTempMax  = tempMax ?  nbrec-1  : 0;
    int nbSnowDepth  = snowDepth ?  nbrec  : 0;
    int nbSnowCateg  = snowCateg ?  nbrec-1  : 0;
    int nbFrzRainCateg = frzRainCateg ?  nbrec-1  : 0;
    int nbCAPEsfc  = CAPEsfc ?  nbrec : 0;
    int nbCINsfc  = CINsfc ?  nbrec : 0;
    int nbReflectivity  = reflectivity ?  nbrec : 0;
    int nbGUSTsfc  = GUSTsfc ?  nbrec : 0;
//    int nbSUNSDsfc  = SUNSDsfc ?  nbrec : 0;
    
    int head = 179;
    qint64 estimate = 0;
    int nbits;  // this can vary when c3 packing is used. Average numbers are used here
    
    nbits = 12;
    estimate += nbWind*(head+(nbits*npts)/8+2 );

    nbits = 9;
    estimate += nbTemp*(head+(nbits*npts)/8+2 );

//    estime += nbTempMin*(head+(nbits*npts)/8+2 );
//    estime += nbTempMax*(head+(nbits*npts)/8+2 );

    nbits = 9;
    estimate += nbRain*(head+24+(nbits*npts)/8+2 );

    nbits = 14;
    estimate += nbPress*(head+(nbits*npts)/8+2 );

    nbits = 7;
    estimate += nbCloud*(head+24+(nbits*npts)/8+2 );

    nbits = 8;
    estimate += nbSnowDepth*(head+(nbits*npts)/8+2 );
    estimate += nbSnowCateg*(head+24+(nbits*npts)/8+2 );
    estimate += nbFrzRainCateg*(head+24+(nbits*npts)/8+2 );

    nbits = 10;
    estimate += nbHumid*(head+(nbits*npts)/8+2 );

    nbits = 14;
    estimate += nbIsotherm0*(head+(nbits*npts)/8+2 );

    nbits = 12;
    estimate += nbCAPEsfc*(head+(nbits*npts)/8+2 );

    nbits = 11;
    estimate += nbCINsfc*(head+(nbits*npts)/8+2 );
    estimate += nbReflectivity*(head+(nbits*npts)/8+2 );

    nbits = 9;
    estimate += nbGUSTsfc*(head+(nbits*npts)/8+2 );
//    estime += nbSUNSDsfc*(head+(nbits*npts)/8+2 );

    int nbalt = 0;
    for (const QCheckBox *box : altitudeBoxes)
        if (box->isChecked()) nbalt++;

    nbits = 12;
    if (atmosphericModel == "ECMWF")
        estimate += nbrec*nbalt*2*(head+(nbits*npts)/8+2 );
    else
        estimate += nbrec*nbalt*5*(head+(nbits*npts)/8+2 );

    int nbskewt = 0;
    if (chkAltitude_SkewT->isChecked())
    {
        if (atmosphericModel == "GFS") nbskewt = 70;
        if (atmosphericModel == "Arpege") nbskewt = 66;
        estimate += nbrec*nbskewt*(head+(nbits*npts)/8+2 );
    }
    // keep a record of the atmosphere estimate. if 0 nothing was selected
    qint64 atmEstimate = estimate;

    // and now the wave estimate
    // recalculate number of points based on which model is used
    if (waveModel == "WW3") // 0.5 deg
    {
        npts = (qint64) (  ceil(fabs(xmax-xmin)/0.5)
                               * ceil(fabs(ymax-ymin)/0.5) );
        nbrec = (int) fmin(8,days)*24/interval +1;
    }
    // EWAM and CWAM are always downloaded whole
    RegularGrid waveGrid { 0, 0, 0, 0, 0, 0 };
    if (waveModel == "EWAM") // 0.1 x 0.05 deg
    {
        waveGrid = RegularGrid { -10.5, 30, 0.1, 0.05, 526, 721 };
        npts = waveGrid.points ();
        nbrec = (int) fmin(4,days)*24/interval +1;
    }
    if (waveModel == "CWAM") // German Bight, ~0.01 deg
    {
        waveGrid = RegularGrid { 6.1667, 53.2292, 1/72.0, 1/120.0, 630, 387 };
        npts = waveGrid.points ();
        nbrec = (int) fmin(3,days)*24/interval +1;
    }


    if (chkWaveSig->isChecked())
    {
        nbits = 9;
        estimate += nbrec*(head+(nbits*npts)/8+2);
    }


    if (chkWaveSwell->isChecked())
    {
        nbits = 15;
        estimate += nbrec*(head+(nbits*npts)/8+2);
        nbits = 9;
        estimate += nbrec*(head+(nbits*npts)/8+2);
        nbits = 10;
        estimate += nbrec*(head+(nbits*npts)/8+2);

    }
    if (chkWaveWind->isChecked())
    {
        nbits = 15;
        estimate += nbrec*(head+(nbits*npts)/8+2);
        nbits = 8;
        estimate += nbrec*(head+(nbits*npts)/8+2);
        nbits = 10;
        estimate += nbrec*(head+(nbits*npts)/8+2);

    }

    qint64 wavEstimate = estimate - atmEstimate;
    // reduce wave estimate due to land overlapping by average of 40%
    wavEstimate = wavEstimate * 0.6;
    // now adjusted estimate is, with packing ~ 65%
    // (the size of the files is known better for some models)
    const qint64 wavSize = qint64 (wavEstimate * 0.65);
    qint64 wavInArea = wavSize;
    if (waveGrid.points () > 0)
        wavInArea = wavSize * waveGrid.pointsIn (requestParams ().area ())
                            / waveGrid.points ();
    GribSizeEstimate atmSize;
    QString sizeNote;
    if (FileLoaderGRIB::estimateSize (requestParams (), atmSize)) {
        atmEstimate = atmSize.download;
        estimate = atmEstimate + wavSize;
        if (atmSize.file < atmSize.download)
            sizeNote += tr(" (saved file: ≃ %1)")
                            .arg (formatSize (atmSize.file + wavSize));
        // The reader makes the grid coarser beyond this.
        const double available = Util::memoryForData ();
        const qint64 memory = cropWanted ? atmSize.croppedMemory : atmSize.memory;
        if (memory > available)
            sizeNote += (atmSize.adaptsToMemory
                ? tr(" - NOTE: too much for the memory of this computer in full "
                     "detail (%1 once open), the grid will be coarser. Select "
                     "fewer data or days, or a longer interval.")
                : tr(" - NOTE: %1 of memory needed once open, a lot for this "
                     "computer. Select fewer data or days, or a longer interval."))
                        .arg (formatSize (memory));
    }
    else {
        estimate = (atmEstimate + wavEstimate) * 0.65;
        atmSize.croppedFile = estimate - wavSize;
    }

    QString ssz = formatSize (estimate);
    if (cropWanted)
        ssz += tr(" (cropped file: ≃ %1)")
                    .arg (formatSize (atmSize.croppedFile + wavInArea));
    ssz += sizeNote;

    // Providers serving native unstructured grids or global index files
    // cannot crop server-side: say so instead of silently delivering the
    // whole domain for a cropped request.
    QString cropNote;
    const bool cropped = (fabs (xmax - xmin) < 359.9)
                      || (fabs (ymax - ymin) < 179.9);
    if (cropped && cropWanted) {
        cropNote = tr (" - NOTE: the whole model domain will be downloaded and "
                       "saved, then the selected area in a second file, which "
                       "will be opened.");
    }
    else if (cropped) {
        if (atmosphericModel != "None"
            && !FileLoaderGRIB::atmModelSupportsCrop (atmosphericModel))
            cropNote += tr (" - NOTE: %1 cannot crop the area; the whole "
                            "model domain will be downloaded.")
                            .arg (atmosphericModel);
        if (waveModel != "None"
            && !FileLoaderGRIB::waveModelSupportsCrop (waveModel))
            cropNote += tr (" - NOTE: wave model %1 cannot crop the area; "
                            "the whole domain will be downloaded.")
                            .arg (waveModel);
    }

    //message if atm model selected but no parameters set
    if (atmEstimate == 0 && cbModel->currentIndex() != 0)
        slotGribMessage(tr("Size: ≃ ") + ssz
                + tr(" - NOTE: No sfc. or alt. parameters are selected!")
                + cropNote);
    else
        slotGribMessage(tr("Size: ≃ ") + ssz + cropNote);
    
    // No hard size cap: ICON global fields can easily exceed the old 50 MB
    // estimate. Only reject a request with nothing selected.
    btOK->setEnabled(estimate != 0 && ! loadInProgress);
}
//-------------------------------------------------------------------------------
void DialogLoadGRIB::slotBtOK()
{
    setCursor(Qt::WaitCursor);
    btCancel->setText(tr("Stop"));
    loadInProgress = true;
    btOK->setEnabled(false);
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
    wholeDomain = serverIgnoresArea ();
    loadgrib->getGribFile (requestParams ());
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
}
//-------------------------------------------------------------------------------
void DialogLoadGRIB::slotBtCancel()
{
    setCursor(oldcursor);
    if (loadInProgress)
    {
        stopDownload ();
        slotParameterUpdated();
    }
    else {
        reject();
    }
}
//-------------------------------------------------------------------------------
void DialogLoadGRIB::setZone (double x0, double y0, double x1, double y1)
{
//    DBG("Original setting: %f, %f,   %f, %f", x0, y0, x1, y1);
    double tmp;
    if (x0 > x1)  { tmp=x0; x0=x1; x1=tmp; }
    if (y0 > y1)  { tmp=y0; y0=y1; y1=tmp; }
//    DBG("After checking x0 > x1 etc: %f, %f,   %f, %f", x0, y0, x1, y1);

    sbNorth->setValue ( y1 );
    sbSouth->setValue ( y0 );
    sbWest->setValue  ( x0 );
    sbEast->setValue  ( x1 );

    resetProgressBars ();
    slotParameterUpdated ();
}
//-------------------------------------------------------------------------------
QFrame *DialogLoadGRIB::createFrameButtonsZone(QWidget *parent)
{
    int ind, lig,col;
    QFrame * ftmp;
    QFrame * frm = new QFrame(parent);
    assert(frm);
    QVBoxLayout  *lay = new QVBoxLayout(frm);
    assert(lay);
    lay->setContentsMargins (0,0,0,0);
    lay->setSpacing (3);
    //------------------------------------------------
    // Geographic area
    //------------------------------------------------
    int sizemin = 0;
    sbSouth = new QDoubleSpinBox(this);
    assert(sbSouth);
    sbSouth->setDecimals(2);
    sbSouth->setMinimum(-90);
    sbSouth->setMaximum(90);
//    sbSouth->setSuffix(tr(" °N"));
    sbNorth = new QDoubleSpinBox(this);
    assert(sbNorth);
    sbNorth->setDecimals(2);
    sbNorth->setMinimum(-90);
    sbNorth->setMaximum(90);
    // TODO suffix needs to be part of value. i.e. -25N is not acceptable
//    sbNorth->setSuffix(tr(" °N"));
    sbWest = new QDoubleSpinBox(this);
    assert(sbWest);
    sbWest->setDecimals(2);
    sbWest->setMinimum(-360);
    sbWest->setMaximum(360);
//    sbWest->setSuffix(tr(" °E"));
    sbEast = new QDoubleSpinBox(this);
    assert(sbEast);
    sbEast->setDecimals(2);
    sbEast->setMinimum(-360);
    sbEast->setMaximum(360);
//    sbEast->setSuffix(tr(" °E"));
    chkCrop = new QCheckBox(tr("After the download, crop to this area in a new file"));
    assert(chkCrop);
    chkCrop->setToolTip (tr("For the models whose server always gives the whole domain: ICON, ICON-EU, ICON-D2, ICON-2I, ECMWF, EWAM and CWAM.\nThe whole file is kept; the new one has only the selected area, and is the one opened."));
    chkCrop->setChecked (Util::getSetting("downloadCropToArea", false).toBool());

    //model combobox
    cbModel = new QComboBox(this);
    assert(cbModel);
    cbModel->addItems(QStringList()<< tr("None") << "GFS"<< "ICON" << "Arpege" << "ECMWF"
                                    << "NAM CONUS" << "NAM CACBN" << "NAM PACIFIC" << "ICON-EU"
                                    << "Arpege-EU" << "Arome 0.025°" << "ICON-D2" << "ICON-2I" );
    cbModel->setMinimumWidth (sizemin);
    cbModel->setMaxVisibleItems(15);
    ind = Util::getSetting("downloadIndModel", 0).toInt();
    ind = Util::inRange(ind, 0, cbModel->count()-1);
    cbModel->setCurrentIndex(ind);

    //Wave model combobox
    cbWvModel = new QComboBox(this);
    assert(cbWvModel);
    cbWvModel->addItems(QStringList()<< tr("None") << "WW3"<< "EWAM" << "CWAM"  );
    cbWvModel->setMinimumWidth (sizemin);
    ind = Util::getSetting("downloadIndWaveModel", 0).toInt();
    ind = Util::inRange(ind, 0, cbWvModel->count()-1);
    cbWvModel->setCurrentIndex(ind);


    //------------------------------------------------
    // Résolution, intervalle, durée
    //------------------------------------------------
    cbResolution = new QComboBox(this);
    assert(cbResolution);
    cbResolution->addItems(QStringList()<< "0.025" << "0.06" << "0.1" << "0.11" << "0.25" << "0.5" << "1.0");
    //arome_025, icon_eu_p10_, arpege_eu_p10_, nam..._, gfs_p25_, gfs_p50_, gfs_1p0_, icon_p25_, arpege_p50_
    cbResolution->setMinimumWidth (65);
    ind = Util::getSetting("downloadIndResolution", 0).toInt();
    ind = Util::inRange(ind, 0, cbResolution->count()-1);
    cbResolution->setCurrentIndex(ind);

    
    cbInterval = new QComboBox(this);
    assert(cbInterval);
    cbInterval->addItems(QStringList()<< "1" << "3" << "6" << "12");
    cbInterval->setMinimumWidth (sizemin);
    ind = Util::getSetting("downloadIndInterval", 0).toInt();
    ind = Util::inRange(ind, 0, cbInterval->count()-1);
    cbInterval->setCurrentIndex(ind);
    
    cbDays = new QComboBox(this);
    assert(cbDays);
    cbDays->addItems(QStringList()<< "1"<<"2"<<"3"<<"4"<<"5"<<"6"<<"7"<<"8"<<"9"<<"10");
    cbDays->setMinimumWidth (sizemin);
    ind = Util::getSetting("downloadIndNbDays", 7).toInt();	
    ind = Util::inRange(ind, 0, cbDays->count()-1);
    cbDays->setCurrentIndex(ind);
    
    cbRunCycle = new QComboBox(this);
    assert(cbRunCycle);
    ind = 0;
    cbRunCycle->insertItem (ind++, tr("Last"), "last");
    cbRunCycle->insertItem (ind++, tr("0 hr"), "00");
    cbRunCycle->insertItem (ind++, tr("6 hr"), "06");
    cbRunCycle->insertItem (ind++, tr("12 hr"), "12");
    cbRunCycle->insertItem (ind++, tr("18 hr"), "18");
    cbRunCycle->setMinimumWidth (sizemin);
    QString data = Util::getSetting("downloadRunCycle", "").toString();
    ind = cbRunCycle->findData (data);
    ind = Util::inRange(ind, 0, cbRunCycle->count()-1);
    cbRunCycle->setCurrentIndex (ind);

    //------------------------------------------------
    // Choice of weather data
    //------------------------------------------------
    chkWind     = new QCheckBox(tr("Wind (10 m)"));
    assert(chkWind);
    chkPressure = new QCheckBox(tr("Mean sea level pressure"));
    assert(chkPressure);
    chkRain     = new QCheckBox(tr("Total precipitation"));
    assert(chkRain);
    chkCloud     = new QCheckBox(tr("Cloud cover")+" ("+tr("total")+")");
    assert(chkCloud);
    chkTemp     = new QCheckBox(tr("Temperature (2 m)"));
    assert(chkTemp);
    chkHumid    = new QCheckBox(tr("Relative humidity (2 m)"));
    assert(chkHumid);
    chkIsotherm0    = new QCheckBox(tr("Isotherm 0°C"));
    assert(chkIsotherm0);
    
//    chkTempMin     = new QCheckBox(tr("Temperature min (2 m)"));
//    assert(chkTempMin);
//    chkTempMax     = new QCheckBox(tr("Temperature max (2 m)"));
//    assert(chkTempMax);
    chkSnowCateg     = new QCheckBox(tr("Snow (snowfall possible)"));
    assert(chkSnowCateg);
    chkFrzRainCateg     = new QCheckBox(tr("Frozen rain (rainfall possible)"));
    assert(chkFrzRainCateg);
    chkSnowDepth     = new QCheckBox(tr("Snow (depth)"));
    assert(chkSnowDepth);
    chkCAPEsfc     = new QCheckBox(tr("CAPE")+" ("+tr("surface")+")");
    assert(chkCAPEsfc);
    chkCINsfc     = new QCheckBox(tr("CIN")+" ("+tr("surface")+")");
    assert(chkCINsfc);
    chkReflectivity     = new QCheckBox(tr("Reflectivity")+" ("+tr("atmosphere")+")");
    assert(chkReflectivity);
    chkGUSTsfc     = new QCheckBox(tr("Wind gust (surface)"));
    assert(chkGUSTsfc);
//    chkSUNSDsfc     = new QCheckBox(tr("Sunshine duration"));
//    assert(chkSUNSDsfc);
    
    //--------------------------------------------------------------------------------
    chkWind->setChecked    (Util::getSetting("downloadWind", true).toBool());
    chkPressure->setChecked(Util::getSetting("downloadPressure", true).toBool());
    chkRain->setChecked    (Util::getSetting("downloadRain", true).toBool());
    chkCloud->setChecked   (Util::getSetting("downloadCloud", true).toBool());
    chkTemp->setChecked    (Util::getSetting("downloadTemp", true).toBool());
    chkHumid->setChecked   (Util::getSetting("downloadHumid", true).toBool());
    chkIsotherm0->setChecked  (Util::getSetting("downloadIsotherm0", true).toBool());
        
//    chkTempMin->setChecked    (Util::getSetting("downloadTempMin", false).toBool());
//    chkTempMax->setChecked    (Util::getSetting("downloadTempMax", false).toBool());
    chkSnowDepth->setChecked  (Util::getSetting("downloadSnowDepth", true).toBool());
    chkSnowCateg->setChecked  (Util::getSetting("downloadSnowCateg", true).toBool());
    chkFrzRainCateg->setChecked  (Util::getSetting("downloadFrzRainCateg", true).toBool());
    chkCAPEsfc->setChecked  (Util::getSetting("downloadCAPEsfc", true).toBool());
    chkCINsfc->setChecked  (Util::getSetting("downloadCINsfc", true).toBool());
    chkReflectivity->setChecked  (Util::getSetting("downloadReflectivity", true).toBool());
    chkGUSTsfc->setChecked  (Util::getSetting("downloadGUSTsfc", true).toBool());
//    chkSUNSDsfc->setChecked (Util::getSetting("downloadSUNSDsfc", false).toBool());
    //----------------------------------------------------------------
    chkAltitude1000  = new QCheckBox ("1000 "+tr("mb"));
    assert (chkAltitude1000);
    chkAltitude1000->setChecked  (Util::getSetting("downloadAltitudeData1000", false).toBool());
    chkAltitude925  = new QCheckBox ("925 "+tr("mb"));
    assert (chkAltitude925);
    chkAltitude925->setChecked  (Util::getSetting("downloadAltitudeData925", false).toBool());

    chkAltitude850  = new QCheckBox ("850 "+tr("mb"));
    assert (chkAltitude850);
    chkAltitude850->setChecked  (Util::getSetting("downloadAltitudeData850", false).toBool());
    chkAltitude700  = new QCheckBox ("700 "+tr("mb"));
    assert (chkAltitude700);
    chkAltitude700->setChecked  (Util::getSetting("downloadAltitudeData700", false).toBool());
    
    chkAltitude600  = new QCheckBox ("600 "+tr("mb"));
    assert (chkAltitude600);
    chkAltitude600->setChecked  (Util::getSetting("downloadAltitudeData600", false).toBool());

    chkAltitude500  = new QCheckBox ("500 "+tr("mb"));
    assert (chkAltitude500);
    chkAltitude500->setChecked  (Util::getSetting("downloadAltitudeData500", false).toBool());
    
    chkAltitude400  = new QCheckBox ("400 "+tr("mb"));
    assert (chkAltitude400);
    chkAltitude400->setChecked  (Util::getSetting("downloadAltitudeData400", false).toBool());

    chkAltitude300  = new QCheckBox ("300 "+tr("mb"));
    assert (chkAltitude300);
    chkAltitude300->setChecked  (Util::getSetting("downloadAltitudeData300", false).toBool());
    chkAltitude250  = new QCheckBox ("250 "+tr("mb"));
    assert (chkAltitude250);
    chkAltitude250->setChecked  (Util::getSetting("downloadAltitudeData250", false).toBool());
    chkAltitude200  = new QCheckBox ("200 "+tr("mb"));
    assert (chkAltitude200);
    chkAltitude200->setChecked  (Util::getSetting("downloadAltitudeData200", false).toBool());

    chkAltitude_SkewT  = new QCheckBox (tr("Skewt-T"));
    assert (chkAltitude_SkewT);
    chkAltitude_SkewT->setChecked  (Util::getSetting("downloadSkewtData", false).toBool());

    chkAltitude_All = new QCheckBox (tr("All"));
    assert (chkAltitude_All);
    altitudeBoxes << chkAltitude1000 << chkAltitude925 << chkAltitude850
                  << chkAltitude700 << chkAltitude600 << chkAltitude500
                  << chkAltitude400 << chkAltitude300 << chkAltitude250
                  << chkAltitude200;
    //----------------------------------------------------------------
    // More data
    //----------------------------------------------------------------
    for (const auto &label : moreDataLabels) {
        MoreData data;
        data.code   = label.code;
        data.box    = new QCheckBox (tr(label.label));
        data.wanted = Util::getSetting("downloadMore_"+data.code, false).toBool();
        data.box->setEnabled (false);           // see updateMoreData()
        moreData << data;
    }
    chkMoreData_All = new QCheckBox (tr("All"));
    //----------------------------------------------------------------
    // Waves
    //----------------------------------------------------------------
    chkWaveSig  = new QCheckBox (tr("Significant height"));
    assert (chkWaveSig);
    chkWaveSwell  = new QCheckBox (tr("Swell"));
    assert (chkWaveSwell);
    chkWaveWind  = new QCheckBox (tr("Wind waves"));
    assert (chkWaveWind);
    
    chkWaveSig->setChecked  (Util::getSetting("downoadWaveSig", false).toBool());
    chkWaveSwell->setChecked  (Util::getSetting("downloadWaveSwell", false).toBool());
    chkWaveWind->setChecked  (Util::getSetting("downloadWaveWind", false).toBool());
    
    //----------------------------------------------------------------
    btOK     = new QPushButton(tr("Download"), this);
    assert(btOK);
    btProxy = new QPushButton(tr("Connection"), this);
    assert(btProxy);
    btApiKeys = new QPushButton(tr("API keys..."), this);
    assert(btApiKeys);
    btCancel = new QPushButton(tr("Cancel"), this);
    assert(btCancel);

    // Two bars: overall progress counts files, the lower one tracks the bytes
    // of the file currently in flight.
    progressBar = new QProgressBar();
    assert(progressBar);
    progressBarOverall = new QProgressBar();
    assert(progressBarOverall);
    resetProgressBars ();

    QLayout  *tlay, *vlay;
    QGridLayout  *tgrid;
    //------------------------------------------------
    // Layout of widgets
    //------------------------------------------------
    ftmp = new QFrame(this);
    tgrid = new QGridLayout(ftmp);
    assert(tgrid);
    tgrid->setContentsMargins (0,0,0,0);
        tgrid->addWidget( new QLabel(tr("Latitude min :")), 0, 0, Qt::AlignRight);
        tgrid->addWidget( sbSouth, 0, 1);
        tgrid->addWidget( new QLabel(tr("Latitude max :")), 0, 2, Qt::AlignRight);
        tgrid->addWidget( sbNorth, 0, 3);
        tgrid->addWidget( new QLabel(tr("Longitude min :")), 1, 0, Qt::AlignRight);
        tgrid->addWidget( sbWest, 1, 1);
        tgrid->addWidget( new QLabel(tr("Longitude max :")), 1, 2, Qt::AlignRight);
        tgrid->addWidget( sbEast, 1, 3);
        tgrid->addWidget( chkCrop, 2, 0, 1, 4);
    lay->addWidget( ftmp);
    //-------------------------
    addSeparator (lay, 'H');


    ftmp = new QFrame(this);
    tgrid = new QGridLayout(ftmp);
    assert(tgrid);
    tgrid->setContentsMargins (0,0,0,0);
    QLabel* atmLabel = new QLabel;
    atmLabel->setText(tr("Atmospheric Model :"));
    atmLabel->setStyleSheet("font-weight: bold; color:orange;");
    tgrid->addWidget( atmLabel, 0, 0, Qt::AlignRight);
    tgrid->addWidget( cbModel, 0, 1);
    //-------------------------
//    addSeparator (tlay, 'V');
    //-------------------------
    QLabel* wvLabel = new QLabel;
    wvLabel->setText(tr("Wave Model :"));
    wvLabel->setStyleSheet("font-weight: bold; color:orange;");
    tgrid->addWidget( wvLabel, 0, 2, Qt::AlignRight);
    tgrid->addWidget( cbWvModel, 0, 3);
    lay->addWidget( ftmp);


    addSeparator (lay, 'H');
    //-------------------------
    ftmp = new QFrame(this);
    tlay = new QHBoxLayout(ftmp);
    assert(tlay);
    tlay->setContentsMargins (0,0,0,0);
        tlay->addWidget( new QLabel(tr("Resolution:")));
        tlay->addWidget( cbResolution);
        tlay->addWidget( new QLabel(tr("°")));
        //-------------------------
        addSeparator (tlay, 'V'); 
        //-------------------------
        tlay->addWidget( new QLabel(tr("Interval:")));
        tlay->addWidget( cbInterval);
        tlay->addWidget( new QLabel(tr("hours")));
        //-------------------------
        addSeparator (tlay, 'V'); 
        //-------------------------
        tlay->addWidget( new QLabel(tr("Period:")));
        tlay->addWidget( cbDays);
        tlay->addWidget( new QLabel(tr("days")));
        //-------------------------
        addSeparator (tlay, 'V'); 
        //-------------------------
        tlay->addWidget( new QLabel(tr("Run cycle:")));
        tlay->addWidget( cbRunCycle);
    lay->addWidget( ftmp);
    //-------------------------
    addSeparator (lay, 'H'); 
    //-------------------------
    QTabWidget *tabWidget = new QTabWidget (this);
    lay->addWidget (tabWidget);
    //-------------------------------------------
    // Standard TAB
    //-------------------------------------------
    QWidget  *tabbox;
    ftmp = new QFrame (this);
    tgrid = new QGridLayout (ftmp);
    assert (tgrid);
    tgrid->setContentsMargins (4,2,4,2);
    tgrid->setSpacing (2);
        // Column 1
        col = 0;
        lig = 0;
        tgrid->addWidget( chkWind ,      lig++, col, Qt::AlignLeft);
        tgrid->addWidget( chkGUSTsfc , lig++, col, Qt::AlignLeft);
        tgrid->addWidget( chkPressure ,  lig++, col, Qt::AlignLeft);
        tgrid->addWidget( chkTemp ,      lig++, col, Qt::AlignLeft);
//		tgrid->addWidget( chkTempMin ,   lig++, col, Qt::AlignLeft);
//		tgrid->addWidget( chkTempMax ,   lig++, col, Qt::AlignLeft);
        tgrid->addWidget( chkIsotherm0 , lig++, col, Qt::AlignLeft);
        tgrid->addWidget( chkCAPEsfc , lig++, col, Qt::AlignLeft);
        tgrid->addWidget( chkCINsfc , lig++, col, Qt::AlignLeft);

        // CAPE + CIN in the same frame
//		ftmp2 = new QFrame(this);
//		assert (ftmp2);
//		tlay = new QHBoxLayout (ftmp2);
//		assert (tlay);
//		tlay->setContentsMargins (0,0,0,0);
//			tlay->addWidget( chkCAPEsfc );
//			tlay->addWidget( chkCINsfc );
//		tgrid->addWidget( ftmp2,  lig++, col, Qt::AlignLeft);
        // Colonne 2
        col = 1;
        lig = 0;
        tgrid->addWidget( chkReflectivity ,   lig++, col, Qt::AlignLeft);
        tgrid->addWidget( chkCloud ,   lig++, col, Qt::AlignLeft);
        tgrid->addWidget( chkHumid ,   lig++, col, Qt::AlignLeft);
        tgrid->addWidget( chkRain ,    lig++, col, Qt::AlignLeft);
        tgrid->addWidget( chkSnowCateg ,  lig++, col, Qt::AlignLeft);
        tgrid->addWidget( chkSnowDepth ,  lig++, col, Qt::AlignLeft);
        tgrid->addWidget( chkFrzRainCateg , lig++, col, Qt::AlignLeft);
    tabWidget->addTab (ftmp, tr("Surface Data"));
    //-------------------------------------------
    // More data TAB
    //-------------------------------------------
    ftmp = new QFrame (this);
    tgrid = new QGridLayout (ftmp);
    tgrid->setContentsMargins (4,2,4,2);
    tgrid->setSpacing (2);
    tgrid->addWidget (new QLabel (
            tr("Published by ICON-EU and ICON-2I, not all of them by both models.")),
            0, 0, 1, 2);
    {
        const int nbrows = (moreData.size() + 1) / 2;
        for (int i=0; i < moreData.size(); i++)
            tgrid->addWidget (moreData.at(i).box, 1 + i%nbrows, i/nbrows, Qt::AlignLeft);
        tgrid->addWidget (chkMoreData_All, 1 + nbrows, 0, Qt::AlignLeft);
    }
    tabWidget->addTab (ftmp, tr("More Data"));
    //-------------------------------------------
    // Altitude TAB
    //-------------------------------------------
    tabbox = new QWidget (ftmp);
    assert (tabbox);
    vlay = new QVBoxLayout (tabbox);
    assert (vlay);
    vlay->addWidget (new QLabel (
            tr("Atmosphere: geopotential altitude, wind, temperature, theta-e, relative humidity.") 
            +"\n"+
            tr("Warning: Selecting this data significantly increases the size of the GRIB file.")
        ));
        ftmp = new QFrame(this);
        assert (ftmp);
        tlay = new QHBoxLayout (ftmp);
        assert (tlay);
        tlay->setContentsMargins (0,0,0,0);
        QFrame *fgrid = new QFrame(this);
        assert (fgrid);
        QGridLayout *gtmp = new QGridLayout (fgrid);
        assert (gtmp);
        gtmp->setContentsMargins (0,0,0,0);
            for (int i=0; i < altitudeBoxes.size(); i++)
                gtmp->addWidget (altitudeBoxes.at(i), i/5, i%5);
        tlay->addWidget (fgrid);
        addSeparator (tlay, 'V'); 
        tlay->addWidget (chkAltitude_All);
        addSeparator (tlay, 'V'); 
        tlay->addWidget (chkAltitude_SkewT);
    vlay->addWidget (ftmp);
    tabWidget->addTab (tabbox, tr("Altitude Data"));
    //-------------------------------------------
    // Waves TAB
    //-------------------------------------------
    tabbox = new QWidget (ftmp);
    assert (tabbox);
    tgrid = new QGridLayout (tabbox);
    assert (tgrid);
    tgrid->setContentsMargins (4,2,4,2);
    tgrid->setSpacing (1);
        // Colonne 1
        col = 0;
        lig = 0;
        tgrid->addWidget (chkWaveSig, lig++, col, Qt::AlignLeft);
        tgrid->addWidget (chkWaveSwell, lig++, col, Qt::AlignLeft);
        tgrid->addWidget (chkWaveWind, lig++, col, Qt::AlignLeft);
        

    tabWidget->addTab (tabbox, tr("Wave Data"));
    
    //-------------------------
    // Context note for the selected atmospheric model (see
    // updateSourceNote()): DWD throttles long-running ICON downloads
    // server-side, which users otherwise mistake for a broken download.
    //-------------------------
    lblSourceNote = new QLabel();
    assert(lblSourceNote);
    lblSourceNote->setWordWrap(true);
    lblSourceNote->setVisible(false);
    lay->addWidget(lblSourceNote);
    //-------------------------
    addSeparator (lay, 'H');
    //-------------------------
    {
        QGridLayout *pgrid = new QGridLayout();
        pgrid->setContentsMargins (0, 0, 0, 0);
        pgrid->addWidget (new QLabel (tr("Overall :")),  0, 0, Qt::AlignRight);
        pgrid->addWidget (progressBarOverall,            0, 1);
        pgrid->addWidget (new QLabel (tr("This file :")), 1, 0, Qt::AlignRight);
        pgrid->addWidget (progressBar,                   1, 1);
        lay->addLayout (pgrid);
    }
    //-------------------------
    labelMsg = new QLabel();
    labelMsg->setWordWrap(true);
    lay->addWidget( labelMsg );
    //-------------------------
    addSeparator (lay, 'H');
    //-------------------------
    ftmp = new QFrame(this);
    tlay = new QHBoxLayout(ftmp);
    assert(tlay);
    tlay->setContentsMargins (0,0,0,0);
        tlay->addWidget (btOK);
        tlay->addWidget (btProxy);
        tlay->addWidget (btApiKeys);
        tlay->addWidget (btCancel);
    lay->addWidget( ftmp);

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
    QFrame *ftmp;
    ftmp = new QFrame ();
    assert (ftmp);
    if (orientation == 'H') {
        ftmp->setFrameShape(QFrame::HLine);
    }
    else {
        ftmp->setFrameShape(QFrame::VLine);
    }
    ftmp->setStyleSheet ("color:#AAAAAA");
    return ftmp;
}









