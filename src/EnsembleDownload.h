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


#ifndef ENSEMBLEDOWNLOAD_H
#define ENSEMBLEDOWNLOAD_H

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QThreadPool>
#include <map>
#include <memory>
#include <vector>

#include "EnsembleStore.h"
#include "GribProvider.h"

class QNetworkAccessManager;
class QNetworkReply;

//---------------------------------------------------------------------------
// Looks for the last run that all the models have, and downloads from their servers the
// fields that a comparison lacks: only those, one by one. The servers work together, and
// one that does not answer does not stop the others.
//---------------------------------------------------------------------------
class EnsembleDownload : public QObject
{
    Q_OBJECT

    public:
        EnsembleDownload (QNetworkAccessManager *manager, QObject *parent);
        ~EnsembleDownload () override;

        EnsembleStore &store ()             {return *fields;}
        // For the calculations in other threads: it can live longer than this object.
        std::shared_ptr<const EnsembleStore> sharedStore () const   {return fields;}

        struct Request
        {
            std::vector<int> quantities;
            int     days = 5;
            GeoArea area {};                // where the values are needed
        };
        // Around a point: all the domain of ICON-EU if the point is in it, because two of the
        // servers send it anyway and then any other point of Europe is free of charge.
        static GeoArea areaAround (double lon, double lat);
        // The models that have the whole area.
        static std::vector<int> modelsFor (const GeoArea &area);

        // The run to compare: of 00 or 12 UTC, complete on all the servers that answer.
        // Invalid: not known yet.
        QDateTime commonRun (const std::vector<int> &models) const;
        // Asks the servers, if what is known is old: then runKnown ().
        void lookForRun ();
        bool isLookingForRun () const;
        // The last hour of the forecast of each model in a run; 0: it does not take part.
        std::vector<int> lastHours (const GeoArea &area) const;

        // Bytes still to download, for each model.
        std::vector<qint64> missingBytes (const Request &request) const;

        void start (const Request &request);        // then finished ()
        void cancel ();
        void stopAll ();            // the same without finished (): the program is closing
        bool isRunning () const             {return running;}
        // Without the pauses that the servers ask for (tests).
        void setHurried (bool on)           {isHurried = on;}

        // After a download: why a model is not there, or not complete; empty: nothing to say.
        const QStringList &problems () const {return problemList;}

    signals:
        void runKnown ();
        void progress (int done, int total, qint64 bytes);
        void finished (bool complete);      // false: cancelled

    private:
        struct Task
        {
            GribRequestParams request;
            QString url;                    // empty: still to be asked to the provider
            qint64  begin = -1, end = -1;   // bytes
            bool    isIndex = false;
            bool    isGeometry = false;     // the cells of ICON-EU, before any field
            int     attempts = 0;
        };
        struct Job                          // of one model
        {
            int model = 0;
            const GribProvider *provider = nullptr;
            QList<Task> waiting;
            int  flying = 0;                // requests sent
            int  working = 0;               // answers being cut
            int  notThere = 0;              // fields
            QString problem;
            QElapsedTimer lastSent;
            bool isTimerOn = false;
            bool needsGeometry = false;
            std::shared_ptr<GribCropper> cropper;
            QThreadPool worker;             // one thread: the cropper is for one at a time
            bool isOver () const {return waiting.isEmpty () && flying == 0 && working == 0;}
        };

        QNetworkAccessManager *network;
        RunChecker            *checker;
        std::shared_ptr<EnsembleStore> fields = std::make_shared<EnsembleStore> ();
        GeoArea                area {};
        std::vector<std::shared_ptr<Job>> jobs;
        QList<QNetworkReply *> replies;
        QStringList            problemList;
        // The cells of ICON-EU, the same in all the runs, and the cropper that knows them.
        QByteArray             latitudes, longitudes;
        bool hasGeometry () const   {return ! latitudes.isEmpty () && ! longitudes.isEmpty ();}
        std::shared_ptr<GribCropper> cropperOfCells;
        GeoArea                areaOfCells {};
        bool   running = false;
        bool   isStarting = false;          // the run first
        bool   isHurried = false;
        Request wanted;
        int    done = 0, total = 0;
        qint64 bytes = 0;

        QList<GribRequestParams> missing (const Request &request, int model,
                                          const QDateTime &run) const;
        void begin ();
        void send (const std::shared_ptr<Job> &job);
        void answered (const std::shared_ptr<Job> &job, const Task &task, QNetworkReply *reply);
        void retry (const std::shared_ptr<Job> &job, Task task, const QString &why);
        void fail (const std::shared_ptr<Job> &job, const QString &why);
        void received (const std::shared_ptr<Job> &job, const Task &task, const QByteArray &body);
        void next (const std::shared_ptr<Job> &job);
        bool isMine (const std::shared_ptr<Job> &job) const;    // not of a download cancelled
};

#endif
