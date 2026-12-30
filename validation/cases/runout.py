"""Real landslides, one by one: how far they ran, and over which ground. The debris is let go where it broke loose, with the standard material."""

import numpy as np
from matplotlib.colors import LinearSegmentedColormap
from scipy import ndimage

from cases.landslide import D, W, flow
from ffval import Result, case, raster
from ffval.plot import (
    ALERT,
    HEAT,
    RELIEF,
    WATER,
    WIDTH,
    colorbar,
    image,
    overlap,
    plt,
)

KECK = ("Keck, J., Istanbulluoglu, E., Campforts, B., Tucker, G. & Horner-Devine, A. (2024). A landslide runout model for sediment transport, landscape evolution, "
        "and hazard assessment applications. Earth Surf. Dynam. 12, 1165-1191. doi:10.5194/esurf-12-1165-2024")
CHANGE = LinearSegmentedColormap.from_list("fh_change", [ALERT, "#FBE3CF", "#DDEBF6", "#24507E"])                # taken away, laid down
GRIDS = "Terrain before the slide, depth of the slide and measured change of the ground, 10 m: github.com/keckje/MassWastingRunout-training-materials, folder inputs."
MERGILI = ("Mergili, M., Fischer, J.-T., Krenn, J. & Pudasaini, S.P. (2017). r.avaflow v1, an advanced open-source computational framework for the propagation and interaction of two-phase mass flows. "
           "Geosci. Model Dev. 10, 553-569. doi:10.5194/gmd-10-553-2017")
SMITH = ("Smith, G.M., Davies, T.R., McSaveney, M.J. & Bell, D.H. (2006). The Acheron rock avalanche, Canterbury, New Zealand: morphology and dynamics. Landslides 3, 62-72. doi:10.1007/s10346-005-0012-1")
CELL, SEEN = 10, 0.1                                                                     # m; a flow deeper than this leaves a trace


def _maps(place, *names):
    return [raster.read(D / place / f"{name}.tif") for name in names]


