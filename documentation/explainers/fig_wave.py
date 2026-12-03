"""FastWave explainer figures."""

import numpy as np
import matplotlib.patches as mpatches
from matplotlib.colors import ListedColormap
from scipy import ndimage

from style import *  # noqa

M = "fastwave"
A = MODEL_ACCENT[M]
SEA = "#2A6FB5"
SEA_LIGHT = "#9CC7EE"


# ---------------------------------------------------------------------------
def fig1_components():
    ex = Explainer(M, 1, "What makes the sea rise during a storm?",
                   "The extreme water level at the coast is a stack: tide, storm surge, wave set-up and wave run-up.",
                   height=5.5, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[1.35, 1], wspace=0.25)
    ax = ex.fig.add_subplot(gs[0, 0])
    panel(ax, "A", "Water-level components at the shore", A)
    scene(ax, (0, 100), (-6, 9))
    x = np.linspace(0, 100, 500)
    beach = np.where(x < 50, -5 + x * 0.05, -2.5 + (x - 50) * 0.24)
    beach = np.minimum(beach, 5.6)
    levels = [("Mean sea level", 0.0, SEA), ("+ high tide", 1.2, "#3E86CF"), ("+ storm surge", 2.4, "#5C9EE0"),
              ("+ wave set-up", 3.0, "#7DB3EA"), ("+ run-up (2%)", 4.6, "#B9D8F5")]
    prev = -6
    for i, (n, lvl, c) in enumerate(levels):
        xr = x[beach < lvl]
        ax.fill_between(x, np.maximum(beach, prev), np.maximum(beach, lvl), where=beach < lvl, color=c, lw=0,
                        zorder=2 + i * 0.1)
        prev = lvl
    ax.fill_between(x, -6, beach, color="#E7D3A6", zorder=4)
    ax.plot(x, beach, color="#B08D4A", lw=1.2, zorder=5)
    # waves on top of set-up
    xw = np.linspace(30, 70, 300)
    ax.plot(xw, 3.0 + 0.55 * np.sin(xw * 0.55) * np.clip((70 - xw) / 25, 0, 1), color="white", lw=1.3, zorder=6)
    # stacked bar legend on the right
    bx = 3
    prev = 0.0
    for n, lvl, c in levels[1:]:
        ax.add_patch(mpatches.Rectangle((bx, prev), 4.5, lvl - prev, fc=c, ec="white", lw=1.0, zorder=7))
        ax.text(bx + 5.5, (prev + lvl) / 2, n, ha="left", va="center", fontsize=7.6, color=INK, zorder=8,
                bbox=dict(boxstyle="round,pad=0.12", fc="white", ec="none", alpha=0.85))
        prev = lvl
    ax.plot([bx - 0.5, bx + 5], [0, 0], color=INK, lw=1.0, zorder=8)
    ax.text(bx + 5.5, -0.3, "mean sea level", fontsize=7.4, va="top", color="white", zorder=8)
    for xb in [88, 95]:
        draw_building(ax, xb - 2.2, 4.4, 2.2, base=np.interp(xb, x, beach), windows=False, z=6)
    badge(ax, 36, 1.8, 1, A)
    badge(ax, 50, 3.9, 2, A)
    badge(ax, 75, 5.6, 3, A)

    ax = chart(ex.fig.add_subplot(gs[0, 1]))
    panel(ax, "B", "Water level through a storm", A)
    t = np.linspace(0, 72, 600)
    tide = 1.2 * np.cos(2 * np.pi * (t - 36) / 12.42)
    surge = 1.4 * np.exp(-((t - 38) / 9) ** 2)
    setup = 0.6 * np.exp(-((t - 38) / 8) ** 2)
    total = tide + surge + setup
    ax.plot(t, tide, color=INK2, lw=1.2, ls=(0, (4, 3)), label="tide only")
    ax.fill_between(t, tide, tide + surge, color="#5C9EE0", alpha=0.35, lw=0, label="surge")
    ax.fill_between(t, tide + surge, total, color="#7DB3EA", alpha=0.6, lw=0, label="wave set-up")
    ax.plot(t, total, color=A, lw=2.2, label="total still-water level")
    ip = np.argmax(total)
    ax.plot(t[ip], total[ip], "o", color=DANGER, ms=7, mec="white", mew=1.2, zorder=5)
    ax.text(t[ip] + 2, total[ip] + 0.05, f"peak of threat {total[ip]:.1f} m", fontsize=7.8, color=DANGER,
            fontweight="bold")
    ax.set_xlim(0, 72)
    ax.set_ylim(-1.6, 4.2)
    ax.set_xlabel("Hours")
    ax.set_ylabel("Water level above mean sea level (m)")
    ax.legend(loc="upper left", fontsize=7.4)
    ex.key([
        (1, "Tide and surge.", "Astronomical tide plus the storm's wind push and low air pressure (≈1 cm per hPa)."),
        (2, "Wave set-up.", "Breaking waves pile water up against the shore, raising the mean level."),
        (3, "Run-up.", "Individual waves rush further up the beach; FastWave uses the level exceeded by 2% of waves."),
    ])
    return ex.save("water_level_stack")


