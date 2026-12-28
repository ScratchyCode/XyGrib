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

#include "MeteoFranceProvider.h"

#include "Util.h"

#include <QCoreApplication>
#include <QRegularExpression>
#include <QSet>
#include <QTime>
#include <QTimeZone>
#include <QUrl>

namespace {
const char* const kApiKeySetting = "mfApiKey";
}

MeteoFranceProvider::MeteoFranceProvider ()
{
}

//---------------------------------------------------------------------------
QString MeteoFranceProvider::name () const
{
    return "Météo-France";
}

//---------------------------------------------------------------------------
QStringList MeteoFranceProvider::models () const
{
    return QStringList () << "Arpege" << "Arpege-EU" << "Arome 0.025°";
}

//---------------------------------------------------------------------------
QString MeteoFranceProvider::apiKey ()
{
    return Util::getSetting (kApiKeySetting, "").toString ().trimmed ();
}

//---------------------------------------------------------------------------
QString MeteoFranceProvider::unavailableReason (const QString& model) const
{
    if (models ().contains (model) && apiKey ().isEmpty ())
        return QCoreApplication::translate ("MeteoFranceProvider",
                "Météo-France models need a free API key: register on "
                "portail-api.meteofrance.fr, subscribe to the model APIs and "
                "paste the key in the window of the button \"API keys...\".");
    return QString ();
}

//---------------------------------------------------------------------------
// WCS layers, as published by the Météo-France API portal (2026-12):
//   Arpege      0.25 deg globe   MF-NWP-GLOBAL-ARPEGE-025-GLOBE-WCS
//   Arpege-EU   0.10 deg Europe  MF-NWP-GLOBAL-ARPEGE-01-EUROPE-WCS
//   Arome       0.025 deg France MF-NWP-HIGHRES-AROME-001-FRANCE-WCS
//---------------------------------------------------------------------------
QString MeteoFranceProvider::wcsBaseUrl (const QString& model)
{
    QString api = "arpege";
    QString layer;
    if (model == "Arpege-EU")
        layer = "MF-NWP-GLOBAL-ARPEGE-01-EUROPE-WCS";
    else if (model == "Arome 0.025°") {
        api   = "arome";
        layer = "MF-NWP-HIGHRES-AROME-001-FRANCE-WCS";
    }
    else
        layer = "MF-NWP-GLOBAL-ARPEGE-025-GLOBE-WCS";
    return "https://public-api.meteofrance.fr/public/" + api + "/1.0/wcs/" + layer;
}

//---------------------------------------------------------------------------
RunSchedule MeteoFranceProvider::runSchedule (const QString& model) const
{
    if (model == "Arpege")
        return RunSchedule { { 0, 12 }, {}, 3 };
    return RunSchedule { { 0, 6, 12, 18 }, {}, 3 };
}

int MeteoFranceProvider::lastForecastHour (const QString& /*model*/,
                                           const QDateTime& /*run*/) const
{
    return 0;       // it changes with the model and the run
}

