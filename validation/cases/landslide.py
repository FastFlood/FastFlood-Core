"""FastSlide and the debris flow model: when slopes fail and how far the debris goes."""

import numpy as np
import pandas as pd

from ffval import Result, case, raster
from ffval.model import tool
from ffval.paths import DATA, WORK
from ffval.plot import (
    GREY,
    HEAT,
    MODEL,
    REFERENCE,
    SECOND,
    SOFT,
    colorbar,
    figure,
    one_to_one,
)

W, D = WORK / "landslide", DATA / "landslide"
G = 9.81


def _slope(angle, rows=30, columns=24, cell=10):
    """A slope that falls to the south."""
    return np.tile(500 - np.tan(np.radians(angle)) * cell * np.arange(rows)[:, None], (1, columns))


@case("landslide", "01_factor_of_safety", "When a slope fails", "analytical", "Is the balance between weight, friction, cohesion and water right?",
      ["Skempton, A.W. & DeLory, F.A. (1957). Stability of natural slopes in London clay. Proc. 4th Int. Conf. Soil Mech. Found. Eng. 2, 378-381."])
def factor_of_safety():
    depth, density, friction = 1.5, 1800, 32
    rows = []
    for angle in (20, 30, 40):
        for cohesion in (0, 2, 5, 10):
            for wet in (0, 0.5, 1):
                model = tool("SlopeStability", 10, into=W / "safety", dem=_slope(angle), soil_depth=depth, cohesion=cohesion, friction=friction, density=density,
                             saturation=wet, max_safety=100)["safety"][15, 12]
                a = np.radians(angle)
                dry, water = depth * density * G, wet * depth * 1000 * G
                strength = cohesion * 1000 + (dry - water) * np.cos(a) ** 2 * np.tan(np.radians(friction))   # the density is that of the soil with its water
                rows.append((angle, cohesion, wet, strength / (dry * np.sin(a) * np.cos(a)), model))
    t = pd.DataFrame(rows, columns=["angle", "cohesion", "wet", "exact", "model"])
    off = 100 * np.abs(t.model / t.exact - 1)
    plain, wet, cohesive = (t.cohesion == 0) & (t.wet == 0), (t.cohesion == 0) & (t.wet > 0), (t.cohesion > 0) & (t.wet == 0)
    r = Result()
    r.below("largest error, dry soil without cohesion", off[plain].max(), 3, "%")
    r.below("largest error, wet soil without cohesion", off[wet].max(), 5, "%")
    r.below("largest error, dry soil with cohesion", off[cohesive].max(), 5, "%")
    r.info("factor of safety of a dry slope of 30° with 5 kPa", *t[(t.angle == 30) & (t.cohesion == 5) & (t.wet == 0)][["model", "exact"]].iloc[0])
    r.finding = ("Weight, friction, cohesion and water add up as in the textbook. Until December 2026 cohesion counted 9.8 times too much in this tool and the water added weight twice; both are repaired."
                 if r.status == "pass" else "The balance is off: compare the units of the cohesion (Pa) and of the weight (Pa), and how the water is counted.")
    r.figure, axes = figure(2, height=3.2)
    for ax, sel, what in zip(axes, (t.cohesion == 0, t.wet == 0), ("Water, no cohesion", "Cohesion, no water")):
        one_to_one(ax, t.exact[sel], t.model[sel], "factor of safety", s=26)
        ax.set_title(what)
    return r


@case("landslide", "02_rain_and_slope", "Rain that makes a slope unstable", "analytical", "Does the soil get wetter down the slope as it should, and weaker?",
      ["Montgomery, D.R. & Dietrich, W.E. (1994). A physically based model for the topographic control on shallow landsliding. Water Resour. Res. 30, 1153-1171. doi:10.1029/93WR02979",
       "Pack, R.T., Tarboton, D.G. & Goodwin, C.N. (1998). The SINMAP approach to terrain stability mapping."])
