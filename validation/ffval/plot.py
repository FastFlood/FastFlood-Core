"""The look of the figures: the FastHazard house style.

What a colour means is the same in every figure:

    MODEL      sky blue    what FastHazard gives
    REFERENCE  navy        the right answer: exact, measured or mapped
    SECOND     amber       a second thing of the model, next to MODEL
    ALERT      orange      the one thing to notice, such as what the model misses. Use it little
    GREY, SOFT             what is only there to compare with
"""

from textwrap import fill

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402
from matplotlib import font_manager  # noqa: E402
from matplotlib.colors import LinearSegmentedColormap  # noqa: E402

from .paths import ROOT  # noqa: E402

NAVY, BLUE, SKY, ORANGE, AMBER = "#0E2A4E", "#3878A3", "#2A97DE", "#FF6600", "#F2A33A"
GREY, SOFT, LINE, LIGHT = "#68849E", "#9DBDD8", "#C9D6E2", "#EEF4F9"
MODEL, REFERENCE, SECOND, ALERT = SKY, NAVY, AMBER, ORANGE
SERIES = [SKY, NAVY, AMBER, BLUE, ORANGE, SOFT]
WIDTH = 9.0                                                                              # inches, of every figure

# maps: water and other amounts, heat and danger, more or less than a middle, and the relief under a map (STONE: below blue and brown)
WATER, HEAT, AROUND, RELIEF, STONE = (LinearSegmentedColormap.from_list(name, colours) for name, colours in {
    "fh_water": ["#EEF4F9", "#9CCBEE", SKY, "#24507E", NAVY],
    "fh_heat": ["#FFF4E8", "#F9CC8D", AMBER, ORANGE, "#7A2A00"],
    "fh_around": [ORANGE, "#F9CC8D", "#F7F9FB", "#9CCBEE", "#24507E"],
    "fh_relief": ["#8AA3BA", "#DCE7F1", "#FFFFFF"], "fh_stone": ["#A3A3A0", "#E4E4E1", "#FFFFFF"]}.items())
for colours in (WATER, HEAT, AROUND, RELIEF, STONE):
    matplotlib.colormaps.register(colours)

for font in (ROOT.parent / "data" / "fonts").glob("Inter-*.ttf"):                         # the font of the program
    font_manager.fontManager.addfont(font)
plt.rcParams.update({
    "font.family": "sans-serif", "font.sans-serif": ["Inter", "Aptos", "Arial", "DejaVu Sans"], "font.size": 9.5,
    "text.color": NAVY, "axes.labelcolor": GREY, "xtick.color": GREY, "ytick.color": GREY, "xtick.labelcolor": GREY, "ytick.labelcolor": GREY,
    "axes.titlesize": 10.5, "axes.titleweight": "semibold", "axes.titlelocation": "left", "axes.titlecolor": NAVY, "axes.titlepad": 9,
    "axes.edgecolor": LINE, "axes.linewidth": 1, "axes.spines.top": False, "axes.spines.right": False, "axes.spines.left": False,
    "axes.grid": True, "grid.color": "#E3EBF2", "grid.linewidth": 0.8, "axes.axisbelow": True, "xtick.major.size": 0, "ytick.major.size": 0,
    "xtick.minor.size": 0, "ytick.minor.size": 0, "axes.prop_cycle": plt.cycler(color=SERIES), "lines.linewidth": 2.2, "lines.markersize": 6.5,
    "lines.markeredgecolor": "white", "lines.markeredgewidth": 0.8, "lines.solid_capstyle": "round", "legend.frameon": False, "legend.labelcolor": NAVY,
    "legend.fontsize": 9, "figure.dpi": 130, "savefig.dpi": 160, "figure.constrained_layout.use": True, "figure.constrained_layout.w_pad": 0.12,
    "figure.constrained_layout.h_pad": 0.08, "axes.formatter.min_exponent": 4, "image.interpolation": "nearest", "image.cmap": "fh_water",
})


def figure(columns=1, rows=1, height=3.4, widths=None):
    """A figure of the standard width; height in inches of one row, without the header."""
    fig, axes = plt.subplots(rows, columns, figsize=(WIDTH, height * rows), squeeze=False, width_ratios=widths)
    return fig, (axes[0][0] if rows == columns == 1 else axes.ravel())


def finish(fig, title, question, status, colour, name):
    """The header and the footer that every figure has: what it is about, how it came out, and where it is from."""
    width, height = fig.get_size_inches()
    question = fill(question, 104)
    top, bottom = 0.72 + 0.17 * question.count("\n"), 0.32
    total = height + top + bottom
    fig.set_size_inches(width, total)
    fig.get_layout_engine().set(rect=(0.012, bottom / total, 0.976, height / total))
    fig.patches.append(plt.Rectangle((0, 1 - 0.055 / total), 1, 0.055 / total, transform=fig.transFigure, color=NAVY, lw=0))
    fig.patches.append(plt.Rectangle((0, 1 - 0.055 / total), 0.12, 0.055 / total, transform=fig.transFigure, color=ORANGE, lw=0))
    left = 0.17 / width
    fig.text(left, 1 - 0.2 / total, title, fontsize=14, fontweight="semibold", va="top", color=NAVY)
    fig.text(left, 1 - 0.47 / total, question, fontsize=9.5, va="top", color=GREY, linespacing=1.3)
    fig.text(1 - left - 0.09 / width, 1 - 0.22 / total, status, fontsize=9, fontweight="semibold", va="top", ha="right", color="white",
             bbox={"boxstyle": "round,pad=0.42,rounding_size=0.9", "fc": colour, "ec": "none"})
    fig.text(left, 0.1 / total, "FastHazard validation", fontsize=7.5, fontweight="semibold", color=BLUE)
    fig.text(1 - left, 0.1 / total, name, fontsize=7.5, ha="right", color=GREY)


