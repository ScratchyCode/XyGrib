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

#include "ModelRuns.h"

#include "GribProvider.h"
#include "Util.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimeZone>

#include <algorithm>

// The runs shown and offered: a day of them, and the same hour of the day
// before while today's run is on its way.
static const int HOURS_CHECKED = 30;
// A run complete for a model may be followed by another one after this.
static const int FRESH_SECONDS = 10*60;
static const int TIMEOUT_MS = 12*1000;

//---------------------------------------------------------------------------
QList<int> RunSchedule::allCycles () const
{
    QList<int> all = cycles + shortCycles;
    std::sort (all.begin (), all.end ());
    return all;
}

//---------------------------------------------------------------------------
QHash<QString, ModelRuns::Known>& ModelRuns::known ()
{
    static QHash<QString, Known> models;
    return models;
}

QList<ModelRun> ModelRuns::runs (const QString& model)
{
    return known ().value (model).runs;
}

void ModelRuns::store (const QString& model, const QList<ModelRun>& runs,
                       const QDateTime& now)
{
    known ().insert (model, Known { now, runs });
}

void ModelRuns::storeListed (const GribProvider& provider, const QString& model,
                             const QList<QDateTime>& listed)
{
    const QDateTime now = QDateTime::currentDateTimeUtc ();
    const RunSchedule schedule = provider.runSchedule (model);
    QList<ModelRun> runs;
    for (const QDateTime& time : startedRuns (schedule.allCycles (),
                                              HOURS_CHECKED, now)) {
        ModelRun run;
        run.time = time;
        run.lastHour = provider.lastForecastHour (model, time);
        if (listed.contains (time))
            run.state = time.addSecs (schedule.lagHours*3600) <= now
                            ? ModelRun::Complete : ModelRun::Publishing;
        runs << run;
    }
    store (model, runs, now);
}

bool ModelRuns::isFresh (const QString& model, const QDateTime& now)
{
    const QDateTime checked = known ().value (model).checked;
    return checked.isValid () && qAbs (checked.secsTo (now)) < FRESH_SECONDS;
}

void ModelRuns::clear ()
{
    known ().clear ();
}

//---------------------------------------------------------------------------
QList<QDateTime> ModelRuns::startedRuns (const QList<int>& cycles, int hours,
                                         const QDateTime& now)
{
    QList<QDateTime> started;
    for (int back = 0; back <= hours/24 + 1; back++) {
        const QDate day = now.toUTC ().date ().addDays (-back);
        for (int hour : cycles) {
            const QDateTime run (day, QTime (hour, 0), QTimeZone::utc ());
            if (run <= now && run.secsTo (now) <= hours*3600)
                started << run;
        }
    }
    std::sort (started.begin (), started.end (), std::greater<QDateTime> ());
    return started;
}

//---------------------------------------------------------------------------
QDateTime ModelRuns::resolve (const RunSchedule& schedule, const QString& model,
                              const QString& cycle, const QDateTime& now)
{
    QList<int> cycles = schedule.cycles;
    bool ok = false;
    const int hour = cycle.toInt (&ok);
    if (ok && schedule.allCycles ().contains (hour))
        cycles = QList<int> { hour };

    const QList<ModelRun> seen = runs (model);
    const bool fresh = isFresh (model, now);
    QDateTime guess;
    for (const QDateTime& run : startedRuns (cycles, 72, now)) {
        const bool due = run.addSecs (schedule.lagHours*3600) <= now;
        if (due && ! guess.isValid ())
            guess = run;
        for (const ModelRun& r : seen)
            if (r.time == run && r.state == ModelRun::Complete)
                return run;
        if (due && ! fresh)
            return run;
    }
    return guess;
}

//---------------------------------------------------------------------------
bool ModelRuns::nextRun (const RunSchedule& schedule, const QString& model,
                         ModelRun& next)
{
    // The main runs, as the last one says how long the next one will take
    QList<ModelRun> complete;
    for (const ModelRun& r : runs (model))
        if (r.state == ModelRun::Complete
                && schedule.cycles.contains (r.time.time ().hour ()))
            complete << r;
    if (complete.isEmpty ())
        return false;

    next = ModelRun ();
    const QDateTime newest = complete.first ().time;
    for (int hour = 1; hour <= 24 && ! next.time.isValid (); hour++) {
        const QDateTime run = newest.addSecs (hour*3600);
        if (schedule.cycles.contains (run.time ().hour ()))
            next.time = run;
    }
    for (const ModelRun& r : runs (model))
        if (r.time == next.time)
            next.state = r.state;

    // A run of the same hour or as long as this one, better than the others:
    // the short ones are ready sooner.
    qint64 delay = schedule.lagHours*3600;
    const ModelRun *like = nullptr;
    for (const ModelRun& r : complete) {
        if (! r.published.isValid ())
            continue;
        if (! like || r.time.time () == next.time.time ())
            like = &r;
    }
    if (like)
        delay = like->time.secsTo (like->published);
    next.published = next.time.addSecs (delay);
    return true;
}

//===========================================================================
RunChecker::RunChecker (QNetworkAccessManager *manager, QObject *parent)
    : QObject (parent), networkManager (manager)
{
}

RunChecker::~RunChecker ()
{
    stop ();
}

void RunChecker::stop ()
{
    jobs.clear ();
    const QList<QNetworkReply *> pending = replies;
    replies.clear ();
    for (QNetworkReply *reply : pending) {
        reply->disconnect (this);
        reply->abort ();
        reply->deleteLater ();
    }
}

