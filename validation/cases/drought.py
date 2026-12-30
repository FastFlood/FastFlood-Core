"""FastDrought: the drought index, its return periods, and drought in a warmer climate."""

import csv

import numpy as np
import pandas as pd
import rasterio
from scipy.stats import norm

from ffval import Result, case, raster
from ffval.model import run
from ffval.paths import DATA, WORK
from ffval.plot import GREY, MODEL, REFERENCE, SECOND, figure

W, D = WORK / "drought", DATA / "drought"
SPEI = ("Vicente-Serrano, S.M., Beguería, S. & López-Moreno, J.I. (2010). A multiscalar drought index sensitive to global warming: the standardized precipitation "
        "evapotranspiration index. J. Climate 23, 1696-1718. doi:10.1175/2009JCLI2909.1")
RECORDS = "Beguería, S. & Vicente-Serrano, S.M., R package SPEI: the monthly water balance of 11 cities from 1900, and the weather of Wichita, Kansas, from 1980."


def fit(balance):
    """The log-logistic distribution of a series (location, scale, shape) from its L-moments, as the R package SPEI does."""
    x = np.sort(balance)
    n = len(x)
    i = np.arange(1, n + 1)
    b0, b1, b2 = x.mean(), np.sum((i - 1) / (n - 1) * x) / n, np.sum((i - 1) * (i - 2) / ((n - 1) * (n - 2)) * x) / n
    l2, shape = 2 * b1 - b0, -(6 * b2 - 6 * b1 + b0) / (2 * b1 - b0)
    scale = l2 * np.sinc(shape)
    return b0 - scale * (1 / shape - np.pi / np.sin(shape * np.pi)), scale, shape


def index(balance, p):
    location, scale, shape = p
    odds = np.maximum(1 - shape * (np.asarray(balance, float) - location) / scale, 1e-9) ** (1 / shape)
    return norm.ppf(np.clip(1 / (1 + odds), 1e-9, 1 - 1e-9))


def as_used(p):
    """The same distribution as alpha, beta and gamma of FastDrought, which can only lean to the wet side."""
    location, scale, shape = p
    shape = min(shape, -0.05)
    return -scale / shape, -1 / shape, location + scale / shape


def monthly_index(balance, month):
    out = np.full(len(balance), np.nan)
    for m in range(1, 13):
        pick = (month == m) & np.isfinite(balance)
        out[pick] = index(balance[pick], fit(balance[pick]))
    return out


def droughts(name, events, distribution, **options):
    """FastDrought for a list of events, each a table of 12 months with rain, evaporation and index. Returns its table, a row per event."""
    folder = W / name
    dem = raster.write(folder / "dem.tif", np.full((4, 4), 10.0), 1000)
    with rasterio.open(dem) as f:
        profile = {**f.profile, "count": 48}
    for k, e in enumerate(events, 1):
        with rasterio.open(folder / f"event_{k:02d}_cog.tif", "w", **profile) as f:
            for m in range(12):
                for b, v in enumerate((e["rain"][m], e["evaporation"][m], e["rain"][m] - e["evaporation"][m], e["index"][m])):
                    f.write(np.full((4, 4), v, "float32"), 4 * m + b + 1)
    given = [x for k, v in options.items() for x in (f"-{k}", v)]
    run("fastdrought", "-sim", "-dem", "dem.tif", "-events_dir", ".", "-events", len(events), "-alpha", distribution[0], "-beta", distribution[1], "-gamma", distribution[2],
        "-sm", 0.25, *given, "-speiout", "spei.tif", "-tableout", "events.csv", folder=folder)
    with open(folder / "events.csv", encoding="utf-8") as f:
        t = pd.DataFrame([{k: float(v) for k, v in row.items()} for row in csv.DictReader(f)])
    t.attrs["level"] = raster.read(folder / "spei.tif")[1, 1]
    return t


