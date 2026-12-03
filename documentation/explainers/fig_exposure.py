"""FastExposure (FastRisk) explainer figures."""

import numpy as np
import matplotlib.patches as mpatches

from style import *  # noqa

M = "fastexposure"
A = MODEL_ACCENT[M]

# Curves copied from model/fastrisk/fastrisk_vulnerability.h
JRC_DEPTH = [0.0, 0.5, 1.0, 1.5, 2.0, 3.0, 4.0, 5.0, 6.0]
JRC_RES = {"fluvial": [0, 25, 40, 50, 60, 75, 85, 92, 100],
           "pluvial": [0, 20, 35, 45, 55, 70, 80, 88, 100],
           "coastal": [0, 32, 50, 62, 72, 84, 91, 96, 100]}
WIND_V = [15, 20, 25, 30, 35, 40, 48, 56, 65, 75]
WIND_RES = [0, 0.5, 2, 6, 15, 30, 55, 75, 90, 100]
WIND_COM = [0, 0.2, 1.5, 5, 12, 25, 48, 70, 88, 100]
SLIDE_H = [0, 0.2, 0.5, 1.0, 1.5, 2.0, 3.0, 4.0]
SLIDE_RES = [0, 8, 25, 55, 80, 95, 100, 100]
HEAT_T = [20, 28, 32, 35, 40, 45, 50, 55]
HEAT_RES = [0, 0, 2, 6, 15, 30, 55, 80]


# ---------------------------------------------------------------------------
def fig1_chain():
    ex = Explainer(M, 1, "From a hazard map to money: the risk chain",
                   "Risk is where three things meet: a hazard strong enough to cause damage, assets in its path, and how fragile those assets are.",
                   height=3.9, key_rows=0)
    gs = ex.grid(1, 1, pad_bottom=0.0)
    ax = ex.fig.add_subplot(gs[0, 0])
    ax.set_xlim(0, 100)
    ax.set_ylim(0, 40)
    ax.set_axis_off()
    steps = [("1", "Hazard", "Peak water depth, gust speed,\ndebris depth or temperature\nfrom the FastHazard models", "#1F6FD1"),
             ("2", "Exposure", "Buildings, roads and land\nparcels overlapping the\nhazard (OSM or your own file)", "#14906C"),
             ("3", "Vulnerability", "Damage curve: what share of\nthe value is lost at that\nintensity (0–100%)", "#C27C00"),
             ("4", "Loss", "Damage ratio × replacement\nvalue, summed per asset,\nper area and per peril", "#D62F2F")]
    w, gap = 21.5, 4.2
    for i, (n, t, d, c) in enumerate(steps):
        x0 = 1 + i * (w + gap)
        ax.add_patch(mpatches.FancyBboxPatch((x0, 6), w, 28, boxstyle="round,pad=0.3,rounding_size=1.5",
                                             fc="white", ec=c, lw=1.6))
        ax.add_patch(mpatches.Rectangle((x0, 30.5), w, 3.5, fc=c, ec="none"))
        ax.text(x0 + 1.5, 32.25, f"{n}  {t}", fontsize=10.5, fontweight="bold", color="white", va="center")
        ax.text(x0 + w / 2, 15, d, fontsize=8.4, color=INK2, ha="center", va="center", linespacing=1.4)
        # icon row
        ix, iy = x0 + w / 2, 24.5
        if i == 0:
            ax.add_patch(mpatches.Rectangle((ix - 6, iy - 2.2), 12, 4.4, fc="#BFDDFB", ec="none"))
            ax.add_patch(mpatches.Rectangle((ix - 6, iy - 2.2), 12, 2.0, fc=WATER, ec="none"))
        elif i == 1:
            for k in range(3):
                ax.add_patch(mpatches.Rectangle((ix - 6 + k * 4.5, iy - 2.2), 3.0, 2.4 + k * 0.9, fc=BUILDING,
                                                ec=BUILDING_EDGE, lw=0.8))
        elif i == 2:
            xx = np.linspace(ix - 6, ix + 6, 50)
            yy = iy - 2.2 + 4.4 * (1 - np.exp(-(xx - xx[0]) / 4))
            ax.plot(xx, yy, color=c, lw=2.0)
            ax.plot([ix - 6, ix - 6, ix + 6], [iy + 2.4, iy - 2.2, iy - 2.2], color=MUTED, lw=0.8)
        else:
            ax.text(ix, iy, "€ $", fontsize=17, fontweight="bold", color=c, ha="center", va="center")
        if i < 3:
            arrow(ax, x0 + w + 0.5, 20, x0 + w + gap - 0.5, 20, color=INK2, lw=1.8, head=8)
    ax.text(50, 1.6, "Compound events: when several perils hit the same asset, damage ratios are combined so the total can never exceed 100%.",
            fontsize=8.4, color=INK, ha="center")
    return ex.save("risk_chain")


