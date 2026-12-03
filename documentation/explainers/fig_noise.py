"""FastNoise explainer figures."""

import numpy as np
import matplotlib.patches as mpatches
from matplotlib.colors import ListedColormap, BoundaryNorm

from style import *  # noqa

M = "fastnoise"
A = MODEL_ACCENT[M]
ALPHA_AIR = 0.005   # dB/m
LAMBDA = 0.68       # m (≈500 Hz)

# Standard noise-map colours (ISO 1996-2 style, 5 dB bands)
NOISE_BANDS = [35, 40, 45, 50, 55, 60, 65, 70, 75, 80]
NOISE_COLS = ["#A0BA6C", "#6EA06E", "#BCD3A2", "#F3E58A", "#E8B864", "#D9884A", "#C64B3C", "#9E2E46", "#7A3A6E",
              "#4A3D8F", "#2D2F6B"]


def emission(v, q, alpha, beta, v0):
    v = np.clip(v, 30, 160)
    return alpha + beta * np.log10(v / v0) + 10 * np.log10(np.maximum(q, 1e-9))


def attenuation(d, G=0.5, H_obs=0.0, canopy=0.0, h_rec=4.0):
    d = np.maximum(d, 1.0)
    Da = 10 * np.log10(2 * np.pi * d)
    Dl = ALPHA_AIR * d
    Db = G * np.minimum(4.5, 1.5 + 2 * np.log10(1 + d / 50))
    dmid = d / 2
    delta = 2 * np.sqrt(dmid ** 2 + H_obs ** 2) - d
    N = 2 * delta / LAMBDA
    Dscr = np.where(H_obs > 0.3, np.clip(10 * np.log10(3 + 20 * np.maximum(0, N)), 0, 25), 0.0)
    Dveg = np.clip(0.05 * canopy, 0, 10)
    Dm = np.maximum(0, 1.5 * (1 - 2 * (0.75 + h_rec) / d))
    return Da, Dl, Db, Dscr, Dveg, Dm


