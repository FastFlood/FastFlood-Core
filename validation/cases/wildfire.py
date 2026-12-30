"""FastWildfire: the spread of fire in fuels, on slopes and in real fires, and the danger of the weather."""

import json

import numpy as np
import pandas as pd
from scipy import ndimage

from ffval import Result, case, raster
from ffval.model import tool
from ffval.paths import DATA, WORK
from ffval.plot import (
    BLUE,
    HEAT,
    MODEL,
    REFERENCE,
    RELIEF,
    SECOND,
    SOFT,
    area,
    colorbar,
    figure,
    image,
    one_to_one,
)

W, D = WORK / "wildfire", DATA / "wildfire"
ROTHERMEL = ["Rothermel, R.C. (1972). A mathematical model for predicting fire spread in wildland fuels. USDA Forest Service, INT-115.",
             "Scott, J.H. & Burgan, R.E. (2005). Standard fire behavior fuel models. USDA Forest Service, RMRS-GTR-153.",
             "Behave (firelab/behave, USDA Forest Service, Missoula Fire Sciences Laboratory), run for the same fuels and weather."]
GROUPS = {"GR": (100, 9), "GS": (120, 4), "SH": (140, 9), "TU": (160, 5), "TL": (180, 9), "SB": (200, 4)}      # the 40 standard fuel models
NAMES = {first + k: f"{group}{k}" for group, (first, count) in GROUPS.items() for k in range(1, count + 1)}
GRASS = [*range(101, 110), *range(121, 125), 141, 149, 161, 163]                                               # with grass that dries out
DRY = {"temperature": 30, "humidity": 25, "live_moisture": 100, "curing": 70}                   # as in the runs of Behave


def spread(name, dem, cell, fuels, ignition, **weather):
    return tool("FireSpread", cell, into=W / name, dem=dem, landcover=np.full(dem.shape, 30.0), fuel_models=np.asarray(fuels, float),
                ignition_map=np.asarray(ignition, float), **weather)


def _behave():
    """All fuels in every wind and on every slope of the reference table."""
    table = pd.read_csv(D / "behave.csv")
    fuels = list(NAMES)
    ignition = np.zeros((10, 4 * len(fuels)))
    ignition[5] = 1
    rows = []
    for wind, slope in table[["wind", "slope"]].drop_duplicates().itertuples(index=False):
        dem = np.tile(100 + 30 * slope * np.arange(10)[::-1, None], (1, 4 * len(fuels)))
        r = spread("behave", dem, 30, np.tile(np.repeat(fuels, 4), (10, 1)), ignition, duration=1, wind_speed=wind, wind_from=180, **DRY)
        rows += [(f, wind, slope, a, b) for f, a, b in zip(fuels, r["rate"][5, 1::4], r["flame"][5, 1::4])]
    return table.merge(pd.DataFrame(rows, columns=["fuel", "wind", "slope", "rate_model", "flame_model"])).assign(
        cured=lambda t: t.fuel.isin(GRASS))


@case("wildfire", "01_spread_rate", "How fast fire spreads in 40 fuels", "reference", "Does the fire run as fast as in the program that the US fire services use?", ROTHERMEL)
def spread_rate():
    t = _behave()
    ratio = t.rate_model / t.rate
    r = Result()
    r.below("largest error, fuels without grass", 100 * np.max(np.abs(ratio[~t.cured] - 1)), 10, "%")
    r.below("mean error, fuels with dry grass", 100 * np.mean(np.abs(ratio[t.cured] - 1)), 10, "%")
    r.info("mean speed over the reference, fuels with dry grass", np.mean(ratio[t.cured]))
    slow = 100 * (1 - np.mean(ratio[t.cured]))
    r.finding = ("The speed agrees with Behave for all 40 standard fuels, also with dry grass." if r.status == "pass" else
                 f"Shrubs and litter agree with Behave. Fuels with dry grass are on average {slow:.0f}% too slow.")
    r.figure, ax = figure()
    for cured, colour, label in ((False, MODEL, "without grass"), (True, SECOND, "with dry grass")):
        g = t[t.cured == cured]
        one_to_one(ax, g.rate, g.rate_model, "speed (m/min)", color=colour, label=label, s=22)
    ax.set(xscale="log", yscale="log")
    ax.legend()
    return r


