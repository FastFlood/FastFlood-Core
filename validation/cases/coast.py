"""FastCoast: wind waves and storm surge on their way to the shore."""

import numpy as np

from ffval import Result, case, raster
from ffval.model import tool
from ffval.paths import WORK
from ffval.plot import GREY, MODEL, REFERENCE, SECOND, figure

W = WORK / "coast"
G = 9.81
AIRY = "Airy, G.B. (1845). Tides and waves. The linear theory of water waves, as in Dean, R.G. & Dalrymple, R.A. (1991), Water wave mechanics for engineers and scientists."


def waves(name, bed, cell, **options):
    """Waves that come in from the west over a sea bed (a row of heights). Returns the maps as rows and the water level at the end."""
    out = tool("SimulateCoastalWaves", cell, into=W / name, dem=np.tile(bed, (5, 1)), folder="frames", **{"edge": "west", "manning": 0, "frames": 40, **options})
    last = raster.read(sorted((W / name / "frames").glob("water_level_*.tif"))[-1])[2]
    return {k: v[2] for k, v in out.items()}, last


def length(period, depth):
    """The length of a wave in water of a depth, from the linear theory."""
    w = 2 * np.pi / period
    k = w / np.sqrt(G * depth)
    for _ in range(100):
        k = 0.5 * k + 0.5 * w ** 2 / (G * np.tanh(k * depth))
    return 2 * np.pi / k


@case("coast", "01_wave_length", "Long and short waves", "analytical", "Do short waves lag behind long ones, as they do at sea?", [AIRY], minutes=0.5)
def wave_length():
    depth, periods, model = 10.0, np.array([5.0, 6, 8, 10, 14]), []
    for t in periods:
        cell = length(t, depth) / 25
        n = 400
        level = waves("length", np.full(n, -depth), cell, wave_height=0.5, wave_period=t, duration=1.5 * n * cell / np.sqrt(G * depth))[1]
        level = level - np.nanmean(level)
        up = np.where(np.diff(np.sign(level[60:280])) > 0)[0]
        model.append(np.mean(np.diff(up)) * cell)
    exact = np.array([length(t, depth) for t in periods])
    off = 100 * np.abs(np.array(model) / exact - 1)
    r = Result()
    r.below("largest error of the length, waves of 8 s and longer", off[2:].max(), 5, "%")
    r.below("largest error, waves of 5 and 6 s", off[:2].max(), 10, "%")
    r.finding = "The length of the waves is right, also for short waves that do not feel the whole depth. Plain flood models get these wrong." if r.status == "pass" else \
        "The length is right for long waves only."
    r.figure, ax = figure()
    x = np.linspace(4, 15, 80)
    ax.plot(x, [length(t, depth) for t in x], color=REFERENCE, label="exact")
    ax.plot(x, x * np.sqrt(G * depth), color=GREY, ls="--", lw=1.2, label="without dispersion")
    ax.plot(periods, model, "o", color=MODEL, label="FastHazard")
    ax.set(xlabel="Wave period (s)", ylabel="Wave length (m)", title="Water of 10 m deep")
    ax.legend()
    return r


@case("coast", "02_wave_height", "Waves that keep their height", "analytical", "Does a wave lose height on its way when nothing slows it down?", [AIRY, "Without friction and on an even bed a wave keeps its height."], minutes=0.5)
def wave_height():
    depth, n = 10.0, 400
    r = Result()
    r.figure, ax = figure()
    for t, colour, limit in ((12, MODEL, 10), (6, SECOND, 20)):
        size = length(t, depth)
        cell = size / 25
        top = waves("height", np.full(n, -depth), cell, wave_height=0.5, wave_period=t, duration=1.5 * n * cell / np.sqrt(G * depth))[0]["max_level"]
        x = np.arange(n) * cell / size
        start, end = np.nanmean(top[(x > 1.5) & (x < 2.5)]), np.nanmean(top[(x > 11) & (x < 12)])
        r.below(f"height lost over ten wave lengths, waves of {t} s", 100 * (1 - end / start), limit, "%")
        ax.plot(x[:350], 100 * top[:350] / start, color=colour, label=f"waves of {t} s")
    ax.axhline(100, color=REFERENCE, lw=1.2, label="exact")
    ax.set(xlabel="Distance (wave lengths)", ylabel="Height left (%)", ylim=(0, 120))
    ax.legend(loc="lower left")
    r.finding = "The waves keep most of their height over ten wave lengths, with 25 cells to a wave." if r.status == "pass" else \
        "Waves lose height on their way, with 25 cells to a wave, the short ones most. Close to the shore this matters little. For a wide bay use smaller cells or start the waves nearer to the coast."
    return r


@case("coast", "03_beach_run_up", "Waves that run up a beach", "laboratory", "How high do waves reach on a beach?",
      ["Hunt, I.A. (1959). Design of seawalls and breakwaters. J. Waterw. Harb. Div. 85, 123-152: the run-up is the height times the breaker number.",
       "Stockdon, H.F. et al. (2006). Empirical parameterization of setup, swash, and runup. Coast. Eng. 53, 573-588. doi:10.1016/j.coastaleng.2005.12.005"], minutes=1)
