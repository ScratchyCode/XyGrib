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


#include "EnsembleDownload.h"

#include <QCoreApplication>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <algorithm>
#include <cmath>

#include "GribCropper.h"
#include "Util.h"

using namespace Ensemble;

// Requests to a server at the same time, when it has no limit of its own.
static const int TOGETHER = 4;
static const int ATTEMPTS = 4;
static const int TIMEOUT_MS = 30*1000;

// Coordinates of the cells of ICON: they come with every request, once is enough.
static bool isGeometry (const QString &url)
{
    return url.contains ("/CLAT/") || url.contains ("/CLON/");
}

//---------------------------------------------------------------------------
EnsembleDownload::EnsembleDownload (QNetworkAccessManager *manager, QObject *parent)
    : QObject (parent), network (manager), checker (new RunChecker (manager, this))
{
    connect (checker, &RunChecker::finished, this, &EnsembleDownload::runKnown);
    connect (this, &EnsembleDownload::runKnown, this, [this] {
        if (isStarting) {
            isStarting = false;
            begin ();
        }
    });
    connect (qApp, &QCoreApplication::aboutToQuit, this, &EnsembleDownload::stopAll);
}

EnsembleDownload::~EnsembleDownload ()
{
    checker->disconnect (this);
    stopAll ();
}

//---------------------------------------------------------------------------
GeoArea EnsembleDownload::areaAround (double lon, double lat)
{
    lon = std::remainder (lon, 360);
    const Model &europe = models ().at (size_t (indexOfModel ("ICON-EU")));
    if (europe.covers (lon, lat))
        return europe.domain;
    // A few hundred miles: another point there has the same data. The borders are on the
    // points of the grids.
    const double dx = 12, dy = 8;
    const double x = std::round (lon), y = std::round (lat);
    return { x - dx, std::max (-90.0, y - dy), x + dx, std::min (90.0, y + dy) };
}

std::vector<int> EnsembleDownload::modelsFor (const GeoArea &area)
{
    std::vector<int> list;
    for (size_t k = 0; k < models ().size (); k++)
        if (models () [k].isWorld () || EnsembleStore::contains (models () [k].domain, area))
            list.push_back (int (k));
    return list;
}

//---------------------------------------------------------------------------
static QStringList namesOf (const std::vector<int> &indices)
{
    QStringList names;
    for (int k : indices)
        names << models ().at (size_t (k)).name;
    return names;
}

static std::vector<int> allModels ()
{
    std::vector<int> all;
    for (size_t k = 0; k < models ().size (); k++)
        all.push_back (int (k));
    return all;
}

bool EnsembleDownload::isLookingForRun () const
{
    return checker->isRunning ();
}

void EnsembleDownload::lookForRun ()
{
    if (checker->isRunning ())
        return;
    QStringList old;
    for (const QString &name : namesOf (allModels ()))
        if (! ModelRuns::isFresh (name))
            old << name;
    if (old.isEmpty ())
        emit runKnown ();
    else
        checker->check (old);
}

QDateTime EnsembleDownload::commonRun (const std::vector<int> &indices) const
{
    QList<QDateTime> common;
    bool isFirst = true;
    for (const QString &name : namesOf (indices)) {
        QList<QDateTime> complete;
        for (const ModelRun &run : ModelRuns::runs (name))
            if (run.state == ModelRun::Complete && run.time.time ().hour () % 12 == 0)
                complete << run.time;
        if (complete.isEmpty ())            // it does not answer: the others go on
            continue;
        if (isFirst)
            common = complete;
        else
            common.removeIf ([&complete] (const QDateTime &t) { return ! complete.contains (t); });
        isFirst = false;
    }
    return common.isEmpty () ? QDateTime () : *std::max_element (common.begin (), common.end ());
}

std::vector<int> EnsembleDownload::lastHours (const GeoArea &wantedArea) const
{
    std::vector<int> hours (models ().size (), 0);
    for (int k : modelsFor (wantedArea)) {
        const QString name = models () [size_t (k)].name;
        hours [size_t (k)] = GribProvider::forModel (name)->lastForecastHour (name, fields->run ());
    }
    return hours;
}