def rain_and_slope():
    angle, recharge, transmissivity, cohesion, friction, depth, density = 30, 0.05, 65, 2, 33, 1.0, 1900
    out = tool("ShallowLandslide", 10, into=W / "rain", dem=_slope(angle, rows=140), recharge=1000 * recharge, transmissivity=transmissivity, cohesion=cohesion,
               friction=friction, depth=depth, density=density)
    a = np.radians(angle)
    distance = 10 * (np.arange(140) + 1)
    wet = np.minimum(recharge * distance / (transmissivity * np.sin(a)), 1)
    safety = (cohesion * 1000 / (density * G * depth) + np.cos(a) ** 2 * (1 - wet * 1000 / density) * np.tan(np.radians(friction))) / (np.sin(a) * np.cos(a))
    keep = slice(3, 135)
    m_wet, m_safe = out["wetness"][:, 12], out["safety"][:, 12]
    r = Result()
    r.below("largest error of the wetness", np.nanmax(np.abs(m_wet - wet)[keep]), 0.05)
    r.below("largest error of the factor of safety", np.nanmax(np.abs(m_safe - safety)[keep]), 0.05)
    r.finding = "The water collects down the slope and the soil weakens just as the equations say." \
        if r.status == "pass" else "The wetness or the strength differs from the equations."
    r.figure, ax = figure()
    ax.plot(distance[keep], safety[keep], color=REFERENCE, lw=4, alpha=0.45, label="safety, exact")
    ax.plot(distance[keep], m_safe[keep], color=MODEL, label="safety, FastHazard")
    ax.plot(distance[keep], wet[keep], color=GREY, lw=4, alpha=0.45, label="wetness, exact")
    ax.plot(distance[keep], m_wet[keep], color=SECOND, label="wetness, FastHazard")
    ax.set(xlabel="Distance from the top of the slope (m)", ylabel="Factor of safety, wetness (0 to 1)")
    ax.legend(ncols=2)
    return r


@case("landslide", "03_earthquake", "Slopes that slide in an earthquake", "reference", "How far does a slope move when the ground shakes?",
      ["Jibson, R.W. (2007). Regression models for estimating coseismic landslide displacement. Eng. Geol. 91, 209-218. doi:10.1016/j.enggeo.2007.01.013"])
def earthquake():
    angle, safety, shakes = 30, 1.3, np.array([0.2, 0.3, 0.4, 0.6, 0.8])
    critical = (safety - 1) * np.sin(np.radians(angle))
    dem = _slope(angle)
    model = np.array([tool("NewmarkDisplacement", 10, into=W / "newmark", dem=dem, safety=np.full(dem.shape, safety), pga=s)["displacement"][15, 12] for s in shakes])
    jibson = lambda a: 10 ** (0.215 + np.log10((1 - critical / a) ** 2.341 * (critical / a) ** -1.438))      # noqa: E731
    r = Result()
    r.below("largest difference", 100 * np.max(np.abs(model / jibson(shakes) - 1)), 5, "%")
    r.finding = "The displacement follows the fit to the records of 2270 earthquakes." if r.status == "pass" else "The displacement differs from the published fit."
    r.figure, ax = figure()
    x = np.linspace(critical * 1.05, 0.85, 200)
    ax.semilogy(x, jibson(x), color=REFERENCE, label="Jibson (2007)")
    ax.semilogy(shakes, model, "o", color=MODEL, label="FastHazard")
    ax.set(xlabel="Peak ground acceleration (g)", ylabel="Displacement (cm)")
    ax.legend()
    return r


def flow(name, dem, cell, release, duration, frames=2, **material):
    """The debris flow model; returns its maps and the depth at the end."""
    out = tool("SimulateDebrisFlow", cell, into=W / name, dem=dem, release=release, duration=duration, frames=frames, folder="frames", gpu="off", **material)
    out["last"] = raster.read(sorted((W / name / "frames").glob("depth_*.tif"))[-1])
    return out


@case("landslide", "04_dry_avalanche", "Dry sand let loose on a slope", "analytical", "Does a mass of dry material run down a slope at the right speed?",
      ["Mangeney, A., Heinrich, P. & Roche, R. (2000). Analytical solution for testing debris avalanche numerical models. Pure Appl. Geophys. 157, 1081-1096. doi:10.1007/s000240050018",
       "Hergarten, S. & Robl, J. (2015). Modelling rapid mass movements using the shallow water equations in Cartesian coordinates. Nat. Hazards Earth Syst. Sci. 15, 671-685. doi:10.5194/nhess-15-671-2015"],
      minutes=0.2)
