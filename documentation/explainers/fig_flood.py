"""FastFlood explainer figures."""

import numpy as np
import matplotlib.patches as mpatches
from matplotlib.colors import LinearSegmentedColormap

from style import *  # noqa

M = "fastflood"
A = MODEL_ACCENT[M]


def terrain_profile(x):
    """Hill -> terrace with a hollow -> slope -> channel -> floodplain town."""
    x = np.asarray(x, dtype=float)
    z = 28 + 42 / (1 + np.exp((x - 16) / 6.5)) + 16 / (1 + np.exp((x - 57) / 5.5))
    z += -5.5 * np.exp(-((x - 37) / 3.4) ** 2)          # hollow on the terrace
    z += -8.0 * np.exp(-((x - 80) / 2.2) ** 2)          # channel
    z += -3.5 * np.exp(-((x - 108) / 12.0) ** 2)        # low floodplain
    z -= 0.03 * (x - 60) * (x > 60)
    return z


def _fill_hollow(x, z, xc, half=9.0):
    m = (x > xc - half) & (x < xc + half)
    xs, zs = x[m], z[m]
    i0 = np.argmin(zs)
    level = min(zs[:i0].max(), zs[i0:].max())
    return xs, zs, level


# ---------------------------------------------------------------------------
def fig1_cycle():
    ex = Explainer(M, 1, "Where does the rain go?",
                   "In a storm, rain splits between the soil, hollows in the land and fast surface runoff that gathers into rivers.",
                   height=5.3, key_rows=2)
    gs = ex.grid(1, 1, pad_bottom=0.015)
    ax = ex.fig.add_subplot(gs[0, 0])
    panel(ax, "A", "A catchment in cross-section (vertical scale exaggerated)", A)
    scene(ax, (0, 140), (12, 108))
    x = np.linspace(0, 140, 1400)
    z = terrain_profile(x)
    ax.fill_between(x, 12, z, color=SOIL, zorder=2)
    ax.fill_between(x, 12, z - 7, color=SOIL_DARK, zorder=2, alpha=0.55)
    ax.fill_between(x, z - 3.0, z, where=(x < 74), color="#A9C8E6", alpha=0.75, zorder=3, lw=0)
    ax.plot(x, z, color=VEG, lw=2.4, zorder=4)
    xs, zs, lvl = _fill_hollow(x, z, 37)
    ax.fill_between(xs, zs, lvl, where=zs < lvl, color=WATER, zorder=5, lw=0)
    xs, zs, lvl = _fill_hollow(x, z, 80, 5)
    ax.fill_between(xs, zs, lvl, where=zs < lvl, color=WATER, zorder=5, lw=0)
    xf = x[(x > 84) & (x < 134)]
    zf = terrain_profile(xf)
    wl = zf.min() + 4.2
    ax.fill_between(xf, zf, wl, where=zf < wl, color=WATER, alpha=0.8, zorder=5, lw=0)
    for xb, hb in [(98, 6.0), (108, 7.5), (118, 6.0)]:
        zb = terrain_profile(np.array([xb]))[0]
        draw_building(ax, xb - 2.8, 5.6, hb, base=zb, roof="gable", windows=False, z=6)
    for x0, x1 in [(8, 30), (44, 74)]:
        xo = x[(x > x0) & (x < x1)]
        ax.plot(xo, terrain_profile(xo) + 0.9, color=WATER, lw=2.6, zorder=6)
    for xa in [14, 52, 62]:
        za = terrain_profile(np.array([xa, xa + 4]))
        arrow(ax, xa, za[0] + 3.6, xa + 4, za[1] + 3.6, color=WATER_DEEP, lw=1.6, head=7)
    draw_cloud(ax, 24, 100, 4.6)
    draw_cloud(ax, 56, 101, 4.0)
    rain(ax, 12, 70, 93, 70, n=36, seed=3)
    for xi in [7, 26, 47]:
        zi = terrain_profile(np.array([xi]))[0]
        arrow(ax, xi, zi + 2.5, xi, zi - 4.5, color="#1E3A8A", lw=1.8, head=6, z=7)
    arrow(ax, 130, wl + 2.5, 139, wl + 2.5, color=WATER_DEEP, lw=2.2, head=8)
    label(ax, 37, 52.5, "hollow", size=7.6, color=INK2)
    label(ax, 80, 35.0, "channel", size=7.6, color=INK2)
    badge(ax, 8, 90, 1, A)
    badge(ax, 3, 62, 2, A)
    badge(ax, 37, 60.5, 3, A)
    badge(ax, 66, 52, 4, A)
    badge(ax, 80, 43.5, 5, A)
    badge(ax, 108, 42, 6, A)
    ex.key([
        (1, "Rain.", "A design storm or radar/forecast rainfall falls on every grid cell."),
        (2, "Infiltration.", "The soil soaks up water at a rate that falls as it wets (Green-Ampt)."),
        (3, "Depression storage.", "Hollows fill up before any water can pass them."),
        (4, "Runoff.", "What the soil cannot take runs downhill, collecting along flow paths."),
        (5, "Channels.", "Streams carry water fast; when full they spill onto the land."),
        (6, "Flooding.", "Water spreads across low ground: depth, speed and arrival time are mapped."),
    ], ncols=3)
    return ex.save("where_rain_goes")


