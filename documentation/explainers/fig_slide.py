"""FastSlide explainer figures."""

import numpy as np
import matplotlib.patches as mpatches
from matplotlib.colors import LinearSegmentedColormap, TwoSlopeNorm

from style import *  # noqa

M = "fastslide"
A = MODEL_ACCENT[M]
G_SOIL, G_W = 18.0, 9.81   # unit weights (kN/m3)
FS_CMAP = LinearSegmentedColormap.from_list("fs", ["#B91C1C", "#F59E0B", "#FDE68A", "#A7D7A0", "#2E7D32"])


def fs_infinite(theta_deg, z=1.5, m=0.0, c=4.0, phi_deg=33.0, kh=0.0):
    """Infinite-slope factor of safety (as in stability.h). m = water table height / soil depth."""
    th = np.deg2rad(theta_deg)
    hw = m * z
    tanphi = np.tan(np.deg2rad(phi_deg))
    num = c + (G_SOIL * z - G_W * hw) * np.cos(th) ** 2 * tanphi - kh * G_SOIL * z * np.cos(th) * np.sin(th) * tanphi
    den = G_SOIL * z * np.sin(th) * np.cos(th) + kh * G_SOIL * z * np.cos(th) ** 2
    return num / np.maximum(den, 1e-6)


# ---------------------------------------------------------------------------
def fig1_forces():
    ex = Explainer(M, 1, "What holds a hillside in place?",
                   "Gravity pulls the soil downslope; friction and cohesion hold it back. Their ratio is the factor of safety.",
                   height=5.5, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[1.15, 1], wspace=0.22)

    ax = ex.fig.add_subplot(gs[0, 0])
    panel(ax, "A", "Forces on a slice of soil", A)
    scene(ax, (0, 12), (0, 8.2), sky=True, equal=True)
    th = np.deg2rad(32)
    # slope surface and bedrock
    L = 14
    ux, uy = np.cos(th), np.sin(th)
    nx, ny = -np.sin(th), np.cos(th)
    p0 = np.array([0.0, 0.3])
    surf = np.array([p0, p0 + L * np.array([ux, uy])])
    d = 1.6
    rock = surf + d * np.array([-nx, -ny])
    ax.add_patch(mpatches.Polygon([surf[0], surf[1], rock[1], rock[0]], fc=SOIL, ec="none", zorder=2))
    ax.add_patch(mpatches.Polygon([rock[0], rock[1], [12, -1], [0, -1]], fc=ROCK, ec="none", zorder=2))
    ax.plot(*surf.T, color=VEG, lw=3, zorder=4)
    ax.plot(*rock.T, color="#4B5563", lw=1.2, zorder=4)
    # water table
    wt = rock + 0.75 * np.array([nx, ny])
    ax.add_patch(mpatches.Polygon([rock[0], rock[1], wt[1], wt[0]], fc=WATER_LIGHT, ec="none", zorder=3, alpha=0.95))
    ax.plot(*wt.T, color=WATER, lw=1.4, ls=(0, (4, 2)), zorder=4)
    # highlighted slice
    s0 = p0 + 5.0 * np.array([ux, uy])
    s1 = p0 + 7.0 * np.array([ux, uy])
    b0 = s0 - d * np.array([nx, ny])
    b1 = s1 - d * np.array([nx, ny])
    ax.add_patch(mpatches.Polygon([s0, s1, b1, b0], fc="none", ec=INK, lw=1.6, zorder=6))
    c = (s0 + s1 + b0 + b1) / 4
    # weight
    arrow(ax, c[0], c[1], c[0], c[1] - 2.0, color=INK, lw=2.2, head=8, z=8)
    label(ax, c[0] + 0.35, c[1] - 1.9, "W", size=9, weight="bold", ha="left")
    # driving component (downslope)
    arrow(ax, c[0], c[1], c[0] - 1.6 * ux, c[1] - 1.6 * uy, color=DANGER, lw=2.2, head=8, z=8)
    label(ax, c[0] - 1.9 * ux - 0.3, c[1] - 1.7 * uy + 0.75, "pull\ndownslope", size=7.6, color=DANGER, ha="right")
    # resistance at base (upslope)
    bm = (b0 + b1) / 2
    arrow(ax, bm[0], bm[1], bm[0] + 1.5 * ux, bm[1] + 1.5 * uy, color=SAFE, lw=2.2, head=8, z=8)
    tip = bm + 1.5 * np.array([ux, uy])
    ax.annotate("friction + cohesion\nhold it back", tip, (9.3, 6.9), fontsize=7.6, color=SAFE, ha="center",
                fontweight="bold", arrowprops=dict(arrowstyle="-", color=SAFE, lw=0.9), zorder=9)
    # pore pressure arrows (push up on the slice base)
    for f in [0.3, 0.7]:
        pb = b0 + f * (b1 - b0)
        arrow(ax, pb[0] - 0.55 * nx, pb[1] - 0.55 * ny, pb[0], pb[1], color=WATER_DEEP, lw=1.6, head=6, z=8)
    ax.text(9.6, 1.25, "water pressure u\nlifts the soil", fontsize=7.4, color="white", ha="center", zorder=9,
            fontweight="bold")
    dim(ax, s1[0] + 0.25 * ux + 0.2, s1[1] + 0.25 * uy, b1[0] + 0.25 * ux + 0.2, b1[1] + 0.25 * uy, "", color=INK2)
    ax.text(s1[0] + 0.55, s1[1] - 0.9, "z", fontsize=9, color=INK2, style="italic")
    ax.add_patch(mpatches.Arc(p0, 2.4, 2.4, theta1=0, theta2=32, color=INK, lw=1.0, zorder=6))
    ax.plot([p0[0], p0[0] + 1.6], [p0[1], p0[1]], color=INK, lw=0.8, zorder=6)
    ax.text(p0[0] + 1.35, p0[1] + 0.22, "θ", fontsize=9, color=INK, zorder=6)
    badge(ax, c[0] - 2.0, c[1] + 0.9, 1, A)
    badge(ax, 7.3, 6.9, 2, A)
    badge(ax, 7.9, 1.3, 3, A)
    ax.text(11.4, 0.25, "bedrock", fontsize=7.6, color="white", ha="right", zorder=6)

    ax = chart(ex.fig.add_subplot(gs[0, 1]))
    panel(ax, "B", "Factor of safety vs slope steepness", A)
    t = np.linspace(5, 55, 300)
    for m, col, lab in [(0.0, SERIES[3], "dry soil"), (0.5, SERIES[0], "half saturated"),
                        (1.0, WATER_DEEP, "fully saturated")]:
        fs = fs_infinite(t, m=m)
        ax.plot(t, fs, color=col, lw=2.2, label=lab)
        tc = t[np.argmin(np.abs(fs - 1))]
        ax.plot(tc, 1, "o", color=col, mec="white", mew=1.2, ms=7, zorder=5)
        ax.text(tc + 0.6, 1.07, f"{tc:.0f}°", fontsize=7.8, color=INK, fontweight="bold")
    ax.axhspan(0, 1, color="#FDE2E2", zorder=0, lw=0)
    ax.axhline(1, color=DANGER, lw=1.2)
    ax.text(6.5, 0.5, "FS < 1: slope fails", ha="left", fontsize=8, color=DANGER, fontweight="bold")
    ax.set_xlim(5, 55)
    ax.set_ylim(0, 4)
    ax.set_xlabel("Slope angle θ (degrees)")
    ax.set_ylabel("Factor of safety FS")
    ax.legend(loc="upper right")
    formula(ax, 0.47, 0.70, r"$FS=\dfrac{c' + (\gamma z-\gamma_w h_w)\cos^2\theta\,\tan\varphi'}{\gamma z\,\sin\theta\cos\theta}$",
            size=9.2)
    ex.key([
        (1, "Driving force.", "The downslope part of the soil's weight grows with steepness (sin θ)."),
        (2, "Resisting force.", "Root and clay cohesion c′ plus friction, which depends on how hard grains press together."),
        (3, "Water lifts the grains.", "Pore pressure reduces that pressing, so the same slope fails at a gentler angle."),
    ])
    return ex.save("slope_forces")


