"""FastHeat: radiation, shade and the heat that a person feels."""

import json

import numpy as np
import pandas as pd

from ffval import Result, case, raster
from ffval.model import tool
from ffval.paths import DATA, WORK
from ffval.plot import (
    HEAT,
    MODEL,
    REFERENCE,
    SECOND,
    colorbar,
    figure,
    image,
    one_to_one,
)

W, D = WORK / "heat", DATA / "heat"
SOLWEIG = ["Lindberg, F., Holmer, B. & Thorsson, S. (2008). SOLWEIG 1.0: modelling spatial variations of 3D radiant fluxes and mean radiant temperature in complex urban settings. "
           "Int. J. Biometeorol. 52, 697-713. doi:10.1007/s00484-008-0162-7",
           "Lindberg, F. & Grimmond, C.S.B. (2011). The influence of vegetation and building morphology on shadow patterns and mean radiant temperatures in urban areas. "
           "Theor. Appl. Climatol. 105, 311-323. doi:10.1007/s00704-010-0382-8"]


@case("heat", "01_utci", "UTCI, the temperature that a person feels", "reference", "Is the heat index computed as it was defined?",
      ["Bröde, P. et al. (2012). Deriving the operational procedure for the Universal Thermal Climate Index (UTCI). Int. J. Biometeorol. 56, 481-494. doi:10.1007/s00484-011-0454-1",
       "Tartarini, F. & Schiavon, S. (2020). pythermalcomfort. SoftwareX 12, 100578, with its table of test values."])
def utci():
    t = pd.read_csv(D / "utci.csv")
    maps = {f"{k}_map": np.tile(t[k].to_numpy(float), (4, 1)) for k in ("temperature", "tmrt", "humidity", "wind")}
    model = tool("UTCI", into=W / "utci", **maps)["utci"][1]
    r = Result()
    r.below("largest difference", np.max(np.abs(model - t.utci)), 0.2, "°C")
    r.finding = "The index follows the official formula, in heat, in cold and in wind." if r.status == "pass" else "The index differs from the official formula."
    r.figure, ax = figure()
    one_to_one(ax, t.utci, model, "UTCI (°C)", s=30)
    return r


@case("heat", "02_canyon_sky", "The sky seen from a street", "analytical", "How much sky is left between two rows of houses?",
      ["Oke, T.R. (1987). Boundary layer climates, 2nd ed., Routledge: weighted for radiation, the sky view factor in the middle of a long street is cos(arctan(2H/W)).",
       "Zakšek, K., Oštir, K. & Kokalj, Ž. (2011). Sky-view factor as a relief visualization technique. Remote Sens. 3, 398-415: the part of the sky dome that is visible."])
def canyon_sky():
    ratios = np.array([0.25, 0.5, 1, 1.5, 2, 3])
    model, width = [], 20
    for h in ratios * width:
        height = np.zeros((121, 81))
        height[:, :30] = height[:, 50:] = h
        svf = tool("SkyViewFactor", into=W / "canyon", dem=height, radius=400, directions=64)["svf"]
        model.append(svf[60, 39:41].mean())

    def part_of_sky(q, weighted):
        a = np.linspace(0, np.pi, 721)[:-1]                              # directions along and across the street
        horizon = np.arctan(2 * np.asarray(q)[:, None] * np.sin(a))
        return np.mean(np.cos(horizon) ** 2 if weighted else 1 - np.sin(horizon), axis=1)
    model = np.array(model)
    r = Result()
    r.below("largest difference with the visible part of the sky", np.max(np.abs(model - part_of_sky(ratios, False))), 0.05)
    r.info("largest difference with the factor weighted for radiation", np.max(np.abs(model - part_of_sky(ratios, True))))
    r.finding = ("FastHazard gives the part of the sky dome that can be seen, and that part is right. Heat models often use another sky view factor, "
                 "weighted for the radiation on flat ground. That one is up to 0.2 higher in streets.")
    r.figure, ax = figure()
    x = np.linspace(0.01, 3.2, 100)
    ax.plot(x, part_of_sky(x, False), color=REFERENCE, label="visible part of the sky (exact)")
    ax.plot(x, part_of_sky(x, True), color=SECOND, ls="--", label="weighted for radiation (exact)")
    ax.plot(ratios, model, "o", color=MODEL, label="FastHazard")
    ax.set(xlabel="Height of the houses / width of the street", ylabel="Sky view factor", ylim=(0, 1))
    ax.legend()
    return r


@case("heat", "03_shadow", "The length of a shadow at noon", "analytical", "Is the sun in the right place, in summer and in winter?",
      ["The height of the sun at noon is 90° minus the latitude plus its declination: +23.44° on 21 June, 0° at the equinox, -23.44° on 21 December."])
def shadow():
    latitude, tall = 49.65, 20
    exact, model, days = [], [], {"2026-06-21": 23.44, "2026-09-23": 0.0, "2026-12-21": -23.44}
    height = np.zeros((200, 90))
    height[140:150, 30:60] = tall                       # a block of 20 m, with its north side at row 140
    for day, declination in days.items():
        exact.append(tall / np.tan(np.radians(90 - latitude + declination)))
        s = tool("Shadow", into=W / "shadow", dem=height, date=day, time="12:00")["shadow"]
        model.append(np.sum(s[:140, 45] < 0.5))
    r = Result()
    for day, m, e in zip(("21 June", "23 September", "21 December"), model, exact):
        r.close(f"length on {day}", m, e, abs=max(1.5, 0.05 * e), unit="m")
    r.finding = "Shadows have the right length in all seasons." if r.status == "pass" else "The length of the shadow is off in some seasons."
    r.figure, ax = figure()
    x = np.arange(3)
    ax.bar(x - 0.18, exact, 0.34, color=REFERENCE, label="exact")
    ax.bar(x + 0.18, model, 0.34, color=MODEL, label="FastHazard")
    ax.set(xticks=x, xticklabels=["21 June", "23 September", "21 December"], ylabel="Shadow of a 20 m block (m)")
    ax.legend()
    return r


