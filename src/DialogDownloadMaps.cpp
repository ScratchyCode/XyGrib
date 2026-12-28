/**********************************************************************
XyGrib: meteorologic GRIB file data viewer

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

#include "DialogDownloadMaps.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QtMath>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>
#include "MapDataFiles.h"
#include "Util.h"

//-------------------------------------------------------------------------------
// Where the pack is hosted: a release on GitHub, so the download does not
// depend on a third-party file server staying online.
static const char *kMapDataUrl =
        "https://github.com/tizbac/XyGrib/releases/download/"
        "v1.3.0-data-gshhs/";

static double toMB (qint64 bytes)
{
    return bytes / 1048576.0;
}

// Already installed by an earlier download?
static bool isInstalled (const MapDataFile& f)
{
    return QFileInfo (DialogDownloadMaps::installDir ()
                      + QString::fromLatin1 (f.name)).size () == f.size;
}

//-------------------------------------------------------------------------------
QString DialogDownloadMaps::installDir ()
{
    // One source of truth with the readers' search path.
    return Util::pathGshhsExtra ();
}

//-------------------------------------------------------------------------------
DialogDownloadMaps::DialogDownloadMaps (QWidget *parent)
    : QDialog (parent)
{
    setWindowTitle (tr("High-resolution maps"));
    nam = new QNetworkAccessManager (this);
    // NOTE: no connect(nam->finished, onFileFinished): the manager emits
    // finished for EVERY reply, which re-entered the handler with the next
    // (empty) reply's buffer and made every file look unpackable.

    QVBoxLayout *lay = new QVBoxLayout (this);

    info = new QLabel (this);
    info->setWordWrap (true);
    lay->addWidget (info);

    bar = new QProgressBar (this);
    bar->setVisible (false);
    lay->addWidget (bar);

    QHBoxLayout *h = new QHBoxLayout;
    btHigh = new QPushButton (tr("Download high detail"), this);
    btFull = new QPushButton (tr("Download full detail"), this);
    btClose = new QPushButton (tr("Not now"), this);
    h->addWidget (btHigh);
    h->addWidget (btFull);
    h->addWidget (btClose);
    lay->addLayout (h);

    connect (btHigh, &QPushButton::clicked, this, [&] { startDownload (0); });
    connect (btFull, &QPushButton::clicked, this, [&] { startDownload (1); });
    connect (btClose, &QPushButton::clicked, this, &DialogDownloadMaps::cancel);

    showChoices ();
    resize (480, 260);
}

//-------------------------------------------------------------------------------
// The style sheet gives the buttons a minimum width that may be too small for
// their texts, and applies only now.
void DialogDownloadMaps::showEvent (QShowEvent *event)
{
    QDialog::showEvent (event);
    resize (size ().expandedTo (sizeHint ()));
}

//-------------------------------------------------------------------------------
// The first page: what can be downloaded, and what is there already.
//-------------------------------------------------------------------------------
void DialogDownloadMaps::showChoices ()
{
    info->setText (
            tr("The map data shipped with XyGrib is coarse. Download the "
               "optional high-resolution set for detailed coastlines and "
               "country borders?\n\n"
               "High detail: ~23 MB\n"
               "Full detail: ~115 MB\n\n"
               "The files are installed in\n%1\n")
                .arg (installDir ()));
    bool haveHigh = true, haveFull = true;
    for (const MapDataFile& f : mapDataFiles ()) {
        if (!isInstalled (f)) {
            if (f.tier == 0) haveHigh = false;
            else haveFull = false;
        }
    }
    btHigh->setEnabled (!haveHigh);
    btFull->setEnabled (!haveHigh || !haveFull);
    btHigh->setText (haveHigh ? tr("High detail (installed)")
                              : tr("Download high detail"));
    btFull->setText (haveHigh && haveFull ? tr("Full detail (installed)")
                                          : tr("Download full detail"));
    btClose->setText (tr("Not now"));
    bar->setVisible (false);
}

//-------------------------------------------------------------------------------
void DialogDownloadMaps::startDownload (int tier)
{
    files.clear ();
    qint64 total = 0;
    for (const MapDataFile& f : mapDataFiles ()) {
        // What an interrupted download left in place is complete.
        if (f.tier <= tier && !isInstalled (f)) {
            files.push_back (f);
            total += f.packedSize;
        }
    }
    if (files.empty ())
        return;
    index = -1;
    doneBytes = 0;
    cancelled = false;
    btHigh->setEnabled (false);
    btFull->setEnabled (false);
    btClose->setText (tr("Cancel"));
    bar->setRange (0, qCeil (toMB (total)));
    bar->setValue (0);
    bar->setVisible (true);
    info->setText (tr("Downloading..."));
    startNextFile ();
}

//-------------------------------------------------------------------------------
void DialogDownloadMaps::startNextFile ()
{
    if (cancelled)
        return;
    index++;
    if (index >= int (files.size ())) {
        btClose->setText (tr("Close"));
        btClose->setEnabled (true);
        info->setText (tr("High-resolution maps are installed."));
        emit downloadFinished ();
        return;
    }
    attempts = 0;
    buffer.clear ();
    issueRequest ();
}

//-------------------------------------------------------------------------------
// Issue the GET for files.at(index). Split out so a failed transfer can be
// re-issued for the same file without advancing.
//-------------------------------------------------------------------------------
void DialogDownloadMaps::issueRequest ()
{
    const QString name = QString::fromLatin1 (files.at (index).name);
    info->setText (tr("Downloading %1 (%2 of %3)...")
                           .arg (name).arg (index + 1).arg (int (files.size ())));
    reply = nam->get (QNetworkRequest (QUrl (QString::fromLatin1 (kMapDataUrl)
                                             + name + ".bz2")));
    connect (reply, &QNetworkReply::readyRead, this, [this] {
        buffer += reply->readAll ();
        bar->setValue (int (toMB (doneBytes + buffer.size ())));
    });
    connect (reply, &QNetworkReply::errorOccurred, this,
             &DialogDownloadMaps::onFileError);
    connect (reply, &QNetworkReply::finished, this,
             &DialogDownloadMaps::onFileFinished);
}

//-------------------------------------------------------------------------------
// Re-issue the current file from scratch (simple and safe: a resumed
// transfer that the server answers with 200 instead of 206 would
// otherwise duplicate the prefix).
//-------------------------------------------------------------------------------
void DialogDownloadMaps::retryCurrentFile ()
{
    if (cancelled || index < 0 || index >= int (files.size ()))
        return;
    buffer.clear ();
    issueRequest ();
}

//-------------------------------------------------------------------------------
void DialogDownloadMaps::onFileError ()
{
    if (cancelled || reply == nullptr)
        return;
    failCurrentFile (reply->errorString ());
}

//-------------------------------------------------------------------------------
void DialogDownloadMaps::failCurrentFile (const QString& err)
{
    if (reply != nullptr) {
        reply->deleteLater ();
        reply = nullptr;
    }
    // Transient transport failures (HTTP/2 stream resets, connection
    // closed mid-transfer) are common on long downloads, and so are files
    // that arrive damaged through a proxy: retry the same file with
    // exponential backoff before giving up.
    if (attempts < 5) {
        attempts++;
        const int waitMs = qMin (1000 * (1 << (attempts - 1)), 15000);
        info->setText (tr("Connection problem (%1) - retry %2 of 5 in %3 s...")
                               .arg (err).arg (attempts).arg (waitMs / 1000));
        QTimer::singleShot (waitMs, this, [&] { retryCurrentFile (); });
        return;
    }
    btHigh->setEnabled (true);
    btFull->setEnabled (true);
    btClose->setText (tr("Not now"));
    bar->setVisible (false);
    info->setText (tr("Download failed: %1").arg (err));
}

//-------------------------------------------------------------------------------
void DialogDownloadMaps::onFileFinished ()
{
    if (cancelled || reply == nullptr)
        return;
    if (reply->error () != QNetworkReply::NoError) {
        onFileError ();
        return;
    }
    const MapDataFile file = files.at (index);
    buffer += reply->readAll ();
    QString err;
    const QByteArray plain = unpackMapDataFile (file, buffer, &err);
    if (plain.isEmpty ()) {
        failCurrentFile (err);
        return;
    }
    QDir ().mkpath (installDir ());
    if (!installMapDataFile (installDir () + QString::fromLatin1 (file.name),
                             plain, &err)) {
        attempts = 5;       // disk full or read-only: retrying cannot help
        failCurrentFile (err);
        return;
    }
    doneBytes += file.packedSize;
    bar->setValue (index+1 == int (files.size ())
                        ? bar->maximum () : int (toMB (doneBytes)));
    reply->deleteLater ();
    reply = nullptr;
    startNextFile ();
}

//-------------------------------------------------------------------------------
void DialogDownloadMaps::cancel ()
{
    cancelled = true;
    if (reply != nullptr) {
        reply->abort ();
        reply->deleteLater ();
        reply = nullptr;
    }
    reject ();
    showChoices ();         // for the next time the dialog opens
}
