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


#include "EnsembleStore.h"

#include <QDir>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <cmath>

#include "GribReader.h"
#include "GribValues.h"

using namespace Ensemble;

//---------------------------------------------------------------------------
EnsembleStore::EnsembleStore () = default;
EnsembleStore::~EnsembleStore () = default;

void EnsembleStore::clear ()
{
    const std::lock_guard<std::mutex> lock (mutex);
    generation ++;
    stored.clear ();
    file.reset ();
}

void EnsembleStore::setRun (const QDateTime &newRun)
{
    if (newRun == runTime)
        return;
    clear ();
    runTime = newRun;
}

//---------------------------------------------------------------------------
bool EnsembleStore::contains (const GeoArea &area, const GeoArea &part)
{
    const double t = 1e-6;
    return part.west >= area.west-t && part.east <= area.east+t
        && part.south >= area.south-t && part.north <= area.north+t;
}

double EnsembleStore::valueAt (const GribRecord *record, int index, double lon, double lat)
{
    if (record == nullptr)
        return NOTHING;
    const double value = record->getInterpolatedValue (lon, lat, true);
    return GribDataIsDef (value) ? Ensemble::quantity (index).fromRecord (value) : NOTHING;
}

//---------------------------------------------------------------------------
static std::vector<std::unique_ptr<GribRecord>> recordsIn (const QByteArray &message)
{
    const auto *bytes = reinterpret_cast<const unsigned char *> (message.constData ());
    return GribReader::recordsOfMessage ({ bytes, bytes + message.size () });
}

// Length of the GRIB2 message at this position; 0: there is none.
static qint64 lengthOfMessage (const QByteArray &data, qint64 position)
{
    if (position + 16 > data.size () || memcmp (data.constData () + position, "GRIB", 4) != 0
            || data.at (position + 7) != 2)
        return 0;
    quint64 length = 0;
    for (int k = 8; k < 16; k++)
        length = length << 8 | uchar (data.at (position + k));
    return length >= 16 && length <= quint64 (data.size () - position) ? qint64 (length) : 0;
}

EnsembleStore::Fields EnsembleStore::prepare (const QByteArray &received, GribCropper &cropper,
                                              const QDateTime &run)
{
    Fields fields;
    for (qint64 p = 0, length; (length = lengthOfMessage (received, p)) > 0; p += length) {
        const QByteArray message = cropper.cropMessage (received.mid (p, length));
        if (message.isEmpty ())
            continue;
        const qint64 position = fields.messages.size ();
        bool isUseful = false;
        const auto records = recordsIn (message);
        for (size_t n = 0; n < records.size (); n++) {
            const GribRecord &record = *records [n];
            int index = 0;
            while (index < QUANTITIES
                    && ! (Ensemble::quantity (index).code == record.getDataCode ()))
                index ++;
            if (index == QUANTITIES || record.getRecordRefDate () != run.toSecsSinceEpoch ())
                continue;
            Entry entry { index, 0, 0, int (n), position, message.size () };
            const time_t seconds = record.getRecordCurrentDate () - record.getRecordRefDate ();
            if (seconds < 0 || seconds % 3600 != 0)
                continue;
            entry.from = entry.to = int (seconds / 3600);
            if (Ensemble::quantity (index).isAccumulated) {
                // only the total of a period, and of the one written in the message
                if (record.getTimeRange () != 4 || record.getPeriodP2 () != entry.to
                        || record.getPeriodP1 () >= entry.to)
                    continue;
                entry.from = record.getPeriodP1 ();
            }
            fields.entries.push_back (entry);
            isUseful = true;
        }
        if (isUseful)
            fields.messages += message;
    }
    return fields;
}

bool EnsembleStore::add (int model, const GeoArea &area, const Fields &fields)
{
    if (fields.entries.empty ())
        return true;
    const std::lock_guard<std::mutex> lock (mutex);
    if (! file) {
        // (the directory of the temporary files can be in memory)
        for (const QString &dir : { QStandardPaths::writableLocation (QStandardPaths::CacheLocation),
                                    QDir::tempPath () }) {
            if (dir.isEmpty () || ! QDir ().mkpath (dir))
                continue;
            file = std::make_unique<QTemporaryFile> (dir + "/ensemble_XXXXXX.grb");
            if (file->open ())
                break;
            file.reset ();
        }
        if (! file)
            return false;
    }
    const qint64 start = file->size ();
    if (! file->seek (start) || file->write (fields.messages) != fields.messages.size ()
            || ! file->flush ())
        return false;
    for (Entry entry : fields.entries) {
        entry.position += start;
        stored [{ model, entry.quantity }].push_back ({ area, entry });
    }
    return true;
}

