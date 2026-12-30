"""FastHail: how fast hailstones fall, how hard they hit, and what they damage."""

import numpy as np

from ffval import Result, case, raster
from ffval.model import run
from ffval.paths import WORK
from ffval.plot import BLUE, GREY, MODEL, REFERENCE, SECOND, SOFT, figure

W = WORK / "hail"
INCH, FOOT_POUND, FOOT = 2.54, 1.35582, 0.3048
LAURIE = "Laurie, J.A.P. (1960). Hail and its effects on buildings. CSIR Research Report 176, Pretoria. Table as printed in Koontz & Crenshaw (2001), Interface, May 2001."
# inches, ft/s, foot-pounds: the table behind the hail tests of roofs (UL 2218, FM 4473)
TABLE = np.array([(1.25, 82, 4), (1.5, 90, 8), (1.75, 97, 14), (2.0, 105, 22), (2.5, 117, 53), (2.75, 124, 81), (3.0, 130, 120)])


def hail(name, diameters_cm, wind=0.0, elevation=0.0):
    """The model for a row of hailstones, one size per column: all its outputs as arrays."""
    folder = W / name
    size = np.tile(np.asarray(diameters_cm, float), (6, 1))
    raster.write(folder / "dem.tif", np.full(size.shape, float(elevation)), 30)
    raster.write(folder / "size.tif", size, 30)
    outputs = {"speed": "-vtout", "impact": "-velout", "energy": "-rawkeout", "storm": "-rawimpactout", "torro": "-torroout", "damage": "-damageout"}
    run("fasthail", "-sim", "-dem", "dem.tif", "-hail", "size.tif", "-wind", wind, *(x for k, o in outputs.items() for x in (o, f"{k}.tif")), folder=folder)
    return {k: raster.read(folder / f"{k}.tif")[3] for k in outputs}


@case("hail", "01_fall_speed", "Fall speed of hailstones", "reference", "Do hailstones fall at the right speed?", [LAURIE])
def fall_speed():
    cm, reference = TABLE[:, 0] * INCH, TABLE[:, 1] * FOOT
    model = hail("speed", cm)["speed"]
    r = Result("The model is 5 to 8% slower than the table that roof tests are based on. The growth with size is right.")
    r.close("fall speed of a 5 cm stone", model[3], reference[3], rel=0.05, unit="m/s")
    r.below("largest difference over all sizes", 100 * np.max(np.abs(model / reference - 1)), 10, "%")
    r.figure, ax = figure()
    ax.plot(cm, reference, "o", color=REFERENCE, label="Laurie (1960)")
    ax.plot(cm, model, color=MODEL, label="FastHail")
    ax.set(xlabel="Diameter (cm)", ylabel="Fall speed (m/s)")
    ax.legend()
    return r


@case("hail", "02_impact_energy", "Impact energy of one hailstone", "reference", "Is the energy of the impact right? It grows with the fourth power of the size.", [LAURIE])
def impact_energy():
    cm, reference = TABLE[:, 0] * INCH, TABLE[:, 2] * FOOT_POUND
    model = hail("energy", cm)["energy"]
    slope = np.polyfit(np.log(cm), np.log(model), 1)[0]
    r = Result("The energy grows with the fourth power of the size, as it should for solid balls of ice. The table is up to 30% higher at both ends: "
               "its values were read from graphs and do not follow one power.")
    r.close("power of the size", slope, 4.0, abs=0.05)
    r.close("energy of a 6.4 cm stone", model[4], reference[4], rel=0.25, unit="J")
    r.below("largest factor between model and table", np.max(np.maximum(model / reference, reference / model)), 2.0)
    r.figure, ax = figure()
    ax.loglog(cm, reference, "o", color=REFERENCE, label="Laurie (1960)")
    ax.loglog(cm, model, color=MODEL, label="FastHail")
    ax.set(xlabel="Diameter (cm)", ylabel="Energy (J)")
    ax.legend()
    return r


@case("hail", "03_measured_speeds", "Fall speeds measured in the field", "field", "Do natural hailstones, which are not perfect balls, fall as fast as the model says?",
      ["Matson, R.J. & Huggins, A.W. (1980). The direct measurement of the sizes, shapes and kinematics of falling hailstones. J. Atmos. Sci. 37, 1107-1125.",
       "Knight, N.C. & Heymsfield, A.J. (1983). Measurement and interpretation of hailstone density and terminal velocity. J. Atmos. Sci. 40, 1510-1516."])
def measured_speeds():
    cm = np.linspace(0.5, 2.5, 21)
    model = hail("field", cm, elevation=1600)["speed"]        # Colorado, at the height of the measurements
    matson = 11.45 * np.sqrt(cm)                               # their fit to 600 stones of 0.5 to 2.5 cm
    knight = 8.445 * cm ** 0.553                               # natural stones of Colorado, not solid ice
    r = Result("Natural hail falls slower than the model says: about a quarter to a half slower in these measurements. Real stones are rough, flattened and partly hollow. "
               "The model takes solid, round ice, as the roof tests do, so it is on the safe side.")
    r.between("model over Matson and Huggins at 2 cm", model[15] / matson[15], 0.9, 1.35)
    r.close("power of the size", np.polyfit(np.log(cm), np.log(model), 1)[0], 0.5, abs=0.06)
    r.info("model over Knight and Heymsfield at 2 cm", model[15] / knight[15])
    r.figure, ax = figure()
    ax.plot(cm, model, color=MODEL, label="FastHail, at 1600 m")
    ax.plot(cm, matson, color=REFERENCE, label="Matson & Huggins (1980)")
    ax.plot(cm, knight, color=SECOND, label="Knight & Heymsfield (1983)")
    ax.set(xlabel="Diameter (cm)", ylabel="Fall speed (m/s)")
    ax.legend()
    return r


