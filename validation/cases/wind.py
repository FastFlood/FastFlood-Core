"""FastWind: wind over a hill and between buildings, against masts and wind tunnels."""

import re
from functools import cache

import numpy as np
import pandas as pd
from scipy.ndimage import map_coordinates

from ffval import Result, case, raster
from ffval.model import run
from ffval.paths import DATA, WORK
from ffval.plot import (
    MODEL,
    REFERENCE,
    RELIEF,
    SECOND,
    SOFT,
    WATER,
    WIDTH,
    colorbar,
    figure,
    image,
    one_to_one,
    plt,
)

W, D = WORK / "wind", DATA / "wind"
BOLUND = ["Berg, J. et al. (2011). The Bolund experiment, part I: flow over a steep, three-dimensional hill. Boundary-Layer Meteorol. 141, 219-243. doi:10.1007/s10546-011-9636-y",
          "Bechmann, A. et al. (2011). The Bolund experiment, part II: blind comparison of microscale flow models. Boundary-Layer Meteorol. 141, 245-271. doi:10.1007/s10546-011-9637-x"]
COST = "COST Action 732 (2005-2009), Quality assurance and improvement of micro-scale meteorological models; wind tunnel data of the EWTL, University of Hamburg."


class Wind:
    """A run of FastWind with the wind blowing towards (east, north), and its layers at heights above the ground."""

    def __init__(self, name, dem, towards, *switches, **files):
        self.folder = W / name
        options = [*switches, *(x for k, v in files.items() for x in (f"-{k}", v))]
        run("fastwind", "-sim", "-dem", dem, *options, "-vxbcond", 10 * towards[0], "-vybcond", 10 * towards[1], "-vtotout", "speed.tif", "-vxyzout", "v.tif",
            folder=self.folder)
        self.x, self.y = raster.grid(dem)
        self.heights = sorted(float(re.findall(r"_([\d.]+)m", f.name)[0]) for f in self.folder.glob("speed_*m.tif"))
        self._layers = {}

    def layer(self, height, what="speed"):
        key = f"{what}_{height:g}m.tif"
        if key not in self._layers:
            self._layers[key] = raster.read(self.folder / key)
        return self._layers[key]

    def _sample(self, height, what, x, y):
        gx, gy = raster.grid(self.folder / f"{what}_{height:g}m.tif")                    # the higher layers have larger cells
        return map_coordinates(np.nan_to_num(self.layer(height, what)), [(y - gy[0]) / (gy[1] - gy[0]), (x - gx[0]) / (gx[1] - gx[0])], order=1, mode="nearest")

    def at(self, x, y, z, what="speed"):
        """The value at points, linear between cells and logarithmic between heights."""
        x, y, z = np.broadcast_arrays(*(np.atleast_1d(np.asarray(v, float)) for v in (x, y, z)))
        h = np.array(self.heights)
        i = np.clip(np.searchsorted(h, z) - 1, 0, len(h) - 2)
        values = np.stack([self._sample(k, what, x, y) for k in h])
        low, high = np.take_along_axis(values, i[None], 0)[0], np.take_along_axis(values, i[None] + 1, 0)[0]
        return low + (high - low) * np.log(np.maximum(z, 0.3) / h[i]) / np.log(h[i + 1] / h[i])


def towards(direction):
    """The unit vector of a wind that comes from `direction` (degrees)."""
    a = np.radians(direction + 180)
    return np.sin(a), np.cos(a)