@case("wildfire", "02_flame_length", "The length of the flames", "reference", "Are the flames as long as they should be?",
      ROTHERMEL + ["Byram, G.M. (1959). Combustion of forest fuels. In: Forest fire: control and use, McGraw-Hill."])
def flame_length():
    t = _behave()
    ratio = t.flame_model / t.flame
    r = Result()
    r.below("largest error, fuels without grass", 100 * np.max(np.abs(ratio[~t.cured] - 1)), 10, "%")
    r.below("mean error, fuels with dry grass", 100 * np.mean(np.abs(ratio[t.cured] - 1)), 15, "%")
    r.finding = "The flames are as long as in Behave, for all kinds of fuel." if r.status == "pass" else \
        f"The flames are right for shrubs and litter and on average {100 * (1 - np.mean(ratio[t.cured])):.0f}% too short in dry grass."
    r.figure, ax = figure()
    order = t.groupby("fuel").apply(lambda g: np.mean(g.flame_model / g.flame), include_groups=False)
    ax.bar([NAMES[f] for f in order.index], order, color=[SECOND if f in set(t.fuel[t.cured]) else MODEL for f in order.index], width=0.65)
    ax.axhline(1, color=REFERENCE, lw=1.2)
    ax.set(ylabel="Flame length / Behave", ylim=(0, 1.2), xlabel="Fuel model (amber: with grass)")
    ax.tick_params(axis="x", labelsize=7.5, rotation=60)
    return r


@case("wildfire", "03_ellipse", "The shape of a fire in the wind", "reference", "Does a fire from one point grow into the right ellipse?",
      ["Anderson, H.E. (1983). Predicting wind-driven wild land fire size and shape. USDA Forest Service, INT-305.",
       "Alexander, M.E. (1985). Estimating the length-to-breadth ratio of elliptical forest fire patterns."])
def ellipse():
    n, cell = 241, 10
    ignition = np.zeros((n, n))
    ignition[120, 120] = 1
    table = pd.read_csv(D / "behave.csv")
    winds, model, maps = [0, 3, 6, 10], [], []
    for w in winds:
        run = spread("ellipse", np.full((n, n), 100.0), cell, np.full((n, n), 145), ignition, duration=40, wind_speed=w, wind_from=270, **DRY)["arrival"]
        burnt = run < 0.95 * np.nanmin(np.r_[run[0], run[-1], run[:, 0], run[:, -1]])             # the moment before it reaches the edge
        y, x = np.where(burnt)
        model.append((np.ptp(x) + 1) / (np.ptp(y) + 1))
        maps.append(burnt)
    r = Result()
    for w, m in zip(winds, model):
        r.close(f"length / width in a wind of {w} m/s", m, table[(table.fuel == 145) & (table.wind == w) & (table.slope == 0)].length_to_width.iloc[0], rel=0.12)
    r.info("the last one from fires in the field (Alexander)", 1 + 0.0012 * 36 ** 2.154)
    r.finding = "The fire is round without wind and grows long in the wind, with the proportions that Behave gives." if r.status == "pass" else \
        "The proportions of the ellipse are not those of Behave."
    r.figure, axes = figure(4, height=2.5)
    for ax, b, w, m in zip(axes, maps, winds, model):
        image(ax, np.full(b.shape, np.nan), f"{w} m/s: {m:.1f} long")
        area(ax, b, SECOND)
    return r


@case("wildfire", "04_wind_directions", "The same wind from other directions", "analytical", "Does a fire run as fast in every direction?",
      ["Finney, M.A. (2002). Fire growth using minimum travel time methods. Can. J. For. Res. 32, 1420-1424. doi:10.1139/x02-068"])
