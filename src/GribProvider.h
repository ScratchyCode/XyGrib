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

#ifndef GRIBPROVIDER_H
#define GRIBPROVIDER_H

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

#include "GridWindow.h"
#include "ModelRuns.h"

//---------------------------------------------------------------------------
// One unit of download work: fetch [begin, end] (inclusive byte offsets) of
// a URL, or the whole resource when begin < 0. Providers whose upstream
// files pack far more than the request needs (ECMWF open data serves one
// ~100 MB file per step holding every public parameter) describe those
// files with small "index" files instead: buildIndexUrls() returns the
// descriptors, and expandIndex() turns each descriptor body into the
// byte-range tasks that are actually worth downloading.
//---------------------------------------------------------------------------
struct GribRangeTask
{
    QString url;
    qint64  begin = -1;
    qint64  end   = -1;
    bool    cropToArea = false;     // see GribRequestParams
};

//---------------------------------------------------------------------------
// What the user asked the download dialog for, translated out of the widget
// layer into plain values. One of these is built per download request and
// handed to a provider, which turns it into upstream URLs.
//---------------------------------------------------------------------------
struct GribRequestParams
{
    QString model;          // "GFS", "ICON-EU", "None", ...
    QString waveModel;      // "WW3", "EWAM", "CWAM", "None"
    QString cycle;          // "last", or the hour of the run: "00", "06"...

    float   x0 = -180.0f;   // west
    float   y0 = -90.0f;    // south
    float   x1 = 180.0f;    // east
    float   y1 = 90.0f;     // north
    float   resolution = 0.25f;

    int     interval = 3;   // hours between forecast steps
    int     days = 1;       // forecast horizon

    // Atmospheric parameters. Single letters, the alphabet of the old broker:
    // W wind, G gust, P pressure, R rain, C clouds, T temperature, H humidity,
    // I 0 degree isotherm, S snow depth, s/Z snow/freezing rain categories,
    // c CAPE, i CIN, r reflectivity. Pressure levels: "2" to "9" for 200 to
    // 925 hPa, "1000", "250", and "skewt" for a sounding. The other data have
    // a word each, see GribProvider::moreData().
    // One field alone of a pressure level: "T850" its temperature, "Z500" its
    // geopotential (see levelFields()), for the models compared in Ensemble.
    QStringList atmParams;
    // Wave parameters: "s" (significant height), "H"/"D"/"P" (swell
    // height/direction/period), "h"/"d"/"p" (wind wave height/direction/period).
    QStringList waveParams;
    // Currents of the sea, added to the data of whatever model is chosen.
    bool currents = false;

    // Set only in the request for the currents that go with another model:
    // the time they are wanted for, and that the area is cut out of the
    // answers of a server which can't do it.
    QDateTime from, to;
    bool cropToArea = false;

    // Set when the models are compared, which must be of the same run at the
    // same hours: this run, and only these hours of its forecast.
    QDateTime exactRun;
    QList<int> exactHours;

    // The single fields among atmParams.
    struct LevelField
    {
        bool isTemperature;             // or geopotential
        int  hPa;
    };
    QList<LevelField> levelFields () const;

    // One request for each model, because they are on different servers: the
    // atmosphere, the waves and the currents, those that are asked for.
    QList<GribRequestParams> parts () const;
    // The only model of a part.
    QString modelOfPart () const { return model != "None" ? model : waveModel; }

    GeoArea area () const { return GeoArea { x0, y0, x1, y1 }; }
};

//---------------------------------------------------------------------------
// What a request costs, when the provider knows its files well enough.
//---------------------------------------------------------------------------
struct GribSizeEstimate
{
    qint64 download = 0;            // bytes to transfer
    qint64 file     = 0;            // bytes of the GRIB file saved
    // The same for the file cropped to the area of the request, when the
    // server gives the whole domain.
    qint64 croppedFile = 0;
};

//---------------------------------------------------------------------------
// A provider fetches weather data straight from an upstream source that does
// the spatial/parameter cropping server-side, so the client does not need a
// broker. Providers return the list of URLs to fetch; FileLoaderGRIB fetches
// them and concatenates the results.
//
// Concatenation is valid because a GRIB2 file is just a sequence of
// self-contained messages, and the reader already handles multi-message files.
//---------------------------------------------------------------------------
class GribProvider
{
    public:
        virtual ~GribProvider() {}

        // All the models that can be downloaded, by the names the dialog
        // shows, and the provider of one (nullptr when there is none).
        static QStringList atmosphericModels ();
        static QStringList waveModels ();
        static const GribProvider * forModel (const QString& model);

