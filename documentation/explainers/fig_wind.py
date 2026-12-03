"""FastWind explainer figures."""

import numpy as np
import matplotlib.patches as mpatches
from matplotlib.colors import LinearSegmentedColormap, TwoSlopeNorm

from style import *  # noqa
from minisolvers import mini_wind_plan

M = "fastwind"
A = MODEL_ACCENT[M]
WIND_CMAP = LinearSegmentedColormap.from_list(
    "windspeed", ["#2B4C7E", "#5D8FC9", "#BFD9EE", "#F4F1E8", "#F6C27A", "#E8743B", "#B5302A"])


# ---------------------------------------------------------------------------
def fig1_profile():
    ex = Explainer(M, 1, "Why is it calmer near the ground?",
                   "Friction with the surface slows the air. The rougher the surface, the deeper and stronger the slow-down.",
                   height=5.3, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[1.25, 1], wspace=0.22)

    # A: profiles over four surfaces, all matched to the same wind at 100 m
    ax = chart(ex.fig.add_subplot(gs[0, 0]))
    panel(ax, "A", "Wind speed profile over different surfaces", A)
    z = np.linspace(0.5, 100, 400)
    surfaces = [("Open sea", 0.0002, SERIES[0]), ("Grassland", 0.03, SERIES[2]),
                ("Suburbs", 0.5, SERIES[3]), ("City centre", 1.5, SERIES[1])]
    zref = 100.0
    for name, z0, col in surfaces:
        zz = np.maximum(z, z0 * 1.5)
        u = np.log(zz / z0) / np.log(zref / z0)
        u = np.where(z < z0 * 1.5, np.nan, u)
        ax.plot(u, z, color=col, lw=2.2)
        u10 = np.log(10 / z0) / np.log(zref / z0)
        ax.plot([u10], [10], "o", ms=6, color=col, mec="white", mew=1.2, zorder=5)
        ax.plot([], [], color=col, lw=2.2, label=f"{name}  ($z_0$ = {z0:g} m) — {u10*100:.0f}% at 10 m")
    ax.legend(loc="upper left", handlelength=1.6, fontsize=7.8)
    ax.axhline(10, color=MUTED, lw=0.9, ls=(0, (4, 3)))
    ax.text(0.02, 10.8, "10 m: standard measuring height", fontsize=7.6, color=INK2, va="bottom")
    ax.set_xlim(0, 1.08)
    ax.set_ylim(0, 100)
    ax.set_xlabel("Wind speed relative to the wind at 100 m")
    ax.set_ylabel("Height above surface (m)")
    ax.xaxis.set_major_formatter(lambda v, p: f"{v*100:.0f}%")
    badge(ax, 0.10, 3.5, 1, A)
    badge(ax, 0.60, 30, 2, A)
    formula(ax, 0.25, 0.50, r"$u(z)=\dfrac{u_*}{\kappa}\,\ln\!\left(\dfrac{z}{z_0}\right)$", size=11)
    ax.text(0.25, 0.36, "$z_0$ = roughness length", transform=ax.transAxes, ha="center", fontsize=7.6, color=INK2)

    # B: storm winds flatten the profile
    ax = chart(ex.fig.add_subplot(gs[0, 1]))
    panel(ax, "B", "Storms mix the air: a flatter profile", A)
    zref10 = 10.0
    z0 = 0.5
    zz = np.linspace(1, 100, 300)
    prof_log = np.log(np.maximum(zz, z0 * 1.5) / z0) / np.log(zref10 / 0.03)
    prof_lin = 1.0 + 0.20 * np.maximum(0, zz - zref10) / np.maximum(50, zz + 50)
    for U, col, lab in [(10, SERIES[0], "Moderate wind (10 m/s)"), (25, SERIES[3], "Gale (25 m/s)"),
                        (40, SERIES[7], "Hurricane (40 m/s)")]:
        w = np.clip((U - 17) / 16, 0, 1)
        w = w * w * (3 - 2 * w)
        p = np.clip((1 - w) * prof_log + w * prof_lin, 0.2, 2.5)
        p = p / np.interp(100, zz, p)
        ax.plot(p, zz, color=col, lw=2.2, label=lab)
    ax.set_xlim(0, 1.08)
    ax.set_ylim(0, 100)
    ax.set_xlabel("Speed relative to 100 m")
    ax.set_ylabel("Height (m)")
    ax.xaxis.set_major_formatter(lambda v, p: f"{v*100:.0f}%")
    ax.legend(loc="upper left", handlelength=1.6)
    badge(ax, 0.52, 22, 3, A)

    ex.key([
        (1, "Rough surfaces brake the wind.", "At 10 m a city keeps ~45% of the wind at 100 m; open sea keeps ~80%."),
        (2, "Same weather, different ground.", "FastWind derives z₀ from land cover, buildings and terrain roughness."),
        (3, "Storm mixing.", "Above ~17 m/s turbulence stirs fast air down, so the profile is blended toward a flat shape."),
    ])
    return ex.save("wind_profile")