def one_to_one(ax, reference, model, quantity, **style):
    """Model against reference with the line where they are equal."""
    r, m = np.asarray(reference, float), np.asarray(model, float)
    low, high = min(np.nanmin(r), np.nanmin(m)), max(np.nanmax(r), np.nanmax(m))
    ax.plot([low, high], [low, high], color=REFERENCE, lw=1.4, zorder=1)
    ax.scatter(r, m, **{"s": 26, "color": MODEL, "alpha": 0.85, "ec": "white", "lw": 0.5, "zorder": 2, **style})
    ax.set_xlabel(f"Reference {quantity}")
    ax.set_ylabel(f"FastHazard {quantity}")


def image(ax, array, title="", **kw):
    ax.grid(False)
    ax.set(xticks=[], yticks=[])
    ax.spines[:].set_visible(False)
    m = ax.imshow(array, **{"cmap": WATER, **kw})
    ax.set_title(title)
    return m


def colorbar(m, axes, label, **kw):
    """The scale of a map, thin and without a frame."""
    bar = np.atleast_1d(axes)[0].figure.colorbar(m, ax=axes, **{"shrink": 0.7, "aspect": 28, "pad": 0.02, **kw})
    bar.outline.set_visible(False)
    bar.set_label(label, color=GREY)
    return bar


WET = ["#E1EFFA", "#93C6EC", SKY, "#1B5C99", NAVY]                                       # water, from shallow to deep
MUD = ["#F5E8D8", "#DDB78B", "#B07A45", "#7A4A22", "#3E2210"]                            # and debris


def mixture(depth, solids, deepest, most=0.6):
    """
    Colours of a flow of water and solids: its depth from light to dark, its solid fraction from blue (water) to brown (`most`).
    Deeper than `deepest` keeps the darkest colour; no depth is transparent.
    """
    depth, solids = np.nan_to_num(depth), np.nan_to_num(solids)
    dark, brown = np.clip(depth / deepest, 0, 1), np.clip(solids / most, 0, 1)[..., None]
    wet, mud = (LinearSegmentedColormap.from_list("", colours)(dark) for colours in (WET, MUD))
    colours = (1 - brown) * wet + brown * mud
    colours[..., 3] = depth > 0
    return colours


def mixture_legend(ax, deepest, most=0.6, box=(0.07, 0.1, 0.3, 0.2)):
    """The legend of `mixture`: a square with the solid fraction along it and the depth upwards, on a white card in the map."""
    x, y, width, height = box
    ax.add_patch(plt.Rectangle((x - 0.13 * width / 0.3, y - 0.085), width * 1.6, height + 0.115, transform=ax.transAxes, fc="white", alpha=0.94, lw=0, zorder=5))
    key = ax.inset_axes((x + 0.02, y, width, height), zorder=6)
    fraction, depth = np.meshgrid(np.linspace(0, most, 60), np.linspace(1e-6, deepest, 60))
    key.imshow(mixture(depth, fraction, deepest, most), origin="lower", extent=(0, 100 * most, 0, deepest), aspect="auto")
    key.grid(False)
    key.spines[:].set_visible(False)
    key.set(xticks=[0, 50 * most, 100 * most], yticks=[0, deepest / 2, deepest])
    key.yaxis.set_major_formatter("{x:g}")
    key.tick_params(labelsize=7.5, pad=2)
    key.set_xlabel("Solids (%)", fontsize=7.5, labelpad=1)
    key.set_ylabel("Depth (m)", fontsize=7.5, labelpad=1)
    return key


def legend_of(ax, entries, **kw):
    """A legend of coloured squares: {label: colour}."""
    for label, colour in entries.items():
        ax.plot([], [], "s", color=colour, ms=8, label=label)
    return ax.legend(**{"loc": "lower left", "frameon": True, "framealpha": 0.92, "edgecolor": "none", **kw})


BOTH, MISSED, EXTRA = "#24507E", ORANGE, "#8CC3EC"


def overlap(ax, model, seen, **kw):
    """Where the model and the mapped place agree, on top of what is drawn already."""
    colours = np.zeros((*np.shape(model), 4))
    for place, colour in ((model & seen, BOTH), (seen & ~model, MISSED), (model & ~seen, EXTRA)):
        colours[place] = matplotlib.colors.to_rgba(colour)
    ax.imshow(colours, **kw)
    legend_of(ax, {"both": BOTH, "mapped only": MISSED, "FastHazard only": EXTRA})


def area(ax, place, colour, **kw):
    """One place in one colour."""
    colours = np.zeros((*np.shape(place), 4))
    colours[place] = matplotlib.colors.to_rgba(colour)
    return ax.imshow(colours, **kw)