        // The model that gives the currents of the sea ("current" among the
        // data of its requests).
        static QString currentsModel () { return "ECMWF"; }

        // Human-readable name, for messages and diagnostics.
        virtual QString name () const = 0;

        // The models served, atmospheric and wave ones.
        virtual QStringList models () const = 0;

        //-------------------------------------------------------------------
        // The runs of a model
        //-------------------------------------------------------------------
        virtual RunSchedule runSchedule (const QString& model) const = 0;

        // Last forecast hour of a run that this program can download, 0 when
        // not known.
        virtual int lastForecastHour (const QString& model,
                                      const QDateTime& run) const = 0;

        // A small file, or one asked only for its headers, that is on the
        // server as soon as the run got to this forecast hour.
        virtual QString fileOfRun (const QString& model, const QDateTime& run,
                                   int hour) const
        { Q_UNUSED (model); Q_UNUSED (run); Q_UNUSED (hour); return QString (); }

        // For the servers that answer with the list of what they have instead.
        virtual QString runCatalogueUrl (const QString& model) const
        { Q_UNUSED (model); return QString (); }
        virtual QList<QDateTime> runsInCatalogue (const QByteArray& body) const
        { Q_UNUSED (body); return QList<QDateTime> (); }

        // The run a request gets: see ModelRuns::resolve().
        QDateTime run (const QString& model, const QString& cycle) const
        { return ModelRuns::resolve (runSchedule (model), model, cycle); }
        QDateTime runOf (const GribRequestParams& p) const
        { return p.exactRun.isValid () ? p.exactRun : run (p.modelOfPart (), p.cycle); }

        // Build the list of URLs for this request, one per forecast step.
        // Empty list means "this request cannot be served".
        virtual QStringList buildUrls (const GribRequestParams& p) const = 0;

        // Suggested file name for the saved GRIB: model, run and days.
        QString suggestedFileName (const GribRequestParams& p) const;

        // Requests that its server accepts in a minute, 0 when there is no
        // known limit.
        virtual int requestsInAMinute () const {return 0;}

        // Can this provider subset the request to the requested area?
        // Providers serving native unstructured grids or global index files
        // cannot crop server-side and deliver the whole domain; the dialog
        // says so instead of silently downloading more than asked, and
        // offers to crop the file afterwards (see GribCropper).
        virtual bool supportsCrop () const {return true;}

        // The words of the "More data" tab this provider has for the model:
        // "weather" weather type (WMO code), "cloudlayers" low, middle and
        // high clouds, "ceiling" cloud ceiling, "dew" dew point, "tminmax"
        // extreme temperatures, "tground" surface temperature, "snowlimit"
        // snow limit, "snowfall" and "graupel" water equivalent of snow and
        // snow pellets, "lightning" lightning potential, "supercell"
        // supercell index and updraft helicity, "shear" wind shear, "vapour"
        // water vapour column, "sun" solar radiation.
        virtual QStringList moreData (const QString& model) const
        { Q_UNUSED (model); return QStringList (); }

        // False when the provider cannot tell; the dialog then guesses from
        // the area and the number of fields.
        virtual bool estimateSize (const GribRequestParams& p,
                                   GribSizeEstimate& size) const
        { Q_UNUSED (p); Q_UNUSED (size); return false; }

        // For the upstream files that hold more than was asked: the part of a
        // downloaded file worth keeping.
        virtual QByteArray selectMessages (const QByteArray& body,
                                           const GribRequestParams& p) const
        { Q_UNUSED (p); return body; }

        // Index-based providers (see GribRangeTask) override these two.
        // buildIndexUrls returns the small descriptor files to fetch before
        // the real download; expandIndex turns one descriptor body into the
        // byte-range tasks. Defaults mean "plain whole-file provider".
        virtual QStringList buildIndexUrls (const GribRequestParams& p) const
        { Q_UNUSED (p); return QStringList (); }

        virtual QList<GribRangeTask> expandIndex (const QString& indexUrl,
                const QByteArray& indexBody,
                const GribRequestParams& p) const
        {
            Q_UNUSED (indexUrl); Q_UNUSED (indexBody); Q_UNUSED (p);
            return QList<GribRangeTask> ();
        }

        // Optional human-readable explanation of why this provider cannot
        // serve the model (e.g. missing credentials). The loader appends
        // it to its error when the provider comes back empty.
        virtual QString unavailableReason (const QString& model) const
        { Q_UNUSED (model); return QString (); }
};

#endif