//---------------------------------------------------------------------------
const EnsembleStore::Stored *EnsembleStore::find (int model, int quantity, int hour,
                                                  const GeoArea &area) const
{                                                   // (locked)
    const auto fields = stored.find ({ model, quantity });
    if (fields != stored.end ())
        for (const Stored &field : fields->second)
            if (field.entry.to == hour && contains (field.area, area))
                return &field;
    return nullptr;
}

bool EnsembleStore::has (int model, int quantity, int hour, const GeoArea &area) const
{
    const std::lock_guard<std::mutex> lock (mutex);
    return find (model, quantity, hour, area) != nullptr;
}

bool EnsembleStore::hasAny (int model, int quantity) const
{
    const std::lock_guard<std::mutex> lock (mutex);
    return stored.count ({ model, quantity }) > 0;
}

std::shared_ptr<GribRecord> EnsembleStore::read (const Entry &entry, int knownAt) const
{
    QByteArray message;
    {
        const std::lock_guard<std::mutex> lock (mutex);
        if (knownAt == generation && file && file->seek (entry.position))
            message = file->read (entry.length);
    }
    if (message.size () != entry.length)
        return nullptr;
    auto records = recordsIn (message);
    return size_t (entry.field) < records.size ()
                ? std::shared_ptr<GribRecord> (std::move (records [size_t (entry.field)])) : nullptr;
}

std::shared_ptr<GribRecord> EnsembleStore::record (int model, int quantity, int hour,
                                                   const GeoArea &area) const
{
    Entry entry{};
    int   knownAt;
    {
        const std::lock_guard<std::mutex> lock (mutex);
        const Stored *field = find (model, quantity, hour, area);
        if (field == nullptr)
            return nullptr;
        entry = field->entry;
        knownAt = generation;
    }
    return read (entry, knownAt);
}

//---------------------------------------------------------------------------
std::vector<Total> EnsembleStore::totals (int model, double lon, double lat) const
{
    std::vector<Total> list;
    std::vector<Entry> entries;
    int knownAt;
    {
        const std::lock_guard<std::mutex> lock (mutex);
        knownAt = generation;
        const auto fields = stored.find ({ model, PRECIPITATION });
        if (fields == stored.end ())
            return list;
        for (const Stored &field : fields->second) {
            const Entry &e = field.entry;
            // (the same one can be there for two areas)
            if (contains (field.area, { lon, lat, lon, lat })
                    && std::none_of (entries.begin (), entries.end (), [&e] (const Entry &other) {
                            return other.from == e.from && other.to == e.to; }))
                entries.push_back (e);
        }
    }
    list.resize (entries.size ());
    GribStore::inParallel (int (entries.size ()), [&] (int k) {
        const Entry &e = entries [size_t (k)];
        list [size_t (k)] = { e.from, e.to, valueAt (read (e, knownAt).get (), PRECIPITATION, lon, lat) };
    });
    return list;
}

//---------------------------------------------------------------------------
Chart EnsembleStore::chart (int quantity, double lon, double lat, int days,
                            const std::vector<int> &lastHours, Precipitation kind) const
{
    Chart chart;
    chart.quantity = quantity;
    chart.hours = forecastHours (days);
    const int count = int (chart.hours.size ());
    for (size_t m = 0; m < lastHours.size (); m++) {
        const int model = int (m);
        if (lastHours [m] <= 0 || ! hasAny (model, quantity))
            continue;
        Line line { model, lastHours [m], std::vector<double> (size_t (count), NOTHING) };
        if (Ensemble::quantity (quantity).isAccumulated) {
            line.values = precipitation (totals (model, lon, lat), chart.hours, kind);
            for (size_t k = 0; k < line.values.size (); k++)
                if (chart.hours [k] > line.lastHour)
                    line.values [k] = NOTHING;
        }
        else {
            GribStore::inParallel (count, [&] (int k) {
                const int hour = chart.hours [size_t (k)];
                if (hour <= line.lastHour)
                    line.values [size_t (k)] = valueAt (record (model, quantity, hour,
                                    { lon, lat, lon, lat }).get (), quantity, lon, lat);
            });
        }
        if (! line.isEmpty ())
            chart.lines.push_back (line);
    }
    chart.computeMean ();
    return chart;
}