# ---------------------------------------------------------------------------
def fig2_trigger():
    ex = Explainer(M, 2, "How a rainstorm triggers a landslide",
                   "The danger peaks after the heaviest rain, when the groundwater in the slope reaches its highest level.",
                   height=6.3, key_rows=1)
    gs = ex.grid(3, 1, height_ratios=[0.8, 1, 1.1], hspace=0.55, left=0.08, right=0.97)
    t = np.linspace(0, 72, 721)
    rain = 18 * np.exp(-((t - 18) / 5.0) ** 2) + 6 * np.exp(-((t - 30) / 4.0) ** 2)
    # simple linear-reservoir groundwater response
    m = np.zeros_like(t)
    for i in range(1, t.size):
        dt = t[i] - t[i - 1]
        m[i] = m[i - 1] + dt * (rain[i] * 0.0105 * (1 - m[i - 1]) - 0.035 * m[i - 1])
    m = np.clip(m, 0, 1)
    fs = fs_infinite(34, z=1.5, m=m, c=4.0, phi_deg=35)
    tf = t[np.argmax(fs < 1)] if np.any(fs < 1) else None

    ax0 = chart(ex.fig.add_subplot(gs[0, 0]))
    panel(ax0, "A", "Rainfall", A)
    ax0.bar(t[::10], rain[::10], width=0.9, color=WATER)
    ax0.set_ylabel("mm/h")
    ax0.set_xlim(0, 72)
    ax0.set_xticklabels([])
    ax0.set_ylim(0, 22)

    ax1 = chart(ex.fig.add_subplot(gs[1, 0]))
    panel(ax1, "B", "Groundwater level in the soil (share of soil depth)", A)
    ax1.fill_between(t, 0, m, color=WATER_LIGHT, lw=0)
    ax1.plot(t, m, color=WATER_DEEP, lw=2.0)
    ax1.set_xlim(0, 72)
    ax1.set_ylim(0, 1)
    ax1.yaxis.set_major_formatter(lambda v, p: f"{v*100:.0f}%")
    ax1.set_xticklabels([])

    ax2 = chart(ex.fig.add_subplot(gs[2, 0]))
    panel(ax2, "C", "Factor of safety", A)
    ax2.axhspan(0.6, 1, color="#FDE2E2", lw=0)
    ax2.plot(t, fs, color=A, lw=2.2)
    ax2.axhline(1, color=DANGER, lw=1.1)
    ax2.set_xlim(0, 72)
    ax2.set_ylim(0.6, 1.6)
    ax2.set_xlabel("Hours since start of storm")
    ipk = np.argmin(fs)
    ax2.plot(t[ipk], fs[ipk], "o", color=DANGER, ms=7, mec="white", mew=1.2)
    ax2.text(t[ipk] + 1.2, fs[ipk] - 0.02, f"minimum FS = {fs[ipk]:.2f}  (peak of threat)", fontsize=8,
             color=DANGER, fontweight="bold", va="top")
    for axx in (ax0, ax1, ax2):
        axx.axvline(t[np.argmax(rain)], color=MUTED, lw=0.8, ls=":")
        if tf is not None:
            axx.axvline(tf, color=DANGER, lw=0.8, ls=(0, (4, 3)))
    if tf is not None:
        ax2.text(tf - 0.8, 1.48, "slope fails", ha="right", fontsize=7.8, color=DANGER)
    badge(ax0, 26, 17, 1, A)
    badge(ax1, 46, 0.78, 2, A)
    badge(ax2, t[ipk] - 3, 0.82, 3, A)
    ex.key([
        (1, "Storm.", "Rain infiltrates and percolates toward the less permeable bedrock."),
        (2, "Water builds up.", "A perched water table rises within the soil and drains slowly afterwards."),
        (3, "Delayed failure.", "FS keeps falling after the rain peak. FastSlide maps the minimum FS of the event."),
    ])
    return ex.save("rain_trigger")


