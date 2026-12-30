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

#ifndef MODELRUNS_H
#define MODELRUNS_H

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QStringList>

class GribProvider;
class QNetworkAccessManager;
class QNetworkReply;

//---------------------------------------------------------------------------
// When a model runs. The hours are UTC.
//---------------------------------------------------------------------------
struct RunSchedule
{
    QList<int> cycles;          // hours of the main runs
    QList<int> shortCycles;     // runs between them, with a shorter forecast:
                                // only on request, never as the last run
    int lagHours = 5;           // from the start of a run to the end of its
                                // publication, when the server was not asked

    QList<int> allCycles () const;      // sorted
};

//---------------------------------------------------------------------------
// One run, as the server of the model has it.
//---------------------------------------------------------------------------
struct ModelRun
{
    enum State { Missing, Publishing, Complete };

    QDateTime time;             // start of the run, UTC
    State     state = Missing;
    int       lastHour = 0;     // end of the forecast, 0 when not known
    QDateTime published;        // when it was complete, if the server tells
};

//---------------------------------------------------------------------------
// The runs seen on the servers, for the whole program: the run announced to
// the user and the run downloaded must be the same one.
//---------------------------------------------------------------------------
class ModelRuns
{
    public:
        // The run a request gets, for "last" or for an hour like "06": the
        // newest one the server had when it was asked, or else the newest one
        // old enough to be there.
        static QDateTime resolve (const RunSchedule& schedule,
                                  const QString& model, const QString& cycle,
                                  const QDateTime& now
                                        = QDateTime::currentDateTimeUtc ());

        // Newest first; empty when the server was never asked.
        static QList<ModelRun> runs (const QString& model);
        static void store (const QString& model, const QList<ModelRun>& runs,
                           const QDateTime& now
                                        = QDateTime::currentDateTimeUtc ());
        // Is what is known still good, or should the server be asked again?
        static bool isFresh (const QString& model, const QDateTime& now
                                        = QDateTime::currentDateTimeUtc ());
        // The same, from a list of the runs the server has. One that has just
        // started is not taken as complete.
        static void storeListed (const GribProvider& provider,
                                 const QString& model,
                                 const QList<QDateTime>& listed);
        static void clear ();

        // Every run that started in the last hours, newest first.
        static QList<QDateTime> startedRuns (const QList<int>& cycles,
                                             int hours, const QDateTime& now);

        // When the run after the newest main one should be complete, from the
        // time the last ones took. False when nothing is known.
        static bool nextRun (const RunSchedule& schedule, const QString& model,
                             ModelRun& next);

    private:
        struct Known
        {
            QDateTime       checked;
            QList<ModelRun> runs;
        };
        static QHash<QString, Known>& known ();
};

//---------------------------------------------------------------------------
// Asks the servers which runs of some models they have. Only the headers of a
// few files are read: the last file of a run tells that it is complete, and
// when. The answers go to ModelRuns.
//---------------------------------------------------------------------------
class RunChecker : public QObject
{ Q_OBJECT
    public:
        RunChecker (QNetworkAccessManager *manager, QObject *parent);
        ~RunChecker () override;

        void check (const QStringList& models);
        void stop ();
        bool isRunning () const {return ! jobs.isEmpty ();}

    signals:
        // error: why nothing is known, empty when the server answered.
        void modelChecked (QString model, QString error);
        void finished ();

    private:
        struct Job
        {
            const GribProvider *provider = nullptr;
            QList<ModelRun>     runs;
            QString             error;
            QString             refused;    // see askFile()
            int                 pending = 0;
            bool                lookingForStart = false;
        };

        void checkRuns (const QString& model);
        void checkCatalogue (const QString& model);
        void askFile (const QString& model, int run, int hour, bool again);
        void runAnswered (const QString& model);
        void done (const QString& model, QString error);
        QNetworkReply * send (const QString& url, bool onlyHeaders);
        static QString errorText (QNetworkReply *reply);

        QNetworkAccessManager  *networkManager;
        QHash<QString, Job>     jobs;
        QList<QNetworkReply *>  replies;
};

#endif
