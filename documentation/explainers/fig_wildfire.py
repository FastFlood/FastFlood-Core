"""FastWildfire explainer figures."""

import numpy as np
import matplotlib.patches as mpatches
from matplotlib.colors import LinearSegmentedColormap, ListedColormap, BoundaryNorm

from style import *  # noqa
from minisolvers import eikonal_arrival

M = "fastwildfire"
A = MODEL_ACCENT[M]
DANGER_CMAP = LinearSegmentedColormap.from_list(
    "fd", ["#F7F4EA", "#FCE3A5", "#F9B86B", "#EE7D45", "#C9372C", "#7A1E2A"])


def v_eff(v):
    v = np.maximum(0.0, v)
    return np.where(v <= 45, v, 45 + 15 * np.tanh((v - 45) / 15))


def ffwi(T, RH, V):
    TF = 1.8 * T + 32
    U = 0.621371 * v_eff(V)
    rh = np.clip(RH, 1, 100)
    m = np.where(rh < 10, 0.03229 + 0.281073 * rh - 0.000578 * rh * TF,
                 np.where(rh <= 50, 2.22749 + 0.160107 * rh - 0.01478 * TF,
                          21.0606 + 0.005565 * rh ** 2 - 0.00035 * rh * TF - 0.483199 * rh))
    m = np.maximum(0.01, m)
    xm = m / 30
    eta = np.where(xm < 1, 1 - 2 * xm + 1.5 * xm ** 2 - 0.5 * xm ** 3, 0)
    return np.maximum(0, eta * np.sqrt(1 + U ** 2) / 0.3002)


def ffdi(T, RH, V, DF):
    rh = np.clip(RH, 3, 100)
    return 2 * np.exp(-0.45 + 0.987 * np.log(np.clip(DF, 1, 10)) - 0.0345 * rh + 0.0338 * T + 0.0234 * v_eff(V))


def slope_factor(deg, cs=3.533):
    tanb = np.tan(np.deg2rad(deg))
    az = np.exp(cs * np.clip(tanb, -0.65, 0.60))
    ex = (np.abs(deg) - 30) / 10
    p = np.where(np.abs(deg) > 30, 1 / (1 + ex ** 2), 1.0)
    return az * p


def lb_ratio(V):
    return 1 + 0.0776 * v_eff(V)


# ---------------------------------------------------------------------------
def fig1_weather():
    ex = Explainer(M, 1, "When is the weather dangerous for fire?",
                   "Hot, dry, windy days dry out fine fuels within hours; long droughts make heavier fuels available too.",
                   height=5.3, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[1.1, 1], wspace=0.3)
    ax = ex.fig.add_subplot(gs[0, 0])
    panel(ax, "A", "Fosberg index (fine fuels) at 35 °C", A)
    rh = np.linspace(5, 80, 160)
    V = np.linspace(0, 80, 160)
    RHg, Vg = np.meshgrid(rh, V)
    F = ffwi(35.0, RHg, Vg)
    levels = [0, 10, 20, 35, 50, 75, 100, 140]
    cf = ax.contourf(RHg, Vg, F, levels=levels, cmap=DANGER_CMAP, extend="max")
    ax.contour(RHg, Vg, F, levels=levels[1:], colors="white", linewidths=0.6)
    cb = ex.fig.colorbar(cf, ax=ax, fraction=0.05, pad=0.02)
    cb.set_label("FFWI", color=INK2)
    cb.outline.set_visible(False)
    ax.set_xlabel("Relative humidity (%)")
    ax.set_ylabel("Wind speed at 10 m (km/h)")
    ax.axhline(45, color=INK, lw=0.8, ls=(0, (4, 3)))
    ax.text(79, 46.5, "above 45 km/h the flame-level wind saturates", ha="right", fontsize=7.2, color=INK)
    ax.plot([12], [55], "o", color=INK, ms=6)
    ax.text(14, 57, "hot dry gale", fontsize=7.6, color=INK, fontweight="bold")
    ax.plot([60], [10], "o", color=INK, ms=6)
    ax.text(62, 12, "humid calm day", fontsize=7.6, color=INK)
    badge(ax, 25, 22, 1, A)

    ax = chart(ex.fig.add_subplot(gs[0, 1]))
    panel(ax, "B", "McArthur index (all fuels) vs drought", A)
    DF = np.linspace(1, 10, 100)
    for (T, RH, V, col, lab) in [(30, 40, 20, SERIES[0], "30 °C, 40% RH, 20 km/h"),
                                 (38, 15, 30, SERIES[1], "38 °C, 15% RH, 30 km/h"),
                                 (42, 8, 50, SERIES[7], "42 °C, 8% RH, 50 km/h")]:
        ax.plot(DF, ffdi(T, RH, V, DF), color=col, lw=2.2, label=lab)
    for lo, hi, n, c in [(12, 25, "high", "#FCE3A5"), (25, 50, "very high", "#F9B86B"), (50, 75, "severe", "#EE7D45"),
                         (75, 100, "extreme", "#C9372C"), (100, 160, "catastrophic", "#7A1E2A")]:
        ax.axhspan(lo, hi, color=c, alpha=0.18, lw=0, zorder=0)
        ax.text(3.0 if n == "high" else 1.15, (lo + min(hi, 140)) / 2, n, fontsize=7.0, color=INK2, va="center")
    ax.set_xlim(1, 10)
    ax.set_ylim(0, 140)
    ax.set_xlabel("Drought factor (1 = wet soils … 10 = fully cured)")
    ax.set_ylabel("FFDI")
    ax.legend(loc="upper left", bbox_to_anchor=(0.18, 1.0), fontsize=7.4)
    badge(ax, 8.6, 30, 2, A)
    ex.key([
        (1, "Fine fuels react fast.", "Grass and litter take up moisture from the air; FFWI combines their dryness with wind."),
        (2, "Drought makes more fuel available.", "FastWildfire derives the drought factor from soil moisture."),
        ("i", "Two worst cases.", "A heat-dominated and a wind-dominated scenario are tested; the more dangerous one wins."),
    ])
    return ex.save("fire_weather")


