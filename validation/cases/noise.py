"""FastNoise: how sound fades with distance, behind walls and over soft ground."""

import numpy as np

from ffval import Result, case
from ffval.model import tool
from ffval.paths import WORK
from ffval.plot import GREY, MODEL, REFERENCE, figure

W = WORK / "noise"
N, CELL = 201, 10
RMG = "Reken- en meetvoorschrift geluid 2012, bijlage III (the Dutch rules for road noise). wetten.overheid.nl"
ISO = "ISO 9613-2 (1996). Acoustics: attenuation of sound during propagation outdoors, part 2."
CNOSSOS = ("ISO/TR 17534-4 (2020), test cases TC01 to TC03 for CNOSSOS-EU, as in the tests of NoiseModelling (Université Gustave Eiffel). "
           "github.com/Universite-Gustave-Eiffel/NoiseModelling")


def levels(name, sources, cell=CELL, **options):
    return tool("NoiseRayTrace", cell, into=W / name, dem=np.zeros(sources.shape), sources=sources, background=0, bounces=1, **{"ground": 0, **options})["level"]


def road(angle=0):
    """A straight road through the middle of the map, `angle` degrees from the north."""
    y, x = np.mgrid[N // 2:-(N // 2) - 1:-1, -(N // 2):N // 2 + 1]
    a = np.radians(angle)
    across = x * np.cos(a) - y * np.sin(a)
    return np.where(np.abs(across) <= 0.5 * max(abs(np.cos(a)), abs(np.sin(a))) + 1e-9, 80.0, 0.0), across * CELL


def _air(d):
    """The absorption by the air in the Dutch rules (dB(A) for traffic)."""
    return 0.01 * d ** 0.9


@case("noise", "01_road", "Noise next to a long road", "analytical", "How much quieter is it further from a road?", [RMG, "A long line of sources loses 3 dB with every doubling of the distance, the air takes a little more."])
def quiet_road():
    level = levels("road", road()[0])[N // 2]
    d = np.array([30, 50, 100, 200, 400, 800])
    model = level[N // 2 + d // CELL]
    half = N // 2 * CELL                                                                  # the road ends at the edge of the map
    exact = -10 * np.log10(d) + 10 * np.log10(np.arctan(half / d)) - _air(d)
    exact += model[1] - exact[1]
    r = Result()
    r.close("from 50 to 200 m", model[3] - model[1], exact[3] - exact[1], abs=1, unit="dB")
    r.close("from 50 to 800 m", model[5] - model[1], exact[5] - exact[1], abs=2, unit="dB")
    r.finding = "The noise of a road fades as it should." if r.status == "pass" else "Far from the road the noise fades at another rate than it should."
    r.figure, ax = figure()
    ax.semilogx(d, exact, color=REFERENCE, label="exact, with the air")
    ax.semilogx(d, model, "o", color=MODEL, label="FastHazard")
    ax.set(xlabel="Distance to the road (m)", ylabel="Level (dB(A))", xticks=d, xticklabels=d)
    ax.minorticks_off()
    ax.legend()
    return r


@case("noise", "02_single_source", "Noise of one machine", "analytical", "And from a single source, such as a pump or a wind turbine?", [ISO])
def single_source():
    s = np.zeros((N, N))
    s[N // 2, N // 2] = 100
    level = levels("point", s, points=True)
    d = np.array([30, 50, 100, 200, 400, 800])
    model = level[N // 2, N // 2 + d // CELL]
    exact = -20 * np.log10(d) - _air(d)
    exact += model[1] - exact[1]
    r = Result()
    r.close("from 50 to 200 m", model[3] - model[1], exact[3] - exact[1], abs=1.5, unit="dB")
    r.close("from 50 to 800 m", model[5] - model[1], exact[5] - exact[1], abs=3, unit="dB")
    r.finding = ("With the option for single sources the sound loses 6 dB with every doubling of the distance, as it should. Without it a source counts as a piece of a road, which loses 3 dB."
                 if r.status == "pass" else f"A single source should lose 6 dB with every doubling of the distance. At 800 m it is {abs(model[5] - exact[5]):.0f} dB too {'loud' if model[5] > exact[5] else 'quiet'}.")
    r.figure, ax = figure()
    ax.semilogx(d, exact, color=REFERENCE, label="exact, with the air")
    ax.semilogx(d, model, "o", color=MODEL, label="FastHazard")
    ax.set(xlabel="Distance to the source (m)", ylabel="Level (dB(A))", xticks=d, xticklabels=d)
    ax.minorticks_off()
    ax.legend()
    return r


@case("noise", "03_all_directions", "The same road in other directions", "analytical", "Does the noise depend on the direction of the road on the map?", ["The level next to a long straight road is the same whatever its direction."])
def all_directions():
    angles, out = [0, 10, 20, 27, 35, 45], []
    for a in angles:
        source, across = road(a)
        level = levels("turn", source)
        centre = np.hypot(*np.mgrid[-(N // 2):N // 2 + 1, -(N // 2):N // 2 + 1]) < 40
        cells = np.sum(source > 0) / N / np.cos(np.radians(min(a, 90 - a))) ** -1          # sound per metre of road: more cells than metres
        out.append(np.mean(level[centre & (np.abs(np.abs(across) - 200) < 8)]) - 10 * np.log10(cells))
    out = np.array(out)
    r = Result()
    r.below("difference between the loudest and the quietest direction, at 200 m", np.ptp(out), 2, "dB")
    r.finding = "The direction of a road matters little." if r.status == "pass" else \
        f"The level at 200 m changes by {np.ptp(out):.1f} dB with the direction of the road. The sound travels along 16 fixed directions, and a drawn road has more or fewer cells for the same length."
    r.figure, ax = figure()
    ax.plot(angles, out - out[0], "o-", color=MODEL)
    ax.axhline(0, color=REFERENCE, lw=1.2)
    ax.set(xlabel="Direction of the road (degrees from the north)", ylabel="Difference with a road to the north (dB)", ylim=(-5, 5))
    return r


def _maekawa(height, wall, behind):
    """The screening (dB) of a long road by a long wall, seen as a row of sources, with Maekawa's rule at 500 Hz, the middle of traffic noise."""
    y = np.linspace(-1000, 1000, 4001)
    low, ear, d = 0.75, 4.0, wall + behind
    free = np.hypot(np.hypot(y, d), ear - low)
    over = np.hypot(np.hypot(wall, y * wall / d), height - low) + np.hypot(np.hypot(behind, y * behind / d), height - ear)
    n = 2 * (over - free) / 0.68 * (1 if low + (ear - low) * wall / d < height else -1)
    loss = np.where(n > -0.12, 10 * np.log10(3 + 20 * np.maximum(n, -0.12)), 0)
    return -10 * np.log10(np.sum(10 ** (-loss / 10) / free ** 2) / np.sum(1 / free ** 2))


@case("noise", "04_barrier", "Behind a noise barrier", "reference", "How much quieter is it behind a wall along the road?",
      ["Maekawa, Z. (1968). Noise reduction by screens. Appl. Acoust. 1, 157-173. doi:10.1016/0003-682X(68)90020-0", ISO])
def barrier():
    height, behind = 4, 60
    walls = np.arange(20, 101, 10)
    source, _ = road()
    free = levels("wall", source)[N // 2]
    model = []
    for w in walls:
        b = np.zeros(source.shape)
        b[:, N // 2 + w // CELL] = height
        model.append((free - levels("wall", source, barriers=b)[N // 2])[N // 2 + (w + behind) // CELL])
    model, exact = np.array(model), np.array([_maekawa(height, w, behind) for w in walls])
    even = walls // CELL % 2 == 0
    r = Result()
    r.close("wall of 4 m, 40 m from the road", model[walls == 40][0], exact[walls == 40][0], abs=3, unit="dB")
    r.close("the same wall at 30 m", model[walls == 30][0], exact[walls == 30][0], abs=3, unit="dB")
    r.below("largest jump when the wall moves by one cell", np.max(np.abs(np.diff(model))), 3, "dB")
    r.finding = (f"The screening depends on where the wall stands on the grid. With an even number of cells between road and wall it is {np.mean(model[even]):.0f} dB, with an odd number {np.mean(model[~even]):.0f} dB, "
                 f"where Maekawa's rule gives {np.mean(exact):.0f} dB. Some of the 16 directions step over two cells at a time and miss a wall of one cell. "
                 "Checking the cells in between would close the gap.")
    r.figure, ax = figure()
    ax.plot(walls, exact, color=REFERENCE, label="Maekawa (1968)")
    ax.plot(walls, model, "o-", color=MODEL, label="FastHazard")
    ax.set(xlabel="Distance from the road to the wall (m), cells of 10 m", ylabel="Quieter by (dB)", ylim=(0, None), title="Wall of 4 m, 60 m behind it")
    ax.legend()
    return r


@case("noise", "05_ground", "Over hard and soft ground", "reference", "How much sound does grass take away, compared with asphalt?", [CNOSSOS])
def ground():
    # the levels per octave of the three official cases: the same source and receiver, 194 m apart, over ground of 0, 0.5 and 1
    official = np.array([[39.95, 39.89, 39.77, 39.60, 39.26, 38.09, 33.61, 17.27], [38.07, 38.01, 37.89, 36.79, 34.29, 36.21, 31.73, 15.39],
                         [36.21, 36.16, 35.31, 29.71, 33.70, 34.36, 29.87, 13.54]])
    weight = np.array([-26.2, -16.1, -8.6, -3.2, 0, 1.2, 1.0, -1.1])
    total = 10 * np.log10(np.sum(10 ** ((official + weight) / 10), 1))
    s = np.zeros((N, N))
    s[N // 2, N // 2] = 100
    model = np.array([levels("ground", s, ground=g)[N // 2, N // 2 + 19] for g in (0, 0.5, 1)])
    r = Result()
    r.close("half soft ground, compared with hard", model[1] - model[0], total[1] - total[0], abs=1.5, unit="dB")
    r.close("soft ground, compared with hard", model[2] - model[0], total[2] - total[0], abs=1.5, unit="dB")
    r.finding = "Soft ground takes away as much sound as in the official European test cases." if r.status == "pass" else "The effect of soft ground differs from the official European test cases."
    r.figure, ax = figure()
    x = np.arange(3)
    ax.bar(x - 0.18, total - total[0], 0.34, color=REFERENCE, label="official test cases")
    ax.bar(x + 0.18, model - model[0], 0.34, color=MODEL, label="FastHazard")
    ax.set(xticks=x, xticklabels=["hard", "half soft", "soft"], ylabel="Compared with hard ground (dB)")
    ax.axhline(0, color=GREY, lw=0.8)
    ax.legend(loc="lower left")
    return r