//---------------------------------------------------------------------------
// One request for each hour, with all the quantities that lack there.
QList<GribRequestParams> EnsembleDownload::missing (const Request &request, int model,
                                                    const QDateTime &run) const
{
    const QString name = models () [size_t (model)].name;
    const int lastHour = GribProvider::forModel (name)->lastForecastHour (name, run);
    std::map<int, QStringList> words;
    for (int q : request.quantities)
        for (int h : forecastHours (request.days)) {
            // (nothing has fallen yet at the start; what is known of another run is no use)
            if (h <= lastHour && ! (h == 0 && quantity (q).isAccumulated)
                    && ! (run == fields->run () && fields->has (model, q, h, request.area)))
                words [h] << quantity (q).request;
        }
    QList<GribRequestParams> list;
    for (const auto &[hour, wordsOfHour] : words) {
        GribRequestParams p;
        p.model = name;
        p.waveModel = "None";
        p.atmParams = wordsOfHour;
        p.exactRun = run;
        p.exactHours = { hour };
        p.x0 = float (request.area.west);
        p.x1 = float (request.area.east);
        p.y0 = float (request.area.south);
        p.y1 = float (request.area.north);
        list << p;
    }
    return list;
}

//---------------------------------------------------------------------------
std::vector<qint64> EnsembleDownload::missingBytes (const Request &request) const
{
    std::vector<qint64> list (models ().size (), 0);
    const std::vector<int> indices = modelsFor (request.area);
    const QDateTime run = commonRun (indices);
    if (! run.isValid ())
        return list;
    for (int k : indices) {
        const GribProvider *provider = GribProvider::forModel (models () [size_t (k)].name);
        for (const GribRequestParams &p : missing (request, k, run)) {
            GribSizeEstimate size;
            if (provider->estimateSize (p, size)) {
                list [size_t (k)] += size.download;
                continue;
            }
            // The server cuts the area: fields of a grid of 0.25 degrees, 1.2 bytes a point
            const RegularGrid grid { -180, -90, 0.25, 0.25, 1440, 721 };
            list [size_t (k)] += qint64 (1.2 * grid.pointsIn (request.area) * p.atmParams.size ());
        }
    }
    return list;
}

//---------------------------------------------------------------------------
void EnsembleDownload::start (const Request &request)
{
    if (running)
        return;
    running = true;
    wanted = request;
    area = request.area;
    problemList.clear ();
    done = total = 0;
    bytes = 0;
    emit progress (0, 0, 0);
    isStarting = true;
    lookForRun ();
}

void EnsembleDownload::begin ()
{
    const std::vector<int> indices = modelsFor (area);
    const QDateTime run = commonRun (indices);
    if (! run.isValid ()) {
        problemList << tr ("The servers do not answer: check the connection.");
        running = false;
        emit finished (true);
        return;
    }
    fields->setRun (run);
    jobs.clear ();
    for (int k : indices) {
        auto job = std::make_shared<Job> ();
        job->model = k;
        const QString name = models () [size_t (k)].name;
        job->provider = GribProvider::forModel (name);
        job->worker.setMaxThreadCount (1);
        job->cropper = std::make_shared<GribCropper> (area);
        const bool isKnown = ! ModelRuns::runs (name).isEmpty ();
        for (const GribRequestParams &p : missing (wanted, k, run)) {
            if (! isKnown) {
                job->problem = tr ("the server does not answer");
                break;
            }
            Task task;
            task.request = p;
            job->waiting << task;
            // all its files, so that the end does not move away
            const bool hasIndex = ! job->provider->buildIndexUrls (p).isEmpty ();
            for (const QString &url : job->provider->buildUrls (p))
                total += isGeometry (url) ? 0 : 1;
            total += hasIndex ? 1 + int (p.atmParams.size ()) : 0;
        }
        jobs.push_back (job);
    }
    emit progress (done, total, bytes);
    const auto all = jobs;
    for (const auto &job : all)
        next (job);
}