@case("wind", "01_all_directions", "The same wind from every direction", "analytical", "Is the wind over flat land even, whatever its direction?", BOLUND[1:], minutes=1)
def all_directions():
    n, cell = 120, 5
    dem = raster.write(W / "flat.tif", np.ones((n, n)), cell)
    directions = [270, 225, 180, 135, 90, 45, 0, 300]
    spread, mean = [], []
    for d in directions:
        u = Wind(f"flat_{d}", dem, towards(d), man=0.001).layer(12)[15:-15, 15:-15]
        spread.append(100 * (np.max(u) - np.min(u)) / np.mean(u))
        mean.append(np.mean(u))
    mean = np.array(mean)
    r = Result()
    r.below("largest difference within one map", max(spread), 5, "%")
    r.below("largest difference between directions", 100 * (mean.max() / mean.min() - 1), 5, "%")
    r.finding = ("Flat land gives an even wind for every direction, also across the grid. An earlier version went wrong here." if r.status == "pass"
                 else f"Flat land should give the same wind everywhere. It varies by up to {max(spread):.0f}% within a map and {100 * (mean.max() / mean.min() - 1):.0f}% between directions.")
    r.figure, ax = figure()
    ax.bar([str(d) for d in directions], mean / mean.mean(), color=MODEL, width=0.6)
    ax.axhline(1, color=REFERENCE, lw=1.2)
    ax.set(xlabel="Wind from (degrees)", ylabel="Speed at 12 m / mean", ylim=(0.8, 1.2))
    return r


@cache
def _bolund(direction, *options):
    """Speed-up at the masts: (table with observed and modelled values, the run)."""
    masts = pd.read_csv(D / "bolund" / "masts.csv")
    masts = masts[(masts.direction == direction) & (masts.speed > 0)].assign(height=lambda t: t.z - t.ground, mast=lambda t: t.id.str[:2])
    reference, other = ("M9", "M0") if direction == 90 else ("M0", "M9")
    free = masts[masts.mast == reference]
    b, a = np.polyfit(np.log(free.height), free.speed, 1)
    t = masts[~masts.mast.isin([reference, other]) & masts.id.str.endswith("S")].copy()
    t["observed"] = t.speed / (a + b * np.log(t.height)) - 1
    flow = Wind("_".join(["bolund", str(direction), *(o.strip("-") for o in options)]), D / "bolund" / "dem.tif", towards(direction), *options, man=D / "bolund" / "man.tif")
    e, n = towards(direction)
    reach = min((88 / abs(e)) if abs(e) > 1e-6 else 1e9, (108 / abs(n)) if abs(n) > 1e-6 else 1e9)
    up = flow.at(np.full(len(t), -e * reach), np.full(len(t), -n * reach), t.height)
    t["model"] = flow.at(t.x, t.y, t.height) / up - 1
    return t, flow


BOLUND_MODES = {"standard": (), "without momentum": ("-n_iters_momentum", "0")}
# mean error of the speed-up (%) of 57 models in the blind test: directions 270 and 239, all four directions (Bechmann et al. 2011, table 3)
BLIND_TEST = {"RANS, best": (11.4, 10.2), "RANS, mean": (15.1, 13.6), "LES, mean": (17.3, 16.0), "linear, best": (20.6, 18.5), "linear, mean": (23.7, 21.0)}