# ---------------------------------------------------------------------------
def fig2_fuel_slope():
    ex = Explainer(M, 2, "What burns, and why fire races uphill",
                   "Land cover sets how much fuel there is; slope tilts the flames toward unburnt fuel above them.",
                   height=5.3, key_rows=1)
    gs = ex.grid(1, 3, width_ratios=[1.0, 0.85, 1.1], wspace=0.35, left=0.115)
    ax = chart(ex.fig.add_subplot(gs[0, 0]), grid=False)
    panel(ax, "A", "Flammability by land cover", A)
    classes = [("Tree cover", 0.80, VEG), ("Shrubland", 0.70, "#7CA34A"), ("Grassland", 0.45, "#C7C25B"),
               ("Mangroves", 0.30, "#4E8F7A"), ("Cropland", 0.20, "#E0C36B"), ("Herb. wetland", 0.05, "#8FB7C9"),
               ("Built-up", 0.02, "#9CA3AF"), ("Bare / rock", 0.01, "#C9B8A3"), ("Water", 0.0, WATER)]
    ys = np.arange(len(classes))[::-1]
    ax.barh(ys, [c[1] for c in classes], color=[c[2] for c in classes], height=0.62)
    for y, (n, v, c) in zip(ys, classes):
        ax.text(v + 0.015, y, f"{v:.2f}", va="center", fontsize=7.6, color=INK)
    ax.set_yticks(ys)
    ax.set_yticklabels([c[0] for c in classes], fontsize=8, color=INK)
    ax.tick_params(axis="y", length=0)
    ax.spines["left"].set_visible(False)
    ax.set_xlim(0, 1.0)
    ax.set_xlabel("Fuel flammability F (0–1)")
    badge(ax, 0.9, ys[2], 1, A)

    ax = ex.fig.add_subplot(gs[0, 1])
    panel(ax, "B", "Flames on a slope", A)
    scene(ax, (0, 10), (0, 10), sky=True, equal=True)
    th = np.deg2rad(28)
    ax.add_patch(mpatches.Polygon([[0, 0], [10, 0], [10, 10 * np.tan(th)]], fc=SOIL, ec="none", zorder=2))
    ax.plot([0, 10], [0, 10 * np.tan(th)], color=VEG, lw=2.4, zorder=3)
    for xt in np.arange(5.6, 9.8, 0.9):
        draw_tree(ax, xt, xt * np.tan(th), 1.6, crown_r=0.42, z=4)
    fx = 4.0
    fy = fx * np.tan(th)

    def flame_poly(w, h, tilt_deg):
        tt = np.linspace(0, 1, 60)
        left = np.c_[-w * np.sin(np.pi * tt) ** 0.8 * (1 - tt) ** 0.3, h * tt]
        right = np.c_[w * np.sin(np.pi * tt[::-1]) ** 0.8 * (1 - tt[::-1]) ** 0.3, h * tt[::-1]]
        pts = np.r_[left, right]
        a_ = np.deg2rad(-tilt_deg)
        R = np.array([[np.cos(a_), -np.sin(a_)], [np.sin(a_), np.cos(a_)]])
        return pts @ R.T + np.array([fx, fy])

    ax.add_patch(mpatches.Polygon(flame_poly(0.75, 3.2, 38), fc=FIRE, ec="#B91C1C", lw=0.8, zorder=5))
    ax.add_patch(mpatches.Polygon(flame_poly(0.38, 1.9, 38), fc="#FDBA74", ec="none", zorder=6))
    for k in range(3):
        arrow(ax, fx + 1.4 + k * 0.5, fy + 1.0 + k * 0.4, fx + 2.4 + k * 0.5, fy + 1.2 + k * 0.6,
              color="#EA580C", lw=1.4, head=6, z=7, ls=(0, (2, 1.5)))
    ax.text(2.3, 6.8, "radiant heat\npreheats fuel\nupslope", fontsize=7.6, color="#9A3412", ha="center")
    badge(ax, 3.0, 4.2, 2, A)

    ax = chart(ex.fig.add_subplot(gs[0, 2]))
    panel(ax, "C", "Slope factor on spread rate", A)
    d = np.linspace(-60, 75, 400)
    ax.plot(d, slope_factor(d), color=A, lw=2.2)
    ax.axvline(0, color=MUTED, lw=0.8)
    ax.axhline(1, color=MUTED, lw=0.8, ls=":")
    ax.axvspan(30, 75, color="#F1F5F9", lw=0, zorder=0)
    ax.text(52, 7.3, "cliffs break\nfuel continuity", ha="center", fontsize=7.4, color=INK2)
    ax.text(-30, 2.2, "downhill:\nslower", ha="center", fontsize=7.4, color=INK2)
    ax.text(14, 8.4, "uphill: up to ~8×", ha="center", fontsize=7.4, color=INK, fontweight="bold")
    ax.set_xlim(-60, 75)
    ax.set_ylim(0, 9.2)
    ax.set_xlabel("Slope in spread direction (°)")
    ax.set_ylabel("× flat-ground spread")
    formula(ax, 0.30, 0.62, r"$A_z = e^{3.53\,\tan\beta}$", size=10)
    badge(ax, 40, 3.5, 3, A)
    ex.key([
        (1, "Fuel map.", "ESA WorldCover classes set a flammability F; roads, towns and water barely burn."),
        (2, "Uphill acceleration.", "Flames lean onto the slope above and preheat it (McArthur/Noble slope rule)."),
        (3, "Natural firebreaks.", "Above ~30° rock and scree interrupt the fuel bed, so spread drops again."),
    ])
    return ex.save("fuel_and_slope")