//---------------------------------------------------------------------------
// Sends the requests of a model, as many as its server accepts.
void EnsembleDownload::send (const std::shared_ptr<Job> &job)
{
    const int inAMinute = job->provider->requestsInAMinute ();
    const int together = inAMinute > 0 ? 1 : TOGETHER;
    while (! job->waiting.isEmpty () && job->flying < together) {
        if (inAMinute > 0 && ! isHurried && job->lastSent.isValid ()) {
            const qint64 wait = 60*1000 / inAMinute - job->lastSent.elapsed ();
            if (wait > 0) {
                if (! job->isTimerOn) {
                    job->isTimerOn = true;
                    QTimer::singleShot (int (wait), this, [this, job] {
                        job->isTimerOn = false;
                        if (isMine (job))
                            send (job); });
                }
                return;
            }
        }
        Task task = job->waiting.takeFirst ();
        if (task.url.isEmpty ()) {
            // The addresses, now that it is its turn
            const QStringList indices = job->provider->buildIndexUrls (task.request);
            QStringList urls = indices.isEmpty () ? job->provider->buildUrls (task.request) : indices;
            QList<Task> tasks;
            for (const QString &url : urls) {
                Task part = task;
                part.url = url;
                part.isIndex = ! indices.isEmpty ();
                part.isGeometry = isGeometry (url);
                job->needsGeometry = job->needsGeometry || part.isGeometry;
                if (! part.isGeometry || ! hasGeometry ())
                    tasks << part;
            }
            for (qsizetype k = tasks.size () - 1; k >= 0; k--)
                job->waiting.prepend (tasks.at (k));
            if (job->waiting.isEmpty ())
                break;
            task = job->waiting.takeFirst ();
        }
        // The fields can be placed only when the cells are known
        if (job->needsGeometry && ! task.isGeometry && ! hasGeometry ()) {
            job->waiting.prepend (task);
            return;
        }
        QNetworkRequest request = Util::makeNetworkRequest (task.url);
        request.setRawHeader ("Accept-Encoding", "identity");
        request.setTransferTimeout (TIMEOUT_MS);
        if (task.begin >= 0)
            request.setRawHeader ("Range", "bytes=" + QByteArray::number (task.begin)
                                            + "-" + QByteArray::number (task.end));
        QNetworkReply *reply = network->get (request);
        replies << reply;
        job->flying ++;
        job->lastSent.start ();
        connect (reply, &QNetworkReply::finished, this,
                 [this, job, task, reply] { answered (job, task, reply); });
    }
}

//---------------------------------------------------------------------------
void EnsembleDownload::answered (const std::shared_ptr<Job> &job, const Task &task,
                                 QNetworkReply *reply)
{
    replies.removeAll (reply);
    reply->deleteLater ();
    if (! isMine (job))
        return;
    job->flying --;
    const int status = reply->attribute (QNetworkRequest::HttpStatusCodeAttribute).toInt ();
    if (status == 404) {
        if (task.isGeometry)
            fail (job, tr ("its grid is not on the server"));
        else {
            const int count = task.isIndex ? int (task.request.atmParams.size ()) : 1;
            job->notThere += count;
            total -= task.isIndex ? count : 0;
            done ++;
        }
        next (job);
        return;
    }
    if (status >= 400 || reply->error () != QNetworkReply::NoError) {
        // (never with the address in it)
        retry (job, task, status >= 400 ? tr ("the server answers with an error (HTTP %1)").arg (status)
                                        : tr ("the server does not answer"));
        return;
    }
    const QByteArray body = reply->readAll ();
    bytes += body.size ();
    if (task.isIndex) {
        const QList<GribRangeTask> ranges = job->provider->expandIndex (task.url, body, task.request);
        const int notThere = int (task.request.atmParams.size () - ranges.size ());
        job->notThere += notThere;
        total -= notThere;
        for (qsizetype k = ranges.size () - 1; k >= 0; k--) {
            Task part = task;
            part.isIndex = false;
            part.attempts = 0;
            part.url = ranges.at (k).url;
            part.begin = ranges.at (k).begin;
            part.end = ranges.at (k).end;
            job->waiting.prepend (part);
        }
        done ++;
        next (job);
        return;
    }
    if (! body.startsWith ("GRIB")) {
        retry (job, task, tr ("the server does not answer"));
        return;
    }
    received (job, task, body);
    next (job);
}