def dry_avalanche():
    angle, friction, height, cell = 30, 23, 10.0, 1.0
    a, d = np.radians(angle), np.radians(friction)
    columns, start = 900, 300
    x = np.arange(columns) * cell
    dem = np.tile(1000 - np.tan(a) * x, (5, 1))
    release = np.where(x < start, height, 0.0) * np.ones((5, 1))                        # depth as measured straight up
    fronts, times = [], np.array([2.0, 4, 6, 8, 10])
    for t in times:
        last = flow("avalanche", dem, cell, release, t, material="granular (dry)", friction_angle=friction, pore_pressure=0, grain_size=0.0001, grain_drag=False,
                    earth_pressure=False)["last"][2]                                     # the exact solution pushes as a fluid
        fronts.append((np.where(last > 0.02 * height)[0].max() - start) * cell / np.cos(a))      # along the slope
    speed = np.sqrt(G * np.cos(a) * height * np.cos(a))
    pull = G * np.cos(a) * (np.tan(a) - np.tan(d))
    # where the depth has gone down to 2% of the depth at rest: a little behind the very tip
    exact = 0.5 * pull * times ** 2 + (2 - 3 * np.sqrt(0.02)) * speed * times
    slopes, model = np.array([15, 20, 25, 30, 35, 40]), []
    for s in slopes:                                                                     # an even layer: no front, only weight and friction
        flow("layer", np.tile(3000 - np.tan(np.radians(s)) * x[:700], (5, 1)), cell, np.full((5, 700), 5.0), 4, material="granular (dry)", friction_angle=10,
             pore_pressure=0, grain_size=0.0001, grain_drag=False, earth_pressure=False)
        model.append(raster.read(sorted((W / "layer" / "frames").glob("velocity_*.tif"))[-1])[2, 400] / 4 / np.cos(np.radians(s)))    # the program gives the speed along the horizontal
    b = np.radians(slopes)
    layer = G * (np.sin(b) - np.cos(b) * np.tan(np.radians(10)))
    r = Result()
    for i in (1, 3, 5):
        r.close(f"acceleration of an even layer on {slopes[i]}°", model[i], layer[i], rel=0.1, unit="m/s²")
    r.close("distance after 10 s", fronts[-1], exact[-1], rel=0.1, unit="m")
    r.below("largest error of the distance", 100 * np.max(np.abs(np.array(fronts) / exact - 1)), 15, "%")
    r.finding = (f"Dry material runs too fast, and more so on steep slopes: {100 * (model[3] / layer[3] - 1):.0f}% more acceleration on 30° and {100 * (model[5] / layer[5] - 1):.0f}% on 40°. "
                 "The model pulls with the tangent of the slope, as for water on flat land, where it should be the sine. Hergarten and Robl (2015) give a small correction for models of this kind.") if r.status != "pass" and model[5] > 1.1 * layer[5] else \
                "The speed is right on slopes up to 40°."
    r.figure, axes = figure(2, height=3.1)
    axes[0].plot(slopes, layer, color=REFERENCE, label="exact")
    axes[0].plot(slopes, model, "o", color=MODEL, label="FastHazard")
    axes[0].set(xlabel="Slope (degrees)", ylabel="Acceleration (m/s²)", title="An even layer, friction angle 10°")
    x = np.linspace(0, 10, 100)
    axes[1].plot(x, 0.5 * pull * x ** 2 + (2 - 3 * np.sqrt(0.02)) * speed * x, color=REFERENCE, label="exact")
    axes[1].plot(times, fronts, "o", color=MODEL, label="FastHazard")
    axes[1].set(xlabel="Time (s)", ylabel="Front along the slope (m)", title="Front, slope 30°, friction 23°")
    axes[0].legend()
    return r


@case("landslide", "05_sand_column", "A column of sand that falls over", "laboratory", "How far does a pile of sand spread when its wall is taken away?",
      ["Lube, G., Huppert, H.E., Sparks, R.S.J. & Freundt, A. (2005). Collapses of two-dimensional granular columns. Phys. Rev. E 72, 041301. doi:10.1103/PhysRevE.72.041301"], minutes=0.2)
