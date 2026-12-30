#!/usr/bin/env python3
"""Natural variability of the weather over Europe, for the dispersion of the models.

For each month: standard deviation of the fields of ERA5 at 00 and 12 UTC, all the days from
1991 to 2020 together, on a grid of 1 degree. And the height of the ground of ERA5, on a grid
of 0.25 degrees. XyGrib reads the two files that this program writes:

    data/ensemble/variability-era5.txt
    data/ensemble/ground-era5.txt

It has to run only once, and not to build XyGrib. The data come from the public copy of ERA5
made for WeatherBench 2 (Google Cloud): no account is needed. It downloads about 25 GB, and
if it is stopped it goes on from the last year finished.

    pip install numpy numcodecs
    python3 tools/variability-era5.py [directory for the temporary files]
"""
import calendar
import concurrent.futures
import datetime
import json
import pathlib
import struct
import sys
import threading
import time
import urllib.request

import numcodecs
import numcodecs.blosc
import numpy as np

ERA5 = "https://storage.googleapis.com/weatherbench2/datasets/era5/"
FIELDS = ERA5 + "1959-2023_01_10-6h-360x181_equiangular_with_poles_conservative.zarr/"
GROUND = ERA5 + "1959-2022-6h-1440x721.zarr/"

FIRST_YEAR, LAST_YEAR = 1991, 2020
HOURS = (0, 12)
WEST, EAST, SOUTH, NORTH = -24, 63, 29, 71      # around the domain of ICON-EU
GRAVITY = 9.80665

# name in the file, variable, level, from the unit of ERA5 to that of XyGrib, unit
QUANTITIES = (
    ("pressure", "mean_sea_level_pressure", None, 0.01, "hPa"),
    ("temperature850", "temperature", 850, 1.0, "C"),
    ("geopotential500", "geopotential", 500, 0.1 / GRAVITY, "dam"),
)
CREDITS = """\
# Source: ERA5 (Hersbach et al. 2020), Copernicus Climate Change Service (C3S), through the
# public copy of WeatherBench 2. Contains modified Copernicus Climate Change Service
# information 1991-2020. Neither the European Commission nor ECMWF is responsible for any use
# that may be made of the Copernicus information or data it contains.
# Licence: https://apps.ecmwf.int/datasets/licences/copernicus/
# Made by tools/variability-era5.py
"""


def get(url, first=None, last=None):
    headers = {} if first is None else {"Range": f"bytes={first}-{last}"}
    for attempt in range(6):
        try:
            with urllib.request.urlopen(urllib.request.Request(url, headers=headers),
                                        timeout=60) as reply:
                return reply.read()
        except OSError as error:
            if attempt == 5 or getattr(error, "code", None) == 404:
                raise
            time.sleep(2 ** attempt)


