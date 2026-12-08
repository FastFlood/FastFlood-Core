#!/usr/bin/env python3
# Makes the synthetic example data of the example scripts (data/examples): a small catchment with a river, hills, a town,
# land use, buildings, roads, districts, rain gauges, a rain event, annual maxima and a daily record of 30 years. Only numpy is needed (the GeoTIFFs are written by
# the small writer below). Run again to make the data again (the same data: the random numbers have a fixed seed).
#
#   python data/examples/make_example_data.py

import json
import math
import os
import struct

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "data")

# the grid: UTM zone 31 north (EPSG:32631), 10 m cells, 320 rows x 400 columns (3.2 x 4 km), in the south of the
# Netherlands (around 5.76 E, 51.40 N)
EPSG = 32631
DX = 10.0
ROWS, COLS = 320, 400
X0, Y0 = 690000.0, 5700000.0      # west and north edge
NODATA = -9999.0


def write_geotiff(path, data, nodata=NODATA):
    """A float32 GeoTIFF (one strip, no compression) with the grid above."""
    data = np.asarray(data, dtype="<f4")
    rows, cols = data.shape
    pixels = data.tobytes()
    entries = []

    def tag(code, typ, count, value):
        entries.append((code, typ, count, value))

    extra = b""
    extra_off = {}
    # (data of tags that do not fit in 4 bytes goes after the IFD)
    scale = struct.pack("<3d", DX, DX, 0.0)
    tie = struct.pack("<6d", 0.0, 0.0, 0.0, X0, Y0, 0.0)
    keys = [1, 1, 0, 3, 1024, 0, 1, 1, 1025, 0, 1, 1, 3072, 0, 1, EPSG]
    geokeys = struct.pack("<%dH" % len(keys), *keys)
    nd = ("%g" % nodata).encode() + b"\0"
    n_tags = 15
    ifd_size = 2 + n_tags * 12 + 4
    header = 8
    pos = header + ifd_size
    for name, blob in (("scale", scale), ("tie", tie), ("keys", geokeys), ("nodata", nd)):
        extra_off[name] = pos + len(extra)
        extra += blob
        if len(extra) % 2:
            extra += b"\0"
    data_off = pos + len(extra)
    tag(256, 4, 1, cols)
    tag(257, 4, 1, rows)
    tag(258, 3, 1, 32)
    tag(259, 3, 1, 1)
    tag(262, 3, 1, 1)
    tag(273, 4, 1, data_off)
    tag(277, 3, 1, 1)
    tag(278, 4, 1, rows)
    tag(279, 4, 1, len(pixels))
    tag(284, 3, 1, 1)
    tag(339, 3, 1, 3)
    tag(33550, 12, 3, extra_off["scale"])
    tag(33922, 12, 6, extra_off["tie"])
    tag(34735, 3, len(keys), extra_off["keys"])
    tag(42113, 2, len(nd), extra_off["nodata"])
    assert len(entries) == n_tags
    out = bytearray(b"II*\0" + struct.pack("<I", header))
    out += struct.pack("<H", n_tags)
    for code, typ, count, value in sorted(entries):
        if typ == 3 and count == 1:
            out += struct.pack("<HHIHH", code, typ, count, value, 0)
        else:
            out += struct.pack("<HHII", code, typ, count, value)
    out += struct.pack("<I", 0)
    out += extra
    out += pixels
    with open(path, "wb") as f:
        f.write(out)


def write_geojson(path, features):
    fc = {"type": "FeatureCollection", "crs": {"type": "name", "properties": {"name": "urn:ogc:def:crs:EPSG::%d" % EPSG}},
          "features": features}
    with open(path, "w", newline="\n") as f:
        json.dump(fc, f, indent=1)


def xy(r, c):
    """Coordinates of the centre of a cell."""
    return X0 + (c + 0.5) * DX, Y0 - (r + 0.5) * DX