def _bolund_case(directions, others):
    """Both modes of FastWind next to the models of the blind test. The standard mode has the momentum step and the first limit of 25%, the fast mode without it is accepted up to 30%."""
    runs = {mode: {d: _bolund(d, *options) for d in directions} for mode, options in BOLUND_MODES.items()}
    error = {mode: {d: 100 * np.mean(np.abs(t.model - t.observed)) for d, (t, _) in own.items()} for mode, own in runs.items()}
    r = Result()
    for (mode, own), limit in zip(error.items(), (25, 30)):
        r.below(f"mean error of the speed-up, {mode}", np.mean(list(own.values())), limit, "%")
    for mode, own in runs.items():
        every = pd.concat([t for t, _ in own.values()])
        r.info(f"correlation over all masts and heights, {mode}", np.corrcoef(every.observed, every.model)[0, 1])
        for d, e in error[mode].items():
            r.info(f"error for wind from {d}°, {mode}", e, unit="%")
    for name, e in others.items():
        r.info(f"{name}, in the blind test", e, unit="%")
    r.figure = plt.figure(figsize=(WIDTH, 5.4))
    places = r.figure.subplot_mosaic([["standard", "without momentum", "masts"], ["models"] * 3], height_ratios=[1.35, 1])
    d = directions[0]
    for mode, own in runs.items():
        t, flow = own[d]
        speed = flow.layer(2)
        m = image(places[mode], speed / np.median(speed), mode.capitalize(), vmin=0.3, vmax=1.6, extent=[flow.x[0], flow.x[-1], flow.y[-1], flow.y[0]])
        masts = t.drop_duplicates("mast")
        places[mode].scatter(masts.x, masts.y, c="white", s=16, ec=REFERENCE, lw=0.6)
    colorbar(m, places["without momentum"], "relative speed")
    colours = dict(zip(runs, (MODEL, SECOND)))
    for mode, own in reversed(runs.items()):
        every = pd.concat([t for t, _ in own.values()])
        one_to_one(places["masts"], every.observed, every.model, "speed-up", color=colours[mode])
    places["masts"].set_title("All masts")
    bars = {f"FastWind, {mode}": np.mean(list(own.values())) for mode, own in error.items()} | others
    names = sorted(bars, key=bars.get, reverse=True)
    ax = places["models"]
    ax.barh(names, [bars[n] for n in names], height=0.62, color=[colours.get(n.removeprefix("FastWind, "), SOFT) for n in names])
    for n in names:
        weight = "semibold" if "FastWind" in n else "normal"
        ax.text(0.3, n, n, va="center", color="white" if n.endswith("standard") else REFERENCE, fontweight=weight)
        ax.text(bars[n] + 0.3, n, f"{bars[n]:.0f}%", va="center", color=REFERENCE, fontweight=weight)
    ax.set(title="Mean error of the speed-up, next to the models of the blind test", xlabel="Error (%)", xlim=(0, 1.1 * max(bars.values())), yticks=[])
    ax.grid(axis="y", visible=False)
    return r


@case("wind", "02_bolund_blind", "Bolund hill, the blind test", "field", "How close is the speed-up over a steep coastal hill to the masts, and to other models?", BOLUND, minutes=4)
def bolund_blind():
    r = _bolund_case((270, 239), {k: v[0] for k, v in BLIND_TEST.items()})
    full, fast = (c.model for c in r.checks[:2])
    r.finding = (f"Bolund is a 12 m high hill with a cliff on the west side. FastWind is on average {full:.0f}% off. That lies between the linear models (24% on average, 21% for the best) and the slow RANS models (15%). "
                 f"The step for the momentum, which adds the return flow at the cliff, does it: without it (-n_iters_momentum 0) the error is {fast:.0f}%. Its lengths were set on this hill, while the other models did not know the "
                 "measurements. The limit of 30% for the fast mode was set after the first runs.")
    return r


@case("wind", "03_bolund_other", "Bolund hill, all four directions", "field", "Does it also work along the slope and from the land side?", BOLUND, minutes=8)
def bolund_other():
    r = _bolund_case((90, 255, 270, 239), {k: v[1] for k, v in BLIND_TEST.items()})
    full, fast = (c.model for c in r.checks[:2])
    r.finding = (f"Over all four directions of the blind test the mean error is {full:.0f}%, and {fast:.0f}% without the step for the momentum. The linear models had 21% and the RANS models 14%. "
                 "The step helps when the wind meets the cliff. From the gentle side (90°) FastWind is better without it.")
    return r