# ---------------------------------------------------------------------------
def fig2_hill():
    ex = Explainer(M, 2, "Why does wind speed up over hills — and drop behind them?",
                   "Air squeezed over a ridge must move faster; on a steep lee slope the flow detaches and leaves a sheltered pocket.",
                   height=5.6, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[1.45, 1], wspace=0.2)

    # A: streamlines over a hill, coloured by speed-up
    ax = ex.fig.add_subplot(gs[0, 0])
    panel(ax, "A", "Streamlines over a ridge (cross-section)", A)
    x = np.linspace(-600, 900, 600)
    H, L = 90.0, 160.0
    hill = H * np.exp(-(x / L) ** 2 * 0.69) * np.where(x > 0, 1.0, 1.0)
    # make lee side steeper
    lee = x > 0
    hill[lee] = H * np.exp(-(x[lee] / (L * 0.55)) ** 2 * 0.69)
    zmax = 420
    X, Zs = np.meshgrid(x, np.linspace(0, 1, 140))
    Hgrid = np.interp(X[0], x, hill)
    Z = Hgrid + Zs * (zmax - Hgrid)
    # speed-up ratio relative to flat ground at the same height above ground
    agl = Z - np.interp(X, x, hill)
    def speedup_at(xv, aglv, Lh, steep):
        sh = np.exp(-(xv / Lh) ** 2 * 0.69)
        s_ = 1 + 2.0 * (H / (2 * Lh)) * sh * np.exp(-aglv / (Lh * 0.8))
        s_ -= 0.10 * np.exp(-((xv + Lh * 2.2) / (Lh * 0.9)) ** 2) * np.exp(-aglv / 150)
        if steep:
            onset = 1 / (1 + np.exp(-(xv - 70) / 18))
            pocket = 0.65 * np.exp(-((xv - 250) / 190) ** 2) * np.exp(-(aglv / 60) ** 2)
            s_ = s_ - onset * (pocket + 0.45 * sh * np.exp(-aglv / 80))
        return s_
    speed = speedup_at(X, agl, L, True)
    cf = ax.pcolormesh(X, Z, speed, cmap=WIND_CMAP, vmin=0.4, vmax=1.6, shading="gouraud", zorder=1, rasterized=True)
    # streamlines: lines of constant 'eta'
    for s in [0.05, 0.11, 0.19, 0.29, 0.42, 0.58, 0.78]:
        disp = hill * np.exp(-s * zmax / (L * 0.9))
        zs = s * zmax + disp
        zs = np.where((x > 60) & (x < 560) & (s < 0.2), np.maximum(zs, s * zmax + hill * 0.0 + (hill > 0) * 0), zs)
        ax.plot(x, zs + 6, color="white", lw=1.0, alpha=0.9, zorder=3)
    ax.fill_between(x, -20, hill, color="#9C8B73", zorder=4)
    ax.plot(x, hill, color="#5B4E3D", lw=1.2, zorder=5)
    # recirculation eddy
    th = np.linspace(0.3, 2 * np.pi - 0.3, 60)
    ax.plot(250 + 95 * np.cos(th), 32 + 22 * np.sin(th), color=INK, lw=1.0, zorder=6)
    arrow(ax, 250 + 95 * np.cos(th[-2]), 32 + 22 * np.sin(th[-2]), 250 + 95 * np.cos(th[-1]),
          32 + 22 * np.sin(th[-1]), color=INK, lw=1.0, head=6)
    for yy in [60, 160, 290]:
        arrow(ax, -585, yy, -500, yy, color=INK, lw=1.6)
    label(ax, -540, 360, "Wind", size=8.5, weight="bold")
    ax.set_xlim(-600, 900)
    ax.set_ylim(-20, zmax)
    ax.set_axis_off()
    badge(ax, 0, 160, 1, A)
    badge(ax, 250, 90, 2, A)
    badge(ax, -330, 30, 3, A)
    cax = ax.inset_axes([0.64, 0.86, 0.33, 0.035])
    cb = ex.fig.colorbar(cf, cax=cax, orientation="horizontal", ticks=[0.5, 1.0, 1.5])
    cb.ax.set_xticklabels(["slow", "normal", "fast"], fontsize=7.4)
    cb.outline.set_visible(False)
    cax.set_title("wind speed", fontsize=7.4, color=INK2, pad=2)

    # B: speed-up at 10 m along the transect for a gentle vs steep hill
    ax = chart(ex.fig.add_subplot(gs[0, 1]))
    panel(ax, "B", "Wind at 10 m along the ridge", A)
    xs = np.linspace(-600, 900, 500)
    for Lh, col, lab, sep_on in [(320, SERIES[0], "Gentle hill (slope ≈ 8°)", False),
                                 (160, SERIES[1], "Steep ridge (lee slope ≈ 30°)", True)]:
        ax.plot(xs, speedup_at(xs, 10.0, Lh, sep_on), color=col, lw=2.2, label=lab)
    ax.axhline(1, color=MUTED, lw=0.9, ls=(0, (4, 3)))
    ax.text(880, 0.97, "flat-ground wind", ha="right", va="top", fontsize=7.6, color=INK2)
    ax.axvline(0, color=MUTED, lw=0.8)
    ax.text(8, 0.36, "crest", fontsize=7.6, color=INK2)
    ax.set_xlabel("Distance from the crest (m)")
    ax.set_ylabel("Speed-up factor  (× flat-ground wind)")
    ax.set_ylim(0.3, 1.75)
    ax.set_xlim(-600, 900)
    ax.legend(loc="upper right")
    badge(ax, -110, 1.52, 1, A)
    badge(ax, 250, 0.40, 2, A)
    badge(ax, -360, 0.82, 3, A)

    ex.key([
        (1, "Crest speed-up.", "Streamlines bunch together over the top: 30–60% faster wind at a ridge crest is common."),
        (2, "Flow separation.", "Behind a lee slope steeper than ~3–18° (less in strong wind) the flow detaches, leaving a calm eddy."),
        (3, "Upwind slow-down.", "Air decelerates slightly at the foot of the slope before being lifted over the ridge."),
    ])
    return ex.save("hill_speedup")


