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

/*************************

Download GRIB File.

Data is always fetched directly from upstream providers (NOAA NOMADS,
DWD open data, ...): a GribProvider turns the request into a list of
URLs and the responses are concatenated into one multi-message GRIB2
file on disk: a long forecast takes gigabytes, too much for the memory. The legacy OpenGribs broker has been removed; the server it
talked to no longer exists.

*************************/

#ifndef FILELOADER_GRIB_H
#define FILELOADER_GRIB_H

#include <QObject>
#include <QtNetwork>
#include <QList>
#include <QTemporaryFile>

#include <memory>

#include "FileLoader.h"
#include "Util.h"
#include "GribProvider.h"

class FileLoaderGRIB : public QObject, FileLoader
{ Q_OBJECT
    public:
        FileLoaderGRIB (QNetworkAccessManager *manager, QWidget *parent);
        ~FileLoaderGRIB();

        // Does the provider for this model/wave model honour the requested
        // area? The download dialog warns when it does not.
        static bool atmModelSupportsCrop (const QString& model);
        static bool waveModelSupportsCrop (const QString& waveModel);

        // What else than the usual data the provider of a model has, and what
        // a request would cost (see GribProvider).
        static QStringList moreData (const QString& model);
        static bool estimateSize (const GribRequestParams& p,
                                  GribSizeEstimate& size);

        void getGribFile (const GribRequestParams& p);
        void stop();
        void abort();

    private:
        std::unique_ptr<QTemporaryFile> content;    // what was received so far
        QWidget *parent;

        bool downloadError;

        //--- direct-provider download state ---
        QList<GribRangeTask>    localTasks;     // files (or byte ranges) to fetch
        int                     localIndex;     // number of tasks done / in flight
        int                     localTotal;     // task count, for progress
        qint64                  localDone;      // bytes accumulated
        int                     localFetched;   // GRIB bodies accepted
        int                     localSkipped;   // optional fields not published
        int                     localCoordCount;// leading CLAT/CLON URLs
        const GribProvider*     localAtmProvider;   // of the first tasks...
        int                     localAtmCount;      // ...this many
        GribRequestParams       localAtmRequest;
        QString                 localSuggested; // suggested save name
        QString                 localSourceName;// provider label for messages
        QList<QNetworkReply *>  localReplies;   // everything outstanding

        //--- index-based providers (ECMWF open data) ---
        // Descriptor files are fetched first, one at a time, and expanded
        // into byte-range tasks; the download phase then walks localTasks.
        struct IndexRequest
        {
            QString              url;
            const GribProvider*  provider;
            GribRequestParams    params;
        };
        QList<IndexRequest> localIndexQueue;     // descriptors not fetched yet
        bool                localResolving;      // true during the resolve phase
        bool                localCurrentIsIndex; // in-flight reply is a descriptor
        IndexRequest        localCurrentIndex;   // the descriptor in flight

        // Progress of the file in flight. Overall progress is the task count
        // (localIndex / localTotal); the per-file bar is these byte counts.
        qint64                  localCurDone;
        qint64                  localCurTotal;

        // Automatic retry counter for the step currently in flight.
        int                     localAttempt;

        void startLocalDownload (const GribRequestParams& p);
        void fetchNextLocalUrl ();
        void startFetch (const QString& url, qint64 begin, qint64 end);
        void retryCurrentStep ();
        void scheduleRetry (const QString& why);
        void askUserRetry (const QString& why);
        static bool looksLikeGrib (const QByteArray& data);
        bool openContent ();
        void failDownload (const QString& why);
        void emitDownloadProgress ();

    public slots:
        void slotNetworkError (QNetworkReply::NetworkError);
        void slotLocalStepFinished ();
        void slotLocalStepProgress (qint64 done, qint64 total);

    signals:
        // The file is deleted with the loader: move it or copy it.
        void signalGribDataReceived (QString fileName, QString suggestedName);
        // Two-bar download progress:
        //   fileDone/fileTotal   overall completion, counted in files
        //   fileBytesDone/Total  current file, in bytes (total <= 0 while unknown)
        //   allBytesDone         bytes received over the whole download, for the speed display
        void signalGribDownloadProgress (int fileDone, int fileTotal,
                qint64 fileBytesDone, qint64 fileBytesTotal, qint64 allBytesDone);
        void signalGribSendMessage (QString msg);
        void signalGribStartLoadData ();
        void signalGribLoadError (QString msg);
};


#endif