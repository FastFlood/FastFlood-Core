"""FastDrought explainer figures."""

import numpy as np
import matplotlib.patches as mpatches
from scipy.stats import norm

from style import *  # noqa

M = "fastdrought"
A = MODEL_ACCENT[M]
MONTHS = ["J", "F", "M", "A", "M", "J", "J", "A", "S", "O", "N", "D"]

SPEI_CLASSES = [(-1.0, -1.5, "#FCE7C2", "moderate"), (-1.5, -2.0, "#F8C98F", "severe"),
                (-2.0, -3.2, "#F0A07A", "extreme")]


def med_climate():
    """Dry-summer (Mediterranean) climatology exactly as in fastdrought.h."""
    m = np.arange(12)
    month_dist = np.minimum(np.abs(m - 6), 12 - np.abs(m - 6))  # July peak (NH)
    ins = np.cos(month_dist / 6.0 * np.pi) * 0.5 + 0.5
    pet = 35 + ins * 125
    p = np.maximum(6.0, 85 - ins * 75)
    return p, pet


def loglogistic_cdf(d, alpha=60.0, beta=2.0, gamma=-100.0):
    diff = np.maximum(d - gamma, 1e-3)
    return 1.0 / (1.0 + (alpha / diff) ** beta)


def loglogistic_pdf(d, alpha=60.0, beta=2.0, gamma=-100.0):
    x = np.maximum(d - gamma, 1e-6)
    r = x / alpha
    return (beta / alpha) * r ** (beta - 1) / (1 + r ** beta) ** 2


