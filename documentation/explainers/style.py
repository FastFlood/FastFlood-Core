"""
Shared visual language for the FastHazard explainer figures.

Every explainer figure follows the same anatomy so readers learn it once:

    ┃ Title phrased as the question the figure answers          FASTWIND · 2
    ┃ One-sentence subtitle with the take-away
    ┌ A  Panel heading ───────────┐ ┌ B  Panel heading ───────────┐
    │  illustration / chart with  │ │                             │
    │  ① ② ③ numbered callouts    │ │                             │
    └─────────────────────────────┘ └─────────────────────────────┘
      ①  plain-language explanation   ②  ...   ③  ...

Colours are role-based (water, soil, vegetation, sun, buildings, danger), so the
same thing looks the same in every model's documentation.
"""

from __future__ import annotations

from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import matplotlib.patches as mpatches
from matplotlib import font_manager
import numpy as np

# ----------------------------------------------------------------------------
# Output location: documentation/image/explainers/
# ----------------------------------------------------------------------------
DOC_DIR = Path(__file__).resolve().parent.parent
OUT_DIR = DOC_DIR / "image" / "explainers"

# ----------------------------------------------------------------------------
# Palette
# ----------------------------------------------------------------------------
INK = "#0F172A"        # primary text
INK2 = "#475569"       # secondary text
MUTED = "#94A3B8"      # axes, faint guides
GRID = "#E9EEF4"
PANEL_BG = "#FFFFFF"
SKY = "#EEF5FC"
SKY_TOP = "#DCEBFA"

WATER = "#2F80D8"
WATER_LIGHT = "#BFDDFB"
WATER_DEEP = "#1D5FAE"
SOIL = "#D8B48A"
SOIL_DARK = "#A47548"
SOIL_WET = "#9C7A58"
ROCK = "#8A8F98"
GRASS = "#7DBB5A"
VEG = "#3F8F3A"
VEG_LIGHT = "#BFE3A9"
SUN = "#F2B705"
SUN_RAY = "#F59E0B"
HEAT = "#E2552B"
COOL = "#2A78D6"
BUILDING = "#D5DCE6"
BUILDING_EDGE = "#4B5563"
WINDOW = "#F8FAFC"
ROAD = "#4B5563"
DANGER = "#D62F2F"
SAFE = "#1A9E5B"
WARN = "#E89B0C"
AIR = "#1A9E77"
SOUND = "#6250D6"
FIRE = "#E4572E"
FIRE_LIGHT = "#FFD3B8"
SMOKE = "#9CA3AF"

# Categorical series order (validated reference palette, fixed order)
SERIES = ["#2a78d6", "#eb6834", "#1baf7a", "#eda100", "#e87ba4", "#008300", "#6250d6", "#e34948"]

MODEL_ACCENT = {
    "fastflood": "#1F6FD1",
    "fastslide": "#9A5B2E",
    "fastdrought": "#C27C00",
    "fastheat": "#E2552B",
    "fastwave": "#0E8FA8",
    "fastwildfire": "#D23B1E",
    "fastwind": "#14906C",
    "fastnoise": "#6250D6",
    "fastexposure": "#334155",
}

MODEL_LABEL = {
    "fastflood": "FASTFLOOD",
    "fastslide": "FASTSLIDE",
    "fastdrought": "FASTDROUGHT",
    "fastheat": "FASTHEAT",
    "fastwave": "FASTWAVE",
    "fastwildfire": "FASTWILDFIRE",
    "fastwind": "FASTWIND",
    "fastnoise": "FASTNOISE",
    "fastexposure": "FASTEXPOSURE",
}


def _pick_font() -> str:
    available = {f.name for f in font_manager.fontManager.ttflist}
    for name in ("Inter", "Segoe UI", "Helvetica Neue", "Arial", "DejaVu Sans"):
        if name in available:
            return name
    return "DejaVu Sans"


FONT = _pick_font()

plt.rcParams.update({
    "font.family": "sans-serif",
    "font.sans-serif": [FONT, "Segoe UI", "Arial", "DejaVu Sans"],
    "mathtext.fontset": "dejavusans",
    "font.size": 9.0,
    "axes.labelsize": 9.0,
    "axes.labelcolor": INK2,
    "axes.titlesize": 10.0,
    "axes.edgecolor": MUTED,
    "axes.linewidth": 0.8,
    "axes.grid": False,
    "xtick.color": INK2,
    "ytick.color": INK2,
    "xtick.labelsize": 8.0,
    "ytick.labelsize": 8.0,
    "xtick.major.size": 3,
    "ytick.major.size": 3,
    "legend.fontsize": 8.0,
    "legend.frameon": False,
    "figure.facecolor": "#FFFFFF",
    "axes.facecolor": PANEL_BG,
    "savefig.facecolor": "#FFFFFF",
    "svg.fonttype": "none",
    "lines.solid_capstyle": "round",
})

FIG_W = 10.0  # inches; documents scale this to page width
KEY_ROW_IN = 0.56  # height of one row of the numbered key


# ----------------------------------------------------------------------------
# Figure scaffolding
# ----------------------------------------------------------------------------
class Explainer:
    """A figure with the standard header (title, subtitle, model tag) and an
    optional numbered key strip along the bottom."""

    def __init__(self, model: str, number: int, title: str, subtitle: str,
                 height: float = 4.6, key_rows: int = 0):
        self.model = model
        self.number = number
        self.accent = MODEL_ACCENT[model]
        self.fig = plt.figure(figsize=(FIG_W, height))
        self.h = height
        # Header geometry in figure fraction
        top_in = 0.95  # inches reserved for the header
        key_in = 0.0 if key_rows == 0 else 0.18 + KEY_ROW_IN * key_rows
        self.top = 1.0 - top_in / height
        self.bottom = key_in / height + 0.035
        self.key_rows = key_rows

        f = self.fig
        f.patches.append(mpatches.Rectangle((0.018, 1 - 0.80 / height), 0.0045, 0.62 / height,
                                            transform=f.transFigure, color=self.accent, zorder=5))
        f.text(0.032, 1 - 0.36 / height, title, fontsize=14.5, fontweight="bold",
               color=INK, va="center", ha="left")
        f.text(0.032, 1 - 0.66 / height, subtitle, fontsize=9.8, color=INK2,
               va="center", ha="left")
        f.text(0.982, 1 - 0.36 / height, f"{MODEL_LABEL[model]}  ·  FIG {number}",
               fontsize=7.6, color=self.accent, fontweight="bold", va="center", ha="right")

    # -- layout ---------------------------------------------------------------
    def grid(self, nrows=1, ncols=2, width_ratios=None, height_ratios=None,
             wspace=0.28, hspace=0.45, left=0.06, right=0.975, pad_bottom=0.06):
        return self.fig.add_gridspec(nrows, ncols, left=left, right=right,
                                     bottom=self.bottom + pad_bottom, top=self.top - 0.055,
                                     width_ratios=width_ratios, height_ratios=height_ratios,
                                     wspace=wspace, hspace=hspace)

    def key(self, items, ncols=3, color=None):
        """items: list of (number_or_symbol, bold_lead, text)."""
        color = color or self.accent
        f = self.fig
        n = len(items)
        rows = int(np.ceil(n / ncols))
        x0, x1 = 0.035, 0.975
        colw = (x1 - x0) / ncols
        row_h = KEY_ROW_IN / self.h
        y_top = (0.10 + KEY_ROW_IN * rows) / self.h
        f.lines.append(plt.Line2D([x0, x1], [y_top + 0.012, y_top + 0.012], transform=f.transFigure,
                                  color=GRID, lw=1.0))
        for i, (num, lead, text) in enumerate(items):
            r, c = divmod(i, ncols)
            x = x0 + c * colw
            y = y_top - (r + 0.5) * row_h - 0.01
            badge_fig(f, x + 0.010, y, num, color)
            # bold lead + regular text, wrapped to column width
            _two_tone(f, x + 0.026, y, lead, text, colw - 0.034)

    def save(self, slug: str):
        OUT_DIR.mkdir(parents=True, exist_ok=True)
        auto_halo(self.fig)
        probs = find_overlaps(self.fig)
        if probs:
            print(f"  [layout] {self.model}_{self.number:02d}_{slug}:")
            for p in probs:
                print("     -", p)
        stem = OUT_DIR / f"{self.model}_{self.number:02d}_{slug}"
        self.fig.savefig(stem.with_suffix(".png"), dpi=220)
        self.fig.savefig(stem.with_suffix(".svg"))
        plt.close(self.fig)
        return stem


def _tex_escape(s: str) -> str:
    return s.replace(" ", r"\ ")


def _two_tone(fig, x, y, lead, text, width_frac):
    """Render 'Lead. text...' with a bold lead, wrapping by character budget."""
    import textwrap
    width_in = width_frac * FIG_W
    chars = max(20, int(width_in * 16.5))  # ~chars per inch at 8.3pt
    full = f"{lead}  {text}"
    lines = textwrap.wrap(full, chars)
    if len(lines) > 3:
        print(f"  [layout] key text too long ({len(lines)} lines): {lead}")
    n = len(lines)
    dy = 0.135 / (fig.get_figheight())
    y0 = y + dy * (n - 1) / 2
    for i, line in enumerate(lines):
        yy = y0 - i * dy
        if i == 0 and line.startswith(lead):
            t1 = fig.text(x, yy, lead, fontsize=8.3, fontweight="bold", color=INK, va="center")
            rest = line[len(lead):]
            bb = t1.get_window_extent(renderer=fig.canvas.get_renderer())
            x_end = fig.transFigure.inverted().transform((bb.x1, bb.y0))[0]
            fig.text(x_end, yy, rest, fontsize=8.3, color=INK2, va="center")
        else:
            fig.text(x, yy, line, fontsize=8.3, color=INK2, va="center")


def badge_fig(fig, x, y, num, color):
    fig.text(x, y, str(num), fontsize=7.6, fontweight="bold", color="white", ha="center",
             va="center", zorder=10,
             bbox=dict(boxstyle="circle,pad=0.22", fc=color, ec="none"))


# ----------------------------------------------------------------------------
# Axes helpers
# ----------------------------------------------------------------------------
def panel(ax, letter: str, title: str, accent: str = INK):
    ax.annotate(letter, (0, 1), xycoords="axes fraction", xytext=(0, 7), textcoords="offset points",
                fontsize=10.5, fontweight="bold", color=accent, ha="left", va="bottom", annotation_clip=False)
    ax.annotate(title, (0, 1), xycoords="axes fraction", xytext=(14 if len(letter) == 1 else 20, 7),
                textcoords="offset points", fontsize=10.2, fontweight="bold", color=INK, ha="left",
                va="bottom", annotation_clip=False)


def chart(ax, grid=True):
    """Clean chart axes: no top/right spines, recessive grid."""
    for s in ("top", "right"):
        ax.spines[s].set_visible(False)
    ax.spines["left"].set_color(MUTED)
    ax.spines["bottom"].set_color(MUTED)
    if grid:
        ax.grid(True, color=GRID, lw=0.8, zorder=0)
        ax.set_axisbelow(True)
    return ax


def scene(ax, xlim, ylim, sky=True, equal=False):
    """Axes for a schematic illustration."""
    ax.set_xlim(*xlim)
    ax.set_ylim(*ylim)
    ax.set_axis_off()
    if equal:
        ax.set_aspect("equal")
    if sky:
        grad = np.linspace(0, 1, 256).reshape(-1, 1)
        from matplotlib.colors import LinearSegmentedColormap
        cmap = LinearSegmentedColormap.from_list("sky", [SKY, SKY_TOP])
        ax.imshow(grad, extent=[xlim[0], xlim[1], ylim[0], ylim[1]], origin="lower",
                  cmap=cmap, aspect="auto", zorder=0)
    return ax


def badge(ax, x, y, num, color, size=8.0, z=30):
    ax.text(x, y, str(num), fontsize=size, fontweight="bold", color="white", ha="center",
            va="center", zorder=z, bbox=dict(boxstyle="circle,pad=0.25", fc=color, ec="white", lw=1.0))


def label(ax, x, y, s, color=INK, size=8.2, ha="center", va="center", weight="normal",
          halo=True, z=25, style="normal", rotation=0):
    kw = {}
    if halo:
        kw["bbox"] = dict(boxstyle="round,pad=0.18", fc="white", ec="none", alpha=0.85)
    return ax.text(x, y, s, color=color, fontsize=size, ha=ha, va=va, fontweight=weight,
                   zorder=z, fontstyle=style, rotation=rotation, **kw)


def arrow(ax, x0, y0, x1, y1, color=INK, lw=1.6, head=7, style="-|>", z=20, ls="-",
          connection="arc3,rad=0", alpha=1.0, shrink=0):
    a = mpatches.FancyArrowPatch((x0, y0), (x1, y1), arrowstyle=f"{style},head_length={head*0.11},head_width={head*0.07}",
                                 color=color, lw=lw, zorder=z, linestyle=ls,
                                 connectionstyle=connection, alpha=alpha,
                                 shrinkA=shrink, shrinkB=shrink, mutation_scale=10)
    ax.add_patch(a)
    return a


def dim(ax, x0, y0, x1, y1, text, color=INK2, offset=(0, 0), size=8, z=22):
    """Dimension line with end ticks and a centred label."""
    ax.annotate("", (x1, y1), (x0, y0), arrowprops=dict(arrowstyle="<->", color=color, lw=1.0,
                shrinkA=0, shrinkB=0), zorder=z)
    label(ax, (x0 + x1) / 2 + offset[0], (y0 + y1) / 2 + offset[1], text, color=color, size=size, z=z + 1)


def formula(ax, x, y, tex, color=INK, size=10.5, ha="center", va="center", box=True, z=40,
            transform=None):
    kw = {}
    if box:
        kw["bbox"] = dict(boxstyle="round,pad=0.45", fc="#F8FAFC", ec="#D7DEE8", lw=0.8)
    return ax.text(x, y, tex, fontsize=size, color=color, ha=ha, va=va, zorder=z,
                   transform=transform or ax.transAxes, **kw)


# ----------------------------------------------------------------------------
# Little drawing primitives reused across models
# ----------------------------------------------------------------------------
def draw_building(ax, x, w, h, base=0.0, z=10, windows=True, roof=None, color=BUILDING, edge=BUILDING_EDGE):
    ax.add_patch(mpatches.Rectangle((x, base), w, h, fc=color, ec=edge, lw=1.0, zorder=z))
    if roof == "gable":
        ax.add_patch(mpatches.Polygon([[x - w * 0.05, base + h], [x + w / 2, base + h + w * 0.35],
                                       [x + w * 1.05, base + h]], closed=True, fc="#94A3B8", ec=edge,
                                      lw=1.0, zorder=z))
    if windows and w > 0 and h > 0:
        nx = max(1, int(w / (h / 5 + 1e-9) * 0.6)) if h > 0 else 1
        nx = int(np.clip(round(w / 3.2), 1, 6))
        ny = int(np.clip(round(h / 4.0), 1, 12))
        ww = w / (nx * 2 + 1)
        wh = h / (ny * 2.2 + 1)
        for i in range(nx):
            for j in range(ny):
                ax.add_patch(mpatches.Rectangle((x + ww * (1 + 2 * i), base + h - wh * (1.4 + 2.2 * j)),
                                                ww, wh, fc=WINDOW, ec="none", zorder=z + 0.1))


def draw_tree(ax, x, base, h, crown_r=None, z=12, color=VEG, alpha=1.0):
    crown_r = crown_r or h * 0.32
    ax.add_patch(mpatches.Rectangle((x - h * 0.03, base), h * 0.06, h * 0.55, fc="#7C5A3A", ec="none", zorder=z))
    ax.add_patch(mpatches.Ellipse((x, base + h - crown_r), crown_r * 2.0, crown_r * 2.1, fc=color,
                                  ec="#2F6B2B", lw=0.8, zorder=z + 0.1, alpha=alpha))


def draw_person(ax, x, base, h=1.75, color="#334155", z=15):
    head_r = h * 0.075
    ax.add_patch(mpatches.Circle((x, base + h - head_r), head_r, fc=color, ec="none", zorder=z))
    ax.add_patch(mpatches.FancyBboxPatch((x - h * 0.09, base + h * 0.42), h * 0.18, h * 0.38,
                                         boxstyle="round,pad=0,rounding_size=0.04", fc=color, ec="none", zorder=z))
    ax.plot([x - h * 0.05, x - h * 0.06], [base + h * 0.44, base], color=color, lw=2.2, zorder=z)
    ax.plot([x + h * 0.05, x + h * 0.06], [base + h * 0.44, base], color=color, lw=2.2, zorder=z)


def draw_sun(ax, x, y, r, z=8, rays=True):
    ax.add_patch(mpatches.Circle((x, y), r, fc=SUN, ec=SUN_RAY, lw=1.2, zorder=z))
    if rays:
        for a in np.linspace(0, 2 * np.pi, 12, endpoint=False):
            ax.plot([x + np.cos(a) * r * 1.3, x + np.cos(a) * r * 1.7],
                    [y + np.sin(a) * r * 1.3, y + np.sin(a) * r * 1.7], color=SUN_RAY, lw=1.3, zorder=z)


def draw_cloud(ax, x, y, s, z=8, color="#AEB8C6", edge="#8391A5"):
    for dx, dy, r in [(-0.9, 0, 0.55), (-0.3, 0.35, 0.7), (0.4, 0.25, 0.62), (0.95, -0.02, 0.48), (0.1, -0.12, 0.6)]:
        ax.add_patch(mpatches.Circle((x + dx * s, y + dy * s), r * s, fc=color, ec="none", zorder=z))
    ax.add_patch(mpatches.Rectangle((x - 0.95 * s, y - 0.55 * s), 1.95 * s, 0.5 * s, fc=color, ec="none", zorder=z))


def rain(ax, x0, x1, y0, y1, n=14, color=WATER, z=7, seed=1):
    rng = np.random.default_rng(seed)
    for _ in range(n):
        x = rng.uniform(x0, x1)
        y = rng.uniform(y1 + (y0 - y1) * 0.25, y0)
        L = (y0 - y1) * 0.18
        ax.plot([x, x - L * 0.15], [y, y - L], color=color, lw=1.2, zorder=z, alpha=0.85)


def wavy(x, amp, k, phase=0.0):
    return amp * np.sin(k * x + phase)


# ----------------------------------------------------------------------------
# Layout QA: detect overlapping text (run automatically on save)
# ----------------------------------------------------------------------------
def _text_artists(fig):
    """Visible, non-empty texts; tick labels only if their tick is inside the view."""
    from matplotlib.text import Text
    drawn_ticks = set()
    all_ticks = set()
    for ax in fig.axes:
        for axis in (ax.xaxis, ax.yaxis):
            for tk in axis.get_major_ticks() + axis.get_minor_ticks():
                all_ticks.update({id(tk.label1), id(tk.label2)})
            if not ax.axison or not axis.get_visible():
                continue
            try:
                for tk in axis._update_ticks():
                    drawn_ticks.update({id(tk.label1), id(tk.label2)})
            except Exception:
                pass
    out = []
    for t in fig.findobj(Text):
        if not t.get_visible() or not t.get_text().strip():
            continue
        if id(t) in all_ticks and id(t) not in drawn_ticks:
            continue
        out.append(t)
    return out