def _run(name, bed, slide, seconds, times, material="debris flow", **more):
    """The debris flow model on the terrain without the slide; its maps, and the depth at the times (s)."""
    out = flow(name, bed, CELL, slide, seconds, frames=seconds // 10 + 1, material=material, **more)
    files = sorted((W / name / "frames").glob("depth_*.tif"))
    out["moments"] = [np.nan_to_num(raster.read(files[t // 10])) for t in times]
    out["deepest"], out["fastest"] = np.nan_to_num(out["max_depth"]), np.nan_to_num(out["max_velocity"])
    return out


def _distance(place, slide):
    """From the middle of the slide to the farthest cell of a place, m."""
    r, c = ndimage.center_of_mass(slide)
    rows, columns = np.where(place)
    return CELL * np.hypot(rows - r, columns - c).max()


def _window(place, edge=6):
    rows, columns = np.where(place)
    return slice(max(0, rows.min() - edge), rows.max() + edge + 1), slice(max(0, columns.min() - edge), columns.max() + edge + 1)


def _compare(r, run, mapped, slide, seen=SEEN):
    model = run["deepest"] > seen
    r.above("mapped ground that the model reaches", 100 * (model & mapped).sum() / mapped.sum(), 60, "%")
    r.above("overlap with the mapped ground (CSI)", (model & mapped).sum() / (model | mapped).sum(), 0.4)
    r.close("distance that the debris runs", _distance(model, slide), _distance(mapped, slide), rel=0.2, unit="m")
    r.info("highest speed", run["fastest"].max(), unit="m/s")
    return model


def _figure(terrain, run, times, mapped, model, seen=SEEN, deposit=None):
    """The debris at some moments, and below them where it was: the largest depth or the deposits, the highest speed and the mapped ground."""
    w = _window(mapped | model)
    gy, gx = np.gradient(terrain, CELL)
    relief = (gx - gy)[w]
    tall = np.ptp(np.where(mapped | model)[0]) / max(1, np.ptp(np.where(mapped | model)[1]))
    fig = plt.figure(figsize=(WIDTH, 2.2 + 3.1 * min(2.0, max(0.7, tall))))
    top, low = fig.subfigures(2, 1)
    deepest, fastest = np.ceil(np.percentile(run["deepest"][model], 98)), np.ceil(np.percentile(run["fastest"][model], 98))
    outline = {"colors": ALERT, "linewidths": 1.1}

    def scene(ax, title, values=None, highest=None, cmap=None):
        image(ax, relief, title, cmap=RELIEF, vmin=-1.2, vmax=1.6)
        m = None if values is None else ax.imshow(np.ma.masked_less(values[w], seen), cmap=cmap, vmin=0, vmax=highest, alpha=0.9)
        ax.contour(mapped[w], [0.5], **outline)
        return m

    axes = top.subplots(1, len(times))
    for ax, t, depth in zip(axes, times, run["moments"]):
        m = scene(ax, f"{t} s", depth, deepest, WATER)
    colorbar(m, axes, "depth (m)")
    maps = [("Largest depth", run["deepest"], deepest, WATER, "m")] if deposit is None else \
        [(title, a, np.ceil(np.percentile(deposit[deposit > seen], 98)), WATER, "m") for title, a in (("Deposit, mapped", deposit), ("Deposit, model", run["moments"][-1]))]
    axes = low.subplots(1, len(maps) + 2)
    for ax, (title, values, highest, colours, unit) in zip(axes, [*maps, ("Highest speed", run["fastest"] * model, fastest, HEAT, "m/s")]):
        colorbar(scene(ax, title, values, highest, colours), ax, unit)
    _both(axes[-1], relief, model[w], mapped[w])
    return fig


def _both(ax, relief, model, mapped):
    image(ax, relief, "Mapped and model", cmap=RELIEF, vmin=-1.2, vmax=1.6)
    overlap(ax, model, mapped)
    legend = ax.get_legend()
    legend.set_loc("upper center")
    legend.set_bbox_to_anchor((0.5, -0.01))


def _streams_figure(terrain, run, change, mapped, model):
    """For flows as narrow as one cell, drawn three cells wide: the measured change of the ground, the largest depth and both together."""
    w = slice(0, 178), slice(38, 178)
    gy, gx = np.gradient(terrain, CELL)
    relief = (gx - gy)[w]
    fig = plt.figure(figsize=(WIDTH, 5.4))
    axes = fig.subplots(1, 3)
    strongest = ndimage.generic_filter(np.nan_to_num(change), lambda a: a[np.abs(a).argmax()], 3)
    for ax, title, values, style, unit in ((axes[0], "Measured change of the ground", strongest, {"cmap": CHANGE, "vmin": -1.5, "vmax": 1.5}, "m"),
                                           (axes[1], "Largest depth in the model", ndimage.maximum_filter(run["deepest"], 3), {"cmap": WATER, "vmin": 0, "vmax": 4}, "m")):
        image(ax, relief, title, cmap=RELIEF, vmin=-1.2, vmax=1.6)
        m = ax.imshow(np.ma.array(values, mask=np.abs(values) < SEEN)[w], **style)
        colorbar(m, ax, unit, location="bottom")
    near = np.ones((3, 3))
    _both(axes[2], relief, ndimage.binary_dilation(model, near)[w], ndimage.binary_dilation(mapped, near)[w])
    colorbar(m, axes[2], "", location="bottom").ax.set_visible(False)                     # its place, so that the maps line up
    return fig


def _cascades(place):
    terrain, slide, change = _maps(place, "terrain", "slide", "change")
    slide, mapped, times = np.nan_to_num(slide), np.isfinite(change), (10, 20, 40, 300)
    run = _run(place, terrain - slide, slide, times[-1], times)
    r = Result()
    model = _compare(r, run, mapped, slide)
    r.info("volume of the slide", slide.sum() * CELL ** 2, unit="m³")
    r.figure = _figure(terrain, run, times, mapped, model)
    return r


@case("landslide", "08_cascades_2009", "Cascade Mountains, 2009", "field", "Does a debris avalanche of 90,000 m³ run down the slope and stop in the valley, as the real one did?", [KECK, GRIDS], minutes=0.2)
def cascades_2009():
    r = _cascades("cascades_2009")
    r.finding = ("A wet slope near Mount St. Helens gave way during rain on snow, and the debris stopped in the river valley below. The model does the same with the standard material: no number was fitted to this slide. "
                 "The model spreads somewhat wider than the mapped ground.")
    return r


@case("landslide", "09_cascades_2021", "Cascade Mountains, 2021", "field", "And a slide of a quarter of the size, from the same scar twelve years later?", [KECK, GRIDS], minutes=0.2)
def cascades_2021():
    r = _cascades("cascades_2021")
    r.finding = ("The debris runs down to the river, about 70 m further than mapped. On its way it covers three times too much ground. The real flow stayed in a small stream channel, about as wide as one cell of 10 m, and this terrain hardly shows that channel. "
                 "The model of Keck et al. was too wide here as well.")
    return r


@case("landslide", "10_olympic_mountains", "Olympic Mountains, 1980s", "calibrated", "Do small slides in a logged valley turn into debris flows that follow the streams?", [KECK, GRIDS], minutes=0.6)
def olympic_mountains():
    terrain, soil, slides, change = _maps("olympic_mountains", "terrain", "soil", "slides", "change")
    slide = np.where(np.isfinite(slides), soil, 0.0)
    mapped = np.isfinite(change)
    run = _run("olympic_mountains", terrain - slide, slide, 600, (600,), erosion=0.1, erodible_depth=1.2)                       # 0.1: a few cm/s, as in the flume of the USGS
    model = run["deepest"] > SEEN
    near = np.ones((3, 3))                                                               # the mapped flows are one cell wide
    r = Result()
    r.above("mapped ground that the model reaches, within a cell", 100 * (ndimage.binary_dilation(model, near) & mapped).sum() / mapped.sum(), 60, "%")
    r.above("model within a cell of the mapped ground", 100 * (ndimage.binary_dilation(mapped, near) & model).sum() / model.sum(), 60, "%")
    r.info("overlap with the mapped ground (CSI)", (model & mapped).sum() / (model | mapped).sum())
    r.info("volume of the slides", slide.sum() * CELL ** 2, unit="m³")
    r.info("debris from the bed", np.nan_to_num(run["eroded"]).sum() * CELL ** 2 if "eroded" in run else np.nan, -np.nansum(np.minimum(change, 0)) * CELL ** 2, "m³")
    r.finding = ("The small slides pick up the wet bed and follow the streams, nearly to where the real ones stopped. They take about half of the debris from the bed that was measured. "
                 "The share of the stress that erodes, 0.1, was chosen with this place in view. It gives a few centimetres per second, as in the flume of the USGS and at Illgraben.")
    r.figure = _streams_figure(terrain, run, change, mapped, model)
    return r


@case("landslide", "11_acheron", "Acheron rock avalanche, New Zealand", "calibrated", "Does a rock avalanche of 6 million m³ turn into the valley and run on for 3.5 km?",
      [SMITH, MERGILI, "Terrain, release, deposit and impact area, 10 m: M. Mergili & J. Krenn, r.avaflow, training data Acheron, avaflow.org."], minutes=3)
def acheron():
    part = np.s_[80:460, 20:380]
    terrain, slide, deposit, impact = (a[part] for a in _maps("acheron", "terrain", "slide", "deposit", "impact"))
    mapped, seen, times = impact > 0, 1.0, (20, 40, 80, 300)
    dry = np.nan_to_num(flow("acheron_dry", terrain, CELL, slide, times[-1], material="rock avalanche")["max_depth"]) > seen
    run = _run("acheron", terrain, slide, times[-1], times, material="landslide (saturated soil)")
    r = Result()
    model = _compare(r, run, mapped, slide, seen)
    last = run["moments"][-1]
    r.info("overlap of the deposits deeper than 1 m (CSI)", ((last > seen) & (deposit > seen)).sum() / ((last > seen) | (deposit > seen)).sum())
    r.info("overlap with a dry material, the standard rock avalanche (CSI)", (dry & mapped).sum() / (dry | mapped).sum())
    r.info("distance with the dry material", _distance(dry, slide), _distance(mapped, slide), "m")
    r.info("volume of the slide", slide.sum() * CELL ** 2, unit="m³")
    r.finding = ("The avalanche hits the other side of the valley, turns and follows the valley, as the real one did about 1100 years ago. This is the standard material of a wet landslide, with no number changed. "
                 "The standard dry rock avalanche stops after a quarter of the way. So the material was chosen on this event: ground full of water carried part of the weight.")
    r.figure = _figure(terrain, run, times, mapped, model, seen, deposit)
    return r
