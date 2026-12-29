#!/usr/bin/env python3
"""Writes packings.grb: the same field in all the ways GRIB2 can pack it.

A global 10 degree grid (36 x 19, from 0 to 350 E) with the temperature at 2 m

    T = 283.15 + 20 cos(lat) cos(lon)   K

at the hours 0-5, one packing each (in the order of PACKINGS), and again at the
hours 6-11 with a bitmap: the points from 100 to 199 (by rows, from the north)
are missing.

Needs python3-eccodes and numpy. The file is kept in the repository: run this
again only to change its contents.
"""
import os
import eccodes as ec
import numpy as np

NI, NJ, STEP = 36, 19, 10.0
PACKINGS = ["grid_simple", "grid_complex", "grid_complex_spatial_differencing",
            "grid_jpeg", "grid_png", "grid_ccsds"]
MISSING = 9999.0

lon = np.radians(np.arange(NI) * STEP)
lat = np.radians(90 - np.arange(NJ) * STEP)
LON, LAT = np.meshgrid(lon, lat)
field = 283.15 + 20 * np.cos(LAT) * np.cos(LON)

out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "packings.grb")
with open(out, "wb") as f:
    for number in range(2 * len(PACKINGS)):
        h = ec.codes_grib_new_from_samples("regular_ll_sfc_grib2")
        for key, value in {
            "centre": 7, "Ni": NI, "Nj": NJ,
            "latitudeOfFirstGridPointInDegrees": 90,
            "latitudeOfLastGridPointInDegrees": -90,
            "longitudeOfFirstGridPointInDegrees": 0,
            "longitudeOfLastGridPointInDegrees": 360 - STEP,
            "iDirectionIncrementInDegrees": STEP,
            "jDirectionIncrementInDegrees": STEP,
            "dataDate": 20260101, "dataTime": 0,
            "indicatorOfUnitOfTimeRange": 1, "forecastTime": number,
            "parameterCategory": 0, "parameterNumber": 0,
            "typeOfFirstFixedSurface": 103,
            "scaleFactorOfFirstFixedSurface": 0,
            "scaledValueOfFirstFixedSurface": 2,
            "bitsPerValue": 12,
        }.items():
            ec.codes_set(h, key, value)
        values = field.ravel().copy()
        if number >= len(PACKINGS):
            ec.codes_set(h, "bitmapPresent", 1)
            ec.codes_set(h, "missingValue", MISSING)
            values[100:200] = MISSING
        ec.codes_set_values(h, values)
        ec.codes_set(h, "packingType", PACKINGS[number % len(PACKINGS)])
        ec.codes_write(h, f)
        ec.codes_release(h)