//---------------------------------------------------------------------------
void EnsembleDownload::retry (const std::shared_ptr<Job> &job, Task task, const QString &why)
{
    if (++ task.attempts >= ATTEMPTS) {
        fail (job, why);
        next (job);
        return;
    }
    // (it counts as flying: the job is not over)
    job->flying ++;
    QTimer::singleShot (isHurried ? 1 : 500 << task.attempts, this, [this, job, task] {
        if (! isMine (job))
            return;
        job->flying --;
        job->waiting.prepend (task);
        next (job);
    });
}

// The others go on; what arrived already stays.
void EnsembleDownload::fail (const std::shared_ptr<Job> &job, const QString &why)
{
    job->problem = why;
    job->waiting.clear ();
}

//---------------------------------------------------------------------------
// Cut to the area in another thread: the cells of ICON-EU take time.
void EnsembleDownload::received (const std::shared_ptr<Job> &job, const Task &task,
                                 const QByteArray &body)
{
    if (task.isGeometry) {
        (task.url.contains ("/CLAT/") ? latitudes : longitudes) = body;
        cropperOfCells.reset ();
        return;
    }
    QByteArray cells;
    if (job->needsGeometry && job->cropper != cropperOfCells) {
        // What it learns of the cells is good for the next downloads too
        const bool isKnown = cropperOfCells && EnsembleStore::contains (areaOfCells, area)
                                            && EnsembleStore::contains (area, areaOfCells);
        if (isKnown)
            job->cropper = cropperOfCells;
        else {
            cells = latitudes + longitudes;
            cropperOfCells = job->cropper;
            areaOfCells = area;
        }
    }
    job->working ++;
    job->worker.start ([this, job, body, cells, cropper = job->cropper, run = fields->run ()] {
        if (! cells.isEmpty ())
            EnsembleStore::prepare (cells, *cropper, run);
        const EnsembleStore::Fields cut = EnsembleStore::prepare (body, *cropper, run);
        QMetaObject::invokeMethod (this, [this, job, cut] {
            if (! isMine (job))
                return;
            job->working --;
            done ++;
            if (cut.entries.empty ())
                job->notThere ++;
            else if (! fields->add (job->model, area, cut))
                fail (job, tr ("the data cannot be written to the disk"));
            next (job);
        }, Qt::QueuedConnection);
    });
}

//---------------------------------------------------------------------------
bool EnsembleDownload::isMine (const std::shared_ptr<Job> &job) const
{
    return running && std::find (jobs.begin (), jobs.end (), job) != jobs.end ();
}

void EnsembleDownload::next (const std::shared_ptr<Job> &job)
{
    if (! isMine (job))
        return;
    send (job);
    emit progress (std::min (done, total), total, bytes);
    if (! isMine (job))                 // cancelled by who listens
        return;
    if (! std::all_of (jobs.begin (), jobs.end (), [] (const auto &j) { return j->isOver (); }))
        return;
    for (const auto &j : jobs) {
        const QString name = models () [size_t (j->model)].name;
        const bool isAnyThere = std::any_of (wanted.quantities.begin (), wanted.quantities.end (),
                            [&] (int q) { return fields->hasAny (j->model, q); });
        if (! j->problem.isEmpty ())
            problemList << (isAnyThere ? tr ("%1 is not complete: %2.") : tr ("%1 is missing: %2."))
                                .arg (name, j->problem);
        else if (j->notThere > 0)
            problemList << tr ("%1: %n field(s) not on the server.", "", j->notThere).arg (name);
    }
    running = false;
    emit finished (true);
}

//---------------------------------------------------------------------------
void EnsembleDownload::stopAll ()
{
    running = false;
    isStarting = false;
    checker->stop ();
    const QList<QNetworkReply *> pending = replies;
    replies.clear ();
    for (QNetworkReply *reply : pending) {
        reply->disconnect (this);
        reply->abort ();
        reply->deleteLater ();
    }
    for (const auto &job : jobs) {
        job->worker.clear ();
        job->worker.waitForDone ();
        if (job->needsGeometry)         // the cropper may not have received the cells
            cropperOfCells.reset ();
    }
    jobs.clear ();
}

void EnsembleDownload::cancel ()
{
    if (! running)
        return;
    stopAll ();
    emit finished (false);
}
