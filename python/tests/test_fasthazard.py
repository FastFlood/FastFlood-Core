"""Tests of the Python package fasthazard: run with python python/tests/test_fasthazard.py (or pytest).

Uses the example data of the repository (data/examples/data) when it is there, otherwise maps made here. Nothing is
downloaded (the data sources need a connection and a key: set FH_TEST_ONLINE=1 to try them).
"""

import os
import sys
import tempfile

import numpy as np

import fasthazard as fh

HERE = os.path.dirname(os.path.abspath(__file__))
EXAMPLES = os.path.join(HERE, "..", "..", "data", "examples", "data")


def _dem():
    p = os.path.join(EXAMPLES, "valley_dem.tif")
    if os.path.isfile(p):
        return fh.read(p)
    y, x = np.mgrid[0:200, 0:300]
    z = 50 + 0.1 * x + 20 * np.exp(-((x - 150) ** 2 + (y - 100) ** 2) / 2000.0)
    return fh.from_numpy(z, (10.0, 0.0, 690000.0, 0.0, -10.0, 5700000.0), "EPSG:32631")


def test_numpy_round_trip():
    a = np.arange(12, dtype="float32").reshape(3, 4)
    a[1, 2] = np.nan
    m = fh.from_numpy(a, (2.0, 0.0, 100.0, 0.0, -2.0, 50.0), 4326)
    assert m.shape == (3, 4)
    assert m.transform == (2.0, 0.0, 100.0, 0.0, -2.0, 50.0)
    assert m.bounds == (100.0, 44.0, 108.0, 50.0)
    assert m.epsg == 4326
    v = m.values
    assert np.isnan(v[1, 2]) and v[2, 3] == 11.0
    # (the array is shared with the map)
    m.array[0, 0] = 42.0
    assert m.values[0, 0] == 42.0
    assert np.asarray(m).shape == (3, 4)
    s = (m + 1) * 2
    assert s.values[2, 3] == 24.0 and np.isnan(s.values[1, 2])


def test_save_and_read():
    m = _dem()
    with tempfile.TemporaryDirectory() as d:
        p = os.path.join(d, "dem.tif")
        m.save(p)
        r = fh.read(p)
        assert r.shape == m.shape
        assert np.allclose(np.nan_to_num(r.values), np.nan_to_num(m.values))
        assert r.crs


def test_tools():
    ids = fh.tools.list()
    assert len(ids) > 100, len(ids)
    assert "Slope" in ids or "SlopeMap" in ids or fh.tools.list("slope")
    dem = _dem()
    name = "Slope" if "Slope" in ids else fh.tools.list("slope")[0]
    slope = getattr(fh.tools, name)(dem=dem) if "dem" in [p["name"] for p in fh.tools.info(name)["params"]] else None
    if slope is not None:
        out = slope if isinstance(slope, fh.Map) else next(iter(slope.values()))
        assert out.shape == dem.shape
        st = out.stats()
        assert st["count"] > 0 and st["max"] >= st["min"]
    assert "Parameters:" in fh.tools.help(name)


def test_shapes_and_sampling():
    p = os.path.join(EXAMPLES, "buildings.geojson")
    if not os.path.isfile(p):
        return
    b = fh.read(p)
    assert len(b) > 0
    gi = b.__geo_interface__
    assert gi["type"] == "FeatureCollection" and len(gi["features"]) == len(b)
    b2 = fh.from_features(gi, crs=b.crs)
    assert len(b2) == len(b)
    dem = _dem()
    s = fh.tools.RasterValuesToShapes(shapes=b, map=dem, where="middle", attribute="ground")
    vals = [f["properties"]["ground"] for f in s.features]
    assert all(v is None or 40 < v < 200 for v in vals)


def test_plot():
    dem = _dem()
    pic = fh.plot(dem, cmap="Elevation", hillshade=True, title="Elevation", label="m", width=400)
    assert pic.array.ndim == 3 and pic.array.shape[2] == 4 and pic.array.shape[1] > 400
    png = pic.png()
    assert png[:8] == b"\x89PNG\r\n\x1a\n"
    with tempfile.TemporaryDirectory() as d:
        pic.save(os.path.join(d, "dem.png"))
        assert os.path.getsize(os.path.join(d, "dem.png")) > 1000
    assert dem._repr_png_()[:4] == b"\x89PNG"
    assert "Elevation" in fh.colormaps()


def test_online():
    if not os.environ.get("FH_TEST_ONLINE"):
        return
    m = fh.read_cog("https://cogtif.fastflood.org/worldpop_2025_100m.tif", (5.9, 50.8, 6.0, 50.9))
    assert m.shape[0] > 0


if __name__ == "__main__":
    failed = 0
    for name, f in sorted(globals().items()):
        if name.startswith("test_") and callable(f):
            try:
                f()
                print("ok  ", name)
            except Exception as e:  # noqa: BLE001
                failed += 1
                print("FAIL", name, repr(e))
    sys.exit(1 if failed else 0)
