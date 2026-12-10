"""FastHazard for Python.

Maps and shapes as Python objects that work with numpy, matplotlib, rasterio and geopandas; every tool of FastHazard
(terrain, hydrology, GIS, statistics, the hazard models, ...) by its name; the FastHazard data sources and catalogs of
satellite data to download data; and pictures of maps to save or to show in a notebook or an IDE.

    import fasthazard as fh
    dem = fh.read("dem.tif")                      # a Map
    slope = fh.tools.Slope(dem=dem)               # a tool by its name (fh.tools.list(), fh.tools.help("Slope"))
    slope.values                                  # a numpy array (missing values are NaN)
    fh.plot(slope, cmap="Spectral", relief=dem).save("slope.png")
    roads = fh.read("roads.gpkg")                 # Shapes; roads.to_geopandas(), roads.__geo_interface__
"""

import os
import sys

_here = os.path.dirname(os.path.abspath(__file__))
_data = os.path.join(_here, "data")

# the data of PROJ and GDAL that come with the package (unless the environment sets other ones)
if os.path.isfile(os.path.join(_data, "proj", "proj.db")):
    os.environ.setdefault("PROJ_DATA", os.path.join(_data, "proj"))
    os.environ.setdefault("PROJ_LIB", os.path.join(_data, "proj"))
if os.path.isdir(os.path.join(_data, "gdal")):
    os.environ.setdefault("GDAL_DATA", os.path.join(_data, "gdal"))
# (Windows: the libraries in bin, with the programs)
if sys.platform == "win32" and hasattr(os, "add_dll_directory"):
    for _d in (_here, os.path.join(_here, "bin")):
        if os.path.isdir(_d):
            os.add_dll_directory(_d)

from . import _core  # noqa: E402
from ._core import Map, Shapes, Data  # noqa: E402
from . import _objects  # noqa: E402,F401  (the Python methods of Map, Shapes and Data)
from ._objects import from_numpy, from_rasterio, from_geopandas, from_features  # noqa: E402
from .tools import tools, run  # noqa: E402
from .data import datasources, fetch, read_cog, download, stac  # noqa: E402
from . import credentials  # noqa: E402
from .credentials import login, logout  # noqa: E402
from .plot import plot, Picture, colormaps  # noqa: E402

__all__ = [
    "Map", "Shapes", "Data", "read", "read_map", "read_shapes", "from_numpy", "from_rasterio", "from_geopandas",
    "from_features", "tools", "run", "datasources", "fetch", "read_cog", "download", "login", "logout", "credentials", "stac", "plot",
    "Picture", "colormaps", "set_programs", "set_runs",
]

# the programs of the hazard models: in the package (bin), or where FH_PROGRAMS says
_bin = os.environ.get("FH_PROGRAMS") or os.path.join(_here, "bin")
if os.path.isdir(_bin):
    _core.set_programs(_bin)
# a key in the environment is used at once (no network); the rest only on fh.login() (credentials.py)
for _name in ("FH_KEY", "FASTHAZARD_KEY"):
    if os.environ.get(_name):
        login(ask=False)
        break


def read_map(path, band=1):
    """Reads a raster file (GeoTIFF, COG, ... anything GDAL can read) as a Map; band counts from 1."""
    return _core.read_map(os.fspath(path), band)


def read_shapes(path):
    """Reads a vector file (GeoPackage, GeoJSON, Shapefile, ...) as Shapes."""
    return _core.read_shapes(os.fspath(path))


_VECTOR = {".gpkg", ".geojson", ".json", ".shp", ".kml", ".gml", ".fgb", ".gdb", ".tab", ".mif", ".gpx", ".sqlite"}


def read(path, band=1):
    """Reads a file as a Map (rasters) or Shapes (vectors), by its extension; other files are tried as both."""
    p = os.fspath(path)
    ext = os.path.splitext(p)[1].lower()
    if ext in _VECTOR:
        return read_shapes(p)
    try:
        return read_map(p, band)
    except RuntimeError:
        return read_shapes(p)


def set_programs(folder):
    """The folder with the programs of the hazard models (fastflood, fastslide, ...): those of a FastHazard
    installation, when the package does not bring them."""
    _core.set_programs(os.fspath(folder))


def set_runs(folder):
    """The folder in which the hazard models make a folder for every run (default: FastHazard/runs in the home
    folder)."""
    _core.set_runs(os.fspath(folder))
