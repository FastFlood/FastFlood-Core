"""Data to download: the data sources of FastHazard, cloud optimized GeoTIFFs, and catalogs of satellite data (STAC).

    fh.login("my-key")                                       # the FastHazard data and models (or FH_KEY)
    fh.datasources()                                         # elevation, land use, soils, climate, ...
    dem = fh.fetch("elevation", (5.9, 50.8, 6.1, 50.95))     # an area as (west, south, east, north), lon/lat
    items = fh.stac.search("earth-search", ["sentinel-2-l2a"], area, "2025-06-01/2025-07-01", max_cloud=20)
    red = fh.stac.load(items[0]["key"], "red", area)
"""

import os

from . import _core


def login(key):
    """Uses a FastHazard key for the data sources and the hazard models (also from the environment: FH_KEY)."""
    return _core.login(key)


def datasources():
    """The data sources of FastHazard as dicts (id, title, category, unit, description, bands)."""
    return _core.datasources()


def _one(maps):
    return maps[0] if len(maps) == 1 else maps


def fetch(source, bounds, pixels=1024):
    """A map of a data source (its id: fasthazard.datasources()) for an area (west, south, east, north in longitude and
    latitude), about pixels cells wide. Several bands: a list of maps."""
    return _one(_core.fetch(source, list(bounds), int(pixels)))


def read_cog(url, bounds, resolution=0.0, max_cells=4096):
    """The part of a cloud optimized GeoTIFF (an url) for an area (west, south, east, north in longitude and latitude),
    with a cell size in the units of the file (0: that of the file, at most max_cells on the longest side). Several
    bands: a list of maps."""
    return _one(_core.read_cog(url, list(bounds), float(resolution), int(max_cells)))


def download(url, folder=""):
    """Downloads a file into a folder (empty: the cache of FastHazard), returns its path."""
    return _core.download(url, os.fspath(folder))


class _Stac:
    """Catalogs of satellite data (STAC): Planetary Computer, Earth Search, Copernicus Data Space, USGS Landsat."""

    def catalogs(self):
        """(id, title, note) of the catalogs."""
        return _core.stac_catalogs()

    def collections(self, catalog):
        """(id, title) of the collections of a catalog."""
        return _core.stac_collections(catalog)

    def search(self, catalog, collections, bounds, datetime="", max_cloud=-1, limit=50):
        """Items for an area (west, south, east, north; lon/lat) and dates ('2025-06-01/2025-07-01'), as dicts with a key
        (for load), the date, cloud cover, bounds and assets."""
        if isinstance(collections, str):
            collections = [collections]
        return _core.stac_search(catalog, list(collections), list(bounds), datetime, float(max_cloud), int(limit))

    def load(self, key, asset, bounds, resolution=0.0, max_cells=4096):
        """An asset of an item (a cloud optimized GeoTIFF) for an area (lon/lat) as a map (a list for several bands)."""
        return _one(_core.stac_load(key, asset, list(bounds), float(resolution), int(max_cells)))


stac = _Stac()
