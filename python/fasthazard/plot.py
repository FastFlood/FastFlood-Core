"""Pictures of maps and shapes: to save as a file, or to show in a notebook (Jupyter) or an IDE.

    pic = fh.plot(depth, cmap="Water", relief=dem, title="Flood depth", label="m")
    pic.save("depth.png")         # png directly; jpg, pdf, svg, ... with matplotlib
    pic                           # shown in a notebook
    pic.show()                    # a window of matplotlib (or the notebook)
    fh.plot(dem, roads, buildings, hillshade=True)
    fh.plot((depth, {"cmap": "viridis", "vmin": 0, "vmax": 2}), (roads, {"color": "black"}))

Colours: the gradients of FastHazard (fh.colormaps()), or any matplotlib colormap by name or object. The picture is
drawn by FastHazard itself, without a window or graphics card, so it works on servers too; for matplotlib figures
use the values and extent of a map: plt.imshow(m.values, extent=m.extent).
"""

import os

import numpy as np

from . import _core
from ._core import Map, Shapes

_FONT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "data", "fonts", "Inter-Regular.ttf")


def colormaps():
    """The colour gradients of FastHazard (matplotlib colormaps can be used too)."""
    return _core.colormaps()


class Picture:
    """A picture of maps and shapes: an RGBA array (rows, columns, 4)."""

    def __init__(self, array):
        self.array = np.asarray(array)

    @property
    def shape(self):
        return self.array.shape

    def png(self):
        """The picture as PNG bytes."""
        return _core.png(self.array)

    def _repr_png_(self):
        return self.png()

    def save(self, path):
        """Saves the picture: .png directly, other formats (jpg, pdf, svg, tif, ...) with matplotlib or Pillow."""
        p = os.fspath(path)
        if p.lower().endswith(".png"):
            with open(p, "wb") as f:
                f.write(self.png())
            return p
        try:
            from PIL import Image
            img = Image.fromarray(self.array)
            if p.lower().endswith((".jpg", ".jpeg")):
                img = img.convert("RGB")
            img.save(p)
            return p
        except ImportError:
            pass
        import matplotlib.pyplot as plt
        h, w = self.array.shape[:2]
        fig = plt.figure(figsize=(w / 100.0, h / 100.0), dpi=100)
        ax = fig.add_axes([0, 0, 1, 1])
        ax.imshow(self.array)
        ax.axis("off")
        fig.savefig(p, dpi=100)
        plt.close(fig)
        return p

    def show(self):
        """Shows the picture: in a notebook as an image, otherwise in a window of matplotlib."""
        try:
            from IPython import get_ipython
            from IPython.display import Image, display
            if get_ipython() is not None and "IPKernelApp" in get_ipython().config:
                display(Image(data=self.png()))
                return
        except ImportError:
            pass
        import matplotlib.pyplot as plt
        h, w = self.array.shape[:2]
        plt.figure(figsize=(w / 100.0, h / 100.0), dpi=100)
        plt.imshow(self.array)
        plt.axis("off")
        plt.show()

    def __repr__(self):
        return "<fasthazard.Picture %d x %d>" % (self.array.shape[1], self.array.shape[0])


def _rgb(color):
    if color is None:
        return None
    if isinstance(color, str):
        try:
            from matplotlib.colors import to_rgb
            return list(to_rgb(color))
        except ImportError:
            c = color.lstrip("#")
            return [int(c[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    c = [float(x) for x in color][:3]
    return [x / 255.0 for x in c] if max(c) > 1.0 else c


def _cmap(cmap):
    """(name of a FastHazard gradient, None) or (None, a table of 256 rgba colours) for a matplotlib colormap."""
    if cmap is None:
        return None, None
    if isinstance(cmap, str) and cmap.lower() in {c.lower() for c in _core.colormaps()}:
        return next(c for c in _core.colormaps() if c.lower() == cmap.lower()), None
    if isinstance(cmap, (list, tuple, np.ndarray)):
        lut = np.asarray(cmap, dtype=float)
        if lut.ndim == 2 and lut.shape[1] in (3, 4):
            if lut.max() > 1.0:
                lut = lut / 255.0
            if lut.shape[1] == 3:
                lut = np.hstack([lut, np.ones((lut.shape[0], 1))])
            return None, lut.tolist()
    import matplotlib
    cm = matplotlib.colormaps[cmap] if isinstance(cmap, str) else cmap
    return None, [list(cm(i / 255.0)) for i in range(256)]


def plot(*layers, cmap=None, vmin=None, vmax=None, width=800, height=None, title=None, label=None, colorbar=True,
         bounds=None, crs=None, relief=None, hillshade=False, color=None, attribute=None, opacity=1.0):
    """A picture of maps and shapes (the first lowest), returned as a Picture (save, show, array).

    layers: Maps and Shapes, or (layer, {options}) with the options of that layer (cmap, vmin, vmax, opacity, shade for
    maps; color, attribute for shapes). The keyword options are those of the layers without their own.
    cmap: a gradient of FastHazard (fh.colormaps()) or a matplotlib colormap; vmin, vmax: its range (default 2 to 98 %).
    relief: an elevation Map that shades the picture; hillshade=True: the first map shades itself.
    bounds: (west, south, east, north) in the coordinates of the picture (crs, default those of the first layer).
    label: the unit at the colour bar.
    """
    items = []
    first_map = None
    for layer in layers:
        opts = {}
        if isinstance(layer, tuple) and len(layer) == 2 and isinstance(layer[1], dict):
            layer, opts = layer
        if isinstance(layer, Map):
            name, lut = _cmap(opts.get("cmap", cmap))
            items.append({"data": layer, "cmap": name, "lut": lut, "vmin": opts.get("vmin", vmin),
                          "vmax": opts.get("vmax", vmax), "opacity": float(opts.get("opacity", opacity)),
                          "shade": bool(opts.get("shade", True))})
            if first_map is None:
                first_map = layer
        elif isinstance(layer, Shapes):
            items.append({"data": layer, "color": _rgb(opts.get("color", color)),
                          "attribute": opts.get("attribute", attribute)})
        else:
            raise TypeError("a layer is a fasthazard Map or Shapes, not %s" % type(layer).__name__)
    if relief is None and hillshade and first_map is not None:
        relief = first_map
    options = {"width": int(width), "height": int(height) if height else None, "title": title, "label": label,
               "colorbar": bool(colorbar), "bounds": list(bounds) if bounds is not None else None,
               "crs": (crs if isinstance(crs, str) else ("EPSG:%d" % crs if isinstance(crs, int) else (crs.to_wkt() if crs is not None else None))),
               "relief": relief, "font": _FONT if os.path.isfile(_FONT) else None}
    return Picture(_core.render(items, options))


def _quicklook(self):
    return plot(self, width=480, hillshade=False).png()


Map.plot = lambda self, *more, **kw: plot(self, *more, **kw)
Shapes.plot = lambda self, *more, **kw: plot(self, *more, **kw)
Map._repr_png_ = _quicklook
Shapes._repr_png_ = _quicklook