# ---------------------------------------------------------------------------
def fig3_hillslope():
    ex = Explainer(M, 3, "Where on a hillside does failure start?",
                   "Steepness, soil depth and wetness all vary along a slope; danger is highest where they combine.",
                   height=5.8, key_rows=1)
    gs = ex.grid(2, 2, width_ratios=[1.45, 1], height_ratios=[1.5, 1], wspace=0.22, hspace=0.12)
    x = np.linspace(0, 100, 600)
    zs = 60 / (1 + np.exp((x - 45) / 15)) + 6
    slope = np.rad2deg(np.arctan(np.abs(np.gradient(zs, x))))
    soil = 1.2 + 1.3 * (x / 100)
    wet = np.clip(0.2 + 0.75 * (x / 100) ** 0.7, 0, 1)
    fs = fs_infinite(np.maximum(slope, 1), z=soil, m=wet, c=7.0, phi_deg=36)
    norm = TwoSlopeNorm(1.0, 0.85, 2.5)

    ax = ex.fig.add_subplot(gs[0, 0])
    panel(ax, "A", "A hillslope after heavy rain, coloured by factor of safety", A)
    scene(ax, (0, 100), (-4, 72))
    sc = 4.0  # visual exaggeration of soil depth
    ax.fill_between(x, -4, zs - soil * sc, color=ROCK, zorder=2, lw=0)
    for i in range(len(x) - 1):
        ax.fill_between(x[i:i + 2], zs[i:i + 2] - soil[i:i + 2] * sc, zs[i:i + 2],
                        color=FS_CMAP(norm(np.clip(fs[i], 0.85, 2.5))), lw=0, zorder=3)
    ax.fill_between(x, zs - wet * soil * sc * 0.0 - soil * sc, zs - soil * sc + wet * soil * sc, color=WATER,
                    alpha=0.25, lw=0, zorder=3.5)
    ax.plot(x, zs, color=INK, lw=1.0, zorder=4)
    ax.plot(x, zs - soil * sc + wet * soil * sc, color=WATER_DEEP, lw=1.0, ls=(0, (4, 2)), zorder=4)
    ax.text(3, 40, "- - water table", fontsize=7.2, color=WATER_DEEP, zorder=6)
    badge(ax, 8, 70, 1, A)
    badge(ax, 50, 46, 2, A)
    badge(ax, 88, 20, 3, A)

    axf = chart(ex.fig.add_subplot(gs[1, 0]))
    axf.axhspan(0, 1, color="#FDE2E2", lw=0, zorder=0)
    axf.scatter(x[::4], fs[::4], c=FS_CMAP(norm(np.clip(fs[::4], 0.85, 2.5))), s=10, zorder=3, lw=0)
    axf.plot(x, fs, color=INK2, lw=0.8, zorder=2)
    axf.axhline(1, color=DANGER, lw=1.1)
    fail = x[fs < 1]
    axf.axvspan(fail.min(), fail.max(), color=DANGER, alpha=0.08, lw=0)
    axf.text((fail.min() + fail.max()) / 2, 2.5, "failure zone (FS < 1)", ha="center", fontsize=8, color=DANGER,
             fontweight="bold")
    ax.axvspan(fail.min(), fail.max(), color=DANGER, alpha=0.06, lw=0, zorder=1)
    axf.set_xlim(0, 100)
    axf.set_ylim(0, 3.2)
    axf.set_ylabel("FS")
    axf.set_xlabel("Distance from the crest (m)")

    ax = chart(ex.fig.add_subplot(gs[:, 1]))
    panel(ax, "B", "Earthquake shaking lowers FS further", A)
    k = np.linspace(0, 0.4, 200)
    for th, col in [(25, SERIES[2]), (32, SERIES[3]), (38, SERIES[1])]:
        ax.plot(k, fs_infinite(th, z=1.5, m=0.3, c=4.0, phi_deg=36, kh=k), color=col, lw=2.2, label=f"slope {th}°")
    ax.axhspan(0, 1, color="#FDE2E2", lw=0, zorder=0)
    ax.axhline(1, color=DANGER, lw=1.1)
    ax.set_xlim(0, 0.4)
    ax.set_ylim(0, 2.6)
    ax.set_xlabel("Peak ground acceleration (× g)")
    ax.set_ylabel("Factor of safety")
    ax.legend(loc="upper right")
    ex.key([
        (1, "Crest.", "Gentle and thin-soiled: little to slide, stays stable."),
        (2, "Mid-slope.", "Steepest section with moderate soil and rising groundwater: where failures typically begin."),
        (3, "Foot.", "Thick and wet but gentle: the soil is held by the low angle."),
    ])
    return ex.save("hillslope_stability")


