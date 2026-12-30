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


#ifndef LOGBOOK_H
#define LOGBOOK_H

#include <QByteArray>
#include <QString>
#include <optional>
#include <vector>

#include "SailRoute.h"

//---------------------------------------------------------------------------
// The logbook: the fixes noted on board, and what classic navigation gets from
// them. No window and no map here, only calculations (as in SailRoute, with the
// same units) and the file on the disk. LogbookPanel shows it.
//---------------------------------------------------------------------------
namespace Logbook
{

struct Fix
{
    enum Log { NO_LOG,              // broken, or not on board
               KNOTS,               // average speed through the water
               MILES };             // miles through the water
    double time = 0;                // UTC, unlike that of all the others
    SailRoute::Position position;
    bool   start = false;           // a passage starts here: no leg arrives here

    // Kept since the fix before
    double compass = 0;             // heading as read
    double correction = 0;          // variation and deviation together, > 0 to the east
    Log    log = NO_LOG;
    double logValue = 0;
    bool   engine = false;
    SailRoute::Flow wind;           // seen on board; unknown: not noted
    QString note;

    // Averages of the forecast between the fix before and this one. They are kept
    // here because the file they come from will soon be another one.
    SailRoute::Flow forecastWind;
    SailRoute::Flow forecastCurrent;

    double heading () const {return SailRoute::normalized360 (compass + correction);}
    const SailRoute::Flow &bestWind () const {return wind.known ? wind : forecastWind;}
};

//---------------------------------------------------------------------------
// From a fix to the next one
//---------------------------------------------------------------------------
struct Leg
{
    double hours = 0;
    double miles = 0;               // over the ground
    double course = 0;
    double speedOverGround = 0;

    // With a log only
    bool   hasLog = false;
    double speed = 0;               // through the water
    double heading = 0;
    SailRoute::Position estimated;  // by dead reckoning, without any current
    // From the estimated place to the real one, in knots: current, leeway and the
    // errors of log, compass and helm, all together.
    SailRoute::Flow drift;
    // How much of it can come from COMPASS_ERROR and LOG_ERROR.
    double uncertainty = 0;

    // With the forecast of the current too
    bool   hasForecast = false;
    SailRoute::Flow rest;           // drift without the current of the forecast
    double restAhead = 0;           // the part along the bow: log, or another current

    // When the wind comes from a side: the part of the rest across the bow
    bool   hasSide = false;
    bool   starboard = false;       // side the wind comes from
    double leeway = 0;              // degrees, < 0 to windward: then it is not leeway
    double usualLeeway = 0;         // the most that is usual; a rule of thumb, not a measure

    // Nobody sails so fast, or drifts so much: something was written wrong.
    bool   isImplausible () const;
};
const double COMPASS_ERROR = 3;     // degrees
const double LOG_ERROR = 0.05;      // of the speed

std::optional<Leg> legBetween (const Fix &from, const Fix &to);

//---------------------------------------------------------------------------
// Current and leeway from two legs on opposite tacks: the leeway changes side, the
// current does not. This one needs no forecast, but the same current in both.
//---------------------------------------------------------------------------
struct Separation
{
    SailRoute::Flow current;
    double leeway = 0;              // degrees, as in Leg
    double disagreement = 0;        // kt that neither of the two can explain
    double firstTime = 0;           // end of the older leg
    bool isPlausible () const;
};
const double maxHoursApart = 6;     // between the ends of the two legs

// The last leg, that arrives at fixes [index], with the nearest one before it that is
// good, in the same passage.
std::optional<Separation> separate (const std::vector<Fix> &fixes, size_t index);

//---------------------------------------------------------------------------
// What to steer to make good a course, with a current.
//---------------------------------------------------------------------------
struct Steering
{
    double heading = 0;
    double speedOverGround = 0;
};
// leeway: degrees, the bow is kept so much closer to the wind. Nothing: the current is
// stronger than the boat.
std::optional<Steering> steer (double course, double speed, const SailRoute::Flow &current,
                               double leeway = 0,
                               const SailRoute::Flow &wind = SailRoute::Flow ());

// Miles from the great circle between two places, and towards where.
struct OffTrack
{
    double miles = 0;
    double towards = 0;
};
OffTrack offTrack (const SailRoute::Position &from, const SailRoute::Position &to,
                   const SailRoute::Position &boat);

//---------------------------------------------------------------------------
// A passage: from its start to the last fix before the next start.
//---------------------------------------------------------------------------
struct Passage
{
    size_t first = 0, last = 0;     // indexes of its fixes
};
Passage passageOf (const std::vector<Fix> &fixes, size_t index);

// The efficiency of RoughBoat that would give the speeds of the log: only under sail
// from the beam to the broad reach, where the route has no other correction.
struct Efficiency
{
    double share = 0;               // 1 is a racing crew with a clean hull
    double hours = 0;
    int    legs = 0;
};
Efficiency efficiencyOf (const std::vector<Fix> &fixes, const Passage &passage,
                         const SailRoute::BoatModel &boatAtItsBest);

// Average between two fixes. Unknown when the forecast does not cover them all.
SailRoute::Flow averageBetween (const Fix &from, const Fix &to,
                                const SailRoute::Sampler &sampler, bool isWind);

//---------------------------------------------------------------------------
// The file: a table (CSV) that a spreadsheet can open. Every change is written at
// once; nothing that can not be read is ever lost.
//---------------------------------------------------------------------------
QByteArray toCsv (const std::vector<Fix> &fixes);
// badLines: how many could not be read
std::vector<Fix> fromCsv (const QByteArray &data, int *badLines);

class Book
{
    public:
        explicit Book (const QString &fileName);
        // In order of time, that is never the same for two of them. The first one is
        // always the start of a passage.
        const std::vector<Fix> &fixes () const {return list;}
        const QString &fileName () const {return name;}

        // False: not written, and nothing changed; see error().
        // replaced: time of the fix that this one takes the place of.
        bool put (const Fix &fix, std::optional<double> replaced = std::nullopt);
        bool remove (double time);
        bool hasFixAt (double time) const;

        // The forecast, for the legs that do not have it yet.
        bool fillForecast (const SailRoute::Sampler &wind, const SailRoute::Sampler &current);

        const QString &error () const {return lastError;}
        // Copy of a file with lines that could not be read; empty: none.
        const QString &damagedCopy () const {return copy;}

    private:
        QString name;
        QByteArray onDisk;          // as it was read or written the last time
        std::vector<Fix> list;
        QString lastError;
        QString copy;
        bool    readable = true;

        void read ();
        bool readAgain ();          // another XyGrib can have changed it
        bool write (std::vector<Fix> newList);
};

} // namespace Logbook

#endif