def main():
    os.makedirs(OUT, exist_ok=True)
    rng = np.random.default_rng(42)
    r, c = np.mgrid[0:ROWS, 0:COLS].astype(float)

    # the river: from the north east to the south west, meandering
    t = c / COLS
    river_r = 0.25 * ROWS + 0.55 * ROWS * t + 18.0 * np.sin(c / 37.0)
    d = r - river_r                                              # cells from the river (north negative)

    # the terrain: a valley falling to the south west, hills on both sides, a terrace for the town, noise
    z = 60.0 - 0.025 * c * DX / 10.0 + 0.008 * r
    z += 0.06 * np.abs(d) ** 1.25
    z += 14.0 * np.exp(-(((r - 60) / 45.0) ** 2 + ((c - 300) / 55.0) ** 2))      # a hill in the north east
    z += 10.0 * np.exp(-(((r - 270) / 40.0) ** 2 + ((c - 90) / 60.0) ** 2))      # a hill in the south west
    town = np.exp(-(((r - 200) / 32.0) ** 2 + ((c - 250) / 45.0) ** 2))
    z = z * (1.0 - 0.6 * town) + (56.0 - 0.01 * c) * 0.6 * town                   # the town on a flattened terrace
    z -= 2.5 * np.exp(-(((r - 120) / 10.0) ** 2 + ((c - 120) / 14.0) ** 2))      # a pond (a closed depression)
    noise = rng.normal(0.0, 1.0, (ROWS // 8 + 2, COLS // 8 + 2))
    # (smooth noise: a cubic B-spline through points 8 cells apart, smooth up to the curvature; steps of a block of 8
    #  cells made terraces and blocky flow, a linear interpolation kinks in the slope)
    def bspline(t):
        return [(1 - t) ** 3 / 6.0, (3 * t ** 3 - 6 * t ** 2 + 4) / 6.0, (-3 * t ** 3 + 3 * t ** 2 + 3 * t + 1) / 6.0, t ** 3 / 6.0]
    fy, fx = r / 8.0, c / 8.0
    yi, xi = fy.astype(int), fx.astype(int)
    wy, wx = bspline(fy - yi), bspline(fx - xi)
    smooth = np.zeros(z.shape)
    for a in range(4):
        for b in range(4):
            smooth += wy[a] * wx[b] * noise[np.clip(yi + a - 1, 0, noise.shape[0] - 1), np.clip(xi + b - 1, 0, noise.shape[1] - 1)]
    z += 0.9 * smooth
    z[np.abs(d) <= 2.5] -= 1.8                                    # the river channel
    write_geotiff(os.path.join(OUT, "valley_dem.tif"), z)

    # land use: 1 forest, 2 grassland, 3 built-up, 4 water, 5 crops
    lu = np.full(z.shape, 5.0)
    lu[z > np.percentile(z, 80)] = 1.0
    lu[(np.abs(d) < 12) & (lu != 1)] = 2.0
    lu[town > 0.45] = 3.0
    lu[np.abs(d) <= 2.5] = 4.0
    lu[np.exp(-(((r - 120) / 10.0) ** 2 + ((c - 120) / 14.0) ** 2)) > 0.5] = 4.0
    write_geotiff(os.path.join(OUT, "landuse.tif"), lu)

    # roughness (Manning) and infiltration capacity (mm/h) from the land use
    manning = {1: 0.12, 2: 0.05, 3: 0.03, 4: 0.03, 5: 0.06}
    ksat = {1: 30.0, 2: 15.0, 3: 2.0, 4: 0.0, 5: 10.0}
    write_geotiff(os.path.join(OUT, "manning.tif"), np.vectorize(manning.get)(lu))
    write_geotiff(os.path.join(OUT, "ksat.tif"), np.vectorize(ksat.get)(lu))

    # the river centre line
    river = [list(xy(float(river_r[0, cc]), cc)) for cc in range(0, COLS, 4)]
    write_geojson(os.path.join(OUT, "river.geojson"), [
        {"type": "Feature", "properties": {"name": "Example river", "width": 8.0}, "geometry": {"type": "LineString", "coordinates": river}}])

    # outlets on the river: two gauging stations upstream and the outlet of the valley (for catchments and flow paths)
    write_geojson(os.path.join(OUT, "outlets.geojson"), [
        {"type": "Feature", "properties": {"id": k + 1, "name": nm}, "geometry": {"type": "Point", "coordinates": list(xy(float(river_r[0, cc]), cc))}}
        for k, (nm, cc) in enumerate([("Upper station", 150), ("Town station", 290), ("Outlet", COLS - 6)])])

    # buildings in the town: rectangles with a height and a use
    feats = []
    uses = ["house", "house", "house", "shop", "school", "office"]
    n = 0
    for bi in range(400):
        rr = 200 + rng.normal(0, 18)
        cc = 250 + rng.normal(0, 28)
        if math.hypot(rr - float(river_r[0, int(min(COLS - 1, max(0, cc)))]), 0) < 6:
            continue
        x, y = xy(rr, cc)
        w = rng.uniform(8, 18)
        h = rng.uniform(8, 14)
        use = uses[int(rng.integers(0, len(uses)))]
        height = {"house": 7.0, "shop": 5.0, "school": 9.0, "office": 14.0}[use] + rng.uniform(-1.5, 1.5)
        ring = [[x - w / 2, y - h / 2], [x + w / 2, y - h / 2], [x + w / 2, y + h / 2], [x - w / 2, y + h / 2], [x - w / 2, y - h / 2]]
        feats.append({"type": "Feature", "properties": {"id": n, "use": use, "height": round(height, 1), "floors": max(1, int(height // 3))},
                      "geometry": {"type": "Polygon", "coordinates": [ring]}})
        n += 1
        if n >= 180:
            break
    write_geojson(os.path.join(OUT, "buildings.geojson"), feats)

    # roads: one along the valley, one across the river through the town
    road1 = [list(xy(float(river_r[0, cc]) - 25, cc)) for cc in range(0, COLS, 10)]
    road2 = [list(xy(rr, 250 + 0.3 * (rr - 200))) for rr in range(60, 300, 10)]
    write_geojson(os.path.join(OUT, "roads.geojson"), [
        {"type": "Feature", "properties": {"name": "Valley road", "type": "primary", "traffic": 8000, "speed": 80}, "geometry": {"type": "LineString", "coordinates": road1}},
        {"type": "Feature", "properties": {"name": "Town street", "type": "residential", "traffic": 1500, "speed": 50}, "geometry": {"type": "LineString", "coordinates": road2}}])

    # districts: four parts of the area
    hx, hy = X0 + COLS * DX / 2, Y0 - ROWS * DX / 2
    xe, ys = X0 + COLS * DX, Y0 - ROWS * DX
    quads = [("North west", X0, hy, hx, Y0), ("North east", hx, hy, xe, Y0), ("South west", X0, ys, hx, hy), ("South east", hx, ys, xe, hy)]
    write_geojson(os.path.join(OUT, "districts.geojson"), [
        {"type": "Feature", "properties": {"name": nm, "population": int(rng.integers(500, 6000))},
         "geometry": {"type": "Polygon", "coordinates": [[[a, b], [cx, b], [cx, dd], [a, dd], [a, b]]]}} for nm, a, b, cx, dd in quads])

    # rain gauges: the total of an event (mm) rising with the elevation
    gauges = []
    for gi in range(14):
        rr, cc = rng.uniform(10, ROWS - 10), rng.uniform(10, COLS - 10)
        zz = float(z[int(rr), int(cc)])
        gauges.append({"type": "Feature", "properties": {"id": gi, "name": "Gauge %d" % (gi + 1), "rain_mm": round(35.0 + 0.4 * zz + rng.normal(0, 3), 1), "elevation": round(zz, 1)},
                       "geometry": {"type": "Point", "coordinates": list(xy(rr, cc))}})
    write_geojson(os.path.join(OUT, "rain_gauges.geojson"), gauges)

    # a rain event: intensity (mm/h) every 10 minutes for 3 hours (a peak after 1 hour)
    with open(os.path.join(OUT, "rain_event.csv"), "w", newline="\n") as f:
        f.write("time_h,intensity_mm_h\n")
        for k in range(19):
            th = k / 6.0
            f.write("%.3f,%.1f\n" % (th, 45.0 * math.exp(-((th - 1.0) / 0.45) ** 2) + 2.0))

    # a discharge record of the river at the outlet: daily maxima of 30 years (for return periods)
    with open(os.path.join(OUT, "annual_maxima.csv"), "w", newline="\n") as f:
        f.write("year,discharge_m3s\n")
        for y in range(1995, 2025):
            q = 40.0 + 12.0 * (-math.log(-math.log(rng.uniform(0.02, 0.98))))
            f.write("%d,%.1f\n" % (y, q))

    write_daily_series(os.path.join(OUT, "daily_series.csv"))
    print("example data in", OUT)


def write_daily_series(path):
    """A daily record of 30 years at the outlet of the valley (for the tools of time series: IDF curves, extremes,
    forecasts, quality checks, correlations): rain (a wet/dry Markov chain with gamma amounts, wetter in winter),
    the air temperature (a season and day-to-day weather), the discharge (the rain through a linear reservoir with a
    base flow) and the water level of a logger with the errors of a real record (error codes, spikes, a stuck sensor,
    a gap). A random generator of its own: the other example data stay the same."""
    import datetime
    rng = np.random.default_rng(7)
    start = datetime.date(1991, 1, 1)
    days = (datetime.date(2021, 1, 1) - start).days
    wet = False
    store = 40.0
    t_anom = 0.0
    rows = []
    for d in range(days):
        day = start + datetime.timedelta(days=d)
        season = math.cos(2.0 * math.pi * (day.timetuple().tm_yday - 15) / 365.25)    # 1 in winter, -1 in summer
        p_wet = (0.55 if wet else 0.30) + 0.08 * season
        wet = rng.uniform() < p_wet
        rain = float(rng.gamma(0.75, 6.5 + 1.5 * season)) if wet else 0.0
        if wet and rng.uniform() < 0.004:
            rain += float(rng.gamma(2.0, 22.0))                                       # a few cloudbursts
        t_anom = 0.75 * t_anom + rng.normal(0.0, 1.6)
        temp = 10.5 - 7.5 * season + t_anom
        store += rain * (0.45 if temp > 0 else 0.25)
        q = 0.9 + 0.11 * store
        store -= 0.11 * store
        level = 0.35 * q ** 0.45
        rows.append([day.isoformat(), rain, temp, q, level])
    # the errors of the logger of the water level
    n = len(rows)
    for i in rng.choice(n, 6, replace=False):
        rows[i][4] = -9999.0                                                          # error codes
    for i in rng.choice(n, 4, replace=False):
        rows[i][4] += 4.0                                                             # spikes
    k = int(n * 0.62)
    for i in range(k, k + 12):
        rows[i][4] = rows[k][4]                                                       # a stuck sensor
    for i in range(int(n * 0.81), int(n * 0.81) + 9):
        rows[i][4] = None                                                             # a gap
    with open(path, "w", newline="\n") as f:
        f.write("date,rain_mm,temperature_c,discharge_m3s,level_raw_m\n")
        for r in rows:
            lv = "" if r[4] is None else ("%.0f" % r[4] if r[4] == -9999.0 else "%.3f" % r[4])
            f.write("%s,%.1f,%.1f,%.2f,%s\n" % (r[0], r[1], r[2], r[3], lv))


if __name__ == "__main__":
    main()