//---------------------------------------------------------------------------
void RunChecker::check (const QStringList& models)
{
    for (const QString& model : models) {
        const GribProvider *provider = GribProvider::forModel (model);
        if (provider == nullptr || jobs.contains (model))
            continue;
        Job job;
        job.provider = provider;
        jobs.insert (model, job);
    }
    for (const QString& model : models) {
        if (! jobs.contains (model))
            continue;
        const GribProvider *provider = jobs.value (model).provider;
        if (! provider->unavailableReason (model).isEmpty ())
            done (model, provider->unavailableReason (model));
        else if (! provider->runCatalogueUrl (model).isEmpty ())
            checkCatalogue (model);
        else
            checkRuns (model);
    }
}

//---------------------------------------------------------------------------
QNetworkReply * RunChecker::send (const QString& url, bool onlyHeaders)
{
    QNetworkRequest request = Util::makeNetworkRequest (url);
    request.setTransferTimeout (TIMEOUT_MS);
    // the state of now, not the one a proxy remembers
    request.setAttribute (QNetworkRequest::CacheLoadControlAttribute,
                          QNetworkRequest::AlwaysNetwork);
    QNetworkReply *reply = onlyHeaders ? networkManager->head (request)
                                       : networkManager->get (request);
    replies << reply;
    return reply;
}

//---------------------------------------------------------------------------
// Never with the address: it can hold the key of the user.
QString RunChecker::errorText (QNetworkReply *reply)
{
    const int status = reply->attribute (
                QNetworkRequest::HttpStatusCodeAttribute).toInt ();
    if (status == 401 || status == 403)
        return tr("access refused by the server (HTTP %1)").arg (status);
    if (status >= 400)
        return tr("the server answers with an error (HTTP %1)").arg (status);
    return tr("the server does not answer");
}

//---------------------------------------------------------------------------
void RunChecker::checkRuns (const QString& model)
{
    Job& job = jobs [model];
    const RunSchedule schedule = job.provider->runSchedule (model);
    for (const QDateTime& run : ModelRuns::startedRuns (schedule.allCycles (),
                        HOURS_CHECKED, QDateTime::currentDateTimeUtc ())) {
        ModelRun r;
        r.time = run;
        r.lastHour = job.provider->lastForecastHour (model, run);
        job.runs << r;
    }
    const QList<ModelRun> runs = job.runs;
    job.pending = int (runs.size ());
    for (int i = 0; i < runs.size (); i++)
        askFile (model, i, runs.at (i).lastHour, true);
}

//---------------------------------------------------------------------------
// Is the file of this forecast hour there?
void RunChecker::askFile (const QString& model, int run, int hour, bool again)
{
    const Job& asked = jobs [model];
    QNetworkReply *reply = send (asked.provider->fileOfRun (model,
                                    asked.runs.at (run).time, hour), true);
    connect (reply, &QNetworkReply::finished, this,
             [this, reply, model, run, hour, again] {
        replies.removeAll (reply);
        reply->deleteLater ();
        if (! jobs.contains (model))
            return;
        Job& job = jobs [model];
        const int status = reply->attribute (
                    QNetworkRequest::HttpStatusCodeAttribute).toInt ();
        if (status == 200) {
            ModelRun& r = job.runs [run];
            if (job.lookingForStart)
                r.state = ModelRun::Publishing;
            else {
                r.state = ModelRun::Complete;
                r.published = reply->header (
                    QNetworkRequest::LastModifiedHeader).toDateTime ().toUTC ();
            }
        }
        else if (status == 403) {
            // The answer of NOAA for the runs it does not have yet, but also
            // the one for who is not welcome: the other runs tell which.
            job.refused = errorText (reply);
        }
        else if (status != 404 && status != 410) {
            if (again) {
                askFile (model, run, hour, false);
                return;
            }
            job.error = errorText (reply);
        }
        runAnswered (model);
    });
}

//---------------------------------------------------------------------------
void RunChecker::runAnswered (const QString& model)
{
    Job& job = jobs [model];
    if (--job.pending > 0)
        return;
    if (job.error.isEmpty () && ! job.refused.isEmpty ()
            && std::none_of (job.runs.cbegin (), job.runs.cend (),
                             [] (const ModelRun& r)
                             { return r.state == ModelRun::Complete; }))
        job.error = job.refused;
    if (! job.error.isEmpty ()) {
        done (model, job.error);
        return;
    }
    if (! job.lookingForStart) {
        // The runs newer than the last complete one: did they start to come?
        job.lookingForStart = true;
        QList<int> newer;
        for (int i = 0; i < job.runs.size ()
                        && job.runs.at (i).state != ModelRun::Complete; i++)
            newer << i;
        if (newer.size () < job.runs.size () && ! newer.isEmpty ()) {
            job.pending = int (newer.size ());
            for (int i : newer)
                askFile (model, i, 0, true);
            return;
        }
    }
    ModelRuns::store (model, job.runs);
    done (model, QString ());
}

//---------------------------------------------------------------------------
// The servers that give a list of their runs.
void RunChecker::checkCatalogue (const QString& model)
{
    QNetworkReply *reply = send (jobs.value (model).provider
                                        ->runCatalogueUrl (model), false);
    connect (reply, &QNetworkReply::finished, this, [this, reply, model] {
        replies.removeAll (reply);
        reply->deleteLater ();
        if (! jobs.contains (model))
            return;
        if (reply->error () != QNetworkReply::NoError) {
            done (model, errorText (reply));
            return;
        }
        const GribProvider *provider = jobs.value (model).provider;
        ModelRuns::storeListed (*provider, model,
                                provider->runsInCatalogue (reply->readAll ()));
        done (model, QString ());
    });
}

//---------------------------------------------------------------------------
// (a copy of the error: it may be the one of the job, removed here)
void RunChecker::done (const QString& model, QString error)
{
    jobs.remove (model);
    emit modelChecked (model, error);
    if (jobs.isEmpty ())
        emit finished ();
}