# ---------------------------------------------------------------------------
def fig3_ellipse():
    ex = Explainer(M, 3, "Wind stretches a fire into an ellipse",
                   "From a single ignition point, a fire grows fastest downwind, slower on its flanks and slowest backwards.",
                   height=5.0, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[1.35, 1], wspace=0.28)
    ax = ex.fig.add_subplot(gs[0, 0])
    panel(ax, "A", "Burnt area after the same time, at three wind speeds", A)
    ax.set_aspect("equal")
    ax.set_xlim(-1.4, 4.6)
    ax.set_ylim(-1.45, 1.4)
    ax.set_axis_off()
    ax.add_patch(mpatches.Rectangle((-1.4, -1.45), 6.0, 2.85, fc="#F4F1E6", ec="none", zorder=0))
    phi = np.linspace(0, 2 * np.pi, 400)
    for V, col in [(60, SERIES[7]), (30, SERIES[1]), (5, SERIES[3])]:
        lb = lb_ratio(V)
        e = np.sqrt(1 - 1 / lb ** 2)
        lam = np.clip((1 - e) / (1 - e * np.cos(phi)), 0.06, 1)
        head = 1.0 + 0.055 * v_eff(V)  # head spread grows with wind
        r = head * lam
        ax.fill(r * np.cos(phi), r * np.sin(phi), color=col, alpha=0.18, zorder=1)
        ax.plot(r * np.cos(phi), r * np.sin(phi), color=col, lw=2.0, zorder=2)
        ax.plot([head, head], [-0.05, -1.0], color=col, lw=0.8, ls=":", zorder=1)
        ax.text(head, -1.05, f"{V} km/h · L/B {lb:.1f}", fontsize=7.4, color=INK, ha="center", va="top")
    ax.plot(0, 0, "*", ms=13, color=INK, zorder=5)
    ax.text(-0.1, -0.22, "ignition", fontsize=7.6, ha="right", color=INK)
    for yy in [-1.15, 1.15]:
        arrow(ax, -1.2, yy, -0.3, yy, color=INK, lw=1.6, head=7)
    ax.text(-1.2, 1.25, "wind", fontsize=8, fontweight="bold", color=INK)
    badge(ax, 3.2, 0.7, 1, A)
    badge(ax, -0.75, 0.35, 2, A)

    ax = chart(ex.fig.add_subplot(gs[0, 1]))
    panel(ax, "B", "Relative spread rate by direction", A)
    ang = np.linspace(0, 180, 181)
    for V, col in [(5, SERIES[3]), (30, SERIES[1]), (60, SERIES[7])]:
        lb = lb_ratio(V)
        e = np.sqrt(1 - 1 / lb ** 2)
        lam = np.clip((1 - e) / (1 - e * np.cos(np.deg2rad(ang))), 0.06, 1)
        ax.plot(ang, lam, color=col, lw=2.2, label=f"{V} km/h")
    ax.set_xlim(0, 180)
    ax.set_xticks([0, 45, 90, 135, 180])
    ax.set_xticklabels(["head\n0°", "45°", "flank\n90°", "135°", "back\n180°"])
    ax.set_ylim(0, 1.05)
    ax.set_ylabel("× head-fire spread rate")
    ax.legend(loc="upper right", title="wind", title_fontsize=7.6)
    formula(ax, 0.55, 0.45, r"$\lambda(\phi)=\dfrac{1-e}{1-e\cos\phi}$" + "\n" + r"$L/B = 1+0.0776\,V$", size=9.5)
    ex.key([
        (1, "Longer, narrower fires.", "Length-to-breadth L/B grows with wind (Anderson, 1983), capped by flame-level wind saturation."),
        (2, "Backing fire.", "Even against the wind a fire creeps on, at a small minimum rate."),
        ("i", "12 wind directions.", "FastWildfire repeats this for 12 compass sectors and keeps the worst result per cell."),
    ])
    return ex.save("wind_ellipse")