# ---------------------------------------------------------------------------
def fig3_buildings():
    ex = Explainer(M, 3, "How do buildings shelter, channel and disturb the wind?",
                   "Buildings cast a 'wind shadow' downstream, while air squeezed around corners and through gaps speeds up.",
                   height=5.9, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[1.55, 1], wspace=0.18)

    ny, nx = 100, 210
    solid = np.zeros((ny, nx), bool)
    blocks = [(40, 52, 24, 46), (40, 52, 54, 76), (98, 106, 18, 34), (122, 152, 64, 72), (100, 110, 44, 54)]
    for x0, x1, y0, y1 in blocks:
        solid[y0:y1, x0:x1] = True
    u, v, shade = mini_wind_plan(solid, U=1.0, wake_rate=0.25, u_ref_ms=8.0)
    spd = np.hypot(u, v)
    spd = np.ma.masked_where(solid, spd)

    ax = ex.fig.add_subplot(gs[0, 0])
    panel(ax, "A", "Plan view: wind speed at pedestrian height", A)
    im = ax.imshow(spd, origin="lower", cmap=WIND_CMAP, norm=TwoSlopeNorm(1.0, 0.0, 1.6),
                   extent=[0, nx, 0, ny], interpolation="bilinear", zorder=1)
    Y, X = np.mgrid[0.5:ny, 0.5:nx]
    ax.streamplot(X, Y, u, v, density=[1.6, 1.0], color="white", linewidth=0.6, arrowsize=0.6, zorder=2)
    for x0, x1, y0, y1 in blocks:
        ax.add_patch(mpatches.Rectangle((x0, y0), x1 - x0, y1 - y0, fc=BUILDING, ec=BUILDING_EDGE, lw=1.0, zorder=4))
    ax.set_xlim(0, nx)
    ax.set_ylim(0, ny)
    ax.set_aspect("equal")
    ax.set_xticks([]); ax.set_yticks([])
    for s in ax.spines.values():
        s.set_color(MUTED)
    for yy in [15, 45, 75]:
        arrow(ax, 2, yy, 14, yy, color=INK, lw=1.6, z=6)
    label(ax, 9, 85, "Wind", size=8.2, weight="bold", z=7)
    badge(ax, 46, 48, 1, A)       # gap jet
    badge(ax, 80, 33, 2, A)       # wake
    badge(ax, 47, 80, 3, A)       # corner acceleration
    badge(ax, 135, 72, 4, A)      # wake behind long block
    cax = ax.inset_axes([0.70, -0.075, 0.29, 0.03])
    cb = ex.fig.colorbar(im, cax=cax, orientation="horizontal", ticks=[0, 1, 1.5])
    cb.ax.set_xticklabels(["calm", "free wind", "+50%"], fontsize=7.2)
    cb.outline.set_visible(False)

    # B: centre-line recovery behind the first building block
    ax = chart(ex.fig.add_subplot(gs[0, 1]))
    panel(ax, "B", "Recovery behind a building", A)
    s1 = np.zeros((60, 160), bool)
    s1[24:36, 20:32] = True
    xs = np.arange(160)
    xb = (xs - 32) / 12.0
    m = xs >= 32
    ax.axvspan(0, 2.0, color="#E7F2EE", zorder=0, lw=0)
    for Ums, col, lab in [(5, SERIES[0], "Light wind (5 m/s)"), (25, SERIES[1], "Storm (25 m/s)")]:
        uu, vv, _ = mini_wind_plan(s1, U=1.0, wake_rate=0.25, u_ref_ms=Ums)
        ax.plot(xb[m], np.hypot(uu, vv)[30][m], color=col, lw=2.2, label=lab)
    ax.legend(loc="lower right")
    ax.axhline(1.0, color=MUTED, lw=0.9, ls=(0, (4, 3)))
    ax.text(5.95, 1.03, "undisturbed wind", ha="right", fontsize=7.6, color=INK2, va="bottom")
    ax.text(0.1, 1.33, "sheltered zone", fontsize=7.8, color="#14906C", fontweight="bold")
    ax.set_xlim(0, 6)
    ax.set_ylim(0, 1.4)
    ax.set_xlabel("Distance behind the building (in building widths)")
    ax.set_ylabel("Wind speed (× undisturbed)")
    formula(ax, 0.64, 0.86, r"$s_{new} = f\,s_{up} + (1-f)\,\bar{s}_{side}$" + "\n" + r"$f = e^{-k_w (1 + 0.1\,U)}$",
            size=9.5)
    badge(ax, 0.5, 0.25, 2, A)

    ex.key([
        (1, "Gap jet.", "Air forced through the passage between buildings speeds up (the Venturi effect)."),
        (2, "Wind shadow.", "Behind a block the wind is weak; mixing with faster air slowly restores it."),
        (3, "Corner streams.", "Flow deflected round the corners creates the gusty spots pedestrians notice."),
        (4, "Long wakes.", "Wider obstacles cast longer shadows. FastWind sweeps them along each wind direction."),
    ], ncols=4)
    return ex.save("buildings_wakes")


# ---------------------------------------------------------------------------
def fig4_roughness_change():
    ex = Explainer(M, 4, "What happens when wind moves onto a new surface?",
                   "Wind does not adapt instantly: a new 'internal boundary layer' grows from the edge and slowly reshapes the profile.",
                   height=4.4, key_rows=1)
    gs = ex.grid(1, 1, pad_bottom=0.015)
    ax = ex.fig.add_subplot(gs[0, 0])
    panel(ax, "A", "Sea → town → forest (cross-section, heights exaggerated)", A)
    scene(ax, (0, 100), (-6, 52))
    # surfaces
    ax.add_patch(mpatches.Rectangle((0, -6), 30, 6, fc=WATER_LIGHT, ec="none", zorder=2))
    x = np.linspace(0, 30, 200)
    ax.plot(x, -0.5 + 0.35 * np.sin(x * 2.2), color=WATER, lw=1.0, zorder=3)
    ax.add_patch(mpatches.Rectangle((30, -6), 70, 6, fc=GRASS, ec="none", zorder=2))
    for xb, wb, hb in [(32, 2.2, 3.4), (35.5, 2.0, 4.6), (39, 2.4, 3.2), (42.5, 1.8, 5.2), (45.6, 2.2, 3.8),
                       (49, 2.0, 4.3), (52.4, 2.3, 3.5), (55.8, 1.9, 4.8), (59, 2.1, 3.6)]:
        draw_building(ax, xb, wb, hb, base=0, windows=False, z=5)
    for xt in np.arange(66, 99, 2.2):
        draw_tree(ax, xt, 0, 6.5, crown_r=1.5, z=5)
    # IBL growth lines (1:10 slope exaggerated)
    xi = np.linspace(30, 100, 50)
    ax.plot(xi, (xi - 30) * 0.42, color=A, lw=1.6, ls=(0, (5, 3)), zorder=6)
    xi2 = np.linspace(64, 100, 50)
    ax.plot(xi2, 6.5 + (xi2 - 64) * 0.42, color=SERIES[1], lw=1.6, ls=(0, (5, 3)), zorder=6)
    label(ax, 70, 21, "new layer over town", color=A, size=7.8)
    label(ax, 94, 13, "new layer\nover forest", color=SERIES[1], size=7.8)

    # profiles at three stations; below each new layer the local surface applies,
    # above it the air still remembers the upwind surface
    zz = np.linspace(0.6, 46, 160)

    def logp(z0, d=0.0):
        return np.log(np.maximum(zz - d, z0 * 1.5) / z0) / np.log(46 / z0)

    def station(x0, u, col):
        ax.plot([x0, x0], [0, 47], color=MUTED, lw=0.8, zorder=7)
        ax.plot(x0 + u * 11, zz, color=col, lw=2.2, zorder=8)
        for zh in [6, 15, 30, 44]:
            arrow(ax, x0, zh, x0 + np.interp(zh, zz, u) * 11, zh, color=col, lw=1.0, head=5, z=8, alpha=0.7)

    station(8, logp(0.0002), SERIES[0])
    ibl_t = (52 - 30) * 0.42
    w = np.clip((zz - 0.3 * ibl_t) / (0.7 * ibl_t), 0, 1)
    u_town = (1 - w) * logp(0.6) + w * logp(0.0002)
    station(52, u_town, A)
    ibl_f = 6.5 + (80 - 64) * 0.42
    w2 = np.clip((zz - 6.5) / (ibl_f - 6.5), 0, 1)
    w3 = np.clip((zz - 0.3 * (80 - 30) * 0.42) / (0.7 * (80 - 30) * 0.42), 0, 1)
    u_up = (1 - w3) * logp(0.6) + w3 * logp(0.0002)
    u_for = np.maximum(logp(1.0, d=4.0), 0.10)
    station(80, (1 - w2) * u_for + w2 * u_up, SERIES[1])
    label(ax, 14, 49.5, "Over sea: smooth, fast", size=8, weight="bold")
    label(ax, 57, 49.5, "Over town: slowed near ground", size=8, weight="bold")
    label(ax, 86, 49.5, "Forest: still adjusting", size=8, weight="bold")
    badge(ax, 30, 3.5, 1, A)
    badge(ax, 60, 14, 2, A)
    badge(ax, 80, 9.5, 3, A)
    formula(ax, 0.37, 0.66, r"$p_{new} = p_{up}\,(1-r) + p_{local}\,r$" + "\n" + r"$r = 1 - e^{-\Delta x / (50\,z)}$",
            size=9.5)

    ex.key([
        (1, "Edge of a new surface.", "Roughness jumps at the coastline; the air near the ground feels it first."),
        (2, "Growing layer.", "The adjusted layer deepens with distance (~1 m per 10 m of fetch), so high winds adapt last."),
        (3, "Memory of upwind terrain.", "FastWind carries a profile multiplier downstream and relaxes it toward the local surface."),
    ])
    return ex.save("roughness_change")