# ---------------------------------------------------------------------------
def fig1_balance():
    ex = Explainer(M, 1, "Drought is a water budget running into the red",
                   "Each month rain pays in and evaporation withdraws. When withdrawals keep winning, soil and rivers run dry.",
                   height=5.3, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[1, 1.25], wspace=0.22)

    ax = ex.fig.add_subplot(gs[0, 0])
    panel(ax, "A", "The root-zone 'bucket'", A)
    scene(ax, (0, 30), (-10, 13), sky=True, equal=True)
    ax.add_patch(mpatches.Rectangle((0, -10), 30, 10, fc=SOIL, ec="none", zorder=1))
    ax.add_patch(mpatches.Rectangle((0, -0.4), 30, 0.4, fc=GRASS, ec="none", zorder=2))
    bx0, bx1, top, fc_l, cur, wp, bot = 4.0, 17.0, -0.6, -1.6, -4.6, -7.0, -9.0
    ax.add_patch(mpatches.Rectangle((bx0, bot), bx1 - bx0, top - bot, fc="#F3E6D3", ec=SOIL_DARK, lw=1.4, zorder=2))
    ax.add_patch(mpatches.Rectangle((bx0, bot), bx1 - bx0, wp - bot, fc="#C9D3DD", ec="none", zorder=3, hatch="////"))
    ax.add_patch(mpatches.Rectangle((bx0, wp), bx1 - bx0, cur - wp, fc=WATER_LIGHT, ec="none", zorder=3))
    ax.plot([bx0, bx1], [cur, cur], color=WATER, lw=1.8, zorder=4)
    ax.plot([bx0, bx1], [fc_l, fc_l], color=INK2, lw=1.0, ls=(0, (4, 3)), zorder=4)
    ax.plot([bx0, bx1], [wp, wp], color=DANGER, lw=1.0, ls=(0, (4, 3)), zorder=4)
    for xr in [8.0, 13.0]:
        yy = np.linspace(-0.4, -6.0, 30)
        ax.plot(xr + 0.35 * np.sin(yy * 2.1), yy, color="#7C5A3A", lw=1.0, zorder=4)
        ax.plot([xr, xr], [-0.4, 2.2], color=VEG, lw=1.8, zorder=4)
        for sgn in (-1, 1):
            ax.add_patch(mpatches.Ellipse((xr + sgn * 0.75, 1.6), 1.6, 0.7, angle=sgn * 25, fc=VEG, ec="none", zorder=4))
    lx = 17.6
    ax.text(lx, fc_l + 0.15, "field capacity (full)", fontsize=7.2, color=INK2, va="bottom", zorder=5)
    ax.text(lx, (cur + wp) / 2, "plant-available water", fontsize=7.4, color=WATER_DEEP, va="center",
            fontweight="bold", zorder=5)
    ax.text(lx, wp - 0.15, "wilting point", fontsize=7.2, color=DANGER, va="top", zorder=5)
    ax.text(lx, bot - 0.15, "unavailable (held by soil)", fontsize=7.0, color=INK2, va="top", zorder=5)
    draw_cloud(ax, 5.0, 10.2, 1.3)
    rain(ax, 3.5, 6.5, 8.6, 3.0, n=10)
    draw_sun(ax, 24.5, 10.0, 1.3)
    arrow(ax, 5.2, 8.0, 5.8, 0.6, color=WATER, lw=2.4, head=8)
    badge(ax, 2.2, 6.4, 1, A)
    label(ax, 2.4, 4.8, "P  rain", color=WATER_DEEP, size=8, weight="bold")
    for xe in [11.0, 14.6]:
        xx = np.linspace(0, 1, 30)
        ax.plot(xe + 0.25 * np.sin(xx * 12), 3.0 + xx * 4.8, color=SUN_RAY, lw=1.6, zorder=6)
        arrow(ax, xe + 0.1, 7.6, xe + 0.2, 8.8, color=SUN_RAY, lw=1.6, head=7)
    badge(ax, 17.0, 8.6, 2, A)
    label(ax, 22.5, 5.4, "PET  evaporative\ndemand", color="#B45309", size=8, weight="bold")
    badge(ax, 2.2, -4.6, 3, A)

    ax = chart(ex.fig.add_subplot(gs[0, 1]))
    panel(ax, "B", "A dry-summer climate: monthly water balance", A)
    p, pet = med_climate()
    x = np.arange(12)
    ax.bar(x - 0.2, p, 0.38, color=WATER, label="Rain  P")
    ax.bar(x + 0.2, pet, 0.38, color="#E8A23A", label="Evaporative demand  PET")
    d = p - pet
    ax.plot(x, d, color=INK, lw=2.0, marker="o", ms=5, mec="white", mew=1.0, label="Balance  D = P − PET", zorder=5)
    ax.fill_between(x, d, 0, where=d < 0, color="#F6C9A8", alpha=0.6, interpolate=True, zorder=1)
    ax.axhline(0, color=INK2, lw=0.9)
    ax.set_xticks(x)
    ax.set_xticklabels(MONTHS)
    ax.set_ylabel("mm per month")
    ax.set_ylim(-170, 245)
    ax.legend(loc="upper center", ncol=3, fontsize=7.6, columnspacing=1.0, handlelength=1.4)
    ax.text(6, -60, "summer deficit", ha="center", fontsize=8, color="#9A3412", fontweight="bold")
    badge(ax, 9.6, -95, 4, A)
    ex.key([
        (1, "Supply.", "Rain refills the soil; what does not fit runs off to rivers."),
        (2, "Demand.", "Sun, heat, dry air and wind set how much water could evaporate (PET)."),
        (3, "Buffer.", "Water held between field capacity and wilting point keeps plants alive."),
        (4, "Deficit.", "D = P − PET below zero means the budget is overdrawn that month."),
    ], ncols=4)
    return ex.save("water_balance")


# ---------------------------------------------------------------------------
def fig2_spei():
    ex = Explainer(M, 2, "Turning a water deficit into a drought index (SPEI)",
                   "How unusual is this month? SPEI compares it with all past years, then puts it on one universal scale.",
                   height=5.3, key_rows=1)
    gs = ex.grid(1, 3, wspace=0.34)
    alpha, beta, gamma = 60.0, 2.0, -100.0
    rng = np.random.default_rng(3)
    u = rng.uniform(0.02, 0.98, 400)
    samples = gamma + alpha * (u / (1 - u)) ** (1 / beta)
    xv = -85.0  # this month's accumulated balance (mm)
    Fv = loglogistic_cdf(xv, alpha, beta, gamma)
    zv = norm.ppf(Fv)

    ax = chart(ex.fig.add_subplot(gs[0, 0]))
    panel(ax, "A", "History of this month (40 years)", A)
    bins = np.linspace(-100, 250, 29)
    ax.hist(samples, bins=bins, density=True, color="#E9D5B5", edgecolor="white", lw=0.8)
    dd = np.linspace(-99, 250, 400)
    ax.plot(dd, loglogistic_pdf(dd, alpha, beta, gamma), color=A, lw=2.2, label="fitted log-logistic")
    ax.axvline(xv, color=DANGER, lw=1.6)
    ax.text(xv + 6, ax.get_ylim()[1] * 0.92, "this year", color=DANGER, fontsize=8, fontweight="bold")
    ax.set_xlabel("Accumulated balance P − PET (mm)")
    ax.set_ylabel("How often")
    ax.set_yticks([])
    ax.legend(loc="upper right")
    badge(ax, 170, ax.get_ylim()[1] * 0.55, 1, A)

    ax = chart(ex.fig.add_subplot(gs[0, 1]))
    panel(ax, "B", "Probability of being this dry", A)
    ax.plot(dd, loglogistic_cdf(dd, alpha, beta, gamma), color=A, lw=2.2)
    ax.plot([xv, xv], [0, Fv], color=DANGER, lw=1.2, ls=(0, (3, 2)))
    ax.plot([xv, 250], [Fv, Fv], color=DANGER, lw=1.2, ls=(0, (3, 2)))
    ax.plot(xv, Fv, "o", color=DANGER, ms=7, mec="white", mew=1.2)
    ax.text(245, Fv + 0.03, f"F = {Fv:.2f}: only {Fv*100:.0f}% of\nyears were this dry", ha="right", va="bottom",
            fontsize=7.8, color=INK)
    ax.set_xlabel("Accumulated balance (mm)")
    ax.set_ylabel("Cumulative probability F(x)")
    ax.set_ylim(0, 1)
    formula(ax, 0.66, 0.42, r"$F(x)=\left[1+\left(\frac{\alpha}{x-\gamma}\right)^{\beta}\right]^{-1}$", size=9.5)
    badge(ax, 40, 0.62, 2, A)

    ax = chart(ex.fig.add_subplot(gs[0, 2]))
    panel(ax, "C", "Same probability on a standard scale", A)
    z = np.linspace(-3.2, 3.2, 300)
    ax.plot(z, norm.pdf(z), color=INK2, lw=1.6)
    for hi, lo, c, n in SPEI_CLASSES:
        zz = np.linspace(max(lo, -3.2), hi, 50)
        ax.fill_between(zz, 0, norm.pdf(zz), color=c, lw=0)
    zz = np.linspace(-3.2, zv, 80)
    ax.fill_between(zz, 0, norm.pdf(zz), color=DANGER, alpha=0.25, lw=0)
    ax.axvline(zv, color=DANGER, lw=1.6)
    ax.text(zv - 0.12, 0.27, f"SPEI\n= {zv:.1f}", color=DANGER, fontsize=9, fontweight="bold", ha="right")
    ax.legend(handles=[mpatches.Patch(color=c, label=f"{n}  ({hi:g} to {lo:g})" if lo > -3 else f"{n}  (below {hi:g})")
                       for hi, lo, c, n in SPEI_CLASSES], loc="upper right", bbox_to_anchor=(1.0, 0.84), fontsize=7.0,
              handlelength=1.0, title="drought class", title_fontsize=7.2)
    ax.set_xlim(-3.2, 3.2)
    ax.set_ylim(0, 0.66)
    ax.set_yticks([])
    ax.spines["left"].set_visible(False)
    ax.set_xlabel("SPEI  (standard deviations from normal)")
    formula(ax, 0.5, 0.93, r"$SPEI=\Phi^{-1}(F)$", size=10)
    badge(ax, 1.6, 0.2, 3, A)
    ex.key([
        (1, "Fit the local climate.", "A 3-parameter log-logistic curve describes how wet or dry this month usually is here."),
        (2, "Read off the rarity.", "The curve gives the share of years at least as dry as this one."),
        (3, "Translate to SPEI.", "That share becomes a z-score: −1 moderate, −1.5 severe, −2 extreme — comparable anywhere."),
    ])
    return ex.save("spei_transform")


