"""Small rasters for the runs."""

import numpy as np
import rasterio
from rasterio.features import rasterize
from rasterio.transform import from_origin
from rasterio.warp import Resampling, reproject

NODATA = -9999.0


def write(path, array, cell, x0=500000.0, y1=5500000.0, crs="EPSG:32631"):
    """A GeoTIFF: `array` from north to south, square cells of `cell` metres, the upper left corner at (x0, y1)."""
    a = np.asarray(array, dtype=np.float32)
    path.parent.mkdir(parents=True, exist_ok=True)
    with rasterio.open(path, "w", driver="GTiff", width=a.shape[1], height=a.shape[0], count=1, dtype="float32", nodata=NODATA,
                       crs=crs, transform=from_origin(x0, y1, cell, cell)) as f:
        f.write(np.where(np.isfinite(a), a, NODATA).astype("float32"), 1)
    return path


def read(path, band=1):
    """The values as float64, NaN where there are none."""
    with rasterio.open(path) as f:
        a = f.read(band).astype(float)
        nodata = f.nodata
    bad = np.abs(a) > 1e30
    return np.where(bad | (a == nodata) if nodata is not None else bad, np.nan, a)


def grid(path):
    """x of the columns and y of the rows at the cell centres."""
    with rasterio.open(path) as f:
        t, w, h = f.transform, f.width, f.height
    return t.c + t.a * (np.arange(w) + 0.5), t.f + t.e * (np.arange(h) + 0.5)


def like(source, target, method="nearest", band=1):
    """The values of the raster file `source` on the grid of the raster file `target`."""
    with rasterio.open(source) as s, rasterio.open(target) as t:
        out = np.full((t.height, t.width), np.nan)
        reproject(rasterio.band(s, band), out, dst_transform=t.transform, dst_crs=t.crs, dst_nodata=np.nan, resampling=Resampling[method])
    return out


def burn(shapes, target, all_touched=False):
    """True where one of the shapes (in the coordinates of the raster file `target`) covers the cell."""
    with rasterio.open(target) as t:
        shapes = [s for s in shapes if s is not None and not s.is_empty]
        return rasterize(shapes, (t.height, t.width), transform=t.transform, all_touched=all_touched, dtype="uint8").astype(bool) if shapes \
            else np.zeros((t.height, t.width), bool)


def window(source, path, box, cell):
    """A part of a raster (west, south, east, north) in cells of another size, smoothly between the values."""
    path.parent.mkdir(parents=True, exist_ok=True)
    west, south, east, north = box
    with rasterio.open(source) as f:
        out = np.zeros((round((north - south) / cell), round((east - west) / cell)), "float32")
        place = from_origin(west, north, cell, cell)
        reproject(rasterio.band(f, 1), out, dst_transform=place, dst_crs=f.crs, resampling=Resampling.cubic)
        with rasterio.open(path, "w", driver="GTiff", height=out.shape[0], width=out.shape[1], count=1, dtype="float32", crs=f.crs, transform=place) as g:
            g.write(out, 1)
    return path.resolve()
