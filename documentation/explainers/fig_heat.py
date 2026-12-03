"""FastHeat explainer figures."""

import numpy as np
import matplotlib.patches as mpatches

from style import *  # noqa
import heatphys as hp

M = "fastheat"
A = MODEL_ACCENT[M]
LAT, DOY = 15.0, 172          # tropical summer afternoon, as in the CLI examples
TA_MAX, RH, WIND = 34.0, 45.0, 3.0

SW = "#F2A50C"   # shortwave (sunlight) colour
LW = "#D9480F"   # longwave (heat radiation) colour


def peak_sun():
    e, dni, dhi, ghi = hp.solar(LAT, DOY, 14.5)
    return float(e), float(dni), float(dhi), float(ghi)


# ---------------------------------------------------------------------------
def fig1_radiation():
    ex = Explainer(M, 1, "Why does the sun make 34 °C feel like 44 °C?",
                   "Your body is heated by radiation from every direction — sunlight, and heat glowing off hot ground and walls.",
                   height=6.3, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[1.25, 1], wspace=0.30)

    # --- A: canyon scene with fluxes
    ax = ex.fig.add_subplot(gs[0, 0])
    panel(ax, "A", "Seven radiation streams reach a pedestrian", A)
    scene(ax, (0, 40), (-2, 26))
    ax.add_patch(mpatches.Rectangle((0, -2), 40, 2, fc="#5B6270", ec="none", zorder=2))
    ax.add_patch(mpatches.Rectangle((0, -0.25), 40, 0.25, fc="#E3E7EC", ec="none", zorder=2))
    draw_building(ax, 0, 9, 17, z=3)
    draw_building(ax, 31, 9, 15, z=3)
    draw_sun(ax, 7.5, 23.0, 1.4)
    px = 20
    draw_person(ax, px, 0, h=5.2, z=10)
    tgt = (px, 3.4)
    # direct beam
    arrow(ax, 9.3, 21.4, px - 0.8, 4.9, color=SW, lw=3.0, head=9)
    badge(ax, 13.0, 14.0, 1, SW)
    # diffuse sky
    for xs in [16, 24]:
        arrow(ax, xs, 21, px + (xs - px) * 0.18, 5.6, color=SW, lw=1.4, head=6, ls=(0, (3, 2)))
    badge(ax, 24.6, 18.5, 2, SW)
    # ground reflected
    arrow(ax, 26.5, 0.15, px + 0.6, 2.2, color=SW, lw=1.6, head=7)
    badge(ax, 27.2, 1.4, 3, SW)
    # wall reflected
    arrow(ax, 31, 10, px + 0.7, 4.2, color=SW, lw=1.6, head=7)
    badge(ax, 29.6, 10.6, 4, SW)
    # longwave: sky
    arrow(ax, 20.6, 21.5, 20.5, 6.0, color=LW, lw=1.4, head=6, ls=(0, (1, 2)))
    badge(ax, 21.6, 21.8, 5, LW)
    # longwave: hot ground (wavy)
    for xg in [14.5, 17.0]:
        xx = np.linspace(0, 1, 30)
        ax.plot(xg + xx * (px - 0.8 - xg), 0.2 + xx * 1.9 + 0.18 * np.sin(xx * 18), color=LW, lw=1.6, zorder=9)
    arrow(ax, 18.9, 2.0, px - 0.6, 2.25, color=LW, lw=1.6, head=6)
    badge(ax, 13.3, 1.6, 6, LW)
    # longwave: walls
    xx = np.linspace(0, 1, 40)
    ax.plot(9 + xx * (px - 1.2 - 9), 7.5 - xx * 3.0 + 0.2 * np.sin(xx * 22), color=LW, lw=1.6, zorder=9)
    arrow(ax, px - 1.6, 4.7, px - 0.9, 4.5, color=LW, lw=1.6, head=6)
    badge(ax, 10.2, 8.4, 7, LW)
    # hot surface label
    label(ax, 35.5, -1.0, "asphalt ≈ 55 °C", color="white", size=7.6, halo=False, weight="bold")
    # legend for colours
    ax.plot([], [], color=SW, lw=2.4, label="Sunlight (short-wave)")
    ax.plot([], [], color=LW, lw=2.4, label="Heat glow (long-wave)")
    ax.legend(loc="upper right", bbox_to_anchor=(1.0, 1.0), fontsize=7.8, frameon=True,
              facecolor="white", edgecolor="none", framealpha=0.9)

    # --- B: absorbed flux budget in sun vs shade
    ax = chart(ex.fig.add_subplot(gs[0, 1]), grid=False)
    panel(ax, "B", "Radiation absorbed by the body (W/m²)", A)
    e, dni, dhi, ghi = peak_sun()
    cases = [("In the sun", dict(svf=0.6, psi=1.0, ground="asphalt")),
             ("Shade of a building", dict(svf=0.6, psi=0.0, ground="asphalt")),
             ("Under a street tree", dict(svf=0.3, psi=0.1, ground="asphalt", canopy_h=8.0))]
    order = ["Direct sun", "Diffuse sky light", "Reflected from ground", "Reflected from walls",
             "Heat from sky", "Heat from ground", "Heat from walls"]
    cols = ["#E08A00", "#F2B33D", "#F7CF7A", "#FBE3B0", "#F4A582", "#D9480F", "#A63A12"]
    ys = np.arange(len(cases))[::-1]
    for y, (name, kw) in zip(ys, cases):
        comp, tmrt, tg = hp.tmrt_components(TA_MAX, RH, dni=dni, dhi=dhi, elev_deg=e, **kw)
        left = 0
        for k, c in zip(order, cols):
            v = comp[k]
            ax.barh(y, v, left=left, color=c, height=0.56, edgecolor="white", linewidth=1.0)
            left += v
        ax.text(left + 12, y, f"$T_{{mrt}}$ = {tmrt:.0f} °C", va="center", fontsize=8.6, color=INK, fontweight="bold")
    ax.set_yticks(ys)
    ax.set_yticklabels([c[0] for c in cases], fontsize=8.4, color=INK)
    ax.set_xlim(0, 900)
    ax.set_ylim(-0.9, 2.55)
    ax.spines["left"].set_visible(False)
    ax.tick_params(axis="y", length=0)
    ax.set_xlabel("Absorbed radiation (W/m²)")
    ax.grid(True, axis="x", color=GRID)
    ax.set_axisbelow(True)
    handles = [mpatches.Patch(color=c, label=f"{i+1}  {k}") for i, (k, c) in enumerate(zip(order, cols))]
    ax.legend(handles=handles, loc="lower left", ncol=2, fontsize=7.6, handlelength=1.1, columnspacing=1.2,
              frameon=True, facecolor="white", edgecolor="none", framealpha=1.0)
    ax.set_ylim(-1.75, 2.45)

    ex.key([
        ("Σ", "Mean radiant temperature (Tmrt).", "All seven streams summed and expressed as one equivalent temperature."),
        (6, "Hot ground matters most.", "In the afternoon, heat glowing from sun-baked asphalt is the largest single input."),
        ("i", "Shade removes ~30 °C of Tmrt.", "Blocking stream 1 also cools the ground under you, removing much of stream 6."),
    ])
    return ex.save("radiation_budget")