def sand_column():
    ratios, width, cell = np.array([0.5, 1.0, 1.5, 2.0, 3.0]), 10.0, 0.25
    law = lambda a: np.where(a < 2.3, 1.2 * a, 1.9 * a ** (2 / 3))                       # noqa: E731
    spread = []
    n = 400
    x = np.arange(n) * cell
    for a in ratios:
        release = np.where(x < width, a * width, 0.0) * np.ones((5, 1))
        last = flow("column", np.zeros((5, n)), cell, release, 25, material="granular (dry)", friction_angle=31, pore_pressure=0, grain_size=0.0001, grain_drag=False,
                    open_boundaries=False)["last"][2]
        spread.append((x[np.where(last > 0.01 * a * width)[0].max()] + cell - width) / width)
    spread = np.array(spread)
    off = spread / law(ratios) - 1
    r = Result()
    r.below("mean error for low columns (height up to 1.5 times the width)", 100 * np.mean(np.abs(off[:3])), 20, "%")
    r.info("error for the highest column", 100 * off[-1], unit="%")
    r.finding = ("Low piles spread as in the laboratory. " if r.status == "pass" else f"Low piles spread {'too far' if np.mean(off[:3]) > 0 else 'not far enough'}, by {100 * np.mean(np.abs(off[:3])):.0f}% on average. ") + \
        "The grains hold each other, so they push the sand out with about half of the force of water (Jaky 1944). The spread in the model depends on the friction angle, here 31°. In the laboratory it did not."
    r.figure, ax = figure()
    x = np.linspace(0.3, 3.2, 100)
    ax.plot(x, law(x), color=REFERENCE, label="laboratory (Lube et al.)")
    ax.plot(ratios, spread, "o", color=MODEL, label="FastHazard")
    ax.set(xlabel="Height / width of the column", ylabel="Spread / width of the column")
    ax.legend()
    return r


@case("landslide", "06_usgs_flume", "The debris flow flume of the USGS", "laboratory", "How far does 10 m³ of real debris run out at the end of a long flume?",
      ["Iverson, R.M., Logan, M., LaHusen, R.G. & Berti, M. (2010). The perfect debris flow? Aggregated results from 28 large-scale experiments. J. Geophys. Res. 115, F03005. doi:10.1029/2009JF001514",
       "Major, J.J. (1997). Depositional processes in large-scale debris-flow experiments. J. Geol. 105, 345-366: deposits of 15 and 16.7 m long."], minutes=0.3)
def usgs_flume():
    cell, slope, pad = 0.5, np.radians(31), np.radians(2.5)
    x = np.arange(0, 125, cell) + cell / 2
    long = 82.5 * np.cos(slope)                                                          # from the gate to the end of the flume
    gate = 8.0
    end = gate + long
    bed = np.where(x < end, (end - x) * np.tan(slope), (end - x) * np.tan(pad))
    n = 41
    dem = np.tile(bed + 50, (n, 1))
    wall = np.ones(n, bool)
    wall[18:22] = False                                                                  # a channel of 2 m
    dem[np.ix_(wall, x < end)] += 3
    release = np.zeros(dem.shape)
    length = 4.5
    release[np.ix_(~wall, (x > gate - length) & (x < gate))] = 10 / (2 * length)
    out = flow("flume", dem, cell, release, 40, frames=80, material="debris flow", solid_fraction=0.6)
    last = np.nan_to_num(out["last"])
    pile = last.max(0)
    runout = x[np.where(pile > 0.03)[0].max()] - end
    arrival = np.nan_to_num(out["arrival"][20], nan=np.nan)
    at = lambda s: arrival[np.abs(x - (gate + s * np.cos(slope))).argmin()]              # noqa: E731
    speed = 34 / (at(66) - at(32)) if at(66) > at(32) else np.nan
    r = Result()
    r.close("length of the deposit", runout, 15.9, rel=0.4, unit="m")
    r.between("speed of the front between 32 and 66 m", speed, 7, 16, "m/s")
    r.info("depth of the deposit", pile[x > end].max(), unit="m")
    r.finding = "The front races down the flume and " + ("stops where the debris stopped in the experiments." if r.checks[0].ok else
                                                         f"comes to rest {runout:.0f} m from its end, about half as far as in the experiments. The speed is right. The mud in the real mixture keeps the pore pressure up for longer than the standard setting does.")
    r.figure, axes = figure(2, height=3.0)
    axes[0].plot(x, out["max_depth"][20], color=MODEL, label="largest depth")
    axes[0].plot(x, last[20], color=SECOND, label="deposit")
    axes[0].axvline(end, color=GREY, lw=1, ls="--")
    axes[0].set(xlabel="Along the flume (m)", ylabel="Depth (m)")
    axes[0].legend()
    m = axes[1].imshow(np.where(last > 0.03, last, np.nan), extent=[x[0] - end, x[-1] - end, -n * cell / 2, n * cell / 2], cmap=HEAT, aspect="equal")
    axes[1].axvspan(0, 15.9, ymin=0.02, ymax=0.06, color=REFERENCE, lw=0)
    axes[1].set(xlim=(-10, 40), xlabel="From the end of the flume (m)", title="Deposit (navy: length in the tests)")
    colorbar(m, axes[1], "m")
    return r


