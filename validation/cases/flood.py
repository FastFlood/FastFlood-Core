"""FastFlood: water waves, rivers at a steady flow, and ten real floods."""

import json
import os

import numpy as np
from rasterio.warp import transform

from ffval import Result, Skipped, case, example, raster
from ffval.model import run, tool
from ffval.paths import DATA, WORK
from ffval.plot import MODEL, REFERENCE, area, figure, legend_of, overlap

W, D = WORK / "flood", DATA / "flood"
G = 9.81
EVENTS = json.loads((D / "events.json").read_text(encoding="utf-8"))


@case("flood", "01_dam_break", "A dam that breaks", "analytical", "Does a wall of water run out at the right speed, over dry land and over water?",
      ["Ritter, A. (1892). Die Fortpflanzung der Wasserwellen. Z. Ver. Dtsch. Ing. 36, 947-954.",
       "Stoker, J.J. (1957). Water waves, Interscience. Also in SWASHES: Delestre, O. et al. (2013), Int. J. Numer. Methods Fluids 72, 269-300. doi:10.1002/fld.3741"], minutes=0.1)
def dam_break():
    n, cell, high, t = 1000, 1.0, 10.0, 25.0
    x = (np.arange(n) + 0.5) * cell - 500
    c = np.sqrt(G * high)
    r = Result()
    r.figure, axes = figure(2, height=3.0)
    for ax, low, name in zip(axes, (0.0, 1.0), ("Over dry land", "Over 1 m of water")):
        release = np.where(x < 0, high, low) * np.ones((5, 1))
        folder = W / f"dam_{low:g}"
        tool("SimulateDebrisFlow", cell, into=folder, dem=np.zeros((5, n)), release=release, material="water", manning=0, duration=t, frames=1, folder="frames", gpu="off")
        model = np.nan_to_num(raster.read(sorted((folder / "frames").glob("depth_*.tif"))[-1])[2])
        fan = (2 * c - x / t) ** 2 / (9 * G)
        if low == 0:
            exact = np.where(x < -c * t, high, np.where(x > 2 * c * t, 0, fan))
        else:                                                                            # Stoker: a plateau between the fan and a shock
            from scipy.optimize import brentq
            m = brentq(lambda h: 2 * (c - np.sqrt(G * h)) - (h - low) * np.sqrt(G * (h + low) / (2 * h * low)), low * 1.0001, high)
            u = 2 * (c - np.sqrt(G * m))
            shock = m * u / (m - low)
            exact = np.where(x < -c * t, high, np.where(x < (u - np.sqrt(G * m)) * t, fan, np.where(x < shock * t, m, low)))
            r.close("speed of the shock over water", x[np.where(model > (m + low) / 2)[0].max()] / t, shock, rel=0.03, unit="m/s")
        r.below(f"mean error of the depth, {name.lower()}", 100 * np.mean(np.abs(model - exact)[200:]) / high, 1.5, "%")
        ax.plot(x, exact, color=REFERENCE, lw=4, alpha=0.45, label="exact")
        ax.plot(x, model, color=MODEL, label="FastHazard")
        ax.set(title=f"{name}, after {t:g} s", xlabel="Distance from the dam (m)", ylabel="Depth (m)", xlim=(-300, 500))
    axes[0].legend()
    r.finding = "Both waves are right: the thin tongue over dry land and the steep wall over water." if r.status == "pass" else "The wave differs from the exact solution."
    return r


@case("flood", "02_river", "A river with a steady flow", "analytical", "How deep is a river that carries a known discharge?",
      ["Manning, R. (1891). On the flow of water in open channels and pipes. Trans. Inst. Civ. Eng. Ireland 20, 161-207.",
       "Van den Bout, B., Jetten, V.G., Van Westen, C.J. & Lombardo, L. (2023). A breakthrough in fast flood simulation. Environ. Model. Softw. 168, 105787. doi:10.1016/j.envsoft.2023.105787"], minutes=0.5)
