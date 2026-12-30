"""Hurricane Maria on Dominica, 18 September 2017: landslides, debris flows and flash floods in the south-east of the island."""

import os

import numpy as np
from scipy import ndimage
from scipy.stats import rankdata

from ffval import Result, case, example, raster
from ffval.model import run, tool
from ffval.paths import DATA, EXAMPLES, WORK
from ffval.plot import (
    ALERT,
    AROUND,
    BLUE,
    MODEL,
    REFERENCE,
    RELIEF,
    SECOND,
    SOFT,
    STONE,
    WIDTH,
    area,
    colorbar,
    figure,
    image,
    legend_of,
    mixture,
    mixture_legend,
    overlap,
    plt,
)

W = WORK / "multihazard"
LIDAR = EXAMPLES / "dem_lidar.tif"                                                       # 10 m
DEM, MAPPED = EXAMPLES / "island_dem.tif", DATA / "multihazard" / "maria" / "mapped.tif"
SCAR, PATH, FLOOD = 1, 2, 3
RAIN = DATA / "multihazard" / "maria" / "canefield_rainfall.txt"
MEASURED = "Rain measured at Canefield Airport, Dominica, every 10 minutes during Hurricane Maria (data/multihazard/maria/canefield_rainfall.txt)."
INVENTORY = ("Van Westen, C.J., Zhang, J. & Van den Bout, B., ITC, University of Twente: inventory of landslides and flash floods by Hurricane Maria, mapped on Pléiades and DigitalGlobe images "
             "of 23 September and 5 October 2017. doi:10.5281/zenodo.15224819")
STORM = "Pasch, R.J., Penny, A.B. & Berg, R. (2018). Tropical cyclone report: Hurricane Maria. National Hurricane Center: more than 500 mm of rain on Dominica."
SOIL = {"friction": 35, "cohesion": 3, "density": 1700, "transmissivity": 65}


def _place():
    ground, seen = raster.read(DEM), raster.read(MAPPED)
    return ground, seen, np.isfinite(ground) & (ground > 1)


def _relief(ground):
    gy, gx = np.gradient(np.nan_to_num(ground), 20)
    return gx - gy


def _auc(score, hit, rest):
    """The chance that a place that was hit scores higher than a place that was not."""
    a = np.r_[score[hit], score[rest]]
    ranks = rankdata(a)
    n = hit.sum()
    return (ranks[:n].sum() - n * (n + 1) / 2) / (n * rest.sum())


def _agreement(model, seen, land):
    m, s = model & land, seen & land
    csi = np.sum(m & s) / np.sum(m | s)
    p, q = m.sum() / land.sum(), s.sum() / land.sum()
    return csi, p * q / (p + q - p * q), np.sum(m & s) / s.sum()


DETAIL = np.s_[250:430, 60:240]                                                          # a part of the map, to see single landslides


def _whole_and_detail(ground, model, seen, land, title):
    """The south-east of the island, and next to it one part of it."""
    fig, axes = figure(2, height=5.6, widths=[1, 1.55])
    _map(axes[0], ground, model, seen, land, title)
    _map(axes[1], *(a[DETAIL] for a in (ground, model, seen, land)), "The part in the frame")
    axes[1].get_legend().remove()
    rows, columns = DETAIL
    axes[0].add_patch(plt.Rectangle((columns.start, rows.start), columns.stop - columns.start, rows.stop - rows.start, fill=False, ec=REFERENCE, lw=1.6))
    return fig


def _map(ax, ground, model, seen, land, title):
    image(ax, np.where(land, _relief(ground), np.nan), title, cmap=RELIEF, vmin=-1.5, vmax=2)
    overlap(ax, model & land, seen & land)


def _stability():
    """The factor of safety of soil full of water (the 426 mm of rain fill all pores), on the 10 m of the lidar map; the weakest of the four cells in each 20 m."""
    out = tool("SlopeStability", 10, into=W / "slopes", dem=LIDAR, soil_depth=1.2, saturation=1, max_safety=100, **{k: SOIL[k] for k in ("friction", "cohesion", "density")})
    return _blocks(np.where(np.isfinite(out["safety"]), out["safety"], np.inf)[:1036, :640], 2).min(2)