# ---------------------------------------------------------------------------
def fig3_runs():
    ex = Explainer(M, 3, "When does a drought start, how long does it last, how bad is it?",
                   "Theory of runs: a drought event is an unbroken run of months below the SPEI = −1 threshold.",
                   height=4.9, key_rows=1)
    gs = ex.grid(1, 1)
    ax = chart(ex.fig.add_subplot(gs[0, 0]))
    panel(ax, "A", "Six years of monthly SPEI", A)
    rng = np.random.default_rng(11)
    n = 72
    t = np.arange(n)
    s = np.zeros(n)
    for i in range(1, n):
        s[i] = 0.6 * s[i - 1] + rng.normal(0, 0.42)
    s += -2.3 * np.exp(-((t - 40) / 3.6) ** 2) - 1.2 * np.exp(-((t - 15) / 1.4) ** 2)
    s = np.clip(s, -3, 3)
    thr = -1.0
    for hi, lo, c, nme in SPEI_CLASSES:
        ax.axhspan(lo, hi, color=c, lw=0, zorder=0, alpha=0.55)
        ax.text(71.4, (hi + max(lo, -3.0)) / 2, nme, ha="right", va="center", fontsize=7.4, color=INK2)
    ax.bar(t, s, color=np.where(s < 0, "#C9A27A", "#7FB3E6"), width=0.8, zorder=2)
    ax.axhline(thr, color=DANGER, lw=1.3, ls=(0, (5, 3)), zorder=3)
    ax.axhline(0, color=INK2, lw=0.8, zorder=3)
    # identify runs
    below = s <= thr
    runs = []
    i = 0
    while i < n:
        if below[i]:
            j = i
            while j + 1 < n and below[j + 1]:
                j += 1
            runs.append((i, j))
            i = j + 1
        else:
            i += 1
    main = max(runs, key=lambda r: np.sum(np.abs(s[r[0]:r[1] + 1] + 1)))
    for (a, b) in runs:
        ax.bar(t[a:b + 1], s[a:b + 1], color="#B45309", width=0.8, zorder=4)
    a, b = main
    sev = np.sum(np.abs(s[a:b + 1] + 1))
    pk = np.argmin(s[a:b + 1]) + a
    ax.fill_between(t[a:b + 1], thr, s[a:b + 1], step="mid", color=DANGER, alpha=0.25, zorder=3)
    dim(ax, a - 0.4, 1.6, b + 0.4, 1.6, "", color=INK, size=8)
    ax.text(b + 0.9, 1.6, f"duration = {b - a + 1} months", fontsize=8, color=INK, va="center")
    ax.plot([a - 0.4, a - 0.4], [1.5, 0.2], color=MUTED, lw=0.8, ls=":")
    ax.plot([b + 0.4, b + 0.4], [1.5, 0.2], color=MUTED, lw=0.8, ls=":")
    ax.annotate(f"peak intensity = {s[pk]:.1f}", (pk, s[pk]), (b + 4.5, s[pk] - 0.1), fontsize=8, color=INK,
                arrowprops=dict(arrowstyle="-", color=INK2, lw=0.8), va="center")
    ax.text(b + 2.5, -1.45, f"severity = Σ|SPEI + 1| = {sev:.1f}", fontsize=8, color=DANGER, fontweight="bold")
    ax.text(0.5, thr + 0.08, "drought threshold  SPEI = −1", fontsize=7.6, color=DANGER, va="bottom")
    ax.set_xlim(-1, 72)
    ax.set_ylim(-3.1, 2.4)
    ax.set_xticks(range(0, 73, 12))
    ax.set_xticklabels([f"year {k+1}" for k in range(7)])
    ax.set_ylabel("SPEI")
    badge(ax, a - 1.6, -1.25, 1, A)
    badge(ax, a - 2.0, 1.6, 2, A)
    badge(ax, pk - 2.2, s[pk] - 0.1, 3, A)
    ex.key([
        (1, "Onset.", "The event starts in the first month at or below −1, and ends when SPEI climbs back above it."),
        (2, "Duration & severity.", "Length in months, and the summed shortfall below the threshold (the shaded area)."),
        (3, "Peak of threat.", "The most negative month — the value FastDrought maps as peak SPEI."),
    ])
    return ex.save("theory_of_runs")