# ---------------------------------------------------------------------------
def green_ampt_rate(t_h, Ks, psi, dtheta, rain):
    """Infiltration rate (mm/h) under constant rain using ponding-time Green-Ampt."""
    t = np.asarray(t_h)
    S = psi * dtheta
    # ponding: rain > Ks; F_p = Ks*S/(rain-Ks)
    if rain <= Ks:
        return np.full_like(t, rain, dtype=float)
    Fp = Ks * S / (rain - Ks)
    tp = Fp / rain
    f = np.empty_like(t, dtype=float)
    F = Fp
    dt = t[1] - t[0]
    for i, ti in enumerate(t):
        if ti <= tp:
            f[i] = rain
            F = rain * ti
        else:
            fi = Ks * (1 + S / max(F, 1e-6))
            fi = min(fi, rain)
            f[i] = fi
            F += fi * dt
    return f


def fig2_infiltration():
    ex = Explainer(M, 2, "How fast can the soil drink?",
                   "At first dry soil soaks up water quickly; as it fills, the uptake slows to its saturated conductivity.",
                   height=5.2, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[0.75, 1.35], wspace=0.25)

    ax = ex.fig.add_subplot(gs[0, 0])
    panel(ax, "A", "Soil column during rain", A)
    scene(ax, (0, 10), (-12, 4), sky=False)
    ax.add_patch(mpatches.Rectangle((2, -11), 6, 11, fc="#E8D2B4", ec=SOIL_DARK, lw=1.2, zorder=2))
    ax.add_patch(mpatches.Rectangle((2, -5), 6, 5, fc="#8FB6D9", ec="none", zorder=3))
    ax.add_patch(mpatches.Rectangle((2, 0), 6, 0.6, fc=WATER, ec="none", zorder=3))
    xs = np.linspace(2, 8, 50)
    ax.plot(xs, -5 + 0.15 * np.sin(xs * 6), color=WATER_DEEP, lw=1.6, zorder=4)
    rain(ax, 2.3, 7.7, 3.8, 0.9, n=14, seed=4)
    ax.text(5, 0.95, "ponded water", ha="center", fontsize=7.4, color=WATER_DEEP, va="bottom", zorder=6)
    ax.text(5, -2.6, "wet soil\n(saturated)", ha="center", fontsize=7.8, color=INK, zorder=5)
    ax.text(5, -10.3, "dry soil", ha="center", fontsize=7.8, color=INK2, zorder=5)
    ax.text(8.3, -5, "wetting\nfront", fontsize=7.4, color=WATER_DEEP, va="center", zorder=5)
    dim(ax, 1.4, 0, 1.4, -5, "", color=INK2)
    ax.text(1.1, -2.5, "F/Δθ", rotation=90, ha="right", va="center", fontsize=7.6, color=INK2)
    for xa in [3.5, 6.5]:
        arrow(ax, xa, -5.6, xa, -7.2, color=WATER_DEEP, lw=1.4, head=6)
    ax.text(5, -8.2, "suction ψ pulls\nwater downward", ha="center", fontsize=7.2, color=WATER_DEEP, zorder=6)
    badge(ax, 9.3, -2.0, 1, A)
    badge(ax, 9.3, -7.5, 2, A)

    ax = chart(ex.fig.add_subplot(gs[0, 1]))
    panel(ax, "B", "Infiltration rate during a 30 mm/h storm", A)
    t = np.linspace(0, 3, 600)
    rainI = 30.0
    soils = [("Sandy soil", 117.8, 49.5, 0.42, SERIES[3]),
             ("Loam", 13.2, 88.9, 0.43, SERIES[2]),
             ("Clay", 1.0, 316.3, 0.38, SERIES[1])]
    for name, Ks, psi, dth, col in soils:
        f = green_ampt_rate(t, Ks, psi, dth, rainI)
        ax.plot(t * 60, f, color=col, lw=2.2, label=f"{name} (K$_{{sat}}$ = {Ks:g} mm/h)")
        if name == "Loam":
            ax.fill_between(t * 60, f, rainI, color="#BFDDFB", alpha=0.8, lw=0, zorder=1)
    ax.axhline(rainI, color=WATER_DEEP, lw=1.6, ls=(0, (5, 3)))
    ax.text(178, rainI + 0.8, "rain intensity 30 mm/h", ha="right", va="bottom", fontsize=7.8, color=WATER_DEEP)
    ax.text(128, 26.6, "runoff from loam", fontsize=7.8, color=WATER_DEEP, ha="center", fontweight="bold")
    ax.text(30, 31.2, "sand absorbs all the rain", fontsize=7.6, color="#B07800", ha="center", va="bottom")
    ax.set_xlim(0, 180)
    ax.set_ylim(0, 37)
    ax.set_xlabel("Time since start of rain (min)")
    ax.set_ylabel("Infiltration rate (mm/h)")
    ax.legend(loc="center right", bbox_to_anchor=(1.0, 0.33))
    formula(ax, 0.36, 0.45, r"$f = K_{sat}\left(1 + \dfrac{\psi\,\Delta\theta}{F}\right)$", size=10.5)
    badge(ax, 9, 25, 3, A)
    ex.key([
        (1, "Wet zone grows.", "Infiltrated water F saturates a layer that thickens with time."),
        (2, "Suction.", "Dry soil below pulls water in (ψ); the pull weakens as the wet layer deepens."),
        (3, "Ponding & runoff.", "Once rain outpaces the soil, the surplus becomes runoff. Clay ponds within minutes."),
    ])
    return ex.save("infiltration")


