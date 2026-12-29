#!/usr/bin/env python3
"""Writes storm.grb: wind and waves for the tests of the waypoints.

Two degree grid over 40 W - 0 and 20-60 N, every 6 hours for 5 days. The wind blows
from north. It is 15 kt everywhere, and 45 kt with 6 m of waves (1 m elsewhere) in a
box of 8 degrees whose centre goes from 34 W 40 N to 22 W 40 N in the 5 days. The waves
stop at the hour 96.

Needs python3-eccodes and numpy. The file is kept in the repository: run this again
only to change its contents.
"""
import os
import eccodes as ec
import numpy as np

SURFACE, ABOVE_GROUND = 1, 103
KNOT = 1852 / 3600
lon, lat = np.meshgrid(np.arange(-40, 1, 2), np.arange(60, 19, -2))


def message(discipline, category, number, values, hour, surface):
    h = ec.codes_grib_new_from_samples("regular_ll_sfc_grib2")
    for key, v in dict(
            tablesVersion=33, centre=98, subCentre=0, discipline=discipline,
            dataDate=20261224, dataTime=0,
            Ni=lon.shape[1], Nj=lon.shape[0],
            latitudeOfFirstGridPointInDegrees=60,
            longitudeOfFirstGridPointInDegrees=320,
            latitudeOfLastGridPointInDegrees=20,
            longitudeOfLastGridPointInDegrees=0,
            iDirectionIncrementInDegrees=2, jDirectionIncrementInDegrees=2,
            productDefinitionTemplateNumber=0,
            parameterCategory=category, parameterNumber=number,
            typeOfFirstFixedSurface=surface[0],
            scaleFactorOfFirstFixedSurface=0,
            scaledValueOfFirstFixedSurface=surface[1],
            indicatorOfUnitOfTimeRange=1, forecastTime=hour,
            bitsPerValue=12).items():
        ec.codes_set(h, key, v)
    ec.codes_set_values(h, values.astype(float).ravel())
    return h


out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "storm.grb")
with open(out, "wb") as f:
    for hour in range(0, 121, 6):
        centre = -34 + 12 * hour / 120
        storm = (abs(lon - centre) <= 4) & (abs(lat - 40) <= 4)
        messages = [
            message(0, 2, 2, 0.0 * lon, hour, (ABOVE_GROUND, 10)),
            message(0, 2, 3, -np.where(storm, 45, 15) * KNOT, hour, (ABOVE_GROUND, 10))]
        if hour <= 96:
            messages.append(message(10, 0, 3, np.where(storm, 6, 1), hour, (SURFACE, 0)))
        for h in messages:
            ec.codes_write(h, f)
            ec.codes_release(h)