# ---------------------------------------------------------------------------
def fig2_svf():
    ex = Explainer(M, 2, "How much sky can you see? The sky view factor",
                   "Narrow, tall streets hide the sky: less cooling to the night sky, more heat bouncing between walls.",
                   height=5.4, key_rows=1)
    gs = ex.grid(1, 4, width_ratios=[1, 1, 1, 1.45], wspace=0.25)
    for i, (hw, name) in enumerate([(0.3, "Wide avenue"), (1.0, "Typical street"), (2.4, "Narrow alley")]):
        ax = ex.fig.add_subplot(gs[0, i])
        W = 10.0
        H = hw * W
        panel(ax, "ABC"[i], name, A)
        scene(ax, (-9.0, 9.0), (-1.0, 30.0), sky=False)
        ax.add_patch(mpatches.Rectangle((-9, -1), 18, 1, fc="#5B6270", ec="none", zorder=2))
        bw = 4.0
        draw_building(ax, -W / 2 - bw, bw, H, windows=False, z=3)
        draw_building(ax, W / 2, bw, H, windows=False, z=3)
        # visible sky wedge from the street centre
        beta = np.arctan2(H, W / 2)
        R = 4.6
        th = np.linspace(beta, np.pi - beta, 50)
        ax.add_patch(mpatches.Polygon(np.c_[np.r_[0, R * np.cos(th)], np.r_[0.2, 0.2 + R * np.sin(th)]],
                                      fc="#BFDDFB", ec="#2F80D8", lw=1.0, zorder=4, alpha=0.9))
        thb = np.linspace(0, beta, 20)
        for side in (1, -1):
            ax.add_patch(mpatches.Polygon(np.c_[np.r_[0, side * R * np.cos(thb)], np.r_[0.2, 0.2 + R * np.sin(thb)]],
                                          fc="#E5E7EB", ec="none", zorder=4))
        svf = np.cos(beta)
        draw_person(ax, 0, 0, h=1.8, z=6)
        ax.text(0, 28.6, f"SVF = {svf:.2f}", ha="center", fontsize=10.5, fontweight="bold", color=INK)
        ax.text(0, 26.8, f"height / width = {hw:g}", ha="center", fontsize=8, color=INK2)
    ax = chart(ex.fig.add_subplot(gs[0, 3]))
    panel(ax, "D", "Sky view factor vs street shape", A)
    hw = np.linspace(0, 4, 200)
    ax.plot(hw, np.cos(np.arctan(2 * hw)), color=A, lw=2.2)
    for v, n in [(0.3, "A"), (1.0, "B"), (2.4, "C")]:
        s = np.cos(np.arctan(2 * v))
        ax.plot(v, s, "o", color=A, mec="white", mew=1.2, ms=7)
        ax.text(v + 0.1, s + 0.03, n, fontsize=8.5, fontweight="bold", color=INK)
    ax.set_xlim(0, 4)
    ax.set_ylim(0, 1.05)
    ax.set_xlabel("Building height ÷ street width")
    ax.set_ylabel("Sky view factor (0 = no sky, 1 = open field)")
    formula(ax, 0.6, 0.78, r"$SVF = \cos\left(\arctan\frac{2H}{W}\right)$", size=10)
    ex.key([
        (1, "Day: shade and glow.", "Low SVF blocks diffuse sunlight but adds heat radiated from the walls (streams 4 and 7)."),
        (2, "Night: trapped heat.", "Walls absorb heat all day and re-emit it; a low SVF stops it escaping to the cold sky."),
        (3, "How FastHeat finds it.", "16 horizon sweeps over terrain, buildings and (partly transparent) tree crowns per cell."),
    ])
    return ex.save("sky_view_factor")