# ---------------------------------------------------------------------------
def fig2_connected():
    ex = Explainer(M, 2, "Why not just colour everything below the water level?",
                   "A 'bathtub' map floods every low spot. In reality water can only reach land that is connected to the sea.",
                   height=5.4, key_rows=1)
    gs = ex.grid(1, 3, width_ratios=[1, 1, 0.55], wspace=0.08, left=0.04, right=0.98)
    ny, nx = 90, 120
    yy, xx = np.mgrid[0:ny, 0:nx]
    dem = (xx - 22) * 0.06 + 0.4 * np.sin(yy / 9.0) + 0.3 * np.cos(xx / 7.0)
    dune = 3.6 * np.exp(-((xx - 40 - 4 * np.sin(yy / 14)) / 3.0) ** 2)
    gap = np.exp(-((yy - 70) / 4.0) ** 2)
    dem += dune * (1 - gap)
    dem -= 1.6 * gap * np.exp(-((xx - 46) / 14) ** 2)
    dem += -2.6 * np.exp(-(((xx - 68) / 14) ** 2 + ((yy - 35) / 16) ** 2))   # polder behind the dune
    dem += -2.0 * np.exp(-(((xx - 75) / 9) ** 2 + ((yy - 75) / 8) ** 2))     # low area near the gap
    level = 1.6
    sea = xx < 6
    below = dem < level
    lab, _ = ndimage.label(below)
    connected = np.isin(lab, np.unique(lab[sea & below]))
    land_cmap = ListedColormap(["#E9E2C9", "#D8CDA3", "#C6B57E", "#AFA068", "#94874F"])
    for i, (mask, title, letter) in enumerate([(below, "Bathtub: all land below 1.6 m", "A"),
                                               (connected, "Connected: only what the sea can reach", "B")]):
        ax = ex.fig.add_subplot(gs[0, i])
        panel(ax, letter, title, A)
        ax.imshow(np.clip(dem, -1, 6), origin="lower", cmap=land_cmap, extent=[0, nx, 0, ny], vmin=-1, vmax=6)
        ax.contour(np.arange(nx) + 0.5, np.arange(ny) + 0.5, dem, levels=[2.5, 3.5], colors="#8B7D4A", linewidths=0.5)
        wat = np.ma.masked_where(~mask, np.ones_like(dem))
        ax.imshow(wat, origin="lower", cmap=ListedColormap([SEA_LIGHT if i == 0 else SEA]), extent=[0, nx, 0, ny],
                  alpha=0.85, interpolation="nearest")
        ax.set_xticks([]); ax.set_yticks([])
        for s_ in ax.spines.values():
            s_.set_color(MUTED)
        label(ax, 3, 86, "sea", ha="left", size=7.6, color="white", halo=False, weight="bold")
        label(ax, 44, 10, "dune", size=7.4)
        if i == 0:
            badge(ax, 68, 35, 1, A)
            label(ax, 68, 26, "flooded?", size=7.4, color=DANGER)
        else:
            badge(ax, 68, 35, 2, A)
            label(ax, 68, 26, "dry: no path", size=7.4, color=SAFE)
            badge(ax, 42, 79, 3, A)
    ax = ex.fig.add_subplot(gs[0, 2])
    ax.set_axis_off()
    ax.text(0.05, 0.86, "Flooded area", fontsize=9, fontweight="bold", color=INK, transform=ax.transAxes)
    a1 = below.sum() - sea.sum()
    a2 = connected.sum() - sea.sum()
    ax.bar([0.25, 0.7], [a1, a2], width=0.3, color=[SEA_LIGHT, SEA], transform=ax.transData)
    ax.set_xlim(0, 1)
    ax.set_ylim(0, a1 * 1.35)
    ax.text(0.25, a1 * 1.03, "bathtub", ha="center", fontsize=7.6, color=INK)
    ax.text(0.7, a2 * 1.03 + a1 * 0.02, "connected", ha="center", fontsize=7.6, color=INK)
    ax.text(0.7, a2 / 2, f"−{(1 - a2 / a1) * 100:.0f}%", ha="center", fontsize=9, color="white", fontweight="bold")
    ex.key([
        (1, "Over-prediction.", "Bathtub maps flood low polders hidden behind dunes and dikes."),
        (2, "Hydraulic connection.", "FastWave fills outward from the sea, cell by cell, only where water can flow."),
        (3, "Weak spots.", "A low gap in the dune lets the sea in — the connected fill finds it automatically."),
    ])
    return ex.save("connected_flooding")


