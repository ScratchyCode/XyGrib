#!/usr/bin/env python3
"""Writes iconeu.grb, a synthetic forecast on a native grid like ICON-EU's.

The cells are on staggered rows, 0.0625 degrees of the globe apart, over 6-9 E
and 43-45 N, written in a random order. They have no place in the file: like on the server
of DWD (centre 78, process 11), the fields CLAT and CLON give it, with 24 bits.
The names of the parameters are translated by ecCodes and not by XyGrib.

    T_2M     = 280 + (lat - 43) + 2 (lon - 6) + hour    K
    HZEROCL  = 2000 m, not defined (-999) east of 7.5 E
    H_SNOW   = 0.5 m, not defined (bitmap) south of 44 N
    TOT_PREC = hour, the same everywhere                kg/m2 since the start

Needs python3-eccodes and numpy. The file is kept in the repository: run this
again only to change its contents.
"""
import os
import eccodes as ec
import numpy as np

STEP = 0.0625
SURFACE, ZERO_DEGREES, ABOVE_GROUND = 1, 4, 103
MISSING = 9999.0

rows = []
for number, y in enumerate(np.arange(43, 45 + STEP / 2, STEP)):
    dx = STEP / np.cos(np.radians(44))
    x = np.arange(6 + dx / 2 * (number % 2), 9, dx)
    rows.append(np.stack([np.full(x.size, y), x]))
lat, lon = np.concatenate(rows, axis=1)
order = np.random.default_rng(1).permutation(lat.size)
lat, lon = lat[order], lon[order]


def message(category, number, values, hour=0, surface=(SURFACE, 0),
            total=False, bits=16):
    h = ec.codes_grib_new_from_samples("GRIB2")

    def put(**keys):
        for key, value in keys.items():
            ec.codes_set(h, key, value)

    put(tablesVersion=19, centre=78, subCentre=255, discipline=0,
        dataDate=20261224, dataTime=0,
        gridDefinitionTemplateNumber=101, numberOfGridUsed=37,
        numberOfGridInReference=1,
        productDefinitionTemplateNumber=8 if total else 0,
        generatingProcessIdentifier=11,
        parameterCategory=category, parameterNumber=number,
        typeOfFirstFixedSurface=surface[0], scaleFactorOfFirstFixedSurface=0,
        scaledValueOfFirstFixedSurface=surface[1])
    if total:
        put(typeOfStatisticalProcessing=1, indicatorOfUnitForTimeRange=1,
            stepRange="0-%d" % hour)
    else:
        put(indicatorOfUnitOfTimeRange=1, forecastTime=hour)
    put(packingType="grid_ccsds", bitsPerValue=bits)
    if (values == MISSING).any():
        put(bitmapPresent=1, missingValue=MISSING)
    ec.codes_set_values(h, np.broadcast_to(values, lat.shape).astype(float))
    return h


messages = [message(191, 1, lat, bits=24), message(191, 2, lon, bits=24)]
for hour in (0, 3):
    messages += [
        message(0, 0, 280 + (lat - 43) + 2 * (lon - 6) + hour, hour,
                (ABOVE_GROUND, 2)),
        message(3, 6, np.where(lon > 7.5, -999.0, 2000.0), hour,
                (ZERO_DEGREES, 0)),
        message(1, 11, np.where(lat < 44, MISSING, 0.5), hour),
    ]
messages.append(message(1, 52, np.full(1, 3.0), 3, total=True))

out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "iconeu.grb")
with open(out, "wb") as f:
    for h in messages:
        ec.codes_write(h, f)
        ec.codes_release(h)