# ---------------------------------------------------------------------------
def fig2_curves():
    ex = Explainer(M, 2, "Damage curves: how fragile is each asset?",
                   "The same intensity causes very different losses depending on the peril and the type of asset.",
                   height=5.4, key_rows=1)
    gs = ex.grid(1, 4, wspace=0.38)
    ax = chart(ex.fig.add_subplot(gs[0, 0]))
    panel(ax, "A", "Flood (JRC, residential)", A)
    for (k, col) in [("coastal", SERIES[0]), ("fluvial", SERIES[2]), ("pluvial", SERIES[3])]:
        ax.plot(JRC_DEPTH, JRC_RES[k], color=col, lw=2.2, marker="o", ms=4, mec="white", mew=0.8, label=k)
    ax.set_xlabel("Water depth (m)")
    ax.set_ylabel("Damage (% of value)")
    ax.set_xlim(0, 6)
    ax.set_ylim(0, 105)
    ax.legend(loc="lower right", title="flood type", title_fontsize=7.4, fontsize=7.4)
    ax.annotate("first 50 cm:\n20–32%", (0.5, 26), (1.4, 10), fontsize=7.6, color=INK,
                arrowprops=dict(arrowstyle="-", color=INK2, lw=0.8))
    badge(ax, 0.5, 40, 1, A)

    ax = chart(ex.fig.add_subplot(gs[0, 1]))
    panel(ax, "B", "Wind (gust at roof level)", A)
    ax.plot(WIND_V, WIND_RES, color=SERIES[0], lw=2.2, marker="o", ms=4, mec="white", mew=0.8, label="residential")
    ax.plot(WIND_V, WIND_COM, color=SERIES[1], lw=2.2, marker="o", ms=4, mec="white", mew=0.8, label="commercial")
    ax.set_xlabel("Peak gust (m/s)")
    ax.set_xlim(15, 75)
    ax.set_ylim(0, 105)
    ax.legend(loc="upper left")
    ax.axvspan(15, 30, color="#F1F5F9", lw=0, zorder=0)
    ax.text(22.5, 50, "little\ndamage", ha="center", fontsize=7.6, color=INK2)
    badge(ax, 45, 30, 2, A)

    ax = chart(ex.fig.add_subplot(gs[0, 2]))
    panel(ax, "C", "Debris flow", A)
    ax.plot(SLIDE_H, SLIDE_RES, color="#9A5B2E", lw=2.2, marker="o", ms=4, mec="white", mew=0.8)
    ax.set_xlabel("Debris depth (m)")
    ax.set_xlim(0, 4)
    ax.set_ylim(0, 105)
    badge(ax, 1.4, 45, 3, A)

    ax = chart(ex.fig.add_subplot(gs[0, 3]))
    panel(ax, "D", "Heat (building systems)", A)
    ax.plot(HEAT_T, HEAT_RES, color=HEAT, lw=2.2, marker="o", ms=4, mec="white", mew=0.8)
    ax.set_xlabel("Max. temperature (°C)")
    ax.set_xlim(20, 56)
    ax.set_ylim(0, 105)
    ax.text(22, 60, "slow, partial\ndamage: cooling,\nroofs, wiring", fontsize=7.4, color=INK2)
    ex.key([
        (1, "Floods hurt early.", "Floors, walls and fittings are damaged as soon as water enters; salt water does more."),
        (2, "Wind has a threshold.", "Below ~30 m/s little breaks; beyond 40 m/s roofs and windows fail quickly."),
        (3, "Debris is brutal.", "A 1 m debris flow destroys over half a house. Custom CSV curves can replace any default."),
    ])
    return ex.save("damage_curves")