# ---------------------------------------------------------------------------
def fig4_runout():
    ex = Explainer(M, 4, "How far does a landslide travel?",
                   "Released material speeds up while the slope is steeper than its friction angle, then slows and deposits.",
                   height=5.4, key_rows=1)
    gs = ex.grid(2, 1, height_ratios=[1.35, 1], hspace=0.35, left=0.08)
    x = np.linspace(0, 1000, 1001)
    z = 400 / (1 + np.exp((x - 330) / 110)) + 20 * np.exp(-((x - 650) / 50) ** 2) * 0 + 5
    dzdx = np.gradient(z, x)
    theta = np.arctan(-dzdx)
    g = 9.81
    mu = np.tan(np.deg2rad(16))
    xi = 600.0
    v = np.zeros_like(x)
    dep = np.zeros_like(x)
    start = 180
    i0 = np.argmin(np.abs(x - start))
    for i in range(i0 + 1, x.size):
        ds = (x[i] - x[i - 1]) / np.cos(theta[i])
        a = g * (np.sin(theta[i]) - mu * np.cos(theta[i])) - g * v[i - 1] ** 2 / (xi * 1.5)
        v2 = v[i - 1] ** 2 + 2 * a * ds
        v[i] = np.sqrt(max(v2, 0))
        if v[i] == 0 and x[i] > 400:
            break
    stop = x[np.argmax((v == 0) & (x > 400))]
    for i in range(x.size):
        if 400 < x[i] < stop:
            dep[i] = max(0, 1 - v[i] / max(v.max(), 1e-6)) ** 2 * 6
    dep += 5.5 * np.exp(-((x - (stop - 40)) / 45) ** 2) * (x < stop + 20)

    ax = ex.fig.add_subplot(gs[0, 0])
    panel(ax, "A", "Path profile: release, track and deposition", A)
    scene(ax, (0, 1000), (-20, 470))
    ax.fill_between(x, -20, z, color=SOIL, zorder=2)
    ax.plot(x, z, color=VEG, lw=2.0, zorder=3)
    rel = (x > 140) & (x < 230)
    ax.fill_between(x[rel], z[rel] - 12, z[rel] + 6, color="#B45309", zorder=4, lw=0)
    ax.fill_between(x, z, z + dep * 9, where=dep > 0.05, color="#92400E", zorder=4, lw=0, alpha=0.9)
    # energy line (Fahrböschung)
    i_top = np.argmin(np.abs(x - 160))
    ax.plot([x[i_top], stop], [z[i_top], np.interp(stop, x, z)], color=INK2, lw=1.0, ls=(0, (5, 3)), zorder=5)
    ang = np.rad2deg(np.arctan((z[i_top] - np.interp(stop, x, z)) / (stop - x[i_top])))
    xm = 0.55 * x[i_top] + 0.45 * stop
    ax.text(xm + 20, np.interp(xm, [x[i_top], stop], [z[i_top], np.interp(stop, x, z)]) + 22,
            f"energy line: travel angle ≈ {ang:.0f}°", fontsize=7.8, color=INK2)
    for xb in [stop + 40, stop + 110]:
        draw_building(ax, xb - 14, 28, 26, base=np.interp(xb, x, z), roof="gable", windows=False, z=5)
    label(ax, 185, 400, "release zone (FS < 1)", size=7.8, color="#92400E", weight="bold")
    label(ax, stop - 40, np.interp(stop - 40, x, z) + 75, "deposit", size=7.8, color="#92400E", weight="bold")
    badge(ax, 120, 330, 1, A)
    badge(ax, 330, 270, 2, A)
    badge(ax, stop - 150, np.interp(stop - 150, x, z) + 45, 3, A)

    ax = chart(ex.fig.add_subplot(gs[1, 0]))
    panel(ax, "B", "Speed of the flow front", A)
    ax.fill_between(x, 0, v, color="#FCD9B6", lw=0)
    ax.plot(x, v, color=A, lw=2.2)
    ax.set_xlim(0, 1000)
    ax.set_ylim(0, v.max() * 1.25)
    ax.set_xlabel("Distance along the path (m)")
    ax.set_ylabel("Speed (m/s)")
    ivm = np.argmax(v)
    ax.plot(x[ivm], v[ivm], "o", color=A, mec="white", mew=1.2, ms=7)
    ax.text(x[ivm] + 12, v[ivm] + 0.6, f"peak {v[ivm]:.0f} m/s → impact pressure ½ρv² ≈ {0.5*2000*v[ivm]**2/1000:.0f} kPa",
            fontsize=7.8, color=INK)
    ex.key([
        (1, "Release.", "Cells with FS < 1 mobilise; the volume comes from the unstable soil depth."),
        (2, "Track.", "Steeper than the basal friction angle: the flow accelerates, limited by turbulent drag."),
        (3, "Run-out.", "On flatter ground friction wins: the flow slows and drops its load, burying what is there."),
    ])
    return ex.save("runout")


FIGURES = [fig1_forces, fig2_trigger, fig3_hillslope, fig4_runout]

if __name__ == "__main__":
    for f in FIGURES:
        print(f())