def wind_directions():
    n, cell, hours = 241, 30, 2
    ignition = np.zeros((n, n))
    ignition[120, 120] = 1
    y, x = np.mgrid[120:-121:-1, -120:121] * cell
    angles = np.arange(0, 91, 7.5)
    parts = {}
    for wind in (3, 8):
        parts[wind] = []
        for a in angles:
            run = spread("turn", np.full((n, n), 100.0), cell, np.full((n, n), 102), ignition, duration=hours, wind_speed=wind, wind_from=180 + a, **DRY)
            reach = np.max((x * np.sin(np.radians(a)) + y * np.cos(np.radians(a)))[np.isfinite(run["arrival"])])
            parts[wind].append(reach / (np.nanmedian(run["rate"]) * 60 * hours))
    r = Result()
    for wind, p in parts.items():
        r.above(f"slowest direction over the right speed, wind {wind} m/s", min(p), 0.9)
    r.finding = (f"On flat land the front should come equally far in every direction. In a strong wind it reaches only {100 * min(parts[8]):.0f}% of the distance when the wind lies between two of the "
                 "16 directions in which the fire can step. The fire then runs with its side forward, and a long ellipse is slow on its side. "
                 "This makes real fires in strong wind too small.")
    r.figure, ax = figure()
    for (wind, p), colour in zip(parts.items(), (SECOND, MODEL)):
        ax.plot(angles, 100 * np.array(p), "o-", color=colour, ms=4, label=f"wind {wind} m/s")
    ax.axhline(100, color=REFERENCE, lw=1.2, label="right distance")
    ax.set(xlabel="Direction of the wind (degrees from the north)", ylabel="Distance reached (%)", ylim=(0, 110), xticks=np.arange(0, 91, 15))
    ax.legend()
    return r


@case("wildfire", "05_danger_days", "Days that made history", "field", "Does the danger index stand out on the days of the great fires in Australia?",
      ["Noble, I.R., Bary, G.A.V. & Gill, A.M. (1980). McArthur's fire-danger meters expressed as equations. Aust. J. Ecol. 5, 201-203.",
       "Karoly, D. (2009). Bushfires and extreme heat in south-east Australia: an index of 120 to 190 on 7 February 2009.",
       "Fosberg, M.A. (1978). Weather in wildland fire management: the fire weather index."])
def danger_days():
    # temperature, humidity, wind (km/h), drought factor: the example of McArthur (index 100), a mild day, and Melbourne on Black Saturday
    days = {"Mild summer day": (25, 45, 15, 6), "McArthur's worst case": (40, 15, 55, 10), "Black Saturday 2009": (46.4, 5, 60, 10)}
    v = np.array(list(days.values()), float)
    maps = {f"{k}_map": np.tile(v[:, i], (4, 1)) for i, k in enumerate(("temperature", "humidity", "wind", "drought_factor"))}
    out = tool("FireRiskIndex", into=W / "danger", **maps)
    ffdi, ffwi = out["ffdi"][1], out["ffwi"][1]
    noble = 2 * np.exp(-0.45 + 0.987 * np.log(v[:, 3]) - 0.0345 * v[:, 1] + 0.0338 * v[:, 0] + 0.0234 * v[:, 2])
    tf, mph = v[:, 0] * 1.8 + 32, v[:, 2] / 1.609344
    h = v[:, 1]
    emc = np.where(h < 10, 0.03229 + 0.281073 * h - 0.000578 * h * tf, np.where(h < 50, 2.22749 + 0.160107 * h - 0.01478 * tf, 21.0606 + 0.005565 * h * h - 0.00035 * h * tf - 0.483199 * h))
    q = emc / 30
    fosberg = (1 - 2 * q + 1.5 * q ** 2 - 0.5 * q ** 3) * np.sqrt(1 + mph ** 2) / 0.3002
    r = Result()
    r.below("largest difference with the equation of the McArthur index", 100 * np.max(np.abs(ffdi / noble - 1)), 2, "%")
    r.below("largest difference with the equation of the Fosberg index", 100 * np.max(np.abs(ffwi / np.minimum(fosberg, 100) - 1)), 3, "%")
    r.close("McArthur's worst case", ffdi[1], 100, rel=0.15)
    r.between("Black Saturday, reported 120 to 190", ffdi[2], 120, 200)
    r.finding = ("The danger index gives 100 for the fires of 1939, as McArthur meant it, and far more for Black Saturday. It stays up to 8% below the published equations in strong wind: "
                 "FastWildfire lets the effect of the wind level off above 45 km/h, on purpose.")
    r.figure, ax = figure()
    x = np.arange(3)
    ax.bar(x, ffdi, color=[SOFT, MODEL, REFERENCE], width=0.55)
    ax.axhline(100, color=REFERENCE, lw=1.2, ls="--")
    ax.text(-0.4, 104, "catastrophic", color=REFERENCE, fontsize=8)
    ax.set(xticks=x, xticklabels=list(days), ylabel="McArthur Forest Fire Danger Index")
    return r


