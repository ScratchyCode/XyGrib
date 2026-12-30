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


#include "RouteWeather.h"

#include <algorithm>
#include <array>

#include "GribValues.h"
#include "GriddedReader.h"

namespace {

const double KNOTS = 3600 / 1852.0;         // in 1 m/s

struct Level {int type, value;};

struct Frame
{
    time_t date;
    GriddedRecord *a;           // component towards east, or speed
    GriddedRecord *b;           // component towards north, or direction
};

//---------------------------------------------------------------------------
// A route needs many maps, near few points: only the values around stay in memory. The
// next times are read together with the first one that is missing, by several threads.
//---------------------------------------------------------------------------
template <class Frames, class RecordsOf>
void keepAround (const Frames &frames, size_t k, double lon, double lat, RecordsOf recordsOf)
{
    const auto isKept = [&] (const GriddedRecord *record) {
        return record->isKeptAround (lon, lat);
    };
    const auto records = recordsOf (frames [k]);
    if (std::all_of (records.begin (), records.end (), isKept))
        return;
    std::vector<const GriddedRecord *> missing;
    for (size_t n = k; n < frames.size () && n < k + 8; n++)
        for (const GriddedRecord *record : recordsOf (frames [n]))
            if (! isKept (record))
                missing.push_back (record);
    GribStore::inParallel (int (missing.size ()), [&] (int n) {
        missing [n]->keepAround (lon, lat);
    });
}

struct Series
{
    bool isWind = true;         // or current
    bool components = true;
    std::vector<Frame> frames;  // in the order of time

    SailRoute::Flow ofFrame (size_t k, double lon, double lat) const;
    SailRoute::Flow at (double lon, double lat, double time) const;
};

//---------------------------------------------------------------------------
SailRoute::Flow Series::ofFrame (size_t k, double lon, double lat) const
{
    keepAround (frames, k, lon, lat, [] (const Frame &frame) {
        return std::array<const GriddedRecord *, 2> { frame.a, frame.b };
    });
    const Frame &frame = frames [k];
    const double a = frame.a->getInterpolatedValue (lon, lat, true);
    const double b = frame.b->getInterpolatedValue (lon, lat, true);
    if (! GribDataIsDef (a) || ! GribDataIsDef (b))
        return SailRoute::Flow ();
    // (the direction is where it comes from, for the currents too: as they are
    // drawn on the map)
    return components ? SailRoute::Flow::fromComponents (a*KNOTS, b*KNOTS)
                      : SailRoute::Flow::blowingFrom (b, a*KNOTS);
}
//---------------------------------------------------------------------------
SailRoute::Flow Series::at (double lon, double lat, double time) const
{
    const auto next = std::lower_bound (frames.begin (), frames.end (), time - 0.5,
                        [] (const Frame &f, double t) {return double (f.date) < t;});
    if (next == frames.end ())
        return SailRoute::Flow ();
    if (double (next->date) <= time + 0.5)
        return ofFrame (next - frames.begin (), lon, lat);
    if (next == frames.begin ())
        return SailRoute::Flow ();
    const Frame &previous = *(next - 1);
    const SailRoute::Flow f0 = ofFrame (next - frames.begin () - 1, lon, lat);
    const SailRoute::Flow f1 = ofFrame (next - frames.begin (), lon, lat);
    if (! f0.known || ! f1.known)
        return SailRoute::Flow ();
    const double k = (time - previous.date) / (next->date - previous.date);
    if (isWind)
        return RouteWeather::Gap {previous.date, next->date}.isTooLong ()
                    ? SailRoute::Flow () : SailRoute::windBetween (f0, f1, k);
    // (a current that turns stops: its components are right)
    return SailRoute::Flow::fromComponents (f0.east + k*(f1.east - f0.east),
                                            f0.north + k*(f1.north - f0.north));
}

//---------------------------------------------------------------------------
// Not one that the menu Options made for the map, at a time that only other data have:
// it would hide the holes.
//---------------------------------------------------------------------------
GriddedRecord *recordOfTheFile (GriddedReader *reader, const DataCode &code, time_t date)
{
    GriddedRecord *record = reader->getRecord (code, date);
    return record && ! record->isInterpolated () ? record : nullptr;
}

//---------------------------------------------------------------------------
// At the first level that has data: the first one is the best.
//---------------------------------------------------------------------------
Series find (GriddedReader *reader, int typeX, int typeY, int typeSpeed,
             int typeDirection, const std::vector<Level> &levels)
{
    Series series;
    if (! reader || ! reader->isOk ())
        return series;
    const std::set<time_t> dates = reader->getListDates ();
    for (const Level &level : levels) {
        for (bool components : { true, false }) {
            const DataCode a (components ? typeX : typeSpeed, level.type, level.value);
            const DataCode b (components ? typeY : typeDirection, level.type, level.value);
            if (! reader->hasData (a) || ! reader->hasData (b))
                continue;
            series.components = components;
            for (time_t date : dates) {
                const Frame frame { date, recordOfTheFile (reader, a, date),
                                          recordOfTheFile (reader, b, date) };
                if (frame.a && frame.b)
                    series.frames.push_back (frame);
            }
            if (! series.frames.empty ())
                return series;
        }
    }
    return series;
}
Series findWind (GriddedReader *reader)
{
    return find (reader, GRB_WIND_VX, GRB_WIND_VY, GRB_WIND_SPEED, GRB_WIND_DIR,
                 { {LV_ABOV_GND, 10}, {LV_ABOV_GND, 3}, {LV_ABOV_GND, 2},
                   {LV_ABOV_GND, 1}, {LV_GND_SURF, 0}, {LV_MSL, 0} });
}
Series findCurrent (GriddedReader *reader)
{
    Series series = find (reader, GRB_CUR_VX, GRB_CUR_VY, GRB_CUR_SPEED, GRB_CUR_DIR,
                          { {LV_GND_SURF, 0}, {LV_BLW_SURF, 1}, {LV_BLW_SURF, 2},
                            {LV_BLW_SURF, 3} });
    series.isWind = false;
    return series;
}

//---------------------------------------------------------------------------
SailRoute::Sampler sampler (const Series &series)
{
    if (series.frames.empty ())
        return SailRoute::Sampler ();
    return [series] (const SailRoute::Position &p, double time) {
        return series.at (SailRoute::normalized180 (p.lon), p.lat, time);
    };
}

} // namespace