//---------------------------------------------------------------------------
// What to look for in the GetCapabilities catalogue. nameHints must ALL be
// present in a coverage id (case-sensitive, ids are upper case); any
// excludeHint disqualifies it. heightM / pressurePa become WCS subsets;
// a spec with neither is a plain surface field.
//
// The names are taken from Météo-France's documented examples where they
// exist (WIND_SPEED, WIND_SPEED_GUST, TEMPERATURE, TOTAL_PRECIPITATION,
// CONVECTIVE_AVAILABLE_POTENTIAL_ENERGY_MAX, SPECIFIC_HEIGHT_LEVEL_ABOVE_
// GROUND, GROUND_OR_WATER_SURFACE). The rest are best-effort patterns:
// because matching happens against the live catalogue, a wrong guess
// simply matches nothing and the field is left out - it never produces a
// blind 404.
//---------------------------------------------------------------------------
QList<MeteoFranceProvider::FieldSpec> MeteoFranceProvider::fieldsFor (const GribRequestParams& p)
{
    QList<FieldSpec> out;
    auto add = [&out] (const QStringList& hints, const QString& height = QString (),
                       const QString& pressure = QString (),
                       const QStringList& excludes = QStringList ()) {
        FieldSpec f;
        f.nameHints   = hints;
        f.heightM     = height;
        f.pressurePa  = pressure;
        f.excludeHints = excludes;
        out << f;
    };

    const QStringList& a = p.atmParams;
    const QString heightLevel = "SPECIFIC_HEIGHT";

    if (a.contains ("W")) {
        add (QStringList () << "WIND_SPEED__" << heightLevel, "10",
             QString (), QStringList () << "GUST");
        add (QStringList () << "WIND_DIRECTION__" << heightLevel, "10");
    }
    if (a.contains ("G"))
        add (QStringList () << "GUST" << heightLevel, "10");
    if (a.contains ("T"))
        add (QStringList () << "TEMPERATURE__" << heightLevel, "2");
    if (a.contains ("H"))
        add (QStringList () << "DEW" << heightLevel, "2");
    if (a.contains ("P"))
        add (QStringList () << "PRESSURE" << "SEA_LEVEL");
    if (a.contains ("R"))
        add (QStringList () << "TOTAL_PRECIPITATION");
    if (a.contains ("c"))
        add (QStringList () << "CAPE");
    if (a.contains ("C"))
        add (QStringList () << "CLOUD", QString (), QString (),
             QStringList () << "HIGH" << "LOW" << "MID" << "MEDIAN");
    if (a.contains ("S"))
        add (QStringList () << "SNOW");

    // Isobaric levels: dialog letters 2..9 = 200..925 hPa; skew-T forces
    // the full set. The pressure subset is in pascals (GRIB convention);
    // if Météo-France expects hectoPascals the fields 404 and are skipped.
    static const int levelsPa[] = { 20000, 30000, 40000, 50000,
                                    60000, 70000, 85000, 92500 };
    static const char* letters[] = { "2", "3", "4", "5", "6", "7", "8", "9" };
    const bool allLevels = a.contains ("skewt");
    for (int i = 0; i < 8; i++) {
        if (! allLevels && ! a.contains (QString::fromLatin1 (letters[i])))
            continue;
        const QString pressure = QString::number (levelsPa[i]);
        add (QStringList () << "TEMPERATURE" << "ISOBARIC", QString (), pressure);
        add (QStringList () << "WIND" << "ISOBARIC", QString (), pressure);
        add (QStringList () << "GEOPOTENTIAL" << "ISOBARIC", QString (), pressure);
        add (QStringList () << "HEIGHT" << "ISOBARIC", QString (), pressure);
        add (QStringList () << "HUMID" << "ISOBARIC", QString (), pressure);
    }
    return out;
}

//---------------------------------------------------------------------------
QStringList MeteoFranceProvider::buildUrls (const GribRequestParams& p) const
{
    // Everything goes through the catalogue/range path below.
    Q_UNUSED (p);
    return QStringList ();
}

//---------------------------------------------------------------------------
QString MeteoFranceProvider::runCatalogueUrl (const QString& model) const
{
    return wcsBaseUrl (model)
            + "/GetCapabilities?service=WCS&version=2.0.1&language=eng"
            + "&apikey=" + QString::fromLatin1 (
                  QUrl::toPercentEncoding (apiKey ()));
}

QStringList MeteoFranceProvider::buildIndexUrls (const GribRequestParams& p) const
{
    QStringList urls;
    if (! models ().contains (p.model))
        return urls;
    if (apiKey ().isEmpty () || fieldsFor (p).isEmpty ())
        return urls;
    urls << runCatalogueUrl (p.model);
    return urls;
}

//---------------------------------------------------------------------------
// Coverage ids look like  PARAM__LEVELTYPE___YYYY-MM-DDThh.mm.ssZ
//---------------------------------------------------------------------------
static const QRegularExpression& coverageId ()
{
    static const QRegularExpression id (
            "([A-Z][A-Z0-9_]*__[A-Z0-9_]+___"
            "(\\d{4}-\\d{2}-\\d{2}T\\d{2}\\.\\d{2}\\.\\d{2})Z)");
    return id;
}