# ---------------------------------------------------------------------------
def fig3_decay():
    ex = Explainer(M, 3, "How far do storm waves reach inland?",
                   "Waves lose energy to friction as they cross the land; rough surfaces such as mangroves stop them quickly.",
                   height=5.3, key_rows=1)
    gs = ex.grid(2, 1, height_ratios=[1, 1.15], hspace=0.38, left=0.08)
    ax = ex.fig.add_subplot(gs[0, 0])
    panel(ax, "A", "Overtopping wave crossing different coastal edges (schematic)", A)
    scene(ax, (0, 600), (-3, 8))
    x = np.linspace(0, 600, 800)
    ground = np.where(x < 80, -2 + x * 0.03, 0.4)
    ax.fill_between(x, -3, ground, color="#E7D3A6", zorder=2)
    ax.fill_between(x, ground, 1.0, where=ground < 1.0, color=SEA_LIGHT, zorder=1.5, lw=0)
    H = 2.0
    k = 1.35 * 0.15 * 0.1 / H
    env = H * np.exp(-np.maximum(x - 80, 0) * k)
    ax.fill_between(x[x > 60], 1.0, 1.0 + env[x > 60] * (0.5 + 0.5 * np.sin(x[x > 60] / 9.0)) * 0.9,
                    color=SEA, alpha=0.75, zorder=3, lw=0)
    for xt in np.arange(110, 330, 11):
        ax.plot([xt, xt], [0.4, 2.0], color="#7C5A3A", lw=1.2, zorder=4)
        ax.add_patch(mpatches.Ellipse((xt, 2.6), 13, 1.6, fc="#2F7D4F", ec="none", zorder=4.1))
    label(ax, 220, 6.4, "mangrove belt", size=7.8, color="#1F5F3A", weight="bold")
    for xb in [420, 470, 520]:
        draw_building(ax, xb - 14, 28, 2.4, base=0.4, windows=False, z=4)
    label(ax, 470, 6.4, "village", size=7.8)
    arrow(ax, 8, 4.6, 50, 4.6, color=INK, lw=1.8, head=8)
    ax.text(10, 6.0, "storm waves", fontsize=7.6, color=INK)
    badge(ax, 90, 4.4, 1, A)

    ax = chart(ex.fig.add_subplot(gs[1, 0]))
    panel(ax, "B", "Wave height remaining with distance inland (2 m wave, 10 s period)", A)
    d = np.linspace(0, 1500, 600)
    for n, col, lab in [(0.03, SERIES[3], "sand / short grass  (n ≈ 0.03)"),
                        (0.08, SERIES[0], "built-up area  (n ≈ 0.08)"),
                        (0.15, SERIES[5], "mangrove / coastal forest  (n ≈ 0.15)")]:
        rate = 1.35 * n * 0.1 / max(H, 0.01)
        ax.plot(d, H * np.exp(-d * rate), color=col, lw=2.2, label=lab)
    ax.axhline(0.5, color=MUTED, lw=0.8, ls=":")
    ax.text(1490, 0.53, "0.5 m: unsafe to stand", ha="right", fontsize=7.4, color=INK2)
    ax.set_xlim(0, 1500)
    ax.set_ylim(0, 2.1)
    ax.set_xlabel("Distance from the shoreline (m)")
    ax.set_ylabel("Wave height (m)")
    ax.legend(loc="upper right", fontsize=7.6)
    formula(ax, 0.36, 0.72, r"$H(x+\Delta x) = H(x)\,e^{-\Delta x\;c\,n\,f\,/\,\max(h,H)}$", size=9.2)
    badge(ax, 240, 0.45, 2, A)
    ex.key([
        (1, "Overland propagation.", "Above the still-water level, the wave part of the water decays with every cell it crosses."),
        (2, "Roughness matters.", "Decay scales with Manning roughness n and wave frequency f: forests and buildings dissipate more."),
        ("i", "Nature-based defences.", "Mangrove or dune planting can be tested by changing land cover in the CLI."),
    ])
    return ex.save("wave_decay")


FIGURES = [fig1_components, fig2_connected, fig3_decay]

if __name__ == "__main__":
    for f in FIGURES:
        print(f())