# ---------------------------------------------------------------------------
def fig4_landscape():
    ex = Explainer(M, 4, "Following a fire front across a real landscape",
                   "The model finds the fastest path for fire to reach every cell — around barriers, through fuel, uphill and downwind.",
                   height=5.6, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[1.45, 1], wspace=0.25)
    ny, nx = 90, 150
    yy, xx = np.mgrid[0:ny, 0:nx]
    fuel = np.full((ny, nx), 0.45)                                   # grassland
    fuel[(xx - 95) ** 2 / 900 + (yy - 60) ** 2 / 400 < 1] = 0.80     # forest patch
    fuel[(xx - 30) ** 2 / 200 + (yy - 20) ** 2 / 150 < 1] = 0.20     # cropland
    river = np.abs(xx - (62 + 8 * np.sin(yy / 12))) < 2.2
    fuel[river & (yy > 8)] = 0.0                                     # river with a gap (ford) at the bottom
    road = np.abs(yy - 72) < 1.0
    fuel[road & (xx > 70)] = 0.02
    elev = 40 * np.exp(-((xx - 115) ** 2 + (yy - 35) ** 2) / 900.0)
    src = np.zeros((ny, nx), bool)
    src[44:47, 8:11] = True
    T = eikonal_arrival(fuel, src, dx=1.0, wind_dir_deg=0.0, LB=2.6, elev=elev)

    ax = ex.fig.add_subplot(gs[0, 0])
    panel(ax, "A", "Arrival time of the fire front (wind from the west)", A)
    fuel_cmap = ListedColormap(["#2F80D8", "#9CA3AF", "#E8DCA8", "#D8D07A", "#5E9E4A"])
    fnorm = BoundaryNorm([-0.01, 0.01, 0.1, 0.3, 0.6, 1.0], fuel_cmap.N)
    ax.imshow(fuel, origin="lower", cmap=fuel_cmap, norm=fnorm, extent=[0, nx, 0, ny], interpolation="nearest")
    Tm = np.ma.masked_invalid(np.where(np.isfinite(T), T, np.nan))
    lv = np.nanpercentile(Tm.filled(np.nan), np.linspace(6, 94, 7))
    cs = ax.contour(np.arange(nx) + 0.5, np.arange(ny) + 0.5, Tm, levels=lv, colors=[FIRE], linewidths=1.4)
    ax.contour(np.arange(nx) + 0.5, np.arange(ny) + 0.5, elev, levels=[10, 20, 30], colors="#6B4F2A",
               linewidths=0.6, linestyles=":")
    ax.plot(9.5, 45.5, "*", ms=14, color=DANGER, mec="white", mew=1.0)
    ax.set_xticks([]); ax.set_yticks([])
    for s_ in ax.spines.values():
        s_.set_color(MUTED)
    for y0 in [12, 80]:
        arrow(ax, 2, y0, 14, y0, color=INK, lw=1.6, head=7)
    label(ax, 72, 4, "ford", size=7.4)
    label(ax, 118, 37, "hill", size=7.4, color="#6B4F2A")
    label(ax, 95, 60, "forest", size=7.4, color="white", halo=False, weight="bold")
    label(ax, 30, 20, "crops", size=7.4, halo=False)
    label(ax, 110, 74.8, "road", size=7.0, halo=False, color=INK)
    badge(ax, 58, 50, 1, A)
    badge(ax, 72, 13, 2, A)
    badge(ax, 104, 30, 3, A)
    ax.plot([], [], color=FIRE, lw=1.4, label="fire-front positions (equal time steps)")
    ax.legend(loc="upper left", fontsize=7.4, frameon=True, facecolor="white", edgecolor="none", framealpha=0.9)

    ax = chart(ex.fig.add_subplot(gs[0, 1]))
    panel(ax, "B", "Shelter behind a firebreak", A)
    dist = np.linspace(0, 6, 300)
    for s_loc, col, lab in [(0.8, SERIES[5], "forest behind the break"), (0.45, SERIES[3], "grassland behind the break")]:
        J = s_loc * (0.25 + 0.75 * (1 - np.exp(-dist / 1.0)))
        ax.plot(dist, J, color=col, lw=2.2, label=lab)
        ax.axhline(s_loc, color=col, lw=0.8, ls=":")
    ax.axvspan(-0.3, 0, color=WATER, alpha=0.6, lw=0)
    ax.text(0.08, 0.93, "river /\nfirebreak", fontsize=7.4, color=WATER_DEEP, va="top")
    ax.set_xlim(-0.3, 6)
    ax.set_ylim(0, 1)
    ax.set_xlabel("Distance downwind of the barrier (in decay lengths τ₀)")
    ax.set_ylabel("Connected wildfire risk J")
    ax.legend(loc="lower right")
    formula(ax, 0.56, 0.27, r"$J = S_{local}\,\left(0.25 + 0.75\,(1-e^{-T/\tau_0})\right)$", size=8.8)
    ex.key([
        (1, "Barriers.", "Rivers and roads stop the front; it must find a way round (or jump at a ford)."),
        (2, "Shortest-time paths.", "An eikonal solver gives the front's arrival time T in every cell."),
        (3, "Fuel and terrain.", "The front races through forest and up the hill, and lags in crops."),
    ])
    return ex.save("landscape_spread")


FIGURES = [fig1_weather, fig2_fuel_slope, fig3_ellipse, fig4_landscape]

if __name__ == "__main__":
    for f in FIGURES:
        print(f())
