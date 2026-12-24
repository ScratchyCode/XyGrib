#!/usr/bin/env python3
"""Writes icon2i.grb, a synthetic forecast with the fields of ICON-2I.

A 12 x 10 grid of 0.5 degrees, seven hours, encoded like the files of
ItaliaMeteo (centre 80, process 62). The parameters are chosen with the names
DWD gives them, translated by ecCodes and not by XyGrib. The values are the
same everywhere, except where the comments say otherwise.

Needs python3-eccodes and numpy. The file is kept in the repository: run this
again only to change its contents.
"""
import os
import eccodes as ec
import numpy as np

NI, NJ, STEP = 12, 10, 0.5
WEST, SOUTH = 6.0, 42.0
EAST_HALF = np.tile(np.arange(NI) >= NI // 2, (NJ, 1))

SURFACE, ZERO_DEGREES, ISOBARIC, ABOVE_SEA, ABOVE_GROUND = 1, 4, 100, 102, 103
AVERAGE, SUM, MAXIMUM = 0, 1, 2


def snow_limit(hour):       # not defined in the eastern half
    return np.where(EAST_HALF, -999.0, 1200.0)


def weather(hour):          # thunderstorm in the west, nothing in the east
    return np.where(EAST_HALF, 0.0, 95.0)


# name, first surface (type, value), second surface, period, value(hour)
# The period is None, or (statistical process, hour it starts from).
START = lambda hour: 0
LAST_HOUR = lambda hour: hour - 1
FIELDS = [
    ("T_2M", (ABOVE_GROUND, 2), None, None, lambda h: 283.15 + h),
    ("T_G", (SURFACE, 0), None, None, lambda h: 285.0),
    ("WW", (SURFACE, 0), None, None, weather),
    ("CLCL", (ISOBARIC, 80000), (SURFACE, 0), None, lambda h: 10.0),
    ("CLCM", (ISOBARIC, 40000), (ISOBARIC, 80000), None, lambda h: 20.0),
    ("CLCH", (ISOBARIC, 0), (ISOBARIC, 40000), None, lambda h: 30.0),
    ("SNOWLMT", (ZERO_DEGREES, 0), None, None, snow_limit),
    ("SNOW_GSP", (SURFACE, 0), None, (SUM, START), lambda h: 0.5 * h),
    ("SNOW_CON", (SURFACE, 0), None, (SUM, START), lambda h: 0.25 * h),
    ("GRAU_GSP", (SURFACE, 0), None, (SUM, START), lambda h: 0.125 * h),
    ("LPI", (SURFACE, 0), None, None, lambda h: 7.0),
    ("SDI_2", (SURFACE, 0), None, None, lambda h: 0.003),
    ("UH_MAX_MED", (ABOVE_SEA, 5000), (ABOVE_SEA, 2000), (MAXIMUM, LAST_HOUR),
     lambda h: 80.0),
    ("WSHEAR_U", (ABOVE_GROUND, 6000), (ABOVE_GROUND, 0), None, lambda h: 3.0),
    ("WSHEAR_V", (ABOVE_GROUND, 6000), (ABOVE_GROUND, 0), None, lambda h: 4.0),
    ("TQV", (SURFACE, 0), None, None, lambda h: 25.0),
    # Means since the start: 100 W/m2 more every hour, and always 20 W/m2.
    ("ASWDIR_S", (SURFACE, 0), None, (AVERAGE, START), lambda h: 50.0 * (h + 1)),
    ("ASWDIFD_S", (SURFACE, 0), None, (AVERAGE, START), lambda h: 20.0),
    ("T", (ISOBARIC, 25000), None, None, lambda h: 220.0),
    ("FI", (ISOBARIC, 100000), None, None, lambda h: 980.665),
]


def message(name, first, second, period, values, hour):
    h = ec.codes_grib_new_from_samples("regular_ll_sfc_grib2")

    def put(**keys):
        for key, value in keys.items():
            ec.codes_set(h, key, value)

    # DWD's names are known for its own centre only.
    put(tablesVersion=19, centre=78, subCentre=255, shortName=name)
    put(centre=80, generatingProcessIdentifier=62,
        dataDate=20261224, dataTime=0,
        Ni=NI, Nj=NJ, jScansPositively=1,
        latitudeOfFirstGridPointInDegrees=SOUTH,
        latitudeOfLastGridPointInDegrees=SOUTH + (NJ - 1) * STEP,
        longitudeOfFirstGridPointInDegrees=WEST,
        longitudeOfLastGridPointInDegrees=WEST + (NI - 1) * STEP,
        iDirectionIncrementInDegrees=STEP, jDirectionIncrementInDegrees=STEP)
    put(typeOfFirstFixedSurface=first[0], scaleFactorOfFirstFixedSurface=0,
        scaledValueOfFirstFixedSurface=first[1])
    if second:
        put(typeOfSecondFixedSurface=second[0],
            scaleFactorOfSecondFixedSurface=0,
            scaledValueOfSecondFixedSurface=second[1])
    put(indicatorOfUnitOfTimeRange=1)
    if period:
        put(typeOfStatisticalProcessing=period[0],
            stepRange="%d-%d" % (period[1](hour), hour))
    else:
        put(forecastTime=hour)
    put(bitsPerValue=16)
    ec.codes_set_values(h, np.broadcast_to(np.asarray(values, float),
                                           (NJ, NI)).ravel())
    return h


out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "icon2i.grb")
with open(out, "wb") as f:
    for name, first, second, period, value in FIELDS:
        for hour in range(1 if period else 0, 7):
            h = message(name, first, second, period, value(hour), hour)
            ec.codes_write(h, f)
            ec.codes_release(h)