def _line_hits(ax, t, r, lines):
    b = t.get_window_extent(r).expanded(0.92, 0.80)
    clip = ax.bbox
    for l in lines:
        xy = l.get_transform().transform(l.get_xydata())
        if len(xy) < 2:
            continue
        seg = np.vstack([np.linspace(xy[k], xy[k + 1], 12) for k in range(len(xy) - 1)])
        seg = seg[(seg[:, 0] >= clip.x0) & (seg[:, 0] <= clip.x1) & (seg[:, 1] >= clip.y0) & (seg[:, 1] <= clip.y1)]
        if len(seg) and ((seg[:, 0] > b.x0) & (seg[:, 0] < b.x1) & (seg[:, 1] > b.y0) & (seg[:, 1] < b.y1)).any():
            return True
    return False


def auto_halo(fig):
    """Give any annotation text that sits on a plotted line a soft white halo."""
    fig.canvas.draw()
    r = fig.canvas.get_renderer()
    for ax in fig.axes:
        lines = [l for l in ax.get_lines() if l.get_visible()]
        for t in ax.texts:
            if (t.get_visible() and t.get_text().strip() and t.get_bbox_patch() is None
                    and t.get_color() not in ("white", "#ffffff", "#FFFFFF") and _line_hits(ax, t, r, lines)):
                t.set_bbox(dict(boxstyle="round,pad=0.15", fc="white", ec="none", alpha=0.88))


def _bbox_of(t, r):
    bp = t.get_bbox_patch()
    if bp is not None:
        try:
            return bp.get_window_extent(r)
        except Exception:
            pass
    return t.get_window_extent(r)


def find_overlaps(fig, pad=1.0):
    """Return a list of human-readable overlap problems (text/text, text/figure edge,
    text/plotted line for text without a white halo)."""
    from matplotlib.lines import Line2D
    fig.canvas.draw()
    r = fig.canvas.get_renderer()
    texts = _text_artists(fig)
    boxes = []
    for t in texts:
        try:
            b = _bbox_of(t, r)
        except Exception:
            continue
        if b.width < 1 or b.height < 1:
            continue
        boxes.append((t, b))
    probs = []
    W, H = fig.bbox.width, fig.bbox.height
    for t, b in boxes:
        if b.x0 < -1 or b.y0 < -1 or b.x1 > W + 1 or b.y1 > H + 1:
            probs.append(f"OUTSIDE  '{t.get_text()[:40]}'")
    for i in range(len(boxes)):
        ti, bi = boxes[i]
        for j in range(i + 1, len(boxes)):
            tj, bj = boxes[j]
            # ignore a text and its own colorbar/legend siblings that are identical
            ox = min(bi.x1, bj.x1) - max(bi.x0, bj.x0)
            oy = min(bi.y1, bj.y1) - max(bi.y0, bj.y0)
            if ox > pad and oy > pad:
                probs.append(f"TEXT/TEXT '{ti.get_text()[:35]}'  x  '{tj.get_text()[:35]}'")
    # text without a halo sitting on top of a data line
    for ax in fig.axes:
        lines = [l for l in ax.get_lines() if l.get_visible()]
        for t in ax.texts:
            if t.get_visible() and t.get_text().strip() and t.get_bbox_patch() is None and _line_hits(ax, t, r, lines):
                probs.append(f"TEXT/LINE '{t.get_text()[:40]}'")
    return probs