QList<QDateTime> MeteoFranceProvider::runsInCatalogue (const QByteArray& body) const
{
    QSet<QString> stamps;
    auto it = coverageId ().globalMatch (QString::fromUtf8 (body));
    while (it.hasNext ())
        stamps.insert (it.next ().captured (2));
    QList<QDateTime> runs;
    for (const QString& stamp : stamps) {
        const QDate day = QDate::fromString (stamp.left (10), "yyyy-MM-dd");
        const QTime clock = QTime::fromString (stamp.mid (11), "hh.mm.ss");
        if (day.isValid () && clock.isValid ())
            runs << QDateTime (day, clock, QTimeZone::utc ());
    }
    return runs;
}

//---------------------------------------------------------------------------
// Scan the WCS catalogue for coverage ids, pick the newest run that fits
// the requested cycle, and emit one GetCoverage URL per (matched field,
// forecast step).
//---------------------------------------------------------------------------
QList<GribRangeTask> MeteoFranceProvider::expandIndex (const QString& indexUrl,
        const QByteArray& indexBody,
        const GribRequestParams& p) const
{
    QList<GribRangeTask> tasks;
    Q_UNUSED (indexUrl);
    if (! models ().contains (p.model) || apiKey ().isEmpty ())
        return tasks;

    const QList<FieldSpec> fields = fieldsFor (p);
    if (fields.isEmpty ())
        return tasks;

    ModelRuns::storeListed (*this, p.model, runsInCatalogue (indexBody));
    const QDateTime chosenRun = run (p.model, p.cycle);
    const QString end = chosenRun.toString ("'___'yyyy-MM-dd'T'HH.mm.ss'Z'");

    QSet<QString> seenIds;      // dedupe across specs/steps
    QSet<QString> runIds;
    auto it = coverageId ().globalMatch (QString::fromUtf8 (indexBody));
    while (it.hasNext ()) {
        const QString id = it.next ().captured (1);
        if (id.endsWith (end))
            runIds.insert (id);
    }
    if (runIds.isEmpty ())
        return tasks;           // nothing published for this cycle yet

    const int maxHour = p.days * 24;
    int step = (p.interval > 0) ? p.interval : 3;
    if (step <= 0)
        step = 3;

    const QString base = wcsBaseUrl (p.model);
    const QString key  = QString::fromLatin1 (QUrl::toPercentEncoding (apiKey ()));

    for (const FieldSpec& f : fields) {
        for (const QString& id : runIds) {
            // Apply the name hints / exclusions.
            bool ok = true;
            for (const QString& h : f.nameHints) {
                if (! id.contains (h)) { ok = false; break; }
            }
            if (! ok) continue;
            for (const QString& x : f.excludeHints) {
                if (id.contains (x)) { ok = false; break; }
            }
            if (! ok) continue;

            for (int h = 0; h <= maxHour; h += step) {
                const QDateTime valid = chosenRun.addSecs (h * 3600);
                QString url = base
                        + "/GetCoverage?service=WCS&version=2.0.1"
                        + "&coverageid=" + id
                        + "&subset=time(" + valid.toString ("yyyy-MM-ddThh:mm:ssZ") + ")"
                        + "&subset=lat(" + QString::number (p.y0, 'f', 4) + ","
                                          + QString::number (p.y1, 'f', 4) + ")"
                        + "&subset=long(" + QString::number (p.x0, 'f', 4) + ","
                                          + QString::number (p.x1, 'f', 4) + ")";
                if (! f.heightM.isEmpty ())
                    url += "&subset=height(" + f.heightM + ")";
                if (! f.pressurePa.isEmpty ())
                    url += "&subset=pressure(" + f.pressurePa + ")";
                url += "&format=application/wmo-grib&apikey=" + key;
                // Two hint patterns can match the same coverage id; fetch
                // each field once per step.
                if (seenIds.contains (url))
                    continue;
                seenIds.insert (url);
                GribRangeTask t;
                t.url = url;
                tasks << t;
            }
        }
    }
    return tasks;
}