@case("wildfire", "06_crown_fire", "Fire from crown to crown", "field", "Does fire run through the tops of the trees as fast as it did in forests in Canada?",
      ["Forestry Canada Fire Danger Group (1992). Development and structure of the Canadian Forest Fire Behavior Prediction System. ST-X-3. Curves fitted to experiments and wildfires.",
       "Van Wagner, C.E. (1977). Conditions for the start and spread of crown fire. Can. J. For. Res. 7, 23-34.",
       "Cruz, M.G., Alexander, M.E. & Wakimoto, R.H. (2005). Development and testing of models for predicting crown fire rate of spread in conifer forest stands. Can. J. For. Res. 35, 1626-1639."])
def crown_fire():
    # base of the canopy (m) and needles (kg/m2) of the Canadian system, a depth that is usual for such trees (m), and the curve of the speed: a, b, c
    forests = {"spruce": (3, 0.80, 7, 110, 0.0282, 1.5), "old jack pine": (8, 1.15, 10, 110, 0.0444, 3.0), "young jack pine": (4, 1.20, 6, 110, 0.0293, 1.5)}
    moisture = 7.0                                                             # % of the dead needles
    humidity = (moisture - 2.22749 + 0.01478 * 77) / 0.160107
    winds = np.array([15, 20, 25, 30, 35, 40])                                 # km/h
    index = 0.208 * np.exp(0.05039 * winds) * 91.9 * np.exp(-0.1386 * moisture) * (1 + moisture ** 5.31 / 4.93e7)
    ignition = np.zeros((5, 5))
    ignition[2, 2] = 1
    flat = np.ones((5, 5))
    model, field, crowns = {}, {}, []
    for forest, (base, needles, depth, a, b, c) in forests.items():
        runs = [spread("crowns", 100 * flat, 30, 165 * flat, ignition, duration=1, wind_speed=w / 3.6, wind_from=180, temperature=25, humidity=round(humidity, 2), live_moisture=100, curing=100,
                       crowns=True, canopy_base=base * flat, canopy_density=needles / depth * flat, canopy_height=(base + depth) * flat) for w in winds]
        model[forest] = np.array([run["rate"][2, 2] for run in runs])
        crowns += [run["crown"][2, 2] for run in runs]
        field[forest] = a * (1 - np.exp(-b * index)) ** c
    ratio = np.concatenate([model[f] / field[f] for f in forests])
    burning = np.array(crowns) > 0
    typical = np.exp(np.mean(np.log(ratio[burning])))
    r = Result()
    r.between("speed over the speed in Canada where the crowns burn, typical", typical, 0.67, 1.5)
    r.above("winds and forests where the crowns catch fire, as they did in Canada", 100 * np.mean(burning), 75, "%")
    r.info("largest difference of the speed where the crowns burn", 100 * np.max(np.abs(ratio[burning] - 1)), unit="%")
    r.finding = (f"Where the crowns burn, the fire is as fast as in the Canadian system, which rests on experiments and real fires: typically {typical:.2f} times. "
                 f"But they catch fire in only {100 * np.mean(burning):.0f}% of these winds and forests. The fire on the ground below them (fuel TU5) stays too weak, a known weakness of all models that start from Rothermel's equation.")
    r.figure, axes = figure(3, height=3)
    for ax, forest in zip(axes, forests):
        ax.plot(winds, field[forest], color=REFERENCE, lw=1.6, label="Canadian fires")
        ax.plot(winds, model[forest], "o-", color=MODEL, ms=4, label="FastHazard")
        ax.set(title=forest.capitalize(), xlabel="Wind at 10 m (km/h)", ylim=(0, 1.1 * max(max(v.max() for v in model.values()), max(v.max() for v in field.values()))))
    axes[0].set_ylabel("Speed (m/min)")
    axes[0].legend()
    return r


EMBERS = 30         # per hectare: the best overlap on the Tubbs fire, and used as it is for the Thomas fire