# ---------------------------------------------------------------------------
def fig1_decibels():
    ex = Explainer(M, 1, "Decibels, and where traffic noise comes from",
                   "Decibels are logarithmic: +3 dB is double the sound energy, +10 dB sounds roughly twice as loud.",
                   height=5.3, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[0.8, 1.2], wspace=0.35)
    ax = ex.fig.add_subplot(gs[0, 0])
    panel(ax, "A", "A decibel ladder (A-weighted)", A)
    ax.set_xlim(0, 10)
    ax.set_ylim(20, 112)
    ax.set_axis_off()
    for i, lo in enumerate(range(20, 110, 5)):
        c = NOISE_COLS[min(max((lo - 35) // 5 + 1, 0), len(NOISE_COLS) - 1)] if lo >= 30 else "#DDE7C7"
        ax.add_patch(mpatches.Rectangle((3.6, lo), 1.2, 5, fc=c, ec="white", lw=0.8))
    for v in range(20, 115, 10):
        ax.text(3.4, v, f"{v}", ha="right", va="center", fontsize=7.6, color=INK2)
    items = [(30, "quiet bedroom at night"), (45, "WHO night guideline, road (Lnight)"),
             (53, "WHO guideline, road (Lden)"), (60, "normal conversation"),
             (70, "busy street at 10 m"), (80, "lorry passing at 7.5 m"), (100, "jack-hammer"), (110, "pain threshold")]
    for v, t in items:
        ax.plot([4.85, 5.3], [v, v], color=INK2, lw=0.8)
        bold = "WHO" in t
        ax.text(5.4, v, t, va="center", fontsize=7.6, color=DANGER if bold else INK,
                fontweight="bold" if bold else "normal")
    ax.text(4.2, 21, "dB(A)", ha="center", va="top", fontsize=7.4, color=INK2)
    badge(ax, 1.6, 53, 1, A)

    ax = chart(ex.fig.add_subplot(gs[0, 1]))
    panel(ax, "B", "Emission of 1000 vehicles/hour by speed (RMG 2012)", A)
    v = np.linspace(30, 130, 200)
    for (lab, al, be, v0, col) in [("light (cars)", 63.7, 28.0, 80, SERIES[0]),
                                   ("medium (vans, buses)", 70.3, 20.0, 70, SERIES[3]),
                                   ("heavy (lorries)", 73.5, 18.0, 70, SERIES[1])]:
        ax.plot(v, emission(v, 1000, al, be, v0), color=col, lw=2.2, label=lab)
    ax.set_xlim(30, 130)
    ax.set_ylim(85, 112)
    ax.set_xlabel("Speed (km/h)")
    ax.set_ylabel("Emission level E (dB)")
    ax.legend(loc="lower right")
    formula(ax, 0.35, 0.86, r"$E = \alpha + \beta\,\log_{10}(v/v_0) + 10\,\log_{10} Q$", size=9.6)
    ax.annotate("", (50, emission(50, 1000, 73.5, 18, 70)), (50, emission(50, 1000, 63.7, 28, 80)),
                arrowprops=dict(arrowstyle="<->", color=INK2, lw=1.0))
    ax.text(52, (emission(50, 1000, 73.5, 18, 70) + emission(50, 1000, 63.7, 28, 80)) / 2,
            "at 50 km/h one lorry\n≈ 20 cars (+13 dB)", fontsize=7.6, color=INK2, va="center")
    badge(ax, 115, 108.5, 2, A)
    ex.key([
        (1, "Health thresholds.", "WHO links long-term road noise above Lden 53 dB and Lnight 45 dB to health effects."),
        (2, "Speed and lorries.", "Tyre and engine noise rise with speed; heavy vehicles dominate at urban speeds."),
        ("i", "Junctions.", "Accelerating traffic near intersections adds up to +1.5–4 dB within 150 m."),
    ])
    return ex.save("decibels_emission")


# ---------------------------------------------------------------------------
def fig2_distance():
    ex = Explainer(M, 2, "How sound fades with distance",
                   "Most of the drop is geometric spreading; soft ground, air and vegetation take off a few more decibels.",
                   height=5.2, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[1.1, 1], wspace=0.28)
    d = np.linspace(5, 600, 400)
    E = 82.0
    ax = chart(ex.fig.add_subplot(gs[0, 0]))
    panel(ax, "A", "Level at a façade next to a busy road (E = 82 dB)", A)
    for G, col, lab in [(0.0, SERIES[1], "hard ground (asphalt, water)  G = 0"),
                        (1.0, SERIES[2], "soft ground (grass, farmland)  G = 1")]:
        Da, Dl, Db, Ds, Dv, Dm = attenuation(d, G=G)
        ax.plot(d, E - (Da + Dl + Db + Ds + Dv - Dm), color=col, lw=2.2, label=lab)
    Da, Dl, Db, Ds, Dv, Dm = attenuation(d, G=1.0, canopy=np.minimum(np.maximum(d - 100, 0), 200))
    ax.plot(d, E - (Da + Dl + Db + Ds + Dv - Dm), color=SERIES[5], lw=2.2, ls=(0, (5, 2)),
            label="soft ground + 200 m wood")
    ax.axhspan(0, 53, color="#ECFDF3", lw=0, zorder=0)
    ax.axhline(53, color=SAFE, lw=0.9, ls=":")
    ax.text(590, 53.6, "53 dB guideline", ha="right", fontsize=7.6, color=SAFE)
    ax.set_xlim(0, 600)
    ax.set_ylim(35, 75)
    ax.set_xlabel("Distance from the road (m)")
    ax.set_ylabel("Sound level (dB)")
    ax.legend(loc="upper right", fontsize=7.4)
    badge(ax, 40, 59, 1, A)

    ax = chart(ex.fig.add_subplot(gs[0, 1]), grid=False)
    panel(ax, "B", "Where the decibels go (200 m, grass, 80 m trees)", A)
    Da, Dl, Db, Ds, Dv, Dm = [float(np.asarray(t)) for t in attenuation(np.array(200.0), G=1.0, canopy=80.0)]
    steps = [("Spreading", Da, "#A78BFA"), ("Ground", Db, "#34D399"), ("Air", Dl, "#7DD3FC"), ("Trees", Dv, "#16A34A")]
    level = E
    ax.bar(0, E, color="#475569", width=0.62)
    ax.text(0, E + 1.2, f"{E:.0f}", ha="center", fontsize=8.4, fontweight="bold", color=INK)
    for i, (n, v, c) in enumerate(steps, start=1):
        ax.bar(i, v, bottom=level - v, color=c, width=0.62)
        ax.text(i, level + 1.2, f"−{v:.1f}", ha="center", fontsize=8.4, fontweight="bold", color=INK)
        ax.plot([i - 1 + 0.31, i - 0.31], [level, level], color=MUTED, lw=0.8)
        level -= v
    corr = Dm
    ax.bar(5, level + corr, color=A, width=0.62)
    ax.plot([4.31, 4.69], [level, level], color=MUTED, lw=0.8)
    ax.text(5, level + corr + 1.2, f"{level + corr:.0f}", ha="center", fontsize=8.4, fontweight="bold", color=INK)
    ax.set_xticks(range(6))
    ax.set_xticklabels(["at the road", "spreading", "ground", "air", "trees", "at 200 m"], fontsize=8, color=INK)
    ax.tick_params(axis="x", length=0)
    ax.set_ylim(0, 92)
    ax.set_ylabel("Sound level (dB)")
    ax.grid(True, axis="y", color=GRID)
    ax.set_axisbelow(True)
    badge(ax, 2.5, 72, 2, A)
    ex.key([
        (1, "Spreading.", "Every doubling of distance takes off ~3 dB as the sound energy spreads out."),
        (2, "Extra losses.", "Porous ground absorbs (up to 4.5 dB), air absorbs high tones, woods add up to 10 dB."),
        ("i", "Night-time weather.", "A small correction adds downward-bending sound at long distances."),
    ])
    return ex.save("distance_attenuation")


# ---------------------------------------------------------------------------
def fig3_barrier():
    ex = Explainer(M, 3, "How a noise barrier works",
                   "Sound must bend over the top of a wall. The longer the detour, the bigger the reduction.",
                   height=5.2, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[1.2, 1], wspace=0.25)
    ax = ex.fig.add_subplot(gs[0, 0])
    panel(ax, "A", "Path difference over a barrier", A)
    scene(ax, (0, 60), (-2, 20), equal=True)
    ax.add_patch(mpatches.Rectangle((0, -2), 60, 2, fc="#9CA3AF", ec="none", zorder=1))
    ax.add_patch(mpatches.Rectangle((0, -0.3), 12, 0.3, fc=ROAD, ec="none", zorder=2))
    # car
    ax.add_patch(mpatches.FancyBboxPatch((3.0, 0.0), 4.2, 1.3, boxstyle="round,pad=0.05,rounding_size=0.3",
                                         fc=SERIES[0], ec="none", zorder=4))
    ax.add_patch(mpatches.FancyBboxPatch((3.9, 1.2), 2.4, 0.9, boxstyle="round,pad=0.05,rounding_size=0.3",
                                         fc=SERIES[0], ec="none", zorder=4))
    for xw in [4.0, 6.3]:
        ax.add_patch(mpatches.Circle((xw, 0.05), 0.45, fc=INK, zorder=5))
    S = np.array([5.0, 0.5])
    bx, bh = 18.0, 5.0
    ax.add_patch(mpatches.Rectangle((bx - 0.4, 0), 0.8, bh, fc="#64748B", ec=INK, lw=0.8, zorder=4))
    draw_building(ax, 46, 12, 14, z=3)
    R = np.array([46.0, 7.5])
    T = np.array([bx, bh])
    ax.plot(*np.c_[S, R], color=INK2, lw=1.2, ls=(0, (4, 3)), zorder=5)
    ax.plot(*np.c_[S, T], color=SOUND, lw=2.2, zorder=6)
    ax.plot(*np.c_[T, R], color=SOUND, lw=2.2, zorder=6)
    for rr in [1.6, 2.6, 3.6]:
        ax.add_patch(mpatches.Arc(T, rr, rr, theta1=-60, theta2=10, color=SOUND, lw=1.0, zorder=6, alpha=0.6))
    ax.plot(*S, "o", color=SOUND, ms=7, zorder=7)
    ax.plot(*R, "o", color=SOUND, ms=7, zorder=7)
    ax.text(30, 3.6, "direct path d (blocked)", fontsize=7.6, color=INK2, rotation=8)
    ax.text(10.5, 4.2, "a", fontsize=9, color=SOUND, style="italic", fontweight="bold")
    ax.text(31, 7.6, "b", fontsize=9, color=SOUND, style="italic", fontweight="bold")
    ax.text(bx, bh + 1.0, "barrier", ha="center", fontsize=7.6, color=INK)
    ax.text(44.5, 8.2, "receiver", ha="right", fontsize=7.6, color=INK)
    formula(ax, 0.50, 0.88, r"$\delta = a + b - d,\quad N = 2\delta/\lambda$", size=9.5)
    badge(ax, bx + 2.2, bh + 2.6, 1, A)
    badge(ax, 25, 1.5, 2, A)

    ax = chart(ex.fig.add_subplot(gs[0, 1]))
    panel(ax, "B", "Barrier reduction (Kurze–Anderson)", A)
    H = np.linspace(0, 8, 300)
    for dist, col in [(20, SERIES[1]), (60, SERIES[0]), (200, SERIES[2])]:
        _, _, _, Ds, _, _ = attenuation(np.full_like(H, dist), H_obs=H)
        ax.plot(H, Ds, color=col, lw=2.2, label=f"receiver {dist} m away")
    ax.set_xlim(0, 8)
    ax.set_ylim(0, 26)
    ax.set_xlabel("Height of barrier above the sound path (m)")
    ax.set_ylabel("Noise reduction (dB)")
    ax.legend(loc="upper left")
    formula(ax, 0.62, 0.20, r"$D_{bar} = 10\log_{10}(3 + 20N)$", size=9.6)
    ax.axhline(25, color=MUTED, lw=0.8, ls=":")
    ax.text(7.9, 24.0, "practical limit 25 dB", ha="right", fontsize=7.4, color=INK2)
    ex.key([
        (1, "Diffraction.", "Sound bends around the top edge; low tones (long wavelengths) bend most easily."),
        (2, "Shadow zone.", "Receivers close behind a tall wall gain most; far away the detour hardly matters."),
        ("i", "Buildings act as barriers too.", "FastNoise uses the tallest obstacle on each sound path."),
    ])
    return ex.save("barrier")


# ---------------------------------------------------------------------------
def noise_map(nx=110, ny=70, dx=4.0):
    yy, xx = np.mgrid[0:ny, 0:nx]
    bh = np.zeros((ny, nx))
    blocks = [(10, 30, 40, 52, 12), (36, 52, 40, 54, 15), (60, 82, 40, 50, 10), (88, 104, 42, 58, 18),
              (12, 26, 8, 22, 9), (40, 60, 6, 20, 12), (70, 92, 8, 22, 9)]
    for x0, x1, y0, y1, h in blocks:
        bh[y0:y1, x0:x1] = h
    road_y = 31
    src_x = np.arange(0, nx, 1)
    E = 80.0
    rec_y, rec_x = np.mgrid[0:ny, 0:nx]
    total = np.zeros((ny, nx))
    ts = np.linspace(0.02, 0.98, 48)
    for sx in src_x:
        dxv = (rec_x - sx) * dx
        dyv = (rec_y - road_y) * dx
        d = np.hypot(dxv, dyv)
        px = np.clip(np.rint(sx + np.outer(ts, (rec_x - sx).ravel())), 0, nx - 1).astype(int)
        py = np.clip(np.rint(road_y + np.outer(ts, (rec_y - road_y).ravel())), 0, ny - 1).astype(int)
        hmax = bh[py, px].max(axis=0).reshape(ny, nx)
        Da, Dl, Db, Ds, Dv, Dm = attenuation(d, G=0.3, H_obs=hmax)
        lvl = E + 10 * np.log10(dx / 10) - (Da + Dl + Db + Ds + Dv - Dm)
        total += 10 ** (lvl / 10)
    L = 10 * np.log10(total + 10 ** (35 / 10))
    # simple façade reflection boost on the street-facing side (–0.97 dB per bounce in FastNoise)
    return L, bh, blocks, road_y


def fig4_map():
    ex = Explainer(M, 4, "Noise map of a street: loud fronts, quiet backs",
                   "Rows of buildings shield what lies behind them — a quiet side can be 15–20 dB below the street side.",
                   height=5.5, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[1.6, 1], wspace=0.32)
    L, bh, blocks, road_y = noise_map()
    ax = ex.fig.add_subplot(gs[0, 0])
    panel(ax, "A", "Day-evening-night level Lden (main road through the middle)", A)
    cmap = ListedColormap(NOISE_COLS)
    norm = BoundaryNorm([0] + NOISE_BANDS + [200], cmap.N)
    Lm = np.ma.masked_where(bh > 0, L)
    im = ax.imshow(Lm, origin="lower", cmap=cmap, norm=norm, interpolation="bilinear",
                   extent=[0, L.shape[1], 0, L.shape[0]])
    for x0, x1, y0, y1, h in blocks:
        ax.add_patch(mpatches.Rectangle((x0, y0), x1 - x0, y1 - y0, fc=BUILDING, ec=BUILDING_EDGE, lw=0.9, zorder=3))
    ax.add_patch(mpatches.Rectangle((0, road_y - 1.5), L.shape[1], 3, fc=ROAD, ec="none", zorder=2, alpha=0.85))
    ax.set_xticks([]); ax.set_yticks([])
    for s_ in ax.spines.values():
        s_.set_color(MUTED)
    cb = ex.fig.colorbar(im, ax=ax, fraction=0.035, pad=0.02, ticks=NOISE_BANDS)
    cb.ax.set_title("dB", fontsize=8, color=INK2)
    cb.outline.set_visible(False)
    badge(ax, 20, 36, 1, A)
    badge(ax, 20, 60, 2, A)
    badge(ax, 56, 47, 3, A)
    ax.plot([96, 96], [32, 66], color=INK, lw=1.0, ls=(0, (3, 2)), zorder=4)
    ax.text(97, 66, "transect B", fontsize=7.4, color=INK, va="top")

    ax = chart(ex.fig.add_subplot(gs[0, 1]))
    panel(ax, "B", "Level along the transect", A)
    col = 96
    yv = np.arange(L.shape[0])
    prof = np.where(bh[:, col] > 0, np.nan, L[:, col])
    m = yv >= road_y
    ax.plot((yv[m] - road_y) * 4.0, prof[m], color=A, lw=2.2)
    y0b = (42 - road_y) * 4.0
    y1b = (58 - road_y) * 4.0
    ax.axvspan(y0b, y1b, color=BUILDING, lw=0)
    ax.text((y0b + y1b) / 2, 72, "building", ha="center", fontsize=7.6, color=INK2)
    ax.axhline(53, color=SAFE, lw=0.9, ls=":")
    ax.text(150, 53.6, "53 dB", ha="right", fontsize=7.4, color=SAFE)
    ax.set_xlim(0, 150)
    ax.set_ylim(35, 80)
    ax.set_xlabel("Distance from road centre (m)")
    ax.set_ylabel("Lden (dB)")
    ex.key([
        (1, "Street side.", "Façades facing the road get the full level, plus extra from reflections between buildings."),
        (2, "Quiet side.", "Behind the block, sound only arrives by bending over roofs or through gaps."),
        (3, "Gaps leak.", "Openings between buildings let a beam of noise through to the back."),
    ])
    return ex.save("noise_map")


# ---------------------------------------------------------------------------
def fig5_lden():
    ex = Explainer(M, 5, "From a day of traffic to one number: Lden",
                   "Evening and night noise is counted as louder than it is, because it disturbs rest and sleep.",
                   height=4.9, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[1.35, 1], wspace=0.28)
    ax = chart(ex.fig.add_subplot(gs[0, 0]), grid=False)
    panel(ax, "A", "Share of daily traffic per hour", A)
    hours = np.arange(24)
    share = np.where((hours >= 7) & (hours < 19), 6.6, np.where((hours >= 19) & (hours < 23), 3.3, 1.0))
    cols = np.where((hours >= 7) & (hours < 19), "#F2B33D", np.where((hours >= 19) & (hours < 23), "#E8743B", "#4F46E5"))
    ax.bar(hours + 0.5, share, width=0.85, color=cols)
    for x0, x1, n, c in [(7, 19, "day (12 h)\n6.6% per hour", "#B07800"), (19, 23, "evening\n3.3%/h", "#B45309"),
                         (0, 7, "night 1.0%/h", "#4338CA")]:
        ax.text((x0 + x1) / 2, 7.3, n, ha="center", fontsize=7.6, color=c, fontweight="bold")
    ax.text(23.5, 2.0, "night", ha="center", fontsize=7.0, color="#4338CA", rotation=90)
    ax.set_xlim(0, 24)
    ax.set_ylim(0, 8.8)
    ax.set_xticks(range(0, 25, 3))
    ax.set_xticklabels([f"{h:02d}" for h in range(0, 25, 3)])
    ax.set_xlabel("Hour of day")
    ax.set_ylabel("% of 24-h traffic")
    ax.grid(True, axis="y", color=GRID)
    ax.set_axisbelow(True)

    ax = chart(ex.fig.add_subplot(gs[0, 1]), grid=False)
    panel(ax, "B", "Combining the periods", A)
    Ld = 65.0
    Le = Ld + 10 * np.log10(3.3 / 6.6)
    Ln = Ld + 10 * np.log10(1.0 / 6.6)
    Lden = 10 * np.log10((12 * 10 ** (Ld / 10) + 4 * 10 ** ((Le + 5) / 10) + 8 * 10 ** ((Ln + 10) / 10)) / 24)
    names = ["L$_{day}$", "L$_{evening}$", "L$_{night}$", "L$_{den}$"]
    vals = [Ld, Le, Ln, Lden]
    pen = [0, 5, 10, 0]
    colsb = ["#F2B33D", "#E8743B", "#4F46E5", A]
    x = np.arange(4)
    ax.bar(x, vals, color=colsb, width=0.6)
    ax.bar(x, pen, bottom=vals, color="none", edgecolor=colsb, hatch="///", width=0.6, lw=1.0)
    for xi, v, p in zip(x, vals, pen):
        ax.text(xi, v + p + 0.6, f"{v:.0f}" + (f" +{p}" if p else ""), ha="center", fontsize=8.4, fontweight="bold",
                color=INK)
    ax.set_xticks(x)
    ax.set_xticklabels(names, fontsize=9)
    ax.tick_params(axis="x", length=0)
    ax.set_ylim(40, 79)
    ax.set_ylabel("dB")
    ax.grid(True, axis="y", color=GRID)
    ax.set_axisbelow(True)
    formula(ax, 0.5, 0.92, r"$L_{den} = 10\log_{10}\frac{1}{24}\left(12\cdot10^{L_d/10} + 4\cdot10^{(L_e+5)/10} + 8\cdot10^{(L_n+10)/10}\right)$",
            size=7.6)
    ex.key([
        ("i", "Traffic pattern.", "FastNoise splits the 24-hour traffic count over the day as in the Dutch RMG 2012 rules."),
        ("+", "Penalties.", "Evening levels count +5 dB and night levels +10 dB (EU Environmental Noise Directive)."),
        ("=", "One map.", "Lden summarises a whole day; Lnight is mapped separately for sleep disturbance."),
    ])
    return ex.save("lden")


FIGURES = [fig1_decibels, fig2_distance, fig3_barrier, fig4_map, fig5_lden]

if __name__ == "__main__":
    for f in FIGURES:
        print(f())