def river():
    cell, width, slope, rough = 10, 20, 0.002, 0.04
    rows, columns = 400, 61
    dem = 100 - slope * cell * np.arange(rows)[:, None] + np.where(np.abs(np.arange(columns) - 30) <= width // 2, 0, 15.0)
    folder = W / "river"
    path = raster.write(folder / "dem.tif", dem, cell)
    floor = (width // 2 * 2 + 1) * cell
    flows, model = np.array([50.0, 200, 800]), []
    for q in flows:
        x, y = transform("EPSG:32631", "EPSG:4326", [500000 + 30.5 * cell], [5500000 - 2.5 * cell])
        (folder / "inflow.geojson").write_text(json.dumps({"type": "FeatureCollection", "features": [
            {"type": "Feature", "properties": {"discharge": q, "area": 500}, "geometry": {"type": "Point", "coordinates": [x[0], y[0]]}}]}))
        run("fastflood", "-sim", "-dem", path, "-rain", 0, "-inf", 0, "-dur", 24, "-man", rough, "-bcond", "inflow.geojson", "-whout", "depth.tif", folder=folder)
        depth = np.nan_to_num(raster.read(folder / "depth.tif"))[150:300, 21:40]
        model.append(np.median(depth))
    normal = (flows * rough / (floor * np.sqrt(slope))) ** 0.6
    model = np.array(model)
    r = Result()
    r.close("depth at 200 m³/s", model[1], normal[1], rel=0.15, unit="m")
    r.below("largest error of the depth, 50 to 800 m³/s", 100 * np.max(np.abs(model / normal - 1)), 20, "%")
    r.finding = "The fast method gives the depth of a steady river, over a wide range of discharges." if r.status == "pass" else \
        f"The fast method is {100 * np.mean(model / normal - 1):+.0f}% from the depth of a steady river on average."
    r.figure, ax = figure()
    q = np.linspace(20, 850, 100)
    ax.plot(q, (q * rough / (floor * np.sqrt(slope))) ** 0.6, color=REFERENCE, label="exact (Manning)")
    ax.plot(flows, model, "o", color=MODEL, label="FastFlood")
    ax.set(xlabel="Discharge (m³/s)", ylabel="Depth (m)", title="Straight river, 210 m wide")
    ax.legend()
    return r


def _event(name):
    """One flood with the automatic set-up of FastFlood, against the observed extent. Needs a key, for the elevation and the discharges of the area."""
    e = EVENTS[name]
    key = os.environ.get("FASTHAZARD_KEY")
    seen = raster.read(D / name / "observed.tif")
    r = Result()
    r.figure, ax = figure(height=4.2)
    r.info("overlap (CSI) in the global validation, as it comes", e["csi_oob"])
    r.info("overlap (CSI) in the global validation, calibrated", e["csi"])
    r.info("observed flooded area", e["obs_km2"], unit="km²")
    box = e["extent"]
    place = [box["ulx"], box["brx"], box["bry"], box["uly"]]
    shape = 1 / np.cos(np.radians((box["uly"] + box["bry"]) / 2))
    ax.set(aspect=shape, xticks=[], yticks=[])
    ax.grid(False)
    ax.spines[:].set_visible(False)
    options = ["-key", key or example.KEY, "-sim", "-autohazard", box["ulx"], box["uly"], box["brx"], box["bry"], e["processes"], int(e["rp"]), e["resolution"], "-nochanwh", "-reachslope", 1,
               "-whout", "depth.tif"]
    if not key:
        example.command("fastflood", options, W / name)
        area(ax, seen == 1, REFERENCE, extent=place, aspect=shape)
        legend_of(ax, {"observed flood": REFERENCE})
        r.finding = (f"Not run here: set FASTHAZARD_KEY to let FastFlood download the terrain and the discharges. In the global validation of FastFlood this flood scored a CSI of {e['csi_oob']:.2f} "
                     f"as it comes and {e['csi']:.2f} after calibration. The map shows the observed flood.")
        raise Skipped(r)
    run("fastflood", *options, folder=W / name)
    model = np.nan_to_num(raster.like(W / name / "depth.tif", D / name / "observed.tif")) > 0.25
    looked = np.isfinite(seen)
    if (~looked).mean() < 0.01:                                                          # no record of where the satellite looked: score within 1 km of the flood
        from scipy.ndimage import distance_transform_edt
        km = (box["uly"] - box["bry"]) * 111.2 / seen.shape[0]
        looked = distance_transform_edt(seen != 1) * km <= 1
    o, m = (seen == 1) & looked, model & looked
    csi = np.sum(o & m) / np.sum(o | m)
    r.above("overlap (CSI) of this run", csi, 0.5)
    r.info("part of the observed flood that was found", np.sum(o & m) / np.sum(o))
    r.finding = f"FastFlood without calibration overlaps the observed flood with a CSI of {csi:.2f}. This simple score has no river mask, so it lies below the {e['csi_oob']:.2f} of the global validation."
    overlap(ax, m, o, extent=place, aspect=shape)
    return r


CATALOGUE = "FastFlood global validation (281 floods), fastflood.org. The settings and scores of this event come from there."
for number, (key, question) in enumerate({
    "IA_Flood_2010_A": "River flood: did FastFlood fill the right part of the valley in Iowa?",
    "KZ_4": "River flood: the Ishim at Petropavl, the largest flood there in 80 years. Where did it go?",
    "CAN_3": "River flood: spring melt on the Saint John River in Canada. Is the wide valley right?",
    "Australia_8": "River flood: Rockhampton on the Fitzroy, a flat delta. Does the water spread as seen?",
    "XaiXai_2026": "River flood: the lower Limpopo at Xai-Xai, a wide plain. How far does it reach?",
    "Netherlands_2021": "Flash flood: the Geul at Valkenburg, a small steep river in a town. Is the narrow flood right?",
    "Lee_2011_C": "Flash and river flood: tropical storm Lee in Pennsylvania. Do both kinds of water add up?",
    "PuertoRico_2": "Flash flood: hurricane Maria on Puerto Rico. Is the coastal plain flooded as seen?",
    "WV_Flood_2016": "Flash flood: West Virginia, narrow mountain valleys. Is the valley floor under water?",
    "Vietnam_Kajiki_2": "Flash and river flood: storm Kajiki in Vietnam. Is the river plain right?"}.items(), 3):
    e = EVENTS[key]
    case("flood", f"{number:02d}_{key.lower()}", f"{e['title']}, {e['date'][:4]}", "field", question, [CATALOGUE, f"Observed extent: {e['provider']}."], minutes=2)(lambda key=key: _event(key))