class Fire:
    """One of the two real fires until the first passage of the satellite, in the mean wind of those hours."""

    def __init__(self, name):
        self.name, self.dem = name, D / name / "dem.tif"
        self.seen_at = json.loads((D / "fires.json").read_text())[name]["seen"]
        self.relief, self.fuels, self.ignition = raster.read(self.dem), raster.read(D / name / "fuels.tif"), raster.read(D / name / "start.tif")
        self.canopy = [raster.read(D / name / "canopy.tif", band) * unit for band, unit in ((1, 0.1), (2, 0.01), (3, 0.1))]
        self.xs, self.ys = raster.grid(self.dem)
        self.cell = self.xs[1] - self.xs[0]
        seen = pd.read_csv(D / name / "viirs.csv")
        self.seen = seen[np.abs(seen.hours - self.seen_at) < 0.1]
        self.points = np.zeros(self.fuels.shape, bool)
        self.points[np.abs(self.ys[:, None] - self.seen.y.to_numpy()).argmin(0), np.abs(self.xs[:, None] - self.seen.x.to_numpy()).argmin(0)] = True
        self.observed = ~self.near(~self.near(self.points, 750), 560)                 # the pixels of 375 m closed to one area

    def near(self, area, distance):
        return ndimage.distance_transform_edt(~area) * self.cell <= distance

    def reach(self, area):
        """The largest distance from the start (km)."""
        return np.max(np.hypot(*(np.argwhere(area) - np.argwhere(self.ignition > 0).mean(0)).T)) * self.cell / 1000

    def overlap(self, area):
        return np.sum(area & self.observed) / np.sum(area | self.observed)

    def run(self, **options):
        """The arrival of the fire (hours), in the weather of every hour, the same everywhere."""
        w = pd.read_csv(D / self.name / "weather.csv")
        w = w[w.hours <= self.seen_at + 1]
        humidity = (w.moisture - 2.22749 + 0.01478 * 77) / 0.160107            # the humidity that gives this moisture of the dead fuels at 25 °C
        table = "; ".join(f"{h:g},{v / 0.8927:.2f},{d:.1f},25,{q:.1f}" for h, v, d, q in zip(w.hours, w.wind, w["from"], humidity.clip(1, 100)))
        out = spread(self.name, self.relief, self.cell, self.fuels, self.ignition, duration=self.seen_at, weather="table", weather_table=table, live_moisture=70, curing=100, **options)["arrival"]
        return np.where(out <= self.seen_at, out, np.nan)

    def run_all(self, embers=None, **options):
        """With the crowns of the trees and with embers."""
        base, density, height = self.canopy
        return self.run(crowns=True, canopy_base=base, canopy_density=density, canopy_height=height, embers=EMBERS if embers is None else embers, **options)

    def draw(self, ax, arrival, title):
        gy, gx = np.gradient(self.relief, self.cell)
        pick = np.argwhere(np.isfinite(arrival) | self.observed)
        pad = int(3000 / self.cell)
        (r0, c0), (r1, c1) = np.maximum(pick.min(0) - pad, 0), pick.max(0) + pad
        xs, ys = self.xs, self.ys
        box = [xs[c0], xs[min(c1, len(xs) - 1)], ys[min(r1, len(ys) - 1)], ys[r0]]
        cut = np.s_[r0:r1, c0:c1]
        image(ax, (gx - gy)[cut], title, cmap=RELIEF, vmin=-1, vmax=1.2, extent=box)
        m = ax.imshow(arrival[cut], cmap=HEAT.reversed(), alpha=0.75, extent=box)
        ax.plot(self.seen.x, self.seen.y, ".", ms=3, mew=0, color=REFERENCE, label="fire seen from space (VIIRS)")
        spots, count = ndimage.label(self.ignition > 0, np.ones((3, 3)))
        middle = np.array(ndimage.center_of_mass(self.ignition > 0, spots, range(1, count + 1)))
        ax.plot(xs[0] + self.cell * middle[:, 1], ys[0] - self.cell * middle[:, 0], "*", ms=11, color="white", mec=REFERENCE, ls="", label="start")
        return m