# ---------------------------------------------------------------------------
def fig3_daycycle():
    ex = Explainer(M, 3, "Sun, shade and trees through a hot day",
                   "Air temperature barely differs between these spots — the felt temperature differs by more than 25 °C.",
                   height=5.2, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[1.35, 1], wspace=0.25)
    hours = np.linspace(5, 20, 181)
    spots = [("Open asphalt square", dict(svf=0.95, ground="asphalt"), "sun", SERIES[1]),
             ("Grass park", dict(svf=0.95, ground="grass"), "sun", SERIES[3]),
             ("Street, shaded 11–16 h by buildings", dict(svf=0.5, ground="asphalt"), "bshade", SERIES[0]),
             ("Under a street tree", dict(svf=0.3, ground="asphalt", canopy_h=8.0), "tree", SERIES[2])]
    ax = chart(ex.fig.add_subplot(gs[0, 0]))
    panel(ax, "A", "Mean radiant temperature through the day", A)
    ta = hp.air_temp(hours, TA_MAX, 10.0)
    for name, kw, mode, col in spots:
        out = []
        for h, t in zip(hours, ta):
            e, dni, dhi, ghi = hp.solar(LAT, DOY, h)
            if mode == "sun":
                psi = 1.0
            elif mode == "bshade":
                psi = 0.0 if 11 <= h <= 16 else 1.0
            else:
                psi = 0.10  # canopy transmissivity default
            _, tm, _ = hp.tmrt_components(t, RH, psi=psi, dni=float(dni), dhi=float(dhi), elev_deg=float(e), **kw)
            out.append(tm)
        ax.plot(hours, out, color=col, lw=2.2, label=name)
    ax.plot(hours, ta, color=INK, lw=1.4, ls=(0, (5, 3)), label="Air temperature")
    ax.axvline(15, color=MUTED, lw=0.8)
    ax.text(15.1, 18.5, "15:00 — peak of threat", fontsize=7.6, color=INK2)
    ax.set_xlim(5, 20)
    ax.set_ylim(18, 84)
    ax.set_xticks(range(6, 21, 2))
    ax.set_xticklabels([f"{h:02d}:00" for h in range(6, 21, 2)])
    ax.set_ylabel("Temperature (°C)")
    ax.legend(loc="upper left", fontsize=7.6, ncol=1)
    badge(ax, 13.2, 37, 1, A)

    # B: PET at 15:00 with stress bands
    ax = chart(ex.fig.add_subplot(gs[0, 1]), grid=False)
    panel(ax, "B", "Felt temperature (PET) at 15:00", A)
    e, dni, dhi, ghi = hp.solar(LAT, DOY, 15.0)
    t15 = TA_MAX
    vals = [("Open asphalt", hp.pet(t15, RH, 0.95, 1.0, ghi, e, WIND, 3.0)),
            ("Grass park", hp.pet(t15, RH, 0.95, 1.0, ghi, e, WIND, 0.4)),
            ("Building shade", hp.pet(t15, RH, 0.5, 0.0, ghi, e, WIND, 3.0)),
            ("Street tree", hp.pet(t15, RH, 0.3, 0.1, ghi, e, WIND, 0.4))]
    bands = [(18, 23, "#F1F5F9", "comfortable"), (23, 29, "#FEF3C7", "slight"), (29, 35, "#FDE2B8", "moderate"),
             (35, 41, "#FBC4A4", "strong"), (41, 50, "#F4A0A0", "extreme")]
    for lo, hi, c, n in bands:
        ax.axvspan(lo, hi, color=c, lw=0, zorder=0)
        ax.text((lo + hi) / 2, 3.72, n, ha="center", fontsize=7.0, color=INK2)
    ys = np.arange(len(vals))[::-1]
    for y, (n, v), col in zip(ys, vals, [SERIES[1], SERIES[3], SERIES[0], SERIES[2]]):
        ax.plot([18, v], [y, y], color=col, lw=2.0, zorder=2)
        ax.plot(v, y, "o", color=col, ms=9, mec="white", mew=1.4, zorder=3)
        ax.text(v + 0.6, y + 0.22, f"{v:.0f} °C", fontsize=8.2, color=INK, fontweight="bold")
    ax.axvline(t15, color=INK, lw=1.0, ls=(0, (4, 3)))
    ax.text(t15 - 0.4, -0.75, f"air {t15:.0f} °C", ha="right", fontsize=7.6, color=INK2)
    ax.set_yticks(ys)
    ax.set_yticklabels([v[0] for v in vals], color=INK)
    ax.tick_params(axis="y", length=0)
    ax.spines["left"].set_visible(False)
    ax.set_xlim(18, 50)
    ax.set_ylim(-0.9, 3.95)
    ax.set_xlabel("PET (°C) — heat-stress class shown above")
    badge(ax, 47.5, 1.0, 2, A)
    ex.key([
        (1, "Shade wins.", "When the building shadow arrives at 11:00, Tmrt drops ~30 °C within minutes."),
        (2, "PET.", "Physiological Equivalent Temperature: the indoor air temperature that would feel the same. FastHeat uses the DPRA/Tygron formulas."),
        ("i", "Grass helps less than shade.", "A cooler ground removes some heat glow, but direct sun still hits you."),
    ])
    return ex.save("day_cycle_pet")