@case("landslide", "07_reach_and_size", "Large landslides go further", "field", "Does the debris reach as far as real landslides of the same size?",
      ["Corominas, J. (1996). The angle of reach as a mobility index for small and large landslides. Can. Geotech. J. 33, 260-271. doi:10.1139/t96-005",
       "Van Westen, C.J., Zhang, J. & Van den Bout, B., ITC, University of Twente: the landslides of Hurricane Maria on Dominica, 2017. The 125 that a 30 m elevation model can resolve."], minutes=0.2)
def reach_and_size():
    volumes, cell = 10.0 ** np.arange(3, 6.6, 0.5), 10
    n = 260
    x = np.arange(n) * cell
    angles = np.interp(x, [0, 300, 900, 1500, 2600], [35, 35, 20, 6, 3])                 # a slope that flattens into a valley
    dem = np.tile(1000 - np.cumsum(np.tan(np.radians(angles))) * cell, (81, 1))
    dem += 0.02 * np.abs(np.arange(81) - 40)[:, None] * cell                             # a shallow gully
    ratio = []
    for v in volumes:
        side = (v / 0.05) ** (1 / 3)                                                     # depth is 5% of the length
        cells = max(1, int(round(side / cell / 2)))
        source = np.zeros(dem.shape)
        source[41 - cells:40 + cells, 20:20 + 2 * cells] = 1
        source *= v / (source.sum() * cell ** 2)
        out = tool("FlowDebrisFast", cell, into=W / "reach", dem=dem, solids=0.6 * source, fluids=0.4 * source)
        wet = np.where((np.nan_to_num(out["deposit"]) > 0.02 * source.max()).any(0))[0]
        toe = max(wet.max(), 20 + 2 * cells)
        ratio.append((dem[40, 20] - dem[40, toe]) / (x[toe] - x[20]))
    ratio = np.array(ratio)
    corominas = 10 ** (-0.085 * np.log10(volumes) - 0.047)
    seen = pd.read_csv(D / "dominica" / "reach.csv")
    r = Result()
    r.below("typical factor between model and the line of 204 landslides", np.exp(np.mean(np.abs(np.log(ratio / corominas)))), 1.35)
    r.below("the largest landslide reaches further than the smallest: ratio of H/L", ratio[-1] / ratio[0], 0.9)
    r.info("median H/L on Dominica", (seen["drop"] / seen.length).median())
    r.finding = "The drop divided by the length of the path falls with the size of the landslide, " + ("close to the line through 204 landslides from all over the world." if r.checks[0].ok else
                                                                                             "but it is away from the line through 204 landslides from all over the world.")
    r.figure, ax = figure()
    for kind, colour, label in (("DS", SOFT, "debris slides, Dominica"), ("DF", GREY, "debris flows, Dominica")):
        s = seen[seen.type == kind]
        ax.scatter(s.volume, s["drop"] / s.length, s=9, color=colour, alpha=0.7, lw=0, label=label)
    ax.plot(volumes, corominas, color=REFERENCE, label="Corominas (1996)")
    ax.plot(volumes, ratio, "o-", color=MODEL, label="FastHazard")
    ax.set(xscale="log", yscale="log", xlabel="Volume (m³)", ylabel="Drop / length", ylim=(0.1, 1.5))
    ax.legend(fontsize=7.5)
    return r