def beach_run_up():
    slope, period, cell = 0.1, 10.0, 1.0
    heights, model = np.array([0.5, 1.0, 1.5, 2.0]), []
    x = np.arange(420) * cell
    bed = np.maximum(-8.0, (x - 330) * slope)
    for h in heights:
        out = waves("beach", bed, cell, wave_height=h, wave_period=period, duration=240, manning=0.02)[0]
        wet = np.nan_to_num(out["max_depth"]) > 0.02
        model.append(bed[np.where(wet)[0].max()])
    deep = G * period ** 2 / (2 * np.pi)
    hunt = slope * np.sqrt(heights * deep)
    model = np.array(model)
    r = Result()
    r.below("mean difference with Hunt's rule", 100 * np.mean(np.abs(model / hunt - 1)), 25, "%")
    r.close("waves of 1 m", model[1], hunt[1], rel=0.25, unit="m")
    r.finding = "The waves reach as high as in the wave flumes, and higher waves reach higher." if r.status == "pass" else f"The waves reach {100 * np.mean(model / hunt - 1):+.0f}% from Hunt's rule on average."
    r.figure, ax = figure()
    h = np.linspace(0.2, 2.2, 50)
    ax.plot(h, slope * np.sqrt(h * deep), color=REFERENCE, label="Hunt (1959), regular waves")
    ax.plot(h, 1.1 * (0.35 * slope * np.sqrt(h * deep) + np.sqrt(h * deep * (0.563 * slope ** 2 + 0.004)) / 2), color=SECOND, ls="--", label="Stockdon (2006), highest 2% in a storm")
    ax.plot(heights, model, "o", color=MODEL, label="FastHazard")
    ax.set(xlabel="Wave height (m)", ylabel="Run-up above the sea (m)", title="Beach of 1 in 10, waves of 10 s", ylim=(0, None))
    ax.legend()
    return r


@case("coast", "04_shoaling", "Waves that grow and break", "analytical", "Do waves grow in front of the beach and then break?",
      [AIRY, "McCowan, J. (1894). On the highest wave of permanent type. Philos. Mag. 38, 351-358: waves break at about 0.78 of the depth."], minutes=0.5)
def shoaling():
    period, h0, cell, slope = 12.0, 1.0, 1.5, 1 / 40
    x = np.arange(520) * cell
    bed = np.minimum(np.maximum(-10.0, -10 + (x - 250) * slope), 2.0)
    top = waves("shoal", bed, cell, wave_height=h0, wave_period=period, duration=300)[0]
    depth = -bed

    def group(d):
        k = 2 * np.pi / length(period, d)
        return (2 * np.pi / period / k) * 0.5 * (1 + 2 * k * d / np.sinh(2 * k * d))
    crest = top["max_level"]
    places = np.array([np.abs(depth - d).argmin() for d in (8.0, 6.0, 4.0, 3.0)])
    before = np.nanmean(crest[(x > 120) & (x < 240)])
    model = crest[places] / before
    exact = np.array([np.sqrt(group(10.0) / group(depth[p])) for p in places])
    breaks = np.nanmax((crest + 0.0)[(depth > 0.3) & (depth < 9)] )
    ratio = np.nanmax(crest[(depth > 0.5) & (depth < 9)] / depth[(depth > 0.5) & (depth < 9)])
    r = Result()
    r.close("crest at 4 m deep, over the crest offshore", model[2], exact[2], rel=0.25)
    r.above("the crest grows before it breaks", breaks / before, 1.1)
    r.between("highest crest over the depth where it breaks", ratio, 0.4, 1.0)
    r.finding = "The waves grow as the sea gets shallow and lose their height where they break." if r.status == "pass" else "The growth or the breaking of the waves differs from theory."
    r.figure, ax = figure()
    shore = 250 + 10 / slope
    ax.plot(x, crest, color=MODEL, label="highest level, FastHazard")
    d = np.linspace(2.2, 10, 50)
    ax.plot(250 + (10 - d) / slope, before * np.sqrt(group(10.0) / np.array([group(v) for v in d])), color=REFERENCE, label="growth, linear theory")
    ax.fill_between(x, -3, np.maximum(bed / 4, -3), color="#DCE5EE", lw=0, label="sea bed (a quarter of the depth)")
    ax.set(xlabel="Distance (m)", ylabel="Level (m)", xlim=(50, shore + 60), ylim=(-2.6, 2.2))
    ax.legend(loc="lower left")
    return r


@case("coast", "05_surge", "A storm surge over low land", "analytical", "Does the water stop where the land is as high as the surge?", ["Still water is level: a slow surge floods the land up to its own height."], minutes=0.3)
def surge():
    cell, level = 5.0, 2.0
    x = np.arange(400) * cell
    bed = np.interp(x, [0, 500, 1500, 2000], [-10, -3, 1, 4])
    out, last = waves("surge", bed, cell, wave_height=0, surge=level, duration=2400, manning=0.02)
    edge = bed[np.where(np.nan_to_num(out["max_depth"]) > 0.05)[0].max()]
    sea = np.nanmedian(last[50:150])
    r = Result()
    r.close("height of the land that is reached", edge, level, abs=0.4, unit="m")
    r.close("level of the sea at the end", sea, level, abs=0.1, unit="m")
    r.finding = "The surge fills the low land up to its own level. The first push runs a little higher." if r.status == "pass" else f"The surge of {level:g} m reaches land of {edge:.1f} m."
    r.figure, ax = figure()
    ax.fill_between(x, -10, bed, color="#DCE5EE", lw=0)
    ax.plot(x, np.where(last > bed + 0.01, last, np.nan), color=MODEL, label="water level at the end")
    ax.axhline(level, color=REFERENCE, ls="--", lw=1.2, label="surge")
    ax.set(xlabel="Distance (m)", ylabel="Height (m)", ylim=(-5, 5))
    ax.legend(loc="upper left")
    return r
