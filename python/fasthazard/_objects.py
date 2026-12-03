"""The Python side of Map, Shapes and Data: numpy, rasterio, xarray, geopandas and matplotlib.

Maps share their values with numpy (Map.array, no copy) or give a copy (Map.values); missing values are NaN. The
transform is that of rasterio and affine: (cell width, 0, west, 0, -cell height, north). Shapes give the
__geo_interface__ (GeoJSON), so shapely, geopandas and folium take them directly.
"""

import io
import json
import os
import tempfile

import numpy as np

from . import _core
from ._core import Map, Shapes, Data


# --- maps ------------------------------------------------------------------------------------------------------------

def _transform_tuple(transform):
    """A transform as 6 numbers (rasterio, affine): also an affine.Affine or a GDAL geotransform in a dict."""
    if transform is None:
        return (1.0, 0.0, 0.0, 0.0, -1.0, 0.0)
    if hasattr(transform, "a") and hasattr(transform, "e"):
        return (transform.a, transform.b, transform.c, transform.d, transform.e, transform.f)
    t = tuple(float(x) for x in transform)
    if len(t) == 9:
        t = t[:6]
    if len(t) != 6:
        raise ValueError("a transform has 6 numbers (cell width, 0, west, 0, -cell height, north)")
    return t


def _crs_text(crs):
    """A coordinate system as text: EPSG codes, WKT, PROJ, a rasterio or pyproj CRS."""
    if crs is None:
        return ""
    if isinstance(crs, int):
        return "EPSG:%d" % crs
    if hasattr(crs, "to_wkt"):
        return crs.to_wkt()
    return str(crs)


def from_numpy(array, transform=None, crs=None, nodata=None):
    """A Map from a 2D array with a transform as rasterio (cell width, 0, west, 0, -cell height, north) and a
    coordinate system (EPSG code, 'EPSG:32631', WKT, a rasterio or pyproj CRS). NaN and nodata are missing values."""
    return Map(np.asarray(array), _transform_tuple(transform), _crs_text(crs), nodata)


def from_rasterio(source, band=1):
    """A Map from a rasterio dataset or a file read with rasterio."""
    import rasterio
    own = isinstance(source, (str, os.PathLike))
    ds = rasterio.open(source) if own else source
    try:
        a = ds.read(band, masked=True).astype("float32").filled(np.nan)
        return from_numpy(a, ds.transform, ds.crs.to_wkt() if ds.crs else None)
    finally:
        if own:
            ds.close()


def _map_values(self):
    """The values as a new numpy array (float32, missing values NaN)."""
    return np.array(self.array, copy=True)


def _map_array_protocol(self, dtype=None, copy=None):
    a = np.array(self.array, copy=True)
    return a if dtype is None else a.astype(dtype)


def _map_like(self, array, nodata=None):
    """A new Map with the place and coordinate system of this one and other values (an array of the same shape)."""
    a = np.asarray(array)
    if a.shape != tuple(self.shape):
        raise ValueError("the array is %s, the map %s" % (a.shape, tuple(self.shape)))
    return Map(a, self.transform, self.crs, nodata)


def _map_affine(self):
    """The transform as an affine.Affine (rasterio)."""
    from affine import Affine
    return Affine(*self.transform)


def _map_extent(self):
    """(west, east, south, north): the extent for matplotlib imshow."""
    w, s, e, n = self.bounds
    return (w, e, s, n)


def _map_profile(self):
    """A rasterio profile to write the map with rasterio: rasterio.open(path, 'w', **m.profile).write(m.values, 1)."""
    from affine import Affine
    return {"driver": "GTiff", "dtype": "float32", "width": self.cols, "height": self.rows, "count": 1,
            "crs": self.crs or None, "transform": Affine(*self.transform), "nodata": float("nan")}


def _map_to_xarray(self, name="value"):
    """The map as an xarray DataArray with x and y coordinates of the cell centres (and the CRS as an attribute)."""
    import xarray as xr
    a, _, c, _, e, f = self.transform
    x = c + a * (np.arange(self.cols) + 0.5)
    y = f + e * (np.arange(self.rows) + 0.5)
    return xr.DataArray(self.values, coords={"y": y, "x": x}, dims=("y", "x"), name=name, attrs={"crs": self.crs})


def _map_stats(self):
    """Count, minimum, maximum, mean and standard deviation of the values (without the missing ones)."""
    v = self.array
    ok = np.isfinite(v)
    n = int(ok.sum())
    if n == 0:
        return {"count": 0}
    w = v[ok]
    return {"count": n, "min": float(w.min()), "max": float(w.max()), "mean": float(w.mean()), "std": float(w.std())}