# ---------------------------------------------------------------------------
def fig3_contributing():
    ex = Explainer(M, 3, "Does the whole catchment send water at once?",
                   "Not in a short storm. Water from far corners is still on its way when the rain stops, so peaks are lower.",
                   height=5.4, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[1, 1.15], wspace=0.25)

    ax = ex.fig.add_subplot(gs[0, 0])
    panel(ax, "A", "Travel-time zones to the outlet", A)
    ax.set_xlim(-1.1, 1.1)
    ax.set_ylim(-0.25, 1.95)
    ax.set_aspect("equal")
    ax.set_axis_off()
    th = np.linspace(0, 2 * np.pi, 300)
    r = 1 + 0.12 * np.sin(3 * th) + 0.06 * np.cos(5 * th)
    bx = 0.95 * r * np.cos(th) * 0.95
    by = 0.85 + 0.95 * r * np.sin(th)
    outlet = np.array([0.0, -0.08])
    yy, xx = np.mgrid[-0.3:2.0:300j, -1.2:1.2:300j]
    from matplotlib.path import Path
    inside = Path(np.c_[bx, by]).contains_points(np.c_[xx.ravel(), yy.ravel()]).reshape(xx.shape)
    dist = np.hypot(xx - outlet[0], (yy - outlet[1]) * 0.9)
    tt = np.ma.masked_where(~inside, dist / dist[inside].max())
    cmap = LinearSegmentedColormap.from_list("tt", ["#1D4ED8", "#93C5FD", "#EFF6FF"])
    ax.contourf(xx, yy, tt, levels=[0, 0.2, 0.4, 0.6, 0.8, 1.0], cmap=cmap, zorder=1)
    ax.contour(xx, yy, tt, levels=[0.2, 0.4, 0.6, 0.8], colors="white", linewidths=1.0, zorder=2)
    ax.plot(bx, by, color=INK2, lw=1.4, zorder=3)
    # river network
    ax.plot([0, 0.05, -0.1, -0.05], [-0.08, 0.5, 1.1, 1.6], color=WATER_DEEP, lw=2.2, zorder=4)
    ax.plot([0.05, 0.55, 0.75], [0.5, 0.9, 1.3], color=WATER_DEEP, lw=1.5, zorder=4)
    ax.plot([-0.1, -0.6, -0.8], [1.1, 1.3, 1.0], color=WATER_DEEP, lw=1.5, zorder=4)
    ax.plot(*outlet, "o", ms=8, color=DANGER, mec="white", mew=1.4, zorder=6)
    ax.text(0.10, -0.08, "outlet", fontsize=8, color=DANGER, fontweight="bold", va="center", zorder=7,
            bbox=dict(boxstyle="round,pad=0.15", fc="white", ec="none", alpha=0.9))
    for k, lab in enumerate(["< 15 min", "15–30", "30–45", "45–60", "> 60 min"]):
        pass
    ax.text(-0.95, 1.85, "darker = water arrives sooner", fontsize=7.6, color=INK2)
    badge(ax, 0.25, 0.25, 1, A)
    badge(ax, 0.72, 1.62, 2, A)

    ax = chart(ex.fig.add_subplot(gs[0, 1]))
    panel(ax, "B", "Share of the catchment contributing to the peak", A)
    xr = np.linspace(0, 1.4, 300)
    for b, col, lab in [(0.5, SERIES[0], "b = 0.5  elongated"),
                        (1.0, SERIES[2], "b = 1  average"),
                        (2.0, SERIES[1], "b = 2  compact")]:
        f = np.where(xr < 1, 1 - (1 - np.minimum(xr, 1)) ** (1 + b), 1.0)
        ax.plot(xr, f, color=col, lw=2.2, label=lab)
    ax.axvline(1.0, color=MUTED, lw=0.9, ls=(0, (4, 3)))
    ax.text(1.02, 0.12, "storm long enough:\nfull steady state", fontsize=7.6, color=INK2)
    ax.set_xlim(0, 1.4)
    ax.set_ylim(0, 1.05)
    ax.yaxis.set_major_formatter(lambda v, p: f"{v*100:.0f}%")
    ax.set_xlabel("Relative storm length  x = 2.5 · duration · velocity / flow length")
    ax.set_ylabel("Fraction of steady-state discharge")
    ax.legend(loc="lower right", bbox_to_anchor=(1.0, 0.25), title="catchment shape", title_fontsize=7.6)
    formula(ax, 0.30, 0.86, r"$f = 1-(1-x)^{1+b}$", size=11)
    badge(ax, 0.3, 0.38, 3, A)
    ex.key([
        (1, "Near the outlet.", "Water from cells close to the outlet arrives first."),
        (2, "Far corners.", "Distant water may still be travelling when the rain stops — it never joins the peak."),
        (3, "Steady state, corrected.", "FastFlood scales its steady-state flow by f, using each cell's flow length and velocity."),
    ])
    return ex.save("contributing_area")


