#!/usr/bin/env python3
"""Writes sailing.grb: wind and sea currents for the tests of the routes, and
sailing_hole.grb: the same without the wind of the hour 9.

One degree grid over 5-15 E and 38-46 N, the same wind everywhere, like the
files of ECMWF (centre 98, currents as parameters 10-3-14 and 10-3-15):

    hour 0    wind from 350 at 10 m/s   current 0.5 m/s towards the east
    hour 3    wind from  10 at 10 m/s
    hour 6                              current 1.0 m/s towards the east
    hour 9    wind from  46 at  8 m/s
    hour 12   wind from  90 at  6 m/s

The currents are not defined (bitmap) east of 12 E: land.

Needs python3-eccodes and numpy. The files are kept in the repository: run this
again only to change their contents.
"""
import os
import eccodes as ec
import numpy as np

SURFACE, ABOVE_GROUND = 1, 103
MISSING = 9999.0
lon, lat = np.meshgrid(np.arange(5, 16), np.arange(46, 37, -1))


def message(discipline, category, number, value, hour, surface, land=False):
    h = ec.codes_grib_new_from_samples("regular_ll_sfc_grib2")
    values = np.full(lon.shape, value, dtype=float)
    if land:
        values[lon > 12] = MISSING
    for key, v in dict(
            tablesVersion=33, centre=98, subCentre=0, discipline=discipline,
            dataDate=20261224, dataTime=0,
            Ni=lon.shape[1], Nj=lon.shape[0],
            latitudeOfFirstGridPointInDegrees=46,
            longitudeOfFirstGridPointInDegrees=5,
            latitudeOfLastGridPointInDegrees=38,
            longitudeOfLastGridPointInDegrees=15,
            iDirectionIncrementInDegrees=1, jDirectionIncrementInDegrees=1,
            productDefinitionTemplateNumber=0,
            parameterCategory=category, parameterNumber=number,
            typeOfFirstFixedSurface=surface[0],
            scaleFactorOfFirstFixedSurface=0,
            scaledValueOfFirstFixedSurface=surface[1],
            indicatorOfUnitOfTimeRange=1, forecastTime=hour,
            bitsPerValue=16).items():
        ec.codes_set(h, key, v)
    if land:
        ec.codes_set(h, "bitmapPresent", 1)
        ec.codes_set(h, "missingValue", MISSING)
    ec.codes_set_values(h, values.ravel())
    return h


def write(name, winds):
    messages = []
    for hour, direction, speed in winds:
        a = np.radians(direction)
        messages += [
            message(0, 2, 2, -speed * np.sin(a), hour, (ABOVE_GROUND, 10)),
            message(0, 2, 3, -speed * np.cos(a), hour, (ABOVE_GROUND, 10))]
    for hour, speed in ((0, 0.5), (6, 1.0)):
        messages += [message(10, 3, 14, speed, hour, (SURFACE, 0), land=True),
                     message(10, 3, 15, 0.0, hour, (SURFACE, 0), land=True)]
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), name)
    with open(out, "wb") as f:
        for h in messages:
            ec.codes_write(h, f)
            ec.codes_release(h)


winds = [(0, 350, 10), (3, 10, 10), (9, 46, 8), (12, 90, 6)]
write("sailing.grb", winds)
write("sailing_hole.grb", [w for w in winds if w[0] != 9])
