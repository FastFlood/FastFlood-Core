"""FastTsunami: the earthquake, the wave over the ocean, and the run-up on the coast."""


import json

import numpy as np
import pandas as pd
from rasterio.warp import transform

from ffval import Result, case, raster
from ffval.model import run, tool
from ffval.paths import DATA, WORK
from ffval.plot import GREY, MODEL, REFERENCE, colorbar, figure, image, one_to_one

W, D = WORK / "tsunami", DATA / "tsunami"
G = 9.81
NTHMP = "NTHMP tsunami benchmark problems (Synolakis et al. 2008, Pure Appl. Geophys. 165, 2197-2228). github.com/rjleveque/nthmp-benchmark-problems"


def tsunami(name, dem, minutes, *options, frames=None):
    """FastTsunami with a sea bed that is in the elevation model already. Returns the maps by name."""
    folder = W / name
    outputs = {"wave": "-waveout", "land": "-inunout", "arrival": "-arrivalout", "ground": "-dout"}
    more = ("-historyout", "frames", "-framedt", frames) if frames else ()
    run("fasttsunami", "-dem", dem, *options, "-duration", minutes, *more, *(x for k, o in outputs.items() for x in (o, f"{k}.tif")), folder=folder)
    return {k: raster.read(folder / f"{k}.tif") for k in outputs}


@case("tsunami", "01_beach", "A wave that runs up a beach", "laboratory", "How high does a wave climb on a plain beach?",
      ["Synolakis, C.E. (1987). The runup of solitary waves. J. Fluid Mech. 185, 523-545. doi:10.1017/S002211208700329X", NTHMP], minutes=1)
def beach():
    lab = pd.read_csv(D / "beach" / "lab.csv")
    depth, cell, slope = 10.0, 1.0, 1 / 19.85
    heights, model = np.array([0.006, 0.0125, 0.0185, 0.04, 0.09]), []
    x = np.arange(-160, 700, cell) + cell / 2
    bed = np.where(x < depth / slope, -x * slope, -depth)
    for h in heights:
        k = np.sqrt(0.75 * h) / depth
        middle = depth / slope + min(np.arccosh(np.sqrt(20)) / k, 300)
        hump = 2 * h * depth / np.cosh(k * (x - middle)) ** 2                            # it splits into two waves of half the height, one to the beach
        dem = raster.write(W / "beach" / "dem.tif", np.tile(bed, (5, 1)), cell)
        raster.write(W / "beach" / "hump.tif", np.tile(hump, (5, 1)), cell)
        seconds = (middle + depth / slope) / np.sqrt(G * depth) + 6 * depth / slope / np.sqrt(G * depth)
        land = tsunami("beach", dem, seconds / 60, "-bathy", "dem.tif", "-displacement", "hump.tif", "-nokajiura", "-nest", "off", "-manning", 0.005, "-mindepth", 0, "-blend", 0)["land"][2]
        model.append(-x[np.where(np.nan_to_num(land) > 0.001 * depth)[0].min()] * slope / depth)
    model = np.array(model)
    curve = lambda h: np.exp(np.polyval(np.polyfit(np.log(lab.height), np.log(lab.runup), 3), np.log(h)))     # noqa: E731
    r = Result()
    r.below("mean difference with the laboratory", 100 * np.mean(np.abs(model / curve(heights) - 1)), 20, "%")
    r.close("wave of 1.85% of the depth", model[2], curve(0.0185), rel=0.15)
    r.finding = "The run-up is close to the laboratory, for small waves and for waves that break." if r.status == "pass" else \
        f"The run-up is {100 * np.mean(model / curve(heights) - 1):+.0f}% from the laboratory on average."
    r.figure, ax = figure()
    ax.loglog(lab.height, lab.runup, "o", color=REFERENCE, ms=4, alpha=0.7, label="laboratory (Synolakis 1987)")
    ax.loglog(heights, model, "s-", color=MODEL, ms=6, label="FastHazard")
    ax.set(xlabel="Height of the wave / depth of the sea", ylabel="Height on the beach / depth")
    ax.legend()
    return r


