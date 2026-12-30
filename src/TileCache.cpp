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


#include "TileCache.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSaveFile>
#include <algorithm>

#include "Util.h"

namespace {

const int TIMEOUT = 30*1000;                    // ms
const int PAUSE_MIN = 15, PAUSE_MAX = 300;      // seconds, without a network
const int RETRY_FAILED = 60;                    // seconds, for one tile
const int RETRY_OVERLOADED = 10;                // the first time, then the double
const int RETRY_REFUSED = 2;                    // the first time, then the double
const int RETRY_MISSING = 24*3600;              // the server does not have it

qint64 now () {return QDateTime::currentMSecsSinceEpoch ();}

} // namespace

//---------------------------------------------------------------------------
TileCache::TileCache (QNetworkAccessManager *manager, const QString &directory,
                      QObject *parent)
    : QObject (parent), manager (manager), directory (directory)
{
    memory.setMaxCost (128 * 1024);             // KB
    timerRetry.setSingleShot (true);
    connect (&timerRetry, &QTimer::timeout, this, &TileCache::arrived);
}
//---------------------------------------------------------------------------
TileCache::~TileCache ()
{
    if (! manager)
        return;                 // the replies went away with it
    const QList<QNetworkReply *> replies = running.keys ();
    for (QNetworkReply *reply : replies) {
        reply->disconnect (this);
        reply->abort ();
        reply->deleteLater ();
    }
}

//---------------------------------------------------------------------------
QString TileCache::fileOf (const QString &key) const
{
    return directory + "/" + key + ".png";
}

//---------------------------------------------------------------------------
QImage TileCache::tile (const Source &source, int level, int x, int y, bool ask)
{
    const QString key = QString ("%1/%2/%3_%4").arg (source.name).arg (level).arg (x).arg (y);
    const auto adapted = [adapt = source.adapt, level, x, y] (const QImage &image) {
        return adapt && ! image.isNull () ? adapt (image, level, x, y) : image;
    };
    const auto request = [&] {
        const qint64 delay = notBefore.value (key) - now ();
        if (ask && delay <= 0)
            waiting << Request {key, source.address (level, x, y, refusals.value (key)),
                                adapted};
        else if (ask && delay <= 3600*1000)
            retryIn (int (delay / 1000) + 1);
    };
    if (const QImage *image = memory.object (key))
        return *image;

    const QFileInfo file (fileOf (key));
    if (file.exists ()) {
        const QImage image = adapted (QImage (file.filePath ()));
        if (! image.isNull ()) {
            memory.insert (key, new QImage (image), qMax (1, int (image.sizeInBytes () / 1024)));
            if (source.days > 0 && file.lastModified ().daysTo (QDateTime::currentDateTime ())
                                        > source.days)
                request ();             // the old one until then
            return image;
        }
    }
    request ();
    return QImage ();
}

//---------------------------------------------------------------------------
bool TileCache::isLoading (const Source &source) const
{
    const auto isOfIt = [name = source.name + "/"] (const Request &r) {
        return r.key.startsWith (name);
    };
    return std::any_of (waiting.cbegin (), waiting.cend (), isOfIt)
        || std::any_of (running.cbegin (), running.cend (), isOfIt);
}

//---------------------------------------------------------------------------
void TileCache::beginAsking ()
{
    waiting.clear ();
}
void TileCache::endAsking ()
{
    startRequests ();
}
//---------------------------------------------------------------------------
void TileCache::startRequests ()
{
    if (! manager || now () < pausedUntil)
        return;
    while (running.size () < maxRunning && ! waiting.isEmpty ()) {
        const Request request = waiting.takeFirst ();
        const bool already = std::any_of (running.cbegin (), running.cend (),
                                [&] (const Request &r) {return r.key == request.key;});
        if (already)
            continue;
        QNetworkRequest r = Util::makeNetworkRequest (request.url);
        r.setAttribute (QNetworkRequest::RedirectPolicyAttribute,
                        QNetworkRequest::NoLessSafeRedirectPolicy);
        r.setTransferTimeout (TIMEOUT);
        QNetworkReply *reply = manager->get (r);
        running.insert (reply, request);
        connect (reply, &QNetworkReply::finished, this, [this, reply] {finished (reply);});
    }
}

//---------------------------------------------------------------------------
void TileCache::finished (QNetworkReply *reply)
{
    const Request request = running.take (reply);
    reply->deleteLater ();
    const int status = reply->attribute (QNetworkRequest::HttpStatusCodeAttribute).toInt ();
    const QByteArray data = reply->readAll ();
    QImage sent, image;
    if (reply->error () == QNetworkReply::NoError && status == 200) {
        sent = QImage::fromData (data);
        image = request.adapt (sent);
    }

    if (! image.isNull ()) {
        pause = 0;
        notBefore.remove (request.key);
        refusals.remove (request.key);
        const QString file = fileOf (request.key);
        QDir ().mkpath (QFileInfo (file).path ());
        QSaveFile f (file);
        if (f.open (QIODevice::WriteOnly) && f.write (data) == data.size ())
            f.commit ();
        limitDiskSize ();
        memory.insert (request.key, new QImage (image),
                       qMax (1, int (image.sizeInBytes () / 1024)));
        emit arrived ();
    }
    else if (status == 0) {
        // No answer at all: no network, or the server is down.
        pause = qBound (PAUSE_MIN, pause*2, PAUSE_MAX);
        pausedUntil = now () + pause*1000;
        waiting.clear ();
        retryIn (pause);
    }
    else if (! sent.isNull () || (status == 200 && data.contains ("ServiceException"))) {
        // Not good, or the server of a map (WMS) has a problem: often a moment
        // later it works.
        const int seconds = RETRY_REFUSED << qMin (refusals [request.key] ++, 9);
        notBefore.insert (request.key, now () + seconds * qint64 (1000));
        retryIn (seconds);
    }
    else if (status >= 502 && status <= 504) {
        // Too many requests, of anybody
        const int seconds = RETRY_OVERLOADED << qMin (refusals [request.key] ++, 5);
        notBefore.insert (request.key, now () + seconds * qint64 (1000));
        retryIn (seconds);
    }
    else {
        const bool missing = status == 200 || status == 204 || status == 404;
        notBefore.insert (request.key, now ()
                            + (missing ? RETRY_MISSING : RETRY_FAILED) * qint64 (1000));
        if (! missing)
            retryIn (RETRY_FAILED);
    }
    startRequests ();
    if (! isLoading ())
        emit allAnswered ();
}

//---------------------------------------------------------------------------
void TileCache::retryIn (int seconds)
{
    if (! timerRetry.isActive () || timerRetry.remainingTime () > seconds*1000 + 100)
        timerRetry.start (seconds*1000 + 100);
}

//---------------------------------------------------------------------------
// The files kept for the longest time go first. Once for each session is
// enough: a session does not download that much.
//---------------------------------------------------------------------------
void TileCache::limitDiskSize ()
{
    if (sizeChecked)
        return;
    sizeChecked = true;
    QFileInfoList files;
    qint64 size = 0;
    QDirIterator it (directory, {"*.png"}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext ()) {
        it.next ();
        files << it.fileInfo ();
        size += files.last ().size ();
    }
    if (size <= maxDiskSize)
        return;
    std::sort (files.begin (), files.end (), [] (const QFileInfo &a, const QFileInfo &b) {
        return a.lastModified () < b.lastModified ();});
    for (const QFileInfo &file : files) {
        if (size <= maxDiskSize * 8/10)
            break;
        if (QFile::remove (file.filePath ()))
            size -= file.size ();
    }
}