def _binary(op):
    def f(self, other):
        o = other.array if isinstance(other, Map) else other
        return self.like(op(self.array, o))
    return f


def _rbinary(op):
    def f(self, other):
        return self.like(op(other, self.array))
    return f


Map.values = property(_map_values)
Map.__array__ = _map_array_protocol
Map.like = _map_like
Map.affine = property(_map_affine)
Map.extent = property(_map_extent)
Map.profile = property(_map_profile)
Map.to_xarray = _map_to_xarray
Map.stats = _map_stats
Map.from_numpy = staticmethod(from_numpy)
Map.from_rasterio = staticmethod(from_rasterio)
for _name, _op in (("add", np.add), ("sub", np.subtract), ("mul", np.multiply), ("truediv", np.divide),
                   ("pow", np.power), ("lt", np.less), ("le", np.less_equal), ("gt", np.greater),
                   ("ge", np.greater_equal)):
    setattr(Map, "__%s__" % _name, _binary(lambda a, b, _o=_op: _o(a, b).astype("float32")))
for _name, _op in (("radd", np.add), ("rsub", np.subtract), ("rmul", np.multiply), ("rtruediv", np.divide)):
    setattr(Map, "__%s__" % _name, _rbinary(lambda a, b, _o=_op: _o(a, b).astype("float32")))
Map.__neg__ = lambda self: self.like(-self.array)
Map.__abs__ = lambda self: self.like(np.abs(self.array))


# --- shapes ----------------------------------------------------------------------------------------------------------

def _shapes_geo_interface(self):
    return json.loads(self.to_geojson())


def from_features(features, crs="EPSG:4326"):
    """Shapes from GeoJSON: a FeatureCollection (dict or text), a list of features, or anything with a
    __geo_interface__ (shapely geometries, geopandas). GeoJSON is in longitude and latitude unless crs says otherwise."""
    if hasattr(features, "__geo_interface__"):
        features = features.__geo_interface__
    if isinstance(features, str):
        text = features
    else:
        if isinstance(features, (list, tuple)):
            features = {"type": "FeatureCollection", "features": list(features)}
        elif features.get("type") not in ("FeatureCollection", "Feature"):
            features = {"type": "FeatureCollection", "features": [{"type": "Feature", "geometry": features, "properties": {}}]}
        elif features.get("type") == "Feature":
            features = {"type": "FeatureCollection", "features": [features]}
        if crs and str(crs).upper() not in ("EPSG:4326", "4326", "OGC:CRS84"):
            c = _crs_text(crs)
            features = dict(features)
            features["crs"] = {"type": "name", "properties": {"name": c if c.upper().startswith("EPSG:") else c}}
        text = json.dumps(features)
    return _core.shapes_from_geojson(text)


def from_geopandas(gdf):
    """Shapes from a geopandas GeoDataFrame (with its coordinate system)."""
    with tempfile.TemporaryDirectory() as d:
        p = os.path.join(d, "shapes.gpkg")
        gdf.to_file(p, driver="GPKG")
        return _core.read_shapes(p)


def _shapes_to_geopandas(self):
    """The shapes as a geopandas GeoDataFrame."""
    import geopandas as gpd
    with tempfile.TemporaryDirectory() as d:
        p = os.path.join(d, "shapes.gpkg")
        self.save(p)
        return gpd.read_file(p)


def _shapes_features(self):
    """The features as GeoJSON dicts."""
    return self.__geo_interface__.get("features", [])


Shapes.__geo_interface__ = property(_shapes_geo_interface)
Shapes.to_geopandas = _shapes_to_geopandas
Shapes.features = property(_shapes_features)
Shapes.from_features = staticmethod(from_features)
Shapes.from_geopandas = staticmethod(from_geopandas)


# --- tables and texts ------------------------------------------------------------------------------------------------

def _data_to_pandas(self):
    """A table as a pandas DataFrame."""
    import pandas as pd
    return pd.read_csv(io.StringIO(self.text()))


def _data_to_dict(self):
    """A table as {column: [values]} (numbers where they are numbers)."""
    import csv
    rows = list(csv.reader(io.StringIO(self.text())))
    if not rows:
        return {}
    out = {h: [] for h in rows[0]}
    for r in rows[1:]:
        for h, v in zip(rows[0], r):
            try:
                v = float(v)
            except ValueError:
                pass
            out[h].append(v)
    return out


Data.to_pandas = _data_to_pandas
Data.to_dict = _data_to_dict
Data.__str__ = lambda self: self.text()
Data.__repr__ = lambda self: "<fasthazard.Data %s %s>" % (self.kind, self.name)