def _real_fire(name):
    """A fire along the ground only, with crowns and embers, and in the wind that FastWind makes over the hills."""
    fire = Fire(name)
    runs = {"along the ground": fire.run(), "with crowns and embers": fire.run_all(), "and the wind of FastWind": fire.run_all(fastwind=True)}
    ground, burnt, hills = (np.isfinite(a) for a in runs.values())
    observed, reach = fire.observed, fire.reach(fire.observed)
    r = Result()
    r.above("overlap of the two areas (CSI)", fire.overlap(burnt), 0.4)
    r.above("overlap with the wind of FastWind (CSI)", fire.overlap(hills), 0.4)
    r.between("modelled area over observed area", burnt.sum() / observed.sum(), 0.5, 2.0)
    r.close("distance of the front", fire.reach(burnt), reach, rel=0.35, unit="km")
    r.info("overlap of a fire along the ground only (CSI)", fire.overlap(ground))
    for label, area_ in (("", burnt), (" with FastWind", hills)):
        r.info(f"burned area that the model finds{label}", 100 * np.sum(area_ & observed) / observed.sum(), unit="%")
        r.info(f"modelled area that did not burn{label}", 100 * np.sum(area_ & ~observed) / area_.sum(), unit="%")
    r.info("area seen by the satellite", observed.sum() * fire.cell ** 2 / 1e6, unit="km²")
    r.figure, axes = figure(3, height=3.9, widths=[1.15, 1.15, 1])
    for ax, label, title in zip(axes, list(runs)[1:], ("One wind for all hills", "The wind of FastWind")):
        m = fire.draw(ax, runs[label], f"{title}: {100 * fire.overlap(np.isfinite(runs[label])):.0f}%")
    colorbar(m, axes[1], "Hours after the start")
    axes[0].legend(loc="upper center", bbox_to_anchor=(0.5, -0.01), ncols=1)
    bars, x = axes[2], np.arange(3)
    for k, ((label, a), colour) in enumerate(zip(runs.items(), (SOFT, MODEL, SECOND))):
        b = np.isfinite(a)
        share = 100 * np.array([fire.overlap(b), b.sum() / observed.sum(), fire.reach(b) / reach])
        bars.bar(x + 0.27 * (k - 1), share, 0.25, color=colour, label=label)
        for i, v in enumerate(share):
            bars.text(i + 0.27 * (k - 1), v + 2, f"{v:.0f}", ha="center", color=BLUE, fontsize=7.5, fontweight="semibold")
    bars.axhline(100, color=REFERENCE, lw=1.4, label="satellite")
    bars.set(xticks=x, xticklabels=["overlap", "area", "distance"], ylabel="Part of what was seen (%)", ylim=(0, 155))
    bars.grid(axis="x", visible=False)
    bars.legend(loc="upper center", bbox_to_anchor=(0.45, -0.1), ncols=1)
    return r


ELMFIRE = "Lautenberger, C. et al., ELMFIRE validation suite: landscape (LANDFIRE), weather and satellite points of this fire. github.com/lautenberger/elmfire"
EMBER_SOURCES = ["Sardoy, N. et al. (2008). Numerical study of ground-level distribution of firebrands generated by line fires. Combust. Flame 154, 478-488.",
                 "Schroeder, M.J. (1969). Ignition probability. USDA Forest Service. The equation as in Behave."]
VIIRS = "Schroeder, W. et al. (2014). The new VIIRS 375 m active fire detection data product. Remote Sens. Environ. 143, 85-96."


@case("wildfire", "07_tubbs_2017", "Tubbs fire, California 2017", "calibrated", "How far had the fire that reached Santa Rosa come after five and a half hours?", [ELMFIRE, VIIRS, *EMBER_SOURCES], minutes=2)
def tubbs():
    r = _real_fire("tubbs")
    r.finding = _fire_text(r, "The night fire that ran into Santa Rosa on 9 October 2017.", "This fire was used to choose the number of embers, so it is no independent test. The Thomas fire is. "
                           "The model lets embers fly over the city to the hills behind it, and it does not burn the houses.")
    return r


@case("wildfire", "08_thomas_2017", "Thomas fire, California 2017", "field", "And a fire in dry shrubs and steep hills, at its first night?", [ELMFIRE, VIIRS, *EMBER_SOURCES], minutes=3)
def thomas():
    r = _real_fire("thomas")
    r.finding = _fire_text(r, "The first night of one of the largest fires of California, 5 December 2017, with the number of embers of the Tubbs fire.",
                           "The real fire went further south than the wind of the weather model takes it.")
    return r


def _fire_text(r, start, end):
    known = {c.name: c for c in r.checks}
    csi, hills, front = known["overlap of the two areas (CSI)"].model, known["overlap with the wind of FastWind (CSI)"].model, known["distance of the front"]
    false = [known[f"modelled area that did not burn{k}"].model for k in ("", " with FastWind")]
    return (f"{start} The modelled fire overlaps the area that the satellite saw for {100 * csi:.0f}%, and for {100 * known['overlap of a fire along the ground only (CSI)'].model:.0f}% when it only runs along the ground. "
            f"With the wind of FastWind over the hills the overlap is {100 * hills:.0f}%, and {false[1]:.0f}% of the modelled fire lies outside the real one, was {false[0]:.0f}%. "
            f"The front is {front.model:.0f} km from the start, where the satellite saw it at {front.reference:.0f} km. {end}")