def _sun_height(latitude, longitude, time):
    """The height of the sun in degrees (Spencer 1971); time in central European standard time."""
    g = 2 * np.pi * (time.dayofyear - 1 + (time.hour - 12) / 24) / 365
    declination = 0.006918 - 0.399912 * np.cos(g) + 0.070257 * np.sin(g) - 0.006758 * np.cos(2 * g) + 0.000907 * np.sin(2 * g)
    equation = 229.18 * (0.000075 + 0.001868 * np.cos(g) - 0.032077 * np.sin(g) - 0.014615 * np.cos(2 * g) - 0.040849 * np.sin(2 * g))
    angle = np.radians((time.hour + time.minute / 60 - 1 + longitude / 15 + equation / 60 - 12) * 15)
    p = np.radians(latitude)
    return np.degrees(np.arcsin(np.sin(p) * np.sin(declination) + np.cos(p) * np.cos(declination) * np.cos(angle)))


def _gothenburg(site, limit):
    """The radiant temperature at a measuring station through the day: FastHazard with the city model and the weather of those days."""
    surface, trees = D / site / "surface.tif", D / site / "trees.tif"
    x, y = json.loads((D / "gothenburg" / "sites.json").read_text())[site]
    xs, ys = raster.grid(surface)
    at = np.abs(ys - y).argmin(), np.abs(xs - x).argmin()
    svf = tool("SkyViewFactor", into=W / site / "sky", dem=surface, vegetation=trees, radius=150, directions=32)["svf"]
    t = pd.read_csv(D / "gothenburg" / "weather.csv", parse_dates=["time"])
    t = t[(t.site == site) & t.tmrt.notna() & (t["global"] > 20)].copy()
    out, noon = [], None
    for row in t.itertuples():
        middle = row.time - pd.Timedelta(minutes=30)                 # the values are means over the hour before
        sun = _sun_height(57.7, 11.97, middle)
        lit = tool("Shadow", into=W / site / "shade", dem=surface, vegetation=trees, date=middle.strftime("%Y-%m-%d"), time=middle.strftime("%H:%M"), utc_offset=1)["shadow"]
        part = float(lit[at])
        m = tool("MeanRadiantTemperature", into=W / site / "tmrt", temperature=row.temperature, humidity=row.humidity, svf_map=svf, sunlit_map=lit,
                 direct=row.direct, diffuse=row.diffuse, sun_elevation=round(float(sun), 3))["tmrt"]
        out.append((m[at], part))
        if noon is None or row.direct > noon[0]:
            noon = (row.direct, m, middle)
    t["model"], t["sunlit"] = zip(*out)
    error = t.model - t.tmrt
    r = Result()
    r.below("typical error (RMSE)", np.sqrt(np.mean(error ** 2)), limit, "°C")
    r.between("bias", np.mean(error), -5, 5, "°C")
    r.above("correlation over the hours", np.corrcoef(t.model, t.tmrt)[0, 1], 0.8)
    r.info("hours measured", len(t))
    r.figure, axes = figure(2, height=3.3)
    m = image(axes[0], noon[1], f"Radiant temperature, {noon[2]:%d %b %Y %H:%M}", cmap=HEAT)
    axes[0].plot(at[1], at[0], "o", mfc="white", mec=REFERENCE, ms=6)
    colorbar(m, axes[0], "°C")
    start = 0
    ticks = []
    for i, (day, g) in enumerate(t.groupby(t.time.dt.date)):
        h = start + np.arange(len(g))
        axes[1].plot(h, g.tmrt, "o-", color=REFERENCE, ms=4, label="measured" if i == 0 else None)
        axes[1].plot(h, g.model, "o-", color=MODEL, ms=4, label="FastHazard" if i == 0 else None)
        ticks.append((h.mean(), day.strftime("%d %b %Y")))
        start = h[-1] + 2
    axes[1].set(ylabel="Mean radiant temperature (°C)", xticks=[a for a, _ in ticks], xticklabels=[b for _, b in ticks])
    axes[1].legend()
    return r


def _tell(r, place, solweig):
    rmse, bias = r.checks[0].model, r.checks[1].model
    return f"{place} The typical error is {rmse:.1f} °C (bias {bias:+.1f} °C). The research model SOLWEIG reports {solweig} °C for these stations."


@case("heat", "04_square", "A square in Gothenburg", "field", "Is the radiant heat on a paved square right through the day?", SOLWEIG, minutes=0.3)
def square():
    r = _gothenburg("gustav_adolfs", 8)
    r.finding = _tell(r, "Gustav Adolfs torg, three days in October, July and August.", "3 to 7")
    return r


@case("heat", "05_campus", "Between buildings and trees", "field", "And at a place that lies in the shade for half of the day?", SOLWEIG[1:], minutes=0.3)
def campus():
    r = _gothenburg("gvc", 8)
    r.finding = _tell(r, "The Geoscience Centre in Gothenburg, three hot days in July 2010.", "3 to 7")
    return r


@case("heat", "06_courtyard", "A dark courtyard", "field", "And in a courtyard where the autumn sun does not reach the ground?", SOLWEIG[:1], minutes=0.2)
def courtyard():
    r = _gothenburg("kronenhuset", 8)
    r.finding = _tell(r, "Kronhuset courtyard, one clear day in October.", "3 to 7")
    return r
