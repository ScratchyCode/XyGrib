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


#ifndef MAKEGRIB_H
#define MAKEGRIB_H

#include <QByteArray>
#include <QDateTime>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <vector>

//---------------------------------------------------------------------------
// A GRIB2 message with a field on a regular grid, from a function of the place.
//---------------------------------------------------------------------------
struct GribField
{
    int center = 98;                    // 7 NOAA, 78 DWD, 98 ECMWF
    int process = 161;                  // 96 GFS, 2 ICON-EU, 161 ECMWF
    int category = 3, number = 1;       // discipline 0
    int levelType = 101, level = 0;     // Pa for the isobaric ones (100)
    QDateTime run;
    int from = 0, to = 0;               // hours: a total of this period when different
    bool isTotal = false;
    double west = -30, south = 25, step = 0.25;
    int ni = 400, nj = 200;
    std::function<double (double lon, double lat)> value;

    QByteArray message () const
    {
        QByteArray body;
        const auto put = [] (QByteArray &a, quint64 v, int bytes) {
            for (int k = bytes-1; k >= 0; k--)
                a.append (char (v >> 8*k));
        };
        const auto section = [&] (int number, const QByteArray &content) {
            put (body, quint64 (content.size () + 5), 4);
            body.append (char (number));
            body += content;
        };
        const auto time = [&] (QByteArray &a, const QDateTime &t) {
            put (a, quint64 (t.date ().year ()), 2);
            for (int v : { t.date ().month (), t.date ().day (), t.time ().hour (), 0, 0 })
                put (a, quint64 (v), 1);
        };
        QByteArray s1;
        put (s1, quint64 (center), 2);
        put (s1, 0, 2);
        for (int v : { 2, 1, 1 })
            put (s1, quint64 (v), 1);
        time (s1, run);
        put (s1, 0, 1);
        put (s1, 1, 1);
        section (1, s1);

        const auto degrees = [] (double d) { return quint64 (std::llround (d * 1e6)); };
        const auto signedDegrees = [&] (double d)
            { return d < 0 ? degrees (-d) | 0x80000000u : degrees (d); };
        QByteArray s3;
        put (s3, 0, 1);
        put (s3, quint64 (ni) * quint64 (nj), 4);
        put (s3, 0, 2);
        put (s3, 0, 2);
        put (s3, 6, 1);
        s3.append (QByteArray (15, char (0xff)));      // (no other shape of the earth)
        put (s3, quint64 (ni), 4);
        put (s3, quint64 (nj), 4);
        put (s3, 0, 4);
        put (s3, 0xFFFFFFFFu, 4);
        const auto longitude = [] (double lon) { return lon < 0 ? lon + 360 : lon; };
        put (s3, signedDegrees (south), 4);
        put (s3, degrees (longitude (west)), 4);
        put (s3, 0x30, 1);
        put (s3, signedDegrees (south + (nj-1)*step), 4);
        put (s3, degrees (longitude (west + (ni-1)*step)), 4);
        put (s3, degrees (step), 4);
        put (s3, degrees (step), 4);
        put (s3, 0x40, 1);              // from south to north
        section (3, s3);

        QByteArray s4;
        put (s4, 0, 2);
        put (s4, isTotal ? 8 : 0, 2);
        put (s4, quint64 (category), 1);
        put (s4, quint64 (number), 1);
        for (int v : { 2, 255, process })
            put (s4, quint64 (v), 1);
        put (s4, 0, 2);
        put (s4, 0, 1);
        put (s4, 1, 1);                 // hours
        put (s4, quint64 (isTotal ? from : to), 4);
        put (s4, quint64 (levelType), 1);
        put (s4, 0, 1);
        put (s4, quint64 (level), 4);
        put (s4, 255, 1);
        put (s4, 0, 1);
        put (s4, 0, 4);
        if (isTotal) {
            time (s4, run.addSecs (to*3600));
            put (s4, 1, 1);
            put (s4, 0, 4);
            put (s4, 1, 1);             // a total
            put (s4, 2, 1);
            put (s4, 1, 1);
            put (s4, quint64 (to - from), 4);
            put (s4, 1, 1);
            put (s4, 0, 4);
        }
        section (4, s4);

        // 24 bits a value, from the lowest one
        QByteArray s7;
        double low = 1e30, high = -1e30;
        std::vector<double> all;
        for (int j = 0; j < nj; j++)
            for (int i = 0; i < ni; i++) {
                const double v = value (west + i*step, south + j*step);
                all.push_back (v);
                low = std::min (low, v);
                high = std::max (high, v);
            }
        const float reference = float (low) - std::fabs (float (low)) * 1e-6f;
        int exponent = -20;
        while ((high - double (reference)) / std::ldexp (1.0, exponent) > 0xFFFFFE)
            exponent ++;
        for (double v : all)
            put (s7, quint64 (std::llround ((v - double (reference))
                                             / std::ldexp (1.0, exponent))), 3);
        quint32 bits = 0;
        memcpy (&bits, &reference, 4);
        QByteArray s5;
        put (s5, all.size (), 4);
        put (s5, 0, 2);
        put (s5, bits, 4);
        put (s5, exponent < 0 ? quint64 (-exponent) | 0x8000 : quint64 (exponent), 2);
        put (s5, 0, 2);
        put (s5, 24, 1);
        put (s5, 0, 1);
        section (5, s5);
        section (6, QByteArray (1, char (255)));
        section (7, s7);

        QByteArray message ("GRIB");
        put (message, 0, 2);
        put (message, 0, 1);
        put (message, 2, 1);
        put (message, quint64 (body.size ()) + 20, 8);
        return message + body + "7777";
    }
};

#endif