# ---------------------------------------------------------------------------
def fig3_compound():
    ex = Explainer(M, 3, "Combining perils and adding up the loss",
                   "Damage from several perils is combined so it never exceeds 100%; losses are then summed over all assets.",
                   height=5.0, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[1, 1.15], wspace=0.3)
    ax = chart(ex.fig.add_subplot(gs[0, 0]), grid=False)
    panel(ax, "A", "One house, hit by wind and flood", A)
    mw = np.interp(42, WIND_V, WIND_RES) / 100
    mf = np.interp(1.0, JRC_DEPTH, JRC_RES["coastal"]) / 100
    comb = 1 - (1 - mw) * (1 - mf)
    naive = mw + mf
    vals = [("Wind\n42 m/s gust", mw, SERIES[0]), ("Coastal flood\n1.0 m", mf, SERIES[2]),
            ("Simple sum\n(wrong)", naive, "#CBD5E1"), ("Combined", comb, A)]
    x = np.arange(len(vals))
    for xi, (n, v, c) in zip(x, vals):
        ax.bar(xi, v * 100, color=c, width=0.62, hatch="//" if "wrong" in n else None, edgecolor="white")
        ax.text(xi, v * 100 + 2, f"{v*100:.0f}%", ha="center", fontsize=8.6, fontweight="bold", color=INK)
    ax.axhline(100, color=DANGER, lw=0.9, ls=":")
    ax.text(3.3, 101.5, "100%", fontsize=7.4, color=DANGER, ha="center")
    ax.set_xticks(x)
    ax.set_xticklabels([v[0] for v in vals], fontsize=7.8, color=INK)
    ax.tick_params(axis="x", length=0)
    ax.set_ylim(0, 128)
    ax.set_yticks([0, 20, 40, 60, 80, 100])
    ax.set_ylabel("Damage (% of value)")
    formula(ax, 0.27, 0.90, r"$MDR = 1-\prod_k (1-MDR_k)$", size=9.6)

    ax = ex.fig.add_subplot(gs[0, 1])
    panel(ax, "B", "Street-level result (example values)", A)
    ax.set_xlim(0, 100)
    ax.set_ylim(0, 60)
    ax.set_axis_off()
    rng = np.random.default_rng(2)
    depth = lambda x: max(0.0, 1.8 - x / 40)
    houses = []
    for i in range(5):
        for j in range(3):
            x0 = 5 + i * 18
            y0 = 6 + j * 17
            d = depth(x0 + 6) + rng.normal(0, 0.1)
            d = max(0, d)
            mdr = np.interp(d, JRC_DEPTH, JRC_RES["fluvial"]) / 100
            area = rng.uniform(80, 160)
            loss = mdr * area * 1500
            houses.append(loss)
            c = __import__("matplotlib").colormaps["OrRd"](0.15 + 0.8 * mdr / 0.6)
            ax.add_patch(mpatches.Rectangle((x0, y0), 13, 12, fc=c, ec=BUILDING_EDGE, lw=0.8))
            ax.text(x0 + 6.5, y0 + 6, f"€{loss/1000:.0f}k", ha="center", va="center", fontsize=7.0,
                    color="white" if mdr > 0.3 else INK, fontweight="bold" if mdr > 0.3 else "normal")
    ax.add_patch(mpatches.Rectangle((0, 0), 100, 60, fc="none", ec=MUTED, lw=0.8))
    arrow(ax, 30, 57, 2, 57, color=WATER_DEEP, lw=1.6, head=6)
    ax.text(32, 57, "deeper water toward the river (left)", fontsize=7.4, color=WATER_DEEP, va="center")
    ax.text(50, -4.5, f"Total for this block: €{sum(houses)/1e6:.2f} million   (MDR × floor area × €1,500/m²)",
            ha="center", fontsize=8.2, color=INK, fontweight="bold")
    ex.key([
        ("×", "No double counting.", "Each peril damages what the other left standing, so 36% + 50% gives 68%, not 86%."),
        ("Σ", "Loss per asset.", "Mean damage ratio × replacement value (floor area × cost per m², or road length × cost)."),
        ("i", "Outputs.", "Per-building values in GeoPackage/PMTiles plus a JSON summary per peril and asset type."),
    ])
    return ex.save("compound_loss")


FIGURES = [fig1_chain, fig2_curves, fig3_compound]

if __name__ == "__main__":
    for f in FIGURES:
        print(f())