# ---------------------------------------------------------------------------
def fig4_buffer():
    ex = Explainer(M, 4, "Weather drought vs. crop drought — and what can soften it",
                   "Soil moisture absorbs part of the shock; irrigation, mulch and better soils absorb more. Warming adds to it.",
                   height=5.2, key_rows=1)
    gs = ex.grid(1, 2, width_ratios=[1.15, 1], wspace=0.28)

    ax = chart(ex.fig.add_subplot(gs[0, 0]))
    panel(ax, "A", "One drought year: meteorological vs agricultural SPEI", A)
    m = np.arange(12)
    peak = 7
    spei = np.clip(-2.4 * np.exp(-((m - peak) ** 2) / (2 * 1.8 ** 2)), -2.6, 0.2)
    sm_clim = 0.22 + 0.08 * np.cos((m - 1) / 12 * 2 * np.pi)
    buf = np.clip(sm_clim - 0.10, 0, 0.35) * 0.6 * 1000
    frac = np.clip(buf / 160, 0.15, 0.25)
    agri = np.where(spei < 0, spei * (1 - frac), spei)
    ax.fill_between(m, spei, agri, color="#CDE6C3", lw=0, label="softened by soil water")
    ax.plot(m, spei, color=SERIES[1], lw=2.2, marker="o", ms=5, mec="white", mew=1, label="Meteorological SPEI (weather)")
    ax.plot(m, agri, color=SERIES[5], lw=2.2, marker="o", ms=5, mec="white", mew=1, label="Agricultural SPEI (root zone)")
    ax.axhline(-1, color=DANGER, lw=1.0, ls=(0, (5, 3)))
    ax.axhline(0, color=INK2, lw=0.8)
    ax.set_xticks(m)
    ax.set_xticklabels(MONTHS)
    ax.set_ylim(-2.8, 0.6)
    ax.set_ylabel("SPEI")
    ax.legend(loc="lower left", fontsize=7.6)
    badge(ax, 9.3, -1.55, 1, A)

    ax = chart(ex.fig.add_subplot(gs[0, 1]), grid=False)
    panel(ax, "B", "Stress test: peak SPEI of the same event", A)
    base_d, base_spei = -150.0, -2.0
    alpha, beta = 60.0, 2.0
    sigma_d = max(20.0, 1.81 * alpha / beta)
    P, PET = 20.0, 150.0
    scen = []

    def run(name, rain_mult=1.0, irrig=0.0, dT=0.0, et_red=0.0, col=SERIES[0]):
        p_mod = max(0.0, P * rain_mult + irrig)
        pet_fac = (1 + 0.05 * max(0, dT)) * max(0.2, 1 - min(et_red, 0.5))
        pet_mod = max(5.0, PET * pet_fac)
        dd = (p_mod - P) - (pet_mod - PET)
        scen.append((name, float(np.clip(base_spei + dd / sigma_d, -3, 3)), col))

    run("Baseline event", col=INK2)
    run("+2 °C warming", dT=2.0, col=SERIES[7])
    run("−30% rain", rain_mult=0.7, col=SERIES[7])
    run("Irrigation 40 mm/month", irrig=40, col=SERIES[2])
    run("Mulch (−20% evaporation)", et_red=0.2, col=SERIES[2])
    ys = np.arange(len(scen))[::-1]
    for hi, lo, c, n in SPEI_CLASSES:
        ax.axvspan(max(lo, -3), hi, color=c, lw=0, zorder=0)
        ax.text((hi + max(lo, -3)) / 2, len(scen) - 0.35, n, ha="center", fontsize=7, color=INK2)
    for y, (n, v, c) in zip(ys, scen):
        ax.plot([0, v], [y, y], color=c, lw=2.0)
        ax.plot(v, y, "o", color=c, ms=9, mec="white", mew=1.4)
        ax.text(v - 0.08, y + 0.28, f"{v:.2f}", ha="center", fontsize=8, color=INK, fontweight="bold")
    ax.axvline(base_spei, color=INK2, lw=0.8, ls=":")
    ax.set_yticks(ys)
    ax.set_yticklabels([s[0] for s in scen], color=INK, fontsize=8.2)
    ax.tick_params(axis="y", length=0)
    ax.spines["left"].set_visible(False)
    ax.set_xlim(-3.0, 0.1)
    ax.set_ylim(-0.6, len(scen) - 0.1)
    ax.set_xlabel("Peak SPEI (more negative = worse)")
    badge(ax, -0.35, 1.5, 2, A)
    ex.key([
        (1, "Soil buffer.", "Water stored in the root zone (FAO-56) absorbs ~15–25% of the meteorological shock."),
        (2, "Levers.", "Scenarios change rain (×), add irrigation (+mm), raise PET by 5% per °C, or cut evaporation."),
        ("i", "Same yardstick.", "Changes are converted with the local spread σ = 1.81·α/β, so results stay comparable."),
    ])
    return ex.save("soil_buffer_scenarios")


FIGURES = [fig1_balance, fig2_spei, fig3_runs, fig4_buffer]

if __name__ == "__main__":
    for f in FIGURES:
        print(f())