# ---------------------------------------------------------------------------
def fig5_gusts():
    ex = Explainer(M, 5, "From average wind to the gust that breaks things",
                   "Damage is done by short peaks, not by averages — and the force grows with the square of the speed.",
                   height=4.9, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[1.35, 1], wspace=0.25)

    ax = chart(ex.fig.add_subplot(gs[0, 0]))
    panel(ax, "A", "Ten minutes of wind at a rooftop", A)
    rng = np.random.default_rng(7)
    t = np.linspace(0, 600, 3000)
    mean = 20.0
    # coloured turbulence
    white = rng.normal(0, 1, t.size)
    from scipy.ndimage import gaussian_filter1d
    turb = gaussian_filter1d(white, 9)
    turb = turb / turb.std() * 3.0
    sig = turb.std()
    u = mean + turb
    gust = mean + 2.5 * sig
    ax.fill_between(t, mean - sig, mean + sig, color="#DCEFE8", zorder=1, lw=0)
    ax.plot(t, u, color=A, lw=1.0, zorder=3)
    ax.axhline(mean, color=INK, lw=1.4, zorder=4)
    ax.axhline(gust, color=DANGER, lw=1.4, ls=(0, (5, 3)), zorder=4)
    ax.text(598, mean - 0.5, "10-min mean  20 m/s", ha="right", va="top", fontsize=8, color=INK,
            bbox=dict(boxstyle="round,pad=0.15", fc="white", ec="none", alpha=0.85), zorder=6)
    ax.text(598, gust + 0.4, f"design gust ≈ {gust:.1f} m/s", ha="right", va="bottom", fontsize=8,
            color=DANGER, fontweight="bold", zorder=6)
    ax.text(8, mean + sig + 0.3, "±σ  turbulence", fontsize=7.6, color="#14906C", va="bottom")
    ax.set_xlim(0, 600)
    ax.set_ylim(8, 34)
    ax.set_xlabel("Time (s)")
    ax.set_ylabel("Wind speed (m/s)")
    formula(ax, 0.30, 0.13, r"$v_{gust} = \bar{v} + 2.5\,\sigma,\quad \sigma=\sqrt{TKE/1.5}$", size=9.5)
    badge(ax, 40, 31, 1, A)

    ax = chart(ex.fig.add_subplot(gs[0, 1]))
    panel(ax, "B", "Wind pressure on a wall", A)
    v = np.linspace(0, 60, 200)
    q = 0.5 * 1.225 * v ** 2 / 1000
    ax.plot(v, q, color=A, lw=2.2)
    for vv, txt in [(20, "strong breeze\nroof tiles safe"), (40, "4× the load")]:
        qq = 0.5 * 1.225 * vv ** 2 / 1000
        ax.plot([vv, vv], [0, qq], color=MUTED, lw=0.8, ls=":")
        ax.plot([0, vv], [qq, qq], color=MUTED, lw=0.8, ls=":")
        ax.plot(vv, qq, "o", color=A, mec="white", mew=1.2, ms=7, zorder=5)
        ax.text(vv - 1.5, qq + 0.06, f"{vv} m/s → {qq:.2f} kPa", fontsize=7.8, color=INK, va="bottom", ha="right")
    ax.set_xlim(0, 60)
    ax.set_ylim(0, 2.3)
    ax.set_xlabel("Gust speed (m/s)")
    ax.set_ylabel("Dynamic pressure (kPa)")
    formula(ax, 0.33, 0.78, r"$q = \frac{1}{2}\,\rho_{air}\,v^2$", size=11)
    badge(ax, 46, 1.65, 2, A)
    ex.key([
        (1, "Gusts ride on the mean.", "FastWind turns local turbulence energy (TKE) into a peak gust 2.5 standard deviations above the mean."),
        (2, "Speed squared.", "Doubling the gust from 20 to 40 m/s quadruples the pressure on roofs, walls and towers."),
        ("i", "Worst direction.", "All 12 compass sectors are computed; each map cell keeps its most dangerous one."),
    ])
    return ex.save("gusts_pressure")


FIGURES = [fig1_profile, fig2_hill, fig3_buildings, fig4_roughness_change, fig5_gusts]

if __name__ == "__main__":
    for f in FIGURES:
        print(f())