@case("tsunami", "02_island", "A wave around an island", "laboratory", "Does the wave bend around an island and hit it from behind as well?",
      ["Briggs, M.J. et al. (1995). Laboratory experiments of tsunami runup on a circular island. Pure Appl. Geophys. 144, 569-593. doi:10.1007/BF00874384", NTHMP], minutes=1)
def island():
    lab = pd.read_csv(D / "island" / "lab.csv")
    scale, cell = 100, 10.0                                                              # the basin of 26 by 30 m, a hundred times larger
    depth, h = 0.32 * scale, 0.045
    nx, ny = 330, 276
    x, y = (np.arange(nx) + 0.5) * cell - 1700, 1380 - (np.arange(ny) + 0.5) * cell
    away = np.hypot(*np.meshgrid(x, y))
    bed = np.clip((3.6 * scale - away) / 4, 0, 0.625 * scale) - depth
    k = np.sqrt(0.75 * h) / depth
    dem = raster.write(W / "island" / "dem.tif", bed, cell)
    raster.write(W / "island" / "hump.tif", np.tile(2 * h * depth / np.cosh(k * (x + 1000)) ** 2, (ny, 1)), cell)
    out = tsunami("island", dem, 3.2, "-bathy", "dem.tif", "-displacement", "hump.tif", "-nokajiura", "-nest", "off", "-manning", 0.01, "-mindepth", 0, "-blend", 0)
    lab = lab[lab.height == h].sort_values("angle")
    wet, px, py = np.nan_to_num(out["land"]) > 0.02, *np.meshgrid(x, y)
    turned = (np.degrees(np.arctan2(py, px)) + 90) % 360                                 # in the laboratory 270 is the side of the wave maker, here the west
    model = []
    for a in lab.angle:
        near = np.abs((turned - a + 180) % 360 - 180) < 6
        model.append(np.max((bed)[wet & near & (bed > 0)], initial=0) / depth)
    seen, model = lab.runup.to_numpy() / 0.32, np.array(model)
    back = (lab.angle > 80) & (lab.angle < 100)
    r = Result()
    r.close("highest run-up at the front, over the depth", model.max(), seen.max(), rel=0.25)
    r.close("run-up at the back", model[back].max(), seen[back].max(), rel=0.4)
    r.below("mean difference around the island", 100 * np.mean(np.abs(model - seen)) / seen.mean(), 30, "%")
    r.finding = ("The wave bends around the island and its two halves meet at the back. " + ("The heights around the island are close to the laboratory." if r.status == "pass" else
                 "The heights on the slopes differ from the laboratory in places: the cells of 10 cm in the basin are coarse for a run-up of 2 to 3 cm."))
    r.figure, axes = figure(2, height=3.2)
    m = image(axes[0], np.where(bed > 0, np.nan, out["wave"] / depth), "Highest wave / depth", extent=[x[0] / scale, x[-1] / scale, y[-1] / scale, y[0] / scale], vmin=0, vmax=0.09)
    colorbar(m, axes[0], "")
    axes[1].plot(lab.angle, seen, "o", color=REFERENCE, label="laboratory")
    axes[1].plot(lab.angle, model, "s-", color=MODEL, ms=4, label="FastHazard")
    axes[1].set(xlabel="Place on the island (270: front, 90: back)", ylabel="Run-up / depth", ylim=(0, None), xticks=[0, 90, 180, 270, 360])
    axes[1].legend()
    return r


@case("tsunami", "03_earthquake_source", "The sea floor after an earthquake", "analytical", "Does the sea floor rise and sink as the theory of faults says?",
      ["Okada, Y. (1985). Surface deformation due to shear and tensile faults in a half-space. Bull. Seismol. Soc. Am. 75, 1135-1154: table 2, case 2."])