# ---------------------------------------------------------------------------
def fig4_depth():
    ex = Explainer(M, 4, "From flow to water depth",
                   "The same discharge is a fast shallow sheet on a steep slope but a deep, slow flood on flat land.",
                   height=5.2, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[1, 1.2], wspace=0.25)

    ax = chart(ex.fig.add_subplot(gs[0, 0]))
    panel(ax, "A", "Depth of flow for a given discharge", A)
    q = np.linspace(0, 5, 300)  # m3/s per metre width
    n = 0.035
    for S, col in [(0.001, SERIES[0]), (0.01, SERIES[2]), (0.1, SERIES[1])]:
        h = (q * n / np.sqrt(S)) ** 0.6
        v = np.where(h > 0, q / np.maximum(h, 1e-6), 0)
        ax.plot(q, h, color=col, lw=2.2, label=f"slope {S*100:g}%")
        ax.text(5.05, h[-1], f"{v[-1]:.1f} m/s", fontsize=7.6, color=INK2, va="center")
    ax.set_xlim(0, 5.9)
    ax.set_ylim(0, 3.4)
    ax.set_xlabel("Discharge per metre width (m³/s/m)")
    ax.set_ylabel("Water depth h (m)")
    ax.legend(loc="upper left")
    formula(ax, 0.62, 0.55, r"$h = \left(\dfrac{q\,n}{\sqrt{S}}\right)^{3/5}$", size=11)
    ax.text(5.05, 3.12, "speed:", fontsize=7.4, color=INK2, va="bottom")
    badge(ax, 2.5, 2.45, 1, A)

    ax = ex.fig.add_subplot(gs[0, 1])
    panel(ax, "B", "Spreading over the floodplain (cross-section)", A)
    scene(ax, (0, 100), (-4, 26))
    x = np.linspace(0, 100, 600)
    z = 6 + 0.0028 * (x - 50) ** 2 - 5.0 * np.exp(-((x - 50) / 3.5) ** 2) - 2.0 * np.exp(-((x - 74) / 4) ** 2)
    z = z + 0.08 * (x - 50) * (x > 50)
    ax.fill_between(x, -4, z, color=SOIL, zorder=2)
    ax.plot(x, z, color=VEG, lw=2.0, zorder=3)
    # bankfull vs flood levels
    lvl_bank = 5.6
    lvl_flood = 9.2
    ax.fill_between(x, z, lvl_flood, where=z < lvl_flood, color=WATER_LIGHT, zorder=2.5, lw=0)
    ax.fill_between(x, z, lvl_bank, where=(z < lvl_bank) & (np.abs(x - 50) < 6), color=WATER, zorder=2.6, lw=0)
    ax.plot([x[z < lvl_flood].min(), x[z < lvl_flood].max()], [lvl_flood, lvl_flood], color=WATER_DEEP, lw=1.4,
            zorder=4)
    for xb in [30, 64]:
        zb = np.interp(xb, x, z)
        draw_building(ax, xb - 4, 8, 4.5, base=zb, roof="gable", windows=False, z=5)
    xb = 64
    zb = np.interp(xb, x, z)
    dim(ax, xb + 5.0, zb, xb + 5.0, lvl_flood, "", color=DANGER)
    ax.text(xb + 6.0, (zb + lvl_flood) / 2, "flood depth", fontsize=7.6, color=DANGER, va="center")
    label(ax, 50, 2.6, "channel", size=7.4, color="white", halo=False)
    label(ax, 84, 14.0, "hollow: filled to\nits spill level", size=7.4, color=INK2)
    badge(ax, 50, 12.2, 2, A)
    badge(ax, 74, 4.6, 3, A)
    ex.key([
        (1, "Manning's equation.", "Steeper slopes and smoother surfaces (lower n) carry the same flow with less depth."),
        (2, "Overbank spreading.", "When the channel is full, FastFlood spreads the excess sideways using a flow-width estimate."),
        (3, "Depressions.", "Hollows store water up to their spill level; FastFlood tracks each one's volume."),
    ])
    return ex.save("flow_to_depth")


FIGURES = [fig1_cycle, fig2_infiltration, fig3_contributing, fig4_depth]

if __name__ == "__main__":
    for f in FIGURES:
        print(f())