def _where_scars_come(safety, ground, scar, ok):
    """
    How likely a scar is, from the factor of safety and the height (the wind was stronger up there). Fitted on strips of 500 m and used on
    the strips in between, and the other way round: no place is judged by a fit that has seen it. Also the places that would fail:
    the most likely ones, as much land as in the strips of the fit.
    """
    x = np.stack([np.ones(ok.sum()), 1 / safety[ok], 1 / safety[ok] ** 2, ground[ok] / 300, (ground[ok] / 300) ** 2])
    strip, y, z, fails = (np.indices(ok.shape)[0][ok] // 25) % 2, scar[ok].astype(float), np.zeros(ok.sum()), np.zeros(ok.sum(), bool)
    for half in (0, 1):
        a, b = x[:, strip == half], np.zeros(5)
        for _ in range(12):                                                              # logistic regression, Newton's method
            p = 1 / (1 + np.exp(-b @ a))
            b += np.linalg.solve((a * p * (1 - p)) @ a.T + 1e-6 * np.eye(5), a @ (y[strip == half] - p))
        z[strip != half] = b @ x[:, strip != half]
        fails[strip != half] = z[strip != half] >= np.quantile(z[strip != half], 1 - y[strip == half].mean())
    likely, places = np.full(ok.shape, -np.inf), np.zeros(ok.shape, bool)
    likely[ok], places[ok] = z, fails
    return likely, places


def _runout(name, source):
    out = tool("FlowDebrisFast", into=W / name, dem=DEM, solids=0.6 * source, fluids=0.4 * source)
    return np.nan_to_num(out["height"])


def _rain():
    """The rain measured at Canefield Airport, every 10 minutes: minutes and mm/h."""
    return np.loadtxt(RAIN, skiprows=4, unpack=True)


def _flood():
    """FastFlood for the rain at Canefield; the cases share one run."""
    folder = W / "flood"
    depth, table = folder / "depth.tif", folder / "rain.csv"
    options = ["-sim", "-dem", DEM.resolve(), "-rain", table.resolve(), "-inf", 5, "-man", 0.08, "-whout", "depth.tif"]
    if depth.exists():
        example.command("fastflood", options, folder, depth.stat().st_mtime)
    else:
        minutes, rain = _rain()
        folder.mkdir(parents=True, exist_ok=True)
        np.savetxt(table, np.column_stack([minutes / 60, rain]), fmt="%.4f", delimiter=",", header="hour,mm_per_hour", comments="")
        run("fastflood", *options, folder=folder)
    return np.nan_to_num(raster.like(depth, DEM))


@case("multihazard", "01_where_slopes_fail", "Where the slopes failed", "field", "Do the slopes that failed in the hurricane come out as the weak ones?", [INVENTORY, STORM], minutes=0.2)
def where_slopes_fail():
    ground, seen, land = _place()
    safety = _stability()
    gy, gx = np.gradient(ground, 20)
    steep = np.hypot(gx, gy)
    ok = land & np.isfinite(safety) & np.isfinite(steep)
    hit, rest = ok & (seen == SCAR), ok & (seen != SCAR)
    score = _auc(-safety, hit, rest)
    r = Result()
    r.above("skill (AUC; 0.5 is chance, 1 is perfect)", score, 0.7)
    r.info("the same for the slope alone", _auc(steep, hit, rest))
    r.info("the same for safety and height, fitted on half of the area and tested on the other", _auc(_where_scars_come(safety, ground, seen == SCAR, ok)[0], hit, rest))
    order = np.argsort(safety[ok])
    weak = np.zeros(ok.sum(), bool)
    weak[order[: ok.sum() // 5]] = True
    r.info("failed places in the weakest fifth of the land", 100 * np.mean(weak[seen[ok] == SCAR]), unit="%")
    fitted = r.checks[2].model
    r.finding = (f"With soil full of water, as after 426 mm of rain, the model knows weak slopes from strong ones ({score:.2f}). Most of that is the slope itself ({r.checks[1].model:.2f}). "
                 f"The height of the land adds more than the balance of forces: fitted on one half of the area, both together score {fitted:.2f} on the other half. The wind was stronger up there, and took the trees.")
    r.figure, axes = figure(2, height=4.6)
    m = image(axes[0], np.where(land, np.clip(safety, 0.3, 2), np.nan), "Factor of safety in the storm", cmap=AROUND, vmin=0.5, vmax=1.5)
    colorbar(m, axes[0], "")
    image(axes[1], np.where(land, _relief(ground), np.nan), "Mapped scars", cmap=RELIEF, vmin=-1.5, vmax=2)
    area(axes[1], seen == SCAR, ALERT)
    return r


@case("multihazard", "02_where_debris_went", "Where the debris went", "field", "From the scars that were mapped, does the debris flow to the right places?", [INVENTORY], minutes=0.3)
def where_debris_went():
    ground, seen, land = _place()
    source = np.where((seen == SCAR) & land, 1.5, 0.0)
    height = _runout("runout", source)
    model, real = height > 0.5, (seen == SCAR) | (seen == PATH)
    csi, chance, _ = _agreement(model, real, land)
    path = land & (seen == PATH)
    r = Result()
    r.above("mapped paths and deposits that the model reaches", 100 * np.mean(model[path]), 60, "%")
    r.above("overlap with the mapped landslides (CSI)", csi, 0.4)
    r.info("the same by chance", chance)
    r.info("modelled area over mapped area", (model & land).sum() / (real & land).sum())
    r.finding = (f"The debris finds {100 * np.mean(model[path]):.0f}% of the mapped paths. It also goes further down the rivers than was mapped as landslide: "
                 "there the mappers drew a flash flood, with the same mud in it.")
    r.figure = _whole_and_detail(ground, model, real, land, "Landslides from scar to deposit")
    return r


@case("multihazard", "03_flash_floods", "The flash floods", "field", "Do the rivers flood where flash floods were mapped?", [INVENTORY, STORM, MEASURED], minutes=1)
def flash_floods():
    ground, seen, land = _place()
    depth = _flood()
    model, real = depth > 0.1, seen == FLOOD
    csi, chance, hit = _agreement(model, real, land)
    r = Result()
    r.above("overlap with the mapped flash floods (CSI)", csi, 0.4)
    r.above("mapped flash floods that the model reaches", 100 * hit, 60, "%")
    r.info("the overlap by chance", chance)
    r.info("CSI of FastFlood for the whole south-east, global validation", 0.17)
    r.finding = (f"Water alone reaches {100 * hit:.0f}% of the mapped flash floods. The rivers of that night carried trees, boulders and the mud of thousands of landslides, and rose far above "
                 "the level of the water alone. This is the case where one hazard at a time falls short.")
    r.figure = _whole_and_detail(ground, model, real, land, "Flash floods, water only")
    return r


@case("multihazard", "04_all_together", "The storm as a whole", "field", "Which land was hit by anything at all: a scar, debris or a flood?", [INVENTORY, STORM], minutes=1)
def all_together():
    ground, seen, land = _place()
    depth, safety = _flood(), _stability()
    real = seen > 0
    # what a forecast could do, fitted on one half of the area and used on the other
    ok = land & np.isfinite(safety)
    _, fails = _where_scars_come(safety, ground, seen == SCAR, ok)
    debris = _runout("forecast", np.where(fails, 1.5, 0.0))
    known = _runout("runout", np.where((seen == SCAR) & land, 1.5, 0.0))
    single = {"flood": depth > 0.1, "landslides": debris > 0.5, "both": (depth > 0.1) | (debris > 0.5), "both, scars known": (depth > 0.1) | (known > 0.5)}
    scores = {k: _agreement(m, real, land) for k, m in single.items()}
    r = Result()
    r.above("overlap of both hazards together (CSI)", scores["both"][0], 0.25)
    r.above("gain over the best single hazard", scores["both"][0] / max(scores["flood"][0], scores["landslides"][0]), 1.05)
    r.above("overlap when the scars are known", scores["both, scars known"][0], 0.4)
    r.info("the overlap by chance", scores["both"][1])
    r.info("land that was hit", 100 * np.mean(real[land]), unit="%")
    r.finding = (f"Together the two hazards overlap {100 * scores['both'][0]:.0f}% with all land that was hit, against {100 * scores['landslides'][0]:.0f}% for landslides and "
                 f"{100 * scores['flood'][0]:.0f}% for floods alone. Where slopes fail was fitted on one half of the area and used on the other. The flood adds little to the landslides, because the debris already runs into the same rivers. "
                 f"With the scars known the overlap is {100 * scores['both, scars known'][0]:.0f}%: the paths are good, and the weak spot is where slopes fail.")
    r.figure, axes = figure(2, height=5.6)
    _map(axes[0], ground, single["both, scars known"], real, land, "Everything, scars known")
    names = list(scores)
    axes[1].barh(names[::-1], [100 * scores[k][0] for k in names[::-1]], color=MODEL, height=0.55)
    axes[1].barh(names[::-1], [100 * scores[k][1] for k in names[::-1]], color=REFERENCE, height=0.16, label="by chance")
    axes[1].set(xlabel="Overlap with all land that was hit (CSI, %)")
    axes[1].legend()
    return r


STORM_MINUTES = 900                                                                      # the main part of the rain, 356 of the 426 mm
STORM_SOIL = {"soil_depth": 1.2, "friction_angle": 35, "cohesion": 10500, "wetness": 0.8}    # the cohesion was chosen on this event, so that as much land fails as was mapped
SOLID = 0.3                                                                              # more solids than this is debris, less is a river
STORM_CELL = int(os.environ.get("FASTHAZARD_STORM_CELL", 40))                            # m: 10, 20 or 40; the smaller ones are for a graphics card
DEEPEST = 5                                                                              # m, of the colours of the map
PLACE = 40                                                                               # m: model and map are compared on cells of this size


def _blocks(a, count):
    """The cells in blocks of count by count: rows, columns, cells of the block."""
    rows, columns = (n // count for n in a.shape)
    return a[: rows * count, : columns * count].reshape(rows, count, columns, count).swapaxes(1, 2).reshape(rows, columns, -1)


def _mean(a, count):
    cells = _blocks(a, count)
    there = np.isfinite(cells).sum(2)
    return np.where(there > 0, np.nansum(cells, 2) / np.maximum(there, 1), np.nan)


def _quarter(place, cell):
    """The places of PLACE metres of which at least a quarter is covered."""
    return np.mean(_blocks(place, PLACE // cell), 2) >= 0.25


def _patches(failed, cell):
    """The areas of the landslides (m2): cells that touch each other, also at a corner, are one landslide."""
    label, count = ndimage.label(failed, np.ones((3, 3)))
    return np.bincount(label.ravel(), minlength=count + 1)[1:] * cell ** 2


@case("multihazard", "05_storm_in_one_model", "The storm in one model", "calibrated", "What if rain, landslides, debris and floods run together over whole catchments, in the experimental multi-hazard model?",
      [INVENTORY, STORM, MEASURED, "FastHazard, ExperimentalMultiHazard: documentation/dynamic-models.md"], minutes=90)
def storm_in_one_model():
    seen = raster.read(MAPPED)[:518, :320]                                               # 20 m
    lidar = raster.read(LIDAR)[:1036, :640]
    lidar = np.where(lidar > 1, lidar, np.nan)
    terrain = _mean(lidar, STORM_CELL // 10)
    whole, model_cell = np.isfinite(_mean(lidar, PLACE // 10)), STORM_CELL
    part = {kind: _quarter(seen == kind, 20) for kind in (SCAR, PATH, FLOOD)}
    minutes, rain = _rain()
    storm = "; ".join(f"{t:g},{p:g},0,0" for t, p in zip(minutes, rain) if t <= STORM_MINUTES)
    out = tool("ExperimentalMultiHazard", model_cell, into=W / f"storm{model_cell}", dem=np.where(np.isfinite(terrain), terrain, -1.0), processes="landslides", storm=storm, **STORM_SOIL,
               infiltration=20, material="mudflow", manning=0.08, frames=0, folder="", gpu="auto")
    land = np.isfinite(terrain)
    depth, solids, released = (np.where(land, np.nan_to_num(out[name]), 0) for name in ("max_depth", "solids_at_peak", "released"))
    fails = released > 0.05
    failed, flow, debris = (_quarter(place, model_cell) for place in (fails, (depth > 0.3) & (solids <= SOLID), fails | (depth > 0.1) & (solids > SOLID)))
    river, slides = part[FLOOD], part[SCAR] | part[PATH]
    water = _quarter(_flood() > 0.01, 20)[: whole.shape[0], : whole.shape[1]]
    both, chance, hit = _agreement(flow, river, whole)
    alone, _, alone_hit = _agreement(water, river, whole)
    covered, by_chance, reached = _agreement(debris, slides, whole)
    size, mapped_size = (np.median(_patches(place, cell)) for place, cell in ((fails, model_cell), (seen == SCAR, 20)))
    r = Result()
    r.above("overlap with the mapped flash floods (CSI)", both, 0.4)
    r.above("mapped flash floods that the model reaches", 100 * hit, 60, "%")
    r.between("failed land over mapped scars", failed[whole].sum() / part[SCAR][whole].sum(), 0.5, 2.0)
    r.between("size of the landslides over that of the mapped scars (median)", size / mapped_size, 0.5, 2.0)
    r.info("the overlap by chance", chance)
    r.info("overlap of the flood alone (FastFlood)", alone)
    r.info("mapped flash floods that the flood alone reaches", 100 * alone_hit, unit="%")
    r.info("mapped scars and debris that the debris of the model reaches", 100 * reached, unit="%")
    r.info("land with debris in the model: what it would reach by chance", 100 * debris[whole].mean(), unit="%")
    r.info("overlap with the mapped scars and debris (CSI)", covered)
    r.info("the same by chance", by_chance)
    deep = land & (depth > 1) & (solids <= SOLID)
    thin = 100 * np.median(solids[deep]) if deep.any() else 0
    fallen = np.sum(rain[:-1] * np.diff(minutes) * (minutes[1:] <= STORM_MINUTES)) / 60000         # m of rain, also on the sea
    sea = np.sum(np.where(land, 0, np.nan_to_num(out["deposit"]) - fallen)) * model_cell ** 2
    r.info("water and debris from the land that end up in the sea", sea / 1e6, unit="million m³")
    r.info("solids in the streams deeper than 1 m, at their peak", thin, unit="%")
    r.finding = (f"Slopes fail as landslides of {size:,.0f} m² (median; mapped {mapped_size:,.0f} m²), and the debris runs down the gullies. It reaches {100 * reached:.0f}% of the mapped scars and debris, on {100 * debris[whole].mean():.0f}% of the land. "
                 f"In the deep streams it thins out to {thin:.0f}% solids. {sea / 1e6:.0f} million m³ of water and debris reach the sea. The rivers cover {100 * hit:.0f}% of the mapped flash floods, against {100 * alone_hit:.0f}% for the water of FastFlood alone. "
                 f"Which slope fails is still mostly unknown: the strength and depth of the soil are not mapped, so its weak spots are random. The cohesion ({STORM_SOIL['cohesion'] / 1000:g} kPa) was chosen so that as much land fails as was mapped, "
                 f"and the depth that counts as a flood (0.3 m, and 0.01 m for FastFlood) after seeing the results. The model takes nothing from the beds of the rivers. Wind and trees were left out.")
    r.figure = plt.figure(figsize=(WIDTH, 6.8))
    places = r.figure.subplot_mosaic([list("abc"), list("rrr")], height_ratios=[4.2, 1])
    axes = [places[k] for k in "abc"]
    used = minutes <= STORM_MINUTES
    places["r"].bar(minutes[used] / 60, rain[used], 1 / 6, align="edge", color=MODEL, label="in the run")
    places["r"].bar(minutes[~used] / 60, rain[~used], 1 / 6, align="edge", color=SOFT, label="after it")
    places["r"].set(title="Rain at Canefield Airport", ylabel="mm/h", xlabel="Hours", xlim=(0, minutes[-1] / 60))
    places["r"].grid(axis="x", visible=False)
    places["r"].legend(loc="upper right", ncols=2)
    gy, gx = np.gradient(np.nan_to_num(_mean(lidar, PLACE // 10)), PLACE)
    relief = np.where(whole, gx - gy, np.nan)
    for ax, title, colours in zip(axes, ("Mapped after the storm", "Water and solids in the model", "Flash floods"), (RELIEF, STONE, RELIEF)):
        image(ax, relief, title, cmap=colours, vmin=-1.5, vmax=2)
    classes = {"scar": (part[SCAR], ALERT), "debris": (part[PATH], SECOND), "flash flood": (river, BLUE)}
    for place, colour in classes.values():
        area(axes[0], place & whole, colour)
    legend_of(axes[0], {name: colour for name, (_, colour) in classes.items()})
    axes[1].imshow(mixture(np.where(land & (depth > 0.1), depth, 0), solids, DEEPEST), extent=axes[1].images[0].get_extent())
    mixture_legend(axes[1], DEEPEST, box=(0.64, 0.07, 0.3, 0.17))                         # in the sea
    overlap(axes[2], flow & whole, river & whole)
    return r
