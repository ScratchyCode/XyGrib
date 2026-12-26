#!/usr/bin/env python3
"""Writes global.grb, the synthetic forecast used by the rendering tests.

A global 5 degree grid (72 x 37, from 0 to 355 E: the last column is followed
by the first one) with smooth analytic fields, so that the expected value is
known everywhere:

    T    = 283.15 + 20 cos(lat) cos(lon)      K, 2 m
    MSLP = 101300 + 2500 cos(lat) cos(lon)    Pa
    U    = 15 cos(lat), V = 5 sin(lon) cos(lat)   m/s, 10 m

global2.grb is its first field in the GRIB2 format.

Needs python3-eccodes and numpy. The file is kept in the repository: run this
again only to change its contents.
"""
import os
import eccodes as ec
import numpy as np

NI, NJ, STEP = 72, 37, 5.0
lon = np.radians(np.arange(NI) * STEP)
lat = np.radians(90 - np.arange(NJ) * STEP)
LON, LAT = np.meshgrid(lon, lat)
wave = np.cos(LAT) * np.cos(LON)

# (GRIB1 parameter, level type, level, values)
FIELDS = [
    (11, 105, 2, 283.15 + 20 * wave),
    (2, 102, 0, 101300 + 2500 * wave),
    (33, 105, 10, 15 * np.cos(LAT)),
    (34, 105, 10, 5 * np.sin(LON) * np.cos(LAT)),
]

out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "global.grb")
with open(out, "wb") as f:
    for hours in (0, 6):
        for param, level_type, level, values in FIELDS:
            h = ec.codes_grib_new_from_samples("regular_ll_sfc_grib1")
            for key, value in {
                "centre": 7, "table2Version": 2,
                "Ni": NI, "Nj": NJ,
                "latitudeOfFirstGridPointInDegrees": 90,
                "latitudeOfLastGridPointInDegrees": -90,
                "longitudeOfFirstGridPointInDegrees": 0,
                "longitudeOfLastGridPointInDegrees": 360 - STEP,
                "iDirectionIncrementInDegrees": STEP,
                "jDirectionIncrementInDegrees": STEP,
                "dataDate": 20260101, "dataTime": 0,
                "indicatorOfParameter": param,
                "indicatorOfTypeOfLevel": level_type, "level": level,
                "unitOfTimeRange": 1, "P1": hours,
                "bitsPerValue": 12,
            }.items():
                ec.codes_set(h, key, value)
            ec.codes_set_values(h, values.ravel())
            ec.codes_write(h, f)
            ec.codes_release(h)

with open(out, "rb") as f:
    h = ec.codes_grib_new_from_file(f)
ec.codes_set(h, "edition", 2)
with open(out.replace("global.grb", "global2.grb"), "wb") as f:
    ec.codes_write(h, f)
ec.codes_release(h)