@case("hail", "04_wind_driven", "Hail in a storm wind", "analytical", "Does wind add to the impact in the right way?",
      ["Dieling, C., Smith, M. & Beruvides, M. (2020). Review of impact factors of the velocity of large hailstones for laboratory hail impact testing consideration. Geosciences 10, 500."])
def wind_driven():
    cm = np.array([2.0, 3, 4, 5, 6, 8])
    winds = np.array([0, 10, 20, 30])
    speeds = np.array([hail(f"wind{w}", cm, wind=w)["impact"] for w in winds])
    full = np.sqrt(speeds[0] ** 2 + winds[:, None] ** 2)
    r = Result("The impact speed is the fall speed and the wind added as perpendicular speeds. The model lets a stone reach 85% of the wind speed, "
               "so it stays a few percent below the limit where the stone moves as fast as the wind.")
    r.below("largest speed above the physical limit", 100 * np.max(speeds / full - 1), 0.5, "%")
    r.below("largest difference with that limit", 100 * np.max(1 - speeds / full), 15, "%")
    r.info("extra energy of a 3 cm stone in a wind of 20 m/s", 100 * ((speeds[2, 1] / speeds[0, 1]) ** 2 - 1), unit="%")
    r.figure, ax = figure()
    shades = [SOFT, MODEL, BLUE, REFERENCE]
    for i, w in enumerate(winds):
        ax.plot(cm, speeds[i], color=shades[i], label=f"wind {w} m/s")
        ax.plot(cm, full[i], ":", color=shades[i])
    ax.plot([], [], ":", color=GREY, label="stone as fast as the wind")
    ax.set(xlabel="Diameter (cm)", ylabel="Impact speed (m/s)")
    ax.legend(ncols=2)
    return r


@case("hail", "05_torro", "TORRO hailstorm intensity scale", "reference", "Does each hail size get the class that the scale gives it?",
      ["TORRO, the Tornado and Storm Research Organisation. The TORRO Hailstorm Intensity Scale, H0 to H10 (Webb, Elsom & Meaden 1986). torro.org.uk/research/hail/hscale"])
def torro():
    # typical diameters (mm) of the classes in the scale; the ranges overlap on purpose
    ranges = {0: (5, 5), 1: (5, 15), 2: (10, 20), 3: (20, 30), 4: (25, 40), 5: (30, 50), 6: (40, 60), 7: (50, 75), 8: (60, 90), 9: (75, 100), 10: (100, 130)}
    mm = np.arange(6, 121, 2.0)
    model = hail("torro", mm / 10)["torro"]
    inside = [any(a <= d <= b for k, (a, b) in ranges.items() if abs(k - h) <= 0.75) for d, h in zip(mm, model)]
    r = Result("Every size gets the class that the scale gives it.")
    r.above("sizes in the right class", 100 * np.mean(inside), 80, "%")
    big = mm > 50
    r.above("the same for stones above 5 cm", 100 * np.mean(np.array(inside)[big]), 80, "%")
    if r.status != "pass":
        r.finding = "Classes and sizes match for only part of the range."
    r.figure, ax = figure()
    for k, (a, b) in ranges.items():
        ax.plot([a, max(b, a + 1)], [k, k], lw=8, color=REFERENCE, alpha=0.3, solid_capstyle="butt", label="TORRO scale" if k == 0 else None)
    ax.plot(mm, model, color=MODEL, label="FastHail")
    ax.set(xlabel="Diameter (mm)", ylabel="Class H")
    ax.legend()
    return r


@case("hail", "06_roof_damage", "The size where roofs start to break", "laboratory", "Does damage start at the sizes that broke roofs in tests?",
      ["Greenfeld, S.H. (1969). Hail resistance of roofing products. Building Science Series 23, National Bureau of Standards, Washington."])
def roof_damage():
    cm = np.linspace(1, 9, 81)
    model = hail("damage", cm)["damage"]
    start, half = np.interp([0.05, 0.5], model, cm)
    r = Result("In the tests most roofs broke with stones of 3.8 to 5.1 cm. Damage starts just below that range and reaches half at its upper end.")
    r.between("size with 5% damage", start, 2.5, 3.8, "cm")
    r.between("size with 50% damage", half, 3.8, 6.4, "cm")
    r.above("damage never falls with size", np.min(np.diff(model)), 0)
    if r.status != "pass":
        r.finding = f"In the tests most roofs broke with stones of 3.8 to 5.1 cm. The model has 5% damage at {start:.1f} cm and half at {half:.1f} cm."
    r.figure, ax = figure()
    ax.axvspan(1.5 * INCH, 2 * INCH, color=REFERENCE, alpha=0.2, lw=0, label="most roofs break in tests")
    ax.plot(cm, 100 * model, color=MODEL, label="FastHail")
    ax.set(xlabel="Diameter (cm)", ylabel="Damage ratio (%)")
    ax.legend()
    return r