//---------------------------------------------------------------------------
SailRoute::Sampler RouteWeather::wind (GriddedReader *reader)
{
    return sampler (findWind (reader));
}
SailRoute::Sampler RouteWeather::current (GriddedReader *reader)
{
    return sampler (findCurrent (reader));
}

SailRoute::WaveSampler RouteWeather::waves (GriddedReader *reader)
{
    const DataCode code (GRB_WAV_SIG_HT, LV_GND_SURF, 0);
    if (! reader || ! reader->isOk () || ! reader->hasData (code))
        return SailRoute::WaveSampler ();
    std::vector<std::pair<time_t, GriddedRecord *>> frames;
    for (time_t date : reader->getListDates ())
        if (GriddedRecord *record = recordOfTheFile (reader, code, date))
            frames.push_back ({date, record});
    if (frames.empty ())
        return SailRoute::WaveSampler ();
    return [frames] (const SailRoute::Position &p, double time) -> std::optional<double> {
        const double lon = SailRoute::normalized180 (p.lon);
        const auto height = [&] (size_t k) -> std::optional<double> {
            keepAround (frames, k, lon, p.lat, [] (const auto &frame) {
                return std::array<const GriddedRecord *, 1> { frame.second };
            });
            const double h = frames [k].second->getInterpolatedValue (lon, p.lat, true);
            return GribDataIsDef (h) ? std::optional<double> (h) : std::nullopt;
        };
        const auto next = std::lower_bound (frames.begin (), frames.end (), time - 0.5,
                            [] (const auto &frame, double t) {return double (frame.first) < t;});
        if (next == frames.end ())
            return std::nullopt;
        if (double (next->first) <= time + 0.5)
            return height (next - frames.begin ());
        if (next == frames.begin ())
            return std::nullopt;
        const auto &previous = *(next - 1);
        const auto h0 = height (next - frames.begin () - 1), h1 = height (next - frames.begin ());
        if (! h0 || ! h1 || Gap {previous.first, next->first}.isTooLong ())
            return std::nullopt;
        const double k = (time - previous.first) / double (next->first - previous.first);
        return *h0 + k*(*h1 - *h0);
    };
}

//---------------------------------------------------------------------------
bool RouteWeather::windPeriod (GriddedReader *reader, time_t *first, time_t *last)
{
    const Series series = findWind (reader);
    if (series.frames.empty ())
        return false;
    *first = series.frames.front ().date;
    *last  = series.frames.back ().date;
    return true;
}

//---------------------------------------------------------------------------
std::vector<RouteWeather::Gap> RouteWeather::windGaps (GriddedReader *reader)
{
    const Series series = findWind (reader);
    const auto &frames = series.frames;
    const auto apart = [&frames] (size_t i) {return frames [i+1].date - frames [i].date;};
    std::vector<Gap> gaps;
    for (size_t i = 0; i + 1 < frames.size (); i++) {
        // (at the beginning and at the end there is only one to compare with)
        const bool wider = frames.size () > 2
                && (i == 0 || apart (i) > apart (i-1))
                && (i + 2 == frames.size () || apart (i) > apart (i+1));
        const Gap gap { frames [i].date, frames [i+1].date };
        if (wider || gap.isTooLong ())
            gaps.push_back (gap);
    }
    return gaps;
}

//---------------------------------------------------------------------------
std::pair<int, int> RouteWeather::windSteps (GriddedReader *reader, double from, double to)
{
    const Series series = findWind (reader);
    std::pair<int, int> steps {0, 0};
    for (size_t i = 0; i + 1 < series.frames.size (); i++) {
        const Gap gap { series.frames [i].date, series.frames [i+1].date };
        if (double (gap.to) <= from || double (gap.from) >= to || gap.isTooLong ())
            continue;
        steps.first  = steps.first ? std::min (steps.first, gap.hours ()) : gap.hours ();
        steps.second = std::max (steps.second, gap.hours ());
    }
    return steps;
}