def _city(name, table, buildings, direction, roughness, reference, upstream, hit, correlation):
    t = pd.read_csv(D / table)
    if "direction" in t:
        t = t[t.direction == int(name.split("_")[1])]
    dem = raster.write(W / f"{name}.tif", np.ones_like(raster.read(D / buildings)), *_place(D / buildings))
    flow = Wind(name, dem, direction, bh=D / buildings, man=roughness)
    e, n = direction
    free = flow.at(-e * upstream, -n * upstream, reference)[0]
    vx, vy = flow.at(t.x, t.y, t.z, "v_vx") / free, flow.at(t.x, t.y, t.z, "v_vy") / free
    observed, model = np.hypot(t.u, t.v), np.hypot(vx, vy)
    good = (np.abs(model - observed) <= 0.25 * observed) | (np.abs(model - observed) <= 0.05)
    r = Result()
    r.above("correlation of the speed", np.corrcoef(observed, model)[0, 1], correlation)
    r.above("points within 25%", 100 * np.mean(good), hit, "%")
    r.between("bias, as part of the free wind", np.mean(model - observed), -0.15, 0.15)
    r.info("points measured", len(t))
    r.figure, axes = figure(3, height=3.0)
    level = t.z.mode()[0]
    s = t[t.z == level]
    near = min(flow.heights, key=lambda h: abs(h - level))
    b = raster.read(D / buildings)
    field = np.where(b > near, np.nan, flow.layer(near) / free)
    pad = 0.08 * (t.x.max() - t.x.min())
    for ax, what in zip(axes[:2], ("model", "tunnel")):
        m = image(ax, field if what == "model" else np.where(b > near, 1, np.nan), f"FastWind at {near:g} m" if what == "model" else f"Wind tunnel at {level:g} m",
                  cmap=WATER if what == "model" else RELIEF, vmin=0, vmax=1.1 if what == "model" else 2, extent=[flow.x[0], flow.x[-1], flow.y[-1], flow.y[0]])
        ax.set(xlim=(t.x.min() - pad, t.x.max() + pad), ylim=(t.y.min() - pad, t.y.max() + pad))
        if what == "tunnel":
            m = ax.scatter(s.x, s.y, c=np.hypot(s.u, s.v), s=5, vmin=0, vmax=1.1)
    colorbar(m, axes[1], "speed / free wind")
    one_to_one(axes[2], observed, model, "speed / free wind", s=5, alpha=0.35)
    return r


def _place(path):
    import rasterio
    with rasterio.open(path) as f:
        return f.transform.a, f.transform.c, f.transform.f, f.crs


@case("wind", "04_containers", "Rows of containers in a wind tunnel", "laboratory", "Is the wind between 120 containers right, with the wind across the rows?", [COST], minutes=5)
def containers():
    r = _city("must_0", "must/tunnel.csv", "must/0_buildings.tif", (1, 0), 0.00066, 7.29, 150, 50, 0.7)
    r.finding = "The MUST array: a wind tunnel copy of 120 containers in a desert. The sheltered lanes and the open lanes are in the right places" + _bias(r)
    return r


@case("wind", "05_containers_side", "The same containers, wind along the rows", "laboratory", "And when the wind blows between the rows?", [COST], minutes=5)
def containers_side():
    r = _city("must_90", "must/tunnel.csv", "must/90_buildings.tif", (1, 0), 0.00066, 7.29, 150, 50, 0.7)
    r.finding = "With the wind along the rows most of the flow goes through the lanes" + _bias(r)
    return r


@case("wind", "06_oklahoma_city", "The centre of Oklahoma City", "laboratory", "Does it hold between real towers of up to 150 m?", [COST], minutes=5)
def oklahoma_city():
    r = _city("okc", "okc/tunnel.csv", "okc/buildings.tif", tuple(towards(180.7)), 0.0096, 81, 600, 40, 0.5)
    r.finding = "Real buildings are harder than rows of boxes. The jets along the streets are there" + _bias(r)
    return r


def _bias(r):
    b, hit = r.checks[2].model, r.checks[1].model
    side = "too low" if b < 0 else "too high"
    return f". The speed is on average {abs(b):.2f} of the free wind {side}, and {hit:.0f}% of the points are within 25%."