# ---------------------------------------------------------------------------
def fig4_uhi():
    ex = Explainer(M, 4, "The urban heat island: why cities stay hot at night",
                   "Built-up, low-greenery districts store the day's heat; it is released after sunset when the countryside cools.",
                   height=5.0, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[1, 1.1], wspace=0.28)
    ax = chart(ex.fig.add_subplot(gs[0, 0]))
    panel(ax, "A", "Maximum heat-island strength", A)
    x = np.linspace(0, 1.6, 100)  # 2 - SVF - Fveg ranges 0..2
    for u, col in [(1.5, SERIES[1]), (3.0, SERIES[3]), (6.0, SERIES[0])]:
        base = hp.uhi_max(1.0, 1.0, wind=u)  # factor 0 → 0
        eff = hp.uhi_max(0.0, 0.0, wind=u) / 2.0
        ax.plot(x, x * eff, color=col, lw=2.2, label=f"wind {u:g} m/s")
    top_eff = hp.uhi_max(0.0, 0.0, wind=1.5) / 2.0
    for xv, n in [(0.15, "rural village"), (0.75, "green suburb"), (1.35, "dense centre")]:
        yv = xv * top_eff
        ax.plot([xv, xv], [0, yv], color=MUTED, lw=0.8, ls=":")
        ax.text(xv + 0.03, 0.25 if xv < 0.5 else yv - 1.6, n, ha="left", fontsize=7.6, color=INK2,
                bbox=dict(boxstyle="round,pad=0.15", fc="white", ec="none"))
    ax.set_xlim(0, 1.6)
    ax.set_ylim(0, 9)
    ax.set_xlabel("Urban form:  2 − SVF − green fraction")
    ax.set_ylabel("UHI$_{max}$ (°C warmer than countryside)")
    ax.legend(loc="upper left")
    formula(ax, 0.70, 0.10, r"$UHI_{max} = (2-SVF-F_{veg})\,\left(\frac{S\,\Delta T^3}{U}\right)^{1/4}$", size=9)

    ax = chart(ex.fig.add_subplot(gs[0, 1]))
    panel(ax, "B", "How much of it is felt at each hour", A)
    h = np.linspace(0, 24, 241)
    ax.fill_between(h, 0, hp.f_sun(h), color="#FDE2D3", lw=0)
    ax.plot(h, hp.f_sun(h), color=A, lw=2.2)
    ax.axvspan(6, 18.5, color="#FFF8E6", lw=0, zorder=0)
    ax.text(12.2, 0.88, "daytime: sun heats\ncity and country alike", ha="center", fontsize=7.8, color=INK2)
    ax.text(2.0, 0.22, "night:\nfull heat\nisland", ha="center", fontsize=7.8, color=INK2)
    ax.set_xlim(0, 24)
    ax.set_ylim(0, 1.05)
    ax.set_xticks(range(0, 25, 4))
    ax.set_xticklabels([f"{v:02d}:00" for v in range(0, 25, 4)])
    ax.set_ylabel("Fraction of UHI$_{max}$ added to air temp.")
    ax.plot(15, hp.f_sun(15), "o", color=A, mec="white", mew=1.2, ms=7)
    ax.text(15.3, hp.f_sun(15) + 0.03, "15:00 ≈ 18%", fontsize=7.8, color=INK)
    ex.key([
        (1, "Form and greenery.", "Less open sky and less vegetation mean more stored heat (Theeuwes et al., 2016)."),
        (2, "Wind flushes it out.", "Stronger wind mixes the warm urban air away; calm nights give the largest heat island."),
        (3, "Timing.", "FastHeat adds UHI_max × an hourly factor (DPRA table) to the station air temperature."),
    ])
    return ex.save("urban_heat_island")