@case("drought", "01_dry_becomes_drier", "Less rain in a dry month", "reference", "What does 20 mm less rain do to a month that was dry already?", [SPEI])
def dry_becomes_drier():
    p = (120.0, 4.0, -170.0)                                                              # alpha, beta, gamma
    start = np.linspace(-2.4, -1.05, 10)
    odds = norm.cdf(start) / norm.sf(start)
    before = p[2] + p[0] * odds ** (1 / p[1])
    events = [{"rain": np.full(12, 100.0), "evaporation": np.full(12, 100 - b), "index": np.full(12, s)} for b, s in zip(before, start)]
    model = droughts("drier", events, p, rainmult=0.8)["Scenario_Peak_SPEI"].to_numpy()
    exact = np.maximum(norm.ppf(1 / (1 + (p[0] / (before - 20 - p[2])) ** p[1])), -3)
    r = Result()
    r.below("largest difference of the index", np.max(np.abs(model - exact)), 0.05)
    r.finding = "The index moves along the fitted distribution, as in the definition of the SPEI. A dry month falls faster than a normal one." if r.status == "pass" else \
        "The index does not move along the fitted distribution as it should."
    r.figure, ax = figure()
    ax.plot(start, start, color=GREY, lw=1, ls="--", label="no change")
    ax.plot(start, exact, color=REFERENCE, label="exact")
    ax.plot(start, model, "o", color=MODEL, label="FastHazard")
    ax.set(xlabel="Drought index before (SPEI)", ylabel="With 20% less rain")
    ax.legend()
    return r