class Array:
    """A variable of a Zarr store, version 2, compressed with Blosc."""

    def __init__(self, store, name):
        self.url = f"{store}{name}/"
        info = json.loads(get(self.url + ".zarray"))
        assert info["compressor"]["id"] == "blosc" and info["order"] == "C" and not info["filters"]
        self.shape, self.chunks = info["shape"], info["chunks"]
        self.dtype = np.dtype(info["dtype"])
        self.separator = info.get("dimension_separator", ".")

    def address(self, chunk):
        return self.url + self.separator.join(str(k) for k in chunk)

    def whole(self):
        """All of it, when it is a single chunk or has one dimension."""
        parts = [np.frombuffer(numcodecs.blosc.decompress(get(self.address((k,)))), self.dtype)
                 for k in range(-(-self.shape[0] // self.chunks[0]))] if len(self.shape) == 1 else \
                [np.frombuffer(numcodecs.blosc.decompress(get(self.address((0,) * len(self.shape)))),
                               self.dtype).reshape(self.chunks)]
        return np.concatenate(parts)[:self.shape[0]]

    def planes(self, chunk, places):
        """The horizontal fields at these places of a chunk. Only the compressed blocks where
        they are get downloaded: a chunk has all the levels."""
        address = self.address(chunk)
        size = self.chunks[-1] * self.chunks[-2]
        head = get(address, 0, 1023)
        raw, block, compressed = struct.unpack("<III", head[4:16])
        count = -(-raw // block)
        starts = struct.unpack(f"<{count}i", head[16:16 + 4*count])
        order = sorted(starts) + [compressed]
        ends = [order[order.index(start) + 1] for start in starts]
        length = size * self.dtype.itemsize
        wanted = sorted({k for place in places for k in range(place * length // block,
                                                ((place + 1) * length - 1) // block + 1)})
        decoded = {}
        while wanted:                       # those one after the other with a single request
            together = [wanted.pop(0)]
            while wanted and ends[together[-1]] == starts[wanted[0]]:
                together.append(wanted.pop(0))
            begin = starts[together[0]]
            part = get(address, begin, ends[together[-1]] - 1)
            for k in together:              # each block as if it was all the data
                body = part[starts[k] - begin:ends[k] - begin]
                contents = min(block, raw - k * block)
                # (the last one is shorter, and then it is never split by byte: flag 0x10)
                flags = head[2] | (0x10 if contents < block else 0)
                decoded[k] = numcodecs.blosc.decompress(
                    bytes((head[0], head[1], flags, head[3]))
                    + struct.pack("<IIIi", contents, contents, 20 + len(body), 20) + body)
        fields = []
        for place in places:
            first, last = place * length // block, ((place + 1) * length - 1) // block
            data = b"".join(decoded[k] for k in range(first, last + 1))
            begin = place * length - first * block
            fields.append(np.frombuffer(data[begin:begin + length], self.dtype)
                          .reshape(self.chunks[-2:]))
        return fields


class Sums:
    def __init__(self, shape):
        self.count = 0
        self.sum = np.zeros(shape)
        self.squares = np.zeros(shape)

    def add(self, values):                  # already without a constant
        self.count += 1
        self.sum += values
        self.squares += values * values

    def deviation(self):
        return np.sqrt((self.squares - self.sum**2 / self.count) / (self.count - 1))


def write(path, title, header, rows):
    with open(path, "w", encoding="ascii", newline="\n") as file:
        file.write(title + CREDITS + header)
        for line in rows:
            file.write(line + "\n")
    print(path, path.stat().st_size // 1024, "KB")


def variability(work, output):
    longitude = Array(FIELDS, "longitude").whole()
    latitude = Array(FIELDS, "latitude").whole()
    hours = Array(FIELDS, "time").whole()               # since 1959-01-01
    levels = list(Array(FIELDS, "level").whole())
    longitudes = np.arange(WEST, EAST + 1)
    latitudes = np.arange(SOUTH, NORTH + 1)
    columns = [int(np.flatnonzero(np.isclose(longitude, x % 360))[0]) for x in longitudes]
    rows = [int(np.flatnonzero(np.isclose(latitude, y))[0]) for y in latitudes]
    lines = []
    for name, variable, level, factor, unit in QUANTITIES:
        array = Array(FIELDS, variable)
        steps = array.chunks[0]
        constant = {"pressure": 101300.0, "temperature850": 273.15, "geopotential500": 55000.0}[name]
        months = [Sums((len(rows), len(columns))) for _ in range(12)]
        for year in range(FIRST_YEAR, LAST_YEAR + 1):
            saved = work / f"{name}-{year}.npz"
            if not saved.exists():
                started = time.time()
                parts = [Sums((len(rows), len(columns))) for _ in range(12)]
                locks = [threading.Lock() for _ in range(12)]

                def day(date):
                    first = (date - datetime.date(1959, 1, 1)).days * 24
                    index = int(np.searchsorted(hours, first))
                    places, chunks = [], set()
                    for hour in HOURS:
                        k = index + hour // 6
                        assert hours[k] == first + hour
                        chunks.add(k // steps)
                        places.append(k % steps if level is None
                                      else (k % steps) * array.chunks[1] + levels.index(level))
                    assert len(chunks) == 1
                    chunk = (chunks.pop(),) + (0,) * (len(array.shape) - 1)
                    for field in array.planes(chunk, places):
                        assert np.isfinite(field).all()
                        values = field[np.ix_(columns, rows)].T.astype(float) - constant
                        with locks[date.month - 1]:
                            parts[date.month - 1].add(values)

                days = [datetime.date(year, 1, 1) + datetime.timedelta(k)
                        for k in range(366 if calendar.isleap(year) else 365)]
                with concurrent.futures.ThreadPoolExecutor(32) as threads:
                    list(threads.map(day, days))
                np.savez(work / "part.npz", count=[p.count for p in parts],
                         sum=[p.sum for p in parts], squares=[p.squares for p in parts])
                (work / "part.npz").rename(saved)
                print(name, year, f"{time.time() - started:.0f} s", flush=True)
            part = np.load(saved)
            for month in range(12):
                months[month].count += int(part["count"][month])
                months[month].sum += part["sum"][month]
                months[month].squares += part["squares"][month]
        for month, sums in enumerate(months, 1):
            expected = sum(calendar.monthrange(y, month)[1]
                           for y in range(FIRST_YEAR, LAST_YEAR + 1)) * len(HOURS)
            assert sums.count == expected
            lines.append(f"{name} {unit} {month}")
            for row in sums.deviation() * factor:
                lines.append(" ".join(f"{value:.2f}" for value in row))
    write(output / "variability-era5.txt",
          f"# Standard deviation of each month, {FIRST_YEAR}-{LAST_YEAR}, 00 and 12 UTC together.\n"
          "# After the grid (west south step columns rows), for each quantity and month a line\n"
          "# with its name, unit and month, and the rows from south to north.\n",
          f"{WEST} {SOUTH} 1 {len(columns)} {len(rows)}\n", lines)


def ground(output):
    longitude = Array(GROUND, "longitude").whole()
    latitude = Array(GROUND, "latitude").whole()
    array = Array(GROUND, "geopotential_at_surface")
    field = array.whole() / GRAVITY
    is_north_south_first = array.shape[0] == len(latitude)
    longitudes = np.arange(WEST, EAST + 0.01, 0.25)
    latitudes = np.arange(SOUTH, NORTH + 0.01, 0.25)
    columns = [int(np.flatnonzero(np.isclose(longitude, x % 360))[0]) for x in longitudes]
    rows = [int(np.flatnonzero(np.isclose(latitude, y))[0]) for y in latitudes]
    heights = field[np.ix_(rows, columns)] if is_north_south_first else field[np.ix_(columns, rows)].T
    write(output / "ground-era5.txt",
          "# Height of the ground, metres.\n"
          "# After the grid (west south step columns rows), the rows from south to north.\n",
          f"{WEST} {SOUTH} 0.25 {len(columns)} {len(rows)}\n",
          (" ".join(str(int(round(max(0, value)))) for value in row) for row in heights))


if __name__ == "__main__":
    work = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "variability-era5-temporary")
    work.mkdir(parents=True, exist_ok=True)
    output = pathlib.Path(__file__).resolve().parent.parent / "data" / "ensemble"
    output.mkdir(parents=True, exist_ok=True)
    ground(output)
    variability(work, output)
