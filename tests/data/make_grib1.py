#!/usr/bin/env python3
"""Writes grib1.grb: the same forecast in every order that GRIB1 allows.

A message for each hour, from 1 to 12, on a grid of 9 x 6 points from 6 to 14 E and
from 38 to 43 N. The temperature at 2 m is

    T = 280 + lon + lat / 10 + hour / 100      K

The rows go from north to south or from south to north, the columns eastwards or
westwards, one row after the other or one column after the other. In the even hours
there is no value where lon + lat is a multiple of 5.

Needs nothing but Python. The file is kept in the repository: run this again only to
change its contents.
"""
import os
import struct

NI, NJ = 9, 6
WEST, EAST, SOUTH, NORTH = 6, 14, 38, 43
BITS = 16


def signed(value, size):
    top = 1 << (8*size - 1)
    return (abs(value) | (top if value < 0 else 0)).to_bytes(size, "big")


def ibm_float(value):
    exponent = 64
    while value >= 1:
        value /= 16
        exponent += 1
    return bytes([exponent]) + int(value * (1 << 24)).to_bytes(3, "big")


def message(hour, scan):
    lons = list(range(WEST, EAST + 1))
    lats = list(range(SOUTH, NORTH + 1))
    if scan & 0x80:
        lons.reverse()
    if not scan & 0x40:
        lats.reverse()
    points = [(lon, lat) for lon in lons for lat in lats] if scan & 0x20 \
        else [(lon, lat) for lat in lats for lon in lons]
    has_bitmap = hour % 2 == 0
    present = [not has_bitmap or (lon + lat) % 5 != 0 for lon, lat in points]
    values = [280 + lon + lat/10 + hour/100 for (lon, lat), ok in zip(points, present) if ok]

    product = bytes([0, 0, 28, 2, 7, 81, 255, 0xC0 if has_bitmap else 0x80, 11, 105, 0, 2,
                     26, 1, 1, 0, 0, 1, hour, 0, 0, 0, 0, 0, 21, 0]) + signed(0, 2)
    grid = (bytes([0, 0, 32, 0, 255, 0]) + struct.pack(">HH", NI, NJ)
            + signed(lats[0]*1000, 3) + signed(lons[0]*1000, 3) + bytes([0x80])
            + signed(lats[-1]*1000, 3) + signed(lons[-1]*1000, 3)
            + struct.pack(">HH", 1000, 1000) + bytes([scan]) + bytes(4))
    bitmap = b""
    if has_bitmap:
        bits = "".join("1" if ok else "0" for ok in present)
        unused = -len(bits) % 16
        body = int(bits + "0"*unused, 2).to_bytes((len(bits) + unused)//8, "big")
        bitmap = (6 + len(body)).to_bytes(3, "big") + bytes([unused, 0, 0]) + body
    reference = 256.0
    packed = b"".join(round((v - reference) * 1024).to_bytes(BITS//8, "big") for v in values)
    data = ((11 + len(packed)).to_bytes(3, "big") + bytes([0]) + signed(-10, 2)
            + ibm_float(reference) + bytes([BITS]) + packed)
    rest = product + grid + bitmap + data + b"7777"
    return b"GRIB" + (8 + len(rest)).to_bytes(3, "big") + b"\1" + rest


out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "grib1.grb")
with open(out, "wb") as f:
    for hour in range(1, 13):
        f.write(message(hour, [0x00, 0x40, 0x80, 0xC0, 0x20, 0x60][(hour - 1)//2]))
