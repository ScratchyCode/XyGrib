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


#ifndef TILECACHE_H
#define TILECACHE_H

#include <QCache>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;

//---------------------------------------------------------------------------
// Pictures of the map squares ("tiles", in the usual numbering of the web
// maps), from a server. Those already seen are kept on the disk: at sea, those
// looked at in the harbour are still there. Without a network nothing is said:
// a tile that can't be had is asked again later, and what is drawn is what
// there is.
//---------------------------------------------------------------------------
class TileCache : public QObject
{
    Q_OBJECT

    public:
        struct Source
        {
            QString name;               // directory on the disk
            int     size = 256;         // of a tile, pixels
            int     minLevel = 0;       // the level n has 2^n x 2^n tiles
            int     maxLevel = 20;
            int     days = 0;           // then a tile is asked again; 0: never
            // refusals: how many times it was asked in vain, see finished ()
            std::function<QString (int level, int x, int y, int refusals)> address;
            // Optional, from what the server gives to the tile. Null: not good.
            std::function<QImage (const QImage &, int level, int x, int y)> adapt;
        };

        TileCache (QNetworkAccessManager *manager, const QString &directory,
                   QObject *parent = nullptr);
        ~TileCache ();

        // Null: not there (yet). ask: get it from the server.
        QImage tile (const Source &source, int level, int x, int y, bool ask);

        // The tiles asked between the two are the ones needed now: those asked
        // before and not started yet are forgotten.
        void beginAsking ();
        void endAsking ();

        bool isLoading () const {return ! running.isEmpty () || ! waiting.isEmpty ();}
        bool isLoading (const Source &source) const;
        bool isOffline () const {return pause > 0;}     // the last one had no answer

        qint64 maxDiskSize = 300 * 1024 * 1024;
        int    maxRunning = 8;          // requests at the same time

    signals:
        void arrived ();                // or it is time to ask again
        void allAnswered ();            // well or badly: nothing more is coming

    private:
        struct Request {QString key; QString url; std::function<QImage (const QImage &)> adapt;};

        QPointer<QNetworkAccessManager> manager;
        QString directory;
        QCache<QString, QImage> memory;
        QList<Request> waiting;
        QHash<QNetworkReply *, Request> running;
        QHash<QString, qint64> notBefore;       // failed: when to ask again, ms
        QHash<QString, int> refusals;           // one after the other
        qint64 pausedUntil = 0;                 // no network
        int    pause = 0;                       // seconds
        QTimer timerRetry;
        bool   sizeChecked = false;

        QString fileOf (const QString &key) const;
        void startRequests ();
        void finished (QNetworkReply *reply);
        void retryIn (int seconds);
        void limitDiskSize ();
};

#endif