def earthquake_source():
    # the check of Okada, in km: the point (2, 3) from the corner of a fault of 3 by 2, its lower edge at 4 deep, dip 70
    long, wide, low, dip, slip, scale = 3.0, 2.0, 4.0, np.radians(70), 10.0, 20.0
    n, cell = 201, 1000.0
    x0, y0 = 500000 - n / 2 * cell, 4000000 + n / 2 * cell
    dem = raster.write(W / "okada" / "dem.tif", np.full((n, n), -4000.0), cell, x0=x0, y1=y0, crs="EPSG:32654")
    # the fault strikes to the east: x along it, y up the dip to the north, so the fault goes down to the south
    lon, lat = transform("EPSG:32654", "EPSG:4326", [500000.0], [4000000.0])
    values = {}
    for name, rake in (("strike", 0), ("dip", 90)):
        out = tool("TsunamiSource", into=W / "okada" / name, dem=dem, lon=lon[0], lat=lat[0], mw=8, strike=90, dip=70, rake=rake, depth=(low - wide / 2 * np.sin(dip)) * scale,
                   length=long * scale, width=wide * scale, slip=slip, smooth=False)["floor_change"]
        # the corner of Okada is the lower end of the fault in the west
        east = (2 - long / 2) * scale * 1000
        north = (3 - wide / 2 * np.cos(dip)) * scale * 1000
        c, w = (500000 + east - x0) / cell - 0.5, (y0 - 4000000 - north) / cell - 0.5
        from scipy.ndimage import map_coordinates
        values[name] = float(map_coordinates(out, [[w], [c]], order=1)[0]) / slip
        section = out[:, n // 2] if name == "dip" else None
    r = Result()
    r.close("rise by sideways slip, part of the slip", values["strike"], -2.747e-3, abs=0.0006)
    r.close("rise by upward slip, part of the slip", values["dip"], -3.564e-2, abs=0.002)
    r.finding = "The rise and fall of the sea floor agree with the published check values." if r.status == "pass" else "The change of the sea floor differs from the published check values."
    r.figure, ax = figure()
    ax.plot((np.arange(n) - n // 2) * cell / 1000, section[::-1], color=MODEL)
    ax.plot(north / 1000, -3.564e-2 * slip, "o", color=REFERENCE, label="check value (Okada 1985)")
    ax.axhline(0, color=GREY, lw=0.8)
    ax.set(xlabel="Across the fault (km)", ylabel="Rise of the sea floor (m)", title="10 m of slip on a fault with a dip of 70°")
    ax.legend()
    return r


@case("tsunami", "04_ocean_to_shelf", "From the deep ocean to the shelf", "analytical", "Does the wave travel at the right speed, and grow where the sea gets shallow?",
      ["Green, G. (1838). On the motion of waves in a variable canal of small depth and width. Trans. Camb. Philos. Soc. 6, 457-462.", "The speed of a long wave is the square root of gravity times depth."], minutes=0.5)
def ocean_to_shelf():
    cell, deep, shelf = 1000.0, 4000.0, 100.0
    x = (np.arange(900) + 0.5) * cell
    bed = -np.interp(x, [450000, 750000], [deep, shelf])
    dem = raster.write(W / "shelf" / "dem.tif", np.tile(bed, (5, 1)), cell)
    raster.write(W / "shelf" / "hump.tif", np.tile(2 * np.exp(-((x - 200000) / 25000) ** 2), (5, 1)), cell)
    wave = tsunami("shelf", dem, 90, "-bathy", "dem.tif", "-displacement", "hump.tif", "-nokajiura", "-nest", "off", "-manning", 0, "-mindepth", 0, "-blend", 0, frames=60)["wave"][2]
    frames = [raster.read(f)[2] for f in sorted((W / "shelf" / "frames").glob("*.tif"))]
    at, peaks = np.array([np.abs(x - v).argmin() for v in (300000, 420000)]), []
    level = np.array([f - (bed if np.nanmin(f) < -50 else 0) for f in frames])
    for c in at:
        peaks.append(np.argmax(level[:, c]) * 60)
    speed = (x[at[1]] - x[at[0]]) / max(1, peaks[1] - peaks[0])
    places = np.arange(480, 720, 40)
    green = (deep / -bed[places]) ** 0.25
    model = wave[places] / wave[400]
    r = Result()
    r.close("speed over 4000 m of water", speed, np.sqrt(G * deep), rel=0.06, unit="m/s")
    r.below("largest error of the height on the slope", 100 * np.max(np.abs(model / green - 1)), 10, "%")
    r.finding = "The wave crosses the ocean at the speed of an aircraft and grows on the slope as Green's law says." if r.status == "pass" else "The speed or the growth of the wave differs from theory."
    r.figure, ax = figure()
    ax.plot(x[450:740] / 1000, (deep / -bed[450:740]) ** 0.25, color=REFERENCE, label="Green's law")
    ax.plot(x[places] / 1000, model, "o", color=MODEL, label="FastHazard")
    ax.set(xlabel="Distance (km), from 4000 m to 100 m deep", ylabel="Height / height in the deep ocean")
    ax.legend()
    return r


@case("tsunami", "05_okushiri_1993", "Okushiri, Japan 1993", "field", "How high did the tsunami climb on the island next to the earthquake?",
      ["Takahashi, T. et al. (1995). Source models for the 1993 Hokkaido Nansei-Oki earthquake tsunami. Pure Appl. Geophys. 144, 747-767. doi:10.1007/BF00874393", NTHMP], minutes=3)
def okushiri():
    points = pd.read_csv(D / "okushiri" / "runup.csv")
    points = points[points.height < 50]
    sea = D / "okushiri" / "dem.tif"
    dem = raster.window(sea, W / "island.tif", (360000, 4648000, 392000, 4688000), 150)      # the island in cells of 150 m, in an ocean of 300 m
    out = tsunami("okushiri", dem, 18, "-bathy", sea, "-displacement", D / "okushiri" / "source.tif", "-nest", "on", "-nodispersive", "-mindepth", 0, "-blend", 0)
    xs, ys = raster.grid(dem)
    top = np.nan_to_num(out["wave"])
    ground = out["ground"]
    shore = (ground <= 0) | (np.nan_to_num(out["land"]) > 0.05)
    high = np.where(shore, top, np.nan)
    model = []
    for p in points.itertuples():
        near = np.hypot(xs[None] - p.x, ys[:, None] - p.y) < 600
        v = high[near & np.isfinite(high)]
        model.append(np.nanmax(v) if v.size else np.nan)
    points["model"] = model
    g = points.dropna()
    ratio = np.log(g.height / g.model.clip(lower=0.1))
    r = Result()
    r.between("geometric mean of observed over model (Aida's K)", np.exp(ratio.mean()), 0.8, 1.2)
    r.below("scatter (Aida's kappa)", np.exp(ratio.std()), 1.6)
    r.info("points measured", len(g))
    r.info("highest at one of these points", g.model.max(), g.height.max(), "m")
    r.finding = (f"On average the measured heights are {np.exp(ratio.mean()):.2f} times the modelled ones. Tsunami services ask for 0.8 to 1.2 with a scatter below 1.6. "
                 "The cells are 150 m wide, from a chart of 300 m. They cannot show the narrow valley at Monai, where the water climbed 30 m, nor the steep shore.")
    r.figure, axes = figure(2, height=4.2)
    show = np.where(ground > 0, np.nan, top)
    m = image(axes[0], show, "Highest water (m)", vmin=0, vmax=12, extent=[xs[0], xs[-1], ys[-1], ys[0]])
    axes[0].set(xlim=(points.x.min() - 12000, points.x.max() + 12000), ylim=(points.y.min() - 12000, points.y.max() + 12000))
    axes[0].scatter(g.x, g.y, c=g.height, vmin=0, vmax=12, s=14, ec="white", lw=0.4)
    colorbar(m, axes[0], "")
    one_to_one(axes[1], g.height, g.model, "height (m)")
    return r


@case("tsunami", "06_tohoku_2011", "Tohoku, Japan 2011", "field", "When did the wave pass the buoys in the ocean, and how high was it?",
      ["Fujii, Y. et al. (2011). Tsunami source of the 2011 off the Pacific coast of Tohoku earthquake. Earth Planets Space 63, 815-820. doi:10.5047/eps.2011.06.010",
       "MacInnes, B.T. et al. (2013). Comparison of earthquake source models for the 2011 Tohoku event using tsunami simulations and near-field observations. Bull. Seismol. Soc. Am. 103, 1256-1274. "
       "Data: github.com/rjleveque/tohoku2011-paper1", "NOAA DART buoys 21401, 21413, 21418 and 21419."], minutes=2)
def tohoku():
    places = {21418: (148.694, 38.711), 21401: (152.583, 42.617), 21413: (152.1167, 30.5153), 21419: (155.736, 44.455)}
    dem = D / "tohoku" / "dem.tif"
    tsunami("tohoku", dem, 130, "-bathy", dem, "-displacement", D / "tohoku" / "source.tif", "-nodispersive", "-nest", "off", frames=60)
    xs, ys = raster.grid(dem)
    import rasterio
    with rasterio.open(dem) as f:
        crs = f.crs
    frames = W / "tohoku" / "frames"
    minutes = np.array(json.loads((frames / "history.json").read_text())["times"]) / 60
    files = sorted(frames.glob("Sea_surface_*.tif"))
    seen = pd.read_csv(D / "tohoku" / "buoys.csv")
    at = {}
    for b, (lon, lat) in places.items():
        x, y = transform("EPSG:4326", crs, [lon], [lat])
        at[b] = np.abs(ys - y[0]).argmin(), np.abs(xs - x[0]).argmin()
    levels = {b: [] for b in places}
    for f in files:
        a = raster.read(f)
        for b, rc in at.items():
            levels[b].append(a[rc])
    r = Result()
    r.figure, axes = figure(2, 2, height=2.4)
    delays, sizes = [], []
    for ax, b in zip(axes, places):
        s = seen[seen.buoy == b]
        t, v, m = s.seconds / 60, s.level.to_numpy(), np.nan_to_num(np.array(levels[b]))
        real = (t > 15).to_numpy()                                                       # before that the buoy feels the earthquake itself
        first_seen, first_model = t[real].to_numpy()[np.argmax(v[real])], minutes[np.argmax(m)]
        delays.append(first_model - first_seen)
        sizes.append(m.max() / v[real].max())
        ax.plot(t[real], v[real], color=REFERENCE, label="buoy")
        ax.plot(minutes, m, color=MODEL, label="FastHazard")
        ax.set(title=f"Buoy {b}", xlim=(0, 130), ylabel="m", xlabel="Minutes after the earthquake")
    axes[0].legend()
    r.below("largest error of the time of the top", np.max(np.abs(delays)), 5, "min")
    r.between("height of the top, model over buoy, mean of four", np.mean(sizes), 0.75, 1.25)
    r.below("largest error of a single top", 100 * np.max(np.abs(np.array(sizes) - 1)), 40, "%")
    r.between("level at the end of the run, mean of the four", np.mean([np.nan_to_num(v[-1]) for v in levels.values()]), -0.1, 0.1, "m")
    r.finding = (f"The top of the wave passes the four buoys within {np.max(np.abs(delays)):.0f} minutes of the measured time, after up to an hour and a half. Its height is {np.mean(sizes):.2f} times the measured one "
                 "on average. After the wave the sea goes back to its level.")
    return r