@case("drought", "02_once_in_fifty_years", "The drought of once in 50 years", "field", "Is the driest month of 50 years as extreme as in a century of records?", [SPEI, RECORDS])
def once_in_fifty_years():
    event = {"rain": np.full(12, 100.0), "evaporation": np.full(12, 150.0), "index": np.full(12, -1.5)}
    model = droughts("level", [event], (120, 4, -170)).attrs["level"]
    table = pd.read_csv(D / "balance.csv")
    months = np.tile(np.arange(1, 13), len(table) // 12)
    levels, lines = {}, {}
    for city in table:
        yearly = monthly_index(table[city].to_numpy(), months).reshape(-1, 12).min(1)
        yearly = np.sort(yearly[np.isfinite(yearly)])
        years = (len(yearly) + 1) / np.arange(1, len(yearly) + 1)
        lines[city] = years, yearly
        levels[city] = np.interp(np.log(50), np.log(years[::-1]), yearly[::-1])
    seen = np.array(list(levels.values()))
    r = Result()
    r.close("index of once in 50 years", model, np.mean(seen), abs=0.3)
    r.info("lowest of the 11 cities", seen.min())
    r.info("highest of the 11 cities", seen.max())
    r.finding = ("The model reads the index of a return period from the normal distribution, with six independent months in a year. " +
                 ("Over 108 years in 11 cities on five continents that comes out close to the records." if r.checks[0].ok else
                  f"Over 108 years in 11 cities the records give {np.mean(seen):.1f}, the model {model:.1f}."))
    r.figure, ax = figure()
    for i, (years, yearly) in enumerate(lines.values()):
        ax.plot(years, yearly, color=REFERENCE, lw=0.9, alpha=0.5, label="11 cities, 1900 to 2007" if i == 0 else None)
    x = np.geomspace(2, 100, 50)
    ax.plot(x, norm.ppf(1 - (1 - 1 / x) ** (1 / 6)), color=MODEL, label="the rule of FastHazard")
    ax.plot(50, model, "o", color=MODEL, ms=8)
    ax.set(xscale="log", xlabel="Return period (years)", ylabel="Driest month of the year (SPEI)", xticks=[2, 5, 10, 20, 50, 100], xticklabels=[2, 5, 10, 20, 50, 100], xlim=(1.5, 110), ylim=(-3.6, -0.8))
    ax.legend()
    return r


def _wichita():
    """The weather of Wichita with evaporation by Thornthwaite (1948) and the monthly index."""
    t = pd.read_csv(D / "wichita.csv")
    mean = t.groupby("month").tmed.mean().clip(lower=0)
    heat = np.sum((mean / 5) ** 1.514)
    power = 6.75e-7 * heat ** 3 - 7.71e-5 * heat ** 2 + 1.792e-2 * heat + 0.49239
    declination = 0.409 * np.sin(2 * np.pi * (30.4 * t.month - 15) / 365 - 1.39)
    hours = 24 / np.pi * np.arccos(-np.tan(np.radians(37.65)) * np.tan(declination))
    t["evaporation"] = 16 * hours / 12 * (10 * t.tmed.clip(lower=0) / heat) ** power
    t["balance"] = t.prcp - t.evaporation
    t["index"] = monthly_index(t.balance.to_numpy(), t.month.to_numpy())
    return t


@case("drought", "03_kansas_2011", "Kansas in the drought of 2011", "field", "Does the model count the length and the size of a real drought right?", [SPEI, RECORDS])
def kansas():
    t = _wichita()
    years = [2011, 2006, 1988, 1981, 2008]
    events, dry = [], []
    for y in years:
        end = t.index[(t.year == y) & (t.month == 10)][0]
        e = t.loc[end - 11:end]                                                           # the twelve months to October, where the record ends in 2011
        events.append({"rain": e.prcp.to_numpy(), "evaporation": e.evaporation.to_numpy(), "index": e["index"].to_numpy()})
        low = e["index"].to_numpy() < 0
        dry.append((e["index"].min(), -e.balance.to_numpy()[low & (e.balance.to_numpy() < 0)].sum()))
    model = droughts("kansas", events, as_used(fit(t.balance.dropna().to_numpy())))
    peak, lack = np.array(dry).T
    r = Result()
    r.below("largest difference of the driest month", np.max(np.abs(model.Baseline_Peak_SPEI - np.maximum(peak, -3))), 0.1)
    r.close("lack of water in 2011", model.Baseline_Deficit_mm[0], lack[0], rel=0.25, unit="mm")
    r.info("months in drought in 2011", model.Baseline_Duration_Months[0])
    r.finding = "The hot summer of 2011 stands out, with the driest month and the lack of water that the station recorded." if r.status == "pass" else \
        "The driest month is right. The lack of water is counted in another way than in the station record." if r.checks[0].ok else "The model finds another size of these droughts than the station record."
    r.figure, axes = figure(2, height=3.0)
    axes[0].bar(np.arange(-1, 11), events[0]["index"], color=[REFERENCE if v < 0 else SECOND for v in events[0]["index"]])
    axes[0].set(title="Wichita, to October 2011", ylabel="SPEI", xticks=[-1, 2, 5, 8], xticklabels=["Nov", "Feb", "May", "Aug"])
    x = np.arange(len(years))
    axes[1].bar(x - 0.18, lack, 0.34, color=REFERENCE, label="station")
    axes[1].bar(x + 0.18, model.Baseline_Deficit_mm, 0.34, color=MODEL, label="FastHazard")
    axes[1].set(xticks=x, xticklabels=years, ylabel="Lack of water (mm)")
    axes[1].legend()
    return r


@case("drought", "04_warming", "The same drought, two degrees warmer", "reference", "How much more water does warmer air take?",
      ["Scheff, J. & Frierson, D.M.W. (2014). Scaling potential evapotranspiration with greenhouse warming. J. Climate 27, 1539-1558. doi:10.1175/JCLI-D-13-00233.1", RECORDS])
def warming():
    t = _wichita()
    e = t.tail(12)
    warm, need = np.array([1.0, 2, 3, 4]), e.evaporation.to_numpy()
    event = {"rain": np.zeros(12), "evaporation": np.maximum(need, 10), "index": np.full(12, -1.5)}     # no rain: the lack of water is the evaporation
    lack = [droughts("warm", [event], as_used(fit(t.balance.dropna().to_numpy())), deltatt=w).iloc[0] for w in warm]
    rate = np.array([100 * (row.Scenario_Deficit_mm / row.Baseline_Deficit_mm - 1) for row in lack]) / warm
    r = Result()
    r.between("more evaporation per degree of warming", rate.mean(), 1.5, 4, "%")
    r.finding = (f"FastDrought lets the evaporation grow by {rate.mean():.1f}% per degree. " +
                 ("That is within the range of the climate models." if r.status == "pass" else
                  "Climate models find 1.5 to 4%, because the air also gets moister when it warms. Droughts of the future come out somewhat too severe."))
    r.figure, ax = figure()
    ax.fill_between(np.r_[0, warm], np.r_[0, 1.5 * warm], np.r_[0, 4 * warm], color=REFERENCE, alpha=0.25, lw=0, label="climate models")
    ax.plot(np.r_[0, warm], np.r_[0, rate * warm], "o-", color=MODEL, label="FastHazard")
    ax.set(xlabel="Warming (°C)", ylabel="More evaporation (%)")
    ax.legend()
    return r