# ---------------------------------------------------------------------------
def fig5_measures():
    ex = Explainer(M, 5, "Which cooling measure helps a pedestrian most?",
                   "FastHeat lets you test measures. Shade beats reflective surfaces for the person standing on them.",
                   height=4.9, key_rows=1)
    gs = ex.grid(1, 1)
    ax = chart(ex.fig.add_subplot(gs[0, 0]), grid=False)
    panel(ax, "A", "Street at 14:30, air 34 °C — ground surface temperature and felt radiant temperature", A)
    e, dni, dhi, ghi = peak_sun()
    cases = [("Asphalt street\n(baseline)", dict(svf=0.6, psi=1.0, ground="asphalt")),
             ("Cool pavement\n(albedo 0.45)", dict(svf=0.6, psi=1.0, ground="asphalt", albedo=0.45)),
             ("Replace with grass", dict(svf=0.6, psi=1.0, ground="grass")),
             ("Shade sail", dict(svf=0.45, psi=0.0, ground="asphalt")),
             ("Street tree\n(8 m crown)", dict(svf=0.3, psi=0.10, ground="asphalt", canopy_h=8.0))]
    x = np.arange(len(cases))
    tg_l, tm_l = [], []
    for name, kw in cases:
        _, tm, tg = hp.tmrt_components(TA_MAX, RH, dni=dni, dhi=dhi, elev_deg=e, **kw)
        tg_l.append(tg); tm_l.append(tm)
    w = 0.36
    b1 = ax.bar(x - w / 2 - 0.01, tg_l, w, color="#9CA3AF", label="Ground surface temperature")
    b2 = ax.bar(x + w / 2 + 0.01, tm_l, w, color=A, label="Mean radiant temperature (what you feel)")
    for xi, v in zip(x, tg_l):
        ax.text(xi - w / 2, v + 1, f"{v:.0f}", ha="center", fontsize=8, color=INK2)
    for xi, v in zip(x, tm_l):
        ax.text(xi + w / 2, v + 1, f"{v:.0f}", ha="center", fontsize=8.4, color=INK, fontweight="bold")
    ax.axhline(TA_MAX, color=INK, lw=1.0, ls=(0, (4, 3)))
    ax.text(-0.55, TA_MAX + 0.8, "air 34 °C", ha="left", fontsize=7.6, color=INK2)
    ax.set_xticks(x)
    ax.set_xticklabels([c[0] for c in cases], color=INK, fontsize=8.4)
    ax.tick_params(axis="x", length=0)
    ax.set_ylabel("°C")
    ax.set_ylim(0, 84)
    ax.set_xlim(-0.6, 4.8)
    ax.grid(True, axis="y", color=GRID)
    ax.set_axisbelow(True)
    ax.legend(loc="upper right", ncol=2)
    badge(ax, 1.18, tm_l[1] + 9, 1, A)
    badge(ax, 3.18, tm_l[3] + 12, 2, A)
    ex.key([
        (1, "Reflective paving: a trade-off.", "The surface is 7 °C cooler, but it reflects more sunlight onto people, so Tmrt rises."),
        (2, "Shade is the strongest lever.", "Sails and trees remove direct sun and cool the ground below: Tmrt falls by ~30 °C."),
        ("i", "Try it yourself.", "Use -adaptations (albedo, canopy height) and -barriers (shade structures) in the CLI."),
    ])
    return ex.save("cooling_measures")


FIGURES = [fig1_radiation, fig2_svf, fig3_daycycle, fig4_uhi, fig5_measures]

if __name__ == "__main__":
    for f in FIGURES:
        print(f())
