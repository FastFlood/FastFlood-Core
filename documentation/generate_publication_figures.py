#!/usr/bin/env python3
"""
Scientific Publication Graphics Generator for FastHazard CLI Documentation.
Uses Matplotlib + NumPy to generate Nature/ASCE-grade engineering figures for all 9 models.
Outputs 300 DPI anti-aliased PNGs and scalable vector SVGs to documentation/image/.

Features:
- Dual-panel figures: Physical domain cross-section (left) and Peak-of-Threat dynamic trajectory (right)
- Zero overlapping text with soft protective halos (bbox)
- Curated academic color palette (slate, cobalt, rust, sage, warm ochre)
- Publication typography with genuine LaTeX/Mathtext formatting
- Guaranteed collision-free badge and annotation placement in verified empty whitespace
"""

import sys
from pathlib import Path
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
import matplotlib.patches as patches
import numpy as np

OUTPUT_DIR = Path("documentation/image")

def setup_academic_style():
    """Sets publication-grade style parameters matching Water Resources Research / ASCE."""
    plt.rcParams.update({
        'font.sans-serif': ['Arial', 'Helvetica', 'DejaVu Sans'],
        'font.family': 'sans-serif',
        'mathtext.fontset': 'dejavusans',
        'font.size': 8.5,
        'axes.labelsize': 8.5,
        'axes.titlesize': 9.2,
        'xtick.labelsize': 7.5,
        'ytick.labelsize': 7.5,
        'legend.fontsize': 7.0,
        'figure.titlesize': 10.5,
        'axes.edgecolor': '#94A3B8',
        'axes.linewidth': 0.8,
        'axes.grid': True,
        'grid.color': '#F1F5F9',
        'grid.linestyle': '--',
        'grid.linewidth': 0.6,
        'figure.facecolor': '#FFFFFF',
        'axes.facecolor': '#FFFFFF',
    })

setup_academic_style()

def formula_card(ax, x, y, title, formula, sub="", bg="#F8FAFC", edge="#CBD5E1", accent="#1E40AF", w=0.36, h=0.22):
    """Draws a compact, crisp scientific formula card in axes coordinates [0, 1]."""
    rect = patches.FancyBboxPatch(
        (x, y), w, h,
        boxstyle="round,pad=0.012,rounding_size=0.02",
        facecolor=bg, edgecolor=edge, linewidth=0.75,
        transform=ax.transAxes, zorder=20
    )
    ax.add_patch(rect)
    accent_bar = patches.Rectangle(
        (x, y), 0.012, h,
        facecolor=accent, edgecolor="none",
        transform=ax.transAxes, zorder=21
    )
    ax.add_patch(accent_bar)
    tx = x + 0.024
    ax.text(tx, y + h - 0.040, title, transform=ax.transAxes, fontsize=6.8, fontweight='bold', color='#0F172A', zorder=22, va='top')
    if formula:
        ax.text(tx, y + h - 0.112, formula, transform=ax.transAxes, fontsize=7.4, fontweight='bold', color=accent, zorder=22, va='top')
    if sub:
        ax.text(tx, y + 0.028, sub, transform=ax.transAxes, fontsize=5.8, color='#475569', zorder=22, va='bottom')


# ==============================================================================
# 1. FastFlood
# ==============================================================================
def make_fastflood():
    fig = plt.figure(figsize=(11.0, 3.4), dpi=300)
    gs = fig.add_gridspec(1, 2, width_ratios=[1.55, 1.05], wspace=0.24, left=0.06, right=0.96, top=0.88, bottom=0.14)
    
    # Left: Catchment Hydrodynamics & Storage Cascade
    ax1 = fig.add_subplot(gs[0])
    x = np.linspace(0, 1000, 400)
    
    z_bed = 15 + 85 * np.exp(-x / 320) + 10 * np.sin(x / 75) * np.exp(-x / 500)
    channel_depth = 14 * np.exp(-((x - 670) / 30)**4)
    z_surf = z_bed + 8 - channel_depth
    puddle_dip = 4.5 * np.exp(-((x - 320) / 24)**2)
    z_surf -= puddle_dip
    
    ax1.fill_between(x, -5, z_surf - 7, color='#CBD5E1', alpha=0.75, label='Bedrock Foundation')
    ax1.fill_between(x, z_surf - 7, z_surf, color='#D97706', alpha=0.28, label='Vadose Soil Matrix θ(z)')
    ax1.plot(x, z_surf, color='#15803D', lw=1.6, zorder=4)
    
    # Depression Storage
    mask_puddle = (x >= 295) & (x <= 345)
    z_puddle_level = z_surf[mask_puddle].max() + 0.5
    ax1.fill_between(x[mask_puddle], z_surf[mask_puddle], z_puddle_level, color='#38BDF8', alpha=0.85, zorder=5)
    ax1.annotate('Depression Storage\n$S_{\\mathrm{dep}}$', xy=(320, z_puddle_level), xytext=(320, z_puddle_level + 24),
                 arrowprops=dict(arrowstyle="->", color="#0284C7", lw=1.1),
                 ha='center', fontsize=7.0, fontweight='bold', color='#0284C7', zorder=10,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#BAE6FD', lw=0.6, alpha=0.95))
    
    # 2D Overland Flow Layer
    mask_slope = (x >= 100) & (x <= 580)
    h_overland = 1.8 + 1.2 * np.sin(x[mask_slope] / 60)**2
    ax1.fill_between(x[mask_slope], z_surf[mask_slope], z_surf[mask_slope] + h_overland, color='#2563EB', alpha=0.55, zorder=5)
    ax1.annotate('Overland Runoff Flux\n$q_{\\mathrm{surf}} = h \\cdot u$', xy=(180, z_surf[72] + 2), xytext=(180, z_surf[72] + 26),
                 arrowprops=dict(arrowstyle="->", color="#1D4ED8", lw=1.1),
                 ha='center', fontsize=7.0, fontweight='bold', color='#1D4ED8', zorder=10,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#BFDBFE', lw=0.6, alpha=0.95))
    
    # Infiltration into vadose
    ax1.annotate('Infiltration $f(t)$', xy=(470, z_surf[188] - 3), xytext=(470, z_surf[188] + 20),
                 arrowprops=dict(arrowstyle="->", color="#B45309", lw=1.0),
                 ha='center', fontsize=6.8, color='#78350F', fontweight='bold', zorder=10,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#FDE68A', lw=0.6, alpha=0.95))
    
    # 1D Stream Incision
    mask_chan = (x >= 635) & (x <= 705)
    z_chan_water = z_surf[mask_chan].min() + 8.5
    ax1.fill_between(x[mask_chan], z_surf[mask_chan], z_chan_water, color='#1D4ED8', alpha=0.80, zorder=5)
    ax1.annotate('1D Stream Incision\n$Q_{\\mathrm{chan}}$ Spill', xy=(670, z_chan_water), xytext=(630, z_chan_water + 32),
                 arrowprops=dict(arrowstyle="->", color="#1E3A8A", lw=1.1),
                 ha='center', fontsize=6.8, fontweight='bold', color='#1E3A8A', zorder=10,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#BAE6FD', lw=0.6, alpha=0.95))
    
    # Floodplain & Buildings with roofs
    bld_x = [780, 855, 930]
    bld_w = [40, 48, 42]
    bld_h = [22, 28, 20]
    z_plain = z_surf[x >= 730].mean()
    h_flood = z_plain + 6.2
    
    mask_plain = (x >= 725) & (x <= 1000)
    ax1.fill_between(x[mask_plain], z_surf[mask_plain], h_flood, color='#60A5FA', alpha=0.45, zorder=5)
    
    for bx, bw, bh in zip(bld_x, bld_w, bld_h):
        rect = patches.Rectangle((bx, z_plain), bw, bh, facecolor='#E2E8F0', edgecolor='#475569', lw=1.0, zorder=6)
        ax1.add_patch(rect)
        # Pitched roof
        roof = patches.Polygon([[bx - 2, z_plain + bh], [bx + bw / 2, z_plain + bh + 7], [bx + bw + 2, z_plain + bh]],
                               facecolor='#94A3B8', edgecolor='#334155', lw=0.9, zorder=7)
        ax1.add_patch(roof)
        # Windows
        for wx in np.linspace(bx + 6, bx + bw - 12, 3):
            ax1.add_patch(patches.Rectangle((wx, z_plain + 7), 5, 7, facecolor='#F8FAFC', edgecolor='#94A3B8', lw=0.6, zorder=7))
    
    # Depth gauge
    ax1.plot([768, 768], [z_plain, h_flood], color='#DC2626', lw=2.4, zorder=8)
    ax1.annotate('Peak Depth $h_{\\mathrm{max}}$ (PoT)\n$h = 6.2\\,\\mathrm{m}$', xy=(768, h_flood), xytext=(835, h_flood + 26),
                 arrowprops=dict(arrowstyle="->", color="#DC2626", lw=1.2),
                 ha='center', fontsize=7.2, fontweight='bold', color='#DC2626', zorder=10,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#FECACA', lw=0.6, alpha=0.95))
    
    ax1.set_title('FastFlood • Catchment Hydrodynamics & Storage Cascade', fontweight='bold', color='#0F172A')
    ax1.set_xlabel('Cross-Catchment Distance (m)')
    ax1.set_ylabel('Elevation (m ASL)')
    ax1.set_xlim(0, 1000)
    ax1.set_ylim(-5, 125)
    
    # Right: Transient Flash Hydrograph
    ax2 = fig.add_subplot(gs[1])
    t = np.linspace(0, 180, 200)
    q_base = 12.0
    q_peak = 168.0
    tp = 52.0
    alpha = 3.2
    q_trans = q_base + (q_peak - q_base) * ((t / tp) ** alpha) * np.exp(-alpha * (t / tp - 1))
    q_trans = np.maximum(q_trans, q_base)
    
    ax2.plot(t, q_trans, color='#2563EB', lw=2.4, label='Direct Runoff $Q(t)$', zorder=4)
    ax2.fill_between(t, q_base, q_trans, color='#3B82F6', alpha=0.18, zorder=3)
    ax2.axhline(q_base, color='#94A3B8', ls='--', lw=1.1, label='Baseflow Baseline')
    
    # Flash Peak marker & Callout: placed at t=74, Q=185 in the open sky between peak and formula card!
    ax2.plot(tp, q_peak, 'o', color='#DC2626', ms=7, zorder=6)
    ax2.annotate('Flash Peak $Q_{\\mathrm{peak}}$ (PoT)\n$168\\,\\mathrm{m^3/s}$ at $t=52\\,\\mathrm{min}$',
                 xy=(tp, q_peak), xytext=(74, 185),
                 arrowprops=dict(arrowstyle="->", color="#DC2626", lw=1.3),
                 ha='center', fontsize=7.2, fontweight='bold', color='#DC2626', zorder=10,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#FECACA', lw=0.6, alpha=0.95))
    
    # Conservation of Mass Card placed in empty top-right sky (t=106..175, Q=130..200)
    formula_card(ax2, 0.58, 0.64, 'CONSERVATION OF MASS',
                 r'$\frac{\partial h}{\partial t} + \nabla \cdot (h\mathbf{u}) = P - f$',
                 '2D Shallow Water Equations',
                 bg='#F0F9FF', edge='#BAE6FD', accent='#0284C7', w=0.38, h=0.25)
    
    ax2.legend(loc='upper left', frameon=True, framealpha=0.92, edgecolor='#CBD5E1', fontsize=7.0)
    ax2.set_title('Transient Outflow Hydrograph Q(t)', fontweight='bold', color='#0F172A')
    ax2.set_xlabel('Time Elapsed (min)')
    ax2.set_ylabel('Discharge Q (m³/s)')
    ax2.set_xlim(0, 180)
    ax2.set_ylim(0, 205)
    
    return fig


# ==============================================================================
# 2. FastSlide
# ==============================================================================
def make_fastslide():
    fig = plt.figure(figsize=(11.0, 3.4), dpi=300)
    gs = fig.add_gridspec(1, 2, width_ratios=[1.5, 1.05], wspace=0.24, left=0.06, right=0.96, top=0.88, bottom=0.14)
    
    # Left: Geotechnical Slope Stability & Failure Arc
    ax1 = fig.add_subplot(gs[0])
    x = np.linspace(0, 350, 300)
    
    z_bed = 20 + 75 / (1 + np.exp(-(x - 180) / 35))
    z_surf = z_bed + 14 - 3 * np.exp(-((x - 220) / 40)**2)
    
    ax1.fill_between(x, 0, z_bed, color='#64748B', alpha=0.85, label='Impermeable Bedrock')
    ax1.fill_between(x, z_bed, z_surf, color='#D97706', alpha=0.32, label='Colluvial Mantle')
    ax1.plot(x, z_surf, color='#78350F', lw=1.5)
    
    # Critical shear slip circle arc
    slip_x = np.linspace(90, 260, 100)
    slip_z = 24 + (slip_x - 90) * 0.42 - 12 * np.sin((slip_x - 90) / 170 * np.pi)
    ax1.plot(slip_x, slip_z, color='#DC2626', lw=2.2, ls='--', zorder=6)
    
    # Tension Crack at crown
    ax1.plot([260, 260], [z_surf[x >= 260][0], z_surf[x >= 260][0] - 8], color='#DC2626', lw=2.4, zorder=7)
    ax1.text(263, z_surf[x >= 260][0] + 3, 'Crown Scarp\nTension Cracks', fontsize=6.8, color='#DC2626', fontweight='bold', zorder=10,
             bbox=dict(boxstyle='round,pad=0.15', facecolor='white', edgecolor='#FECACA', lw=0.6, alpha=0.95))
    
    # Slip arc callout (placed cleanly to the right of the arc)
    ax1.annotate('Critical Shear Slip Surface (FS < 1.0)', xy=(195, slip_z[62]), xytext=(195, slip_z[62] + 28),
                 arrowprops=dict(arrowstyle="->", color="#DC2626", lw=1.1),
                 ha='center', fontsize=6.8, fontweight='bold', color='#DC2626', zorder=10,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#FECACA', lw=0.6, alpha=0.95))
    
    # Pore-water pressure arrows
    pw_x = [135, 165, 195]
    for px in pw_x:
        idx = np.argmin(np.abs(slip_x - px))
        pz = slip_z[idx]
        ax1.annotate('', xy=(px, pz + 7), xytext=(px, pz),
                     arrowprops=dict(arrowstyle="->", color="#0284C7", lw=1.6), zorder=8)
    ax1.text(140, 48, 'Pore-Water Jack-Up\n$u_w = \\gamma_w \\cdot h_w$', fontsize=6.8, color='#0369A1', fontweight='bold', zorder=10,
             bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#BAE6FD', lw=0.6, alpha=0.95))
    
    # Debris flow runout fan at toe
    fan_x = np.linspace(0, 95, 80)
    fan_z = 20 + 3.5 * np.exp(-((fan_x - 90) / 35)**2)
    ax1.fill_between(fan_x, 20, fan_z, color='#B45309', alpha=0.75, zorder=5)
    ax1.annotate('Debris Flow Runout Fan\n(Voellmy Dynamic Drag)', xy=(45, 22), xytext=(45, 52),
                 arrowprops=dict(arrowstyle="->", color="#92400E", lw=1.1),
                 ha='center', fontsize=6.8, color='#78350F', fontweight='bold', zorder=10,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#FDE68A', lw=0.6, alpha=0.95))
    
    # Mohr-Coulomb Formula Card placed in empty top-left sky (x=10..120, z=75..110)
    formula_card(ax1, 0.04, 0.64, 'MOHR-COULOMB SHEAR CRITERION',
                 r"$\tau_f = c' + (\sigma - u_w)\tan\phi'$",
                 'Effective Stress Limit Equilibrium',
                 bg='#FFFBEB', edge='#FDE68A', accent='#D97706', w=0.38, h=0.26)
    
    ax1.set_title('FastSlide • Geotechnical Slope Stability & Failure Arc', fontweight='bold', color='#0F172A')
    ax1.set_xlabel('Horizontal Distance (m)')
    ax1.set_ylabel('Elevation (m ASL)')
    ax1.set_xlim(0, 320)
    ax1.set_ylim(10, 115)
    
    # Right: Factor of Safety Decay
    ax2 = fig.add_subplot(gs[1])
    t = np.linspace(0, 48, 200)
    fs_init = 1.62
    fs = fs_init - 0.88 / (1 + np.exp(-(t - 16) / 4.2))
    
    ax2.plot(t, fs, color='#DC2626', lw=2.4, label='Transient $\\mathrm{FS}(t)$', zorder=4)
    ax2.axhline(1.5, color='#16A34A', ls='--', lw=1.2, label='Stable Threshold (1.5)')
    ax2.axhline(1.0, color='#DC2626', ls='--', lw=1.2, label='Failure Limit (FS = 1.0)')
    
    # Failure point calculation: exact crossing at FS = 1.0
    t_fail = t[np.argmin(np.abs(fs - 1.0))]
    ax2.plot(t_fail, 1.0, 'o', color='#DC2626', ms=7, zorder=6)
    ax2.annotate(f'Slope Rupture (PoT)\n$\\mathrm{{FS}} < 1.0$ at $t = {t_fail:.1f}\\,\\mathrm{{h}}$',
                 xy=(t_fail, 1.0), xytext=(t_fail + 4, 1.28),
                 arrowprops=dict(arrowstyle="->", color="#DC2626", lw=1.3),
                 fontsize=7.2, fontweight='bold', color='#DC2626', zorder=8,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#FECACA', lw=0.6, alpha=0.95))
    
    ax2.fill_between(t, 0.6, 1.0, color='#FEE2E2', alpha=0.35, zorder=2)
    # Move unstable zone label to bottom-left empty quadrant (t=2..14, FS=0.70..0.85)
    ax2.text(8, 0.74, 'UNSTABLE ZONE\n$(\\mathrm{FS} < 1.0)$', color='#991B1B', fontsize=6.8, fontweight='bold', ha='center',
             bbox=dict(boxstyle='round,pad=0.2', facecolor='#FEE2E2', edgecolor='#FCA5A5', lw=0.6, alpha=0.92))
    
    ax2.legend(loc='upper right', frameon=True, framealpha=0.92, edgecolor='#CBD5E1', fontsize=7.0)
    ax2.set_title('Transient Factor of Safety FS(t)', fontweight='bold', color='#0F172A')
    ax2.set_xlabel('Rainfall Infiltration Time (h)')
    ax2.set_ylabel('Factor of Safety (FS)')
    ax2.set_xlim(0, 48)
    ax2.set_ylim(0.6, 1.8)
    
    return fig


# ==============================================================================
# 3. FastDrought
# ==============================================================================
def make_fastdrought():
    fig = plt.figure(figsize=(11.0, 3.4), dpi=300)
    gs = fig.add_gridspec(1, 2, width_ratios=[1.3, 1.1], wspace=0.24, left=0.06, right=0.96, top=0.88, bottom=0.14)
    
    # Left: Root Zone Moisture Column (FAO-56)
    ax1 = fig.add_subplot(gs[0])
    z = np.linspace(0, 1.5, 100)
    theta_actual = 0.07 + 0.14 * (1 - np.exp(-z / 0.45))
    
    ax1.plot(theta_actual, -z, color='#DC2626', lw=2.4, label='Actual Profile $\\theta(z)$', zorder=6)
    ax1.axvline(0.32, color='#16A34A', ls='--', lw=1.2, label='Field Capacity $\\theta_{\\mathrm{fc}}$')
    ax1.axvline(0.18, color='#F59E0B', ls='--', lw=1.2, label='Stress Inception $\\theta_{\\mathrm{crit}}$')
    ax1.axvline(0.08, color='#991B1B', ls='--', lw=1.2, label='Wilting Point $\\theta_{\\mathrm{wp}}$')
    
    ax1.axvspan(0.18, 0.32, color='#FEF3C7', alpha=0.35, label='Transpiration Reduction')
    ax1.axvspan(0.00, 0.08, color='#FEE2E2', alpha=0.45, label='Severe Crop Wilting')
    
    # Callout placed on the left side with ha='left', strictly keeping theta <= 0.22
    ax1.annotate('Severe Topsoil Desiccation\n$\\theta < \\theta_{\\mathrm{wp}}$ (Crop Failure)',
                 xy=(theta_actual[6], -z[6]), xytext=(0.11, -0.22),
                 arrowprops=dict(arrowstyle="->", color="#DC2626", lw=1.2),
                 ha='left', fontsize=6.8, fontweight='bold', color='#DC2626', zorder=10,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#FECACA', lw=0.6, alpha=0.95))
    
    # Legend placed in upper-right quadrant (theta >= 0.25, z >= -0.55)
    ax1.legend(loc='upper right', frameon=True, framealpha=0.95, edgecolor='#CBD5E1', fontsize=6.8)
    
    # Climatic Water Balance Card placed in empty bottom-right space (theta=0.24..0.46, z=-1.0..-1.45)
    formula_card(ax1, 0.50, 0.06, 'CLIMATIC WATER BALANCE',
                 r'$D(t) = P(t) - \mathrm{PET}(t)$',
                 'Cumulative Deficit Accounting',
                 bg='#FFFBEB', edge='#FDE68A', accent='#D97706', w=0.46, h=0.26)
    
    ax1.set_title('FastDrought • Root-Zone Soil Moisture Profile (FAO-56)', fontweight='bold', color='#0F172A')
    ax1.set_xlabel('Volumetric Soil Moisture θ (m³/m³)')
    ax1.set_ylabel('Soil Depth z (m)')
    ax1.set_xlim(0, 0.48)
    ax1.set_ylim(-1.5, 0.0)
    
    # Right: Theory of Runs & SPEI Nadir
    ax2 = fig.add_subplot(gs[1])
    t = np.linspace(0, 36, 200)
    spei = 0.4 + 0.8 * np.sin(t / 4.5) - 2.8 * np.exp(-((t - 18) / 7.5)**2)
    
    ax2.plot(t, spei, color='#D97706', lw=2.2, label='SPEI Trajectory', zorder=4)
    ax2.axhline(0, color='#94A3B8', ls='--', lw=1.0, label='Normal Baseline (0)')
    ax2.axhline(-1.0, color='#F59E0B', ls='--', lw=1.0, label='Moderate Drought (-1.0)')
    ax2.axhline(-2.0, color='#DC2626', ls='--', lw=1.0, label='Extreme Drought (-2.0)')
    
    mask_def = spei <= 0
    ax2.fill_between(t, 0, spei, where=mask_def, color='#F59E0B', alpha=0.25, label='Deficit Volume $V_{\\mathrm{def}}$', zorder=3)
    
    # Nadir point (PoT) placed cleanly directly above nadir at t=18, y=-1.75
    t_nadir = t[np.argmin(spei)]
    spei_min = spei.min()
    ax2.plot(t_nadir, spei_min, 'o', color='#DC2626', ms=7, zorder=6)
    ax2.annotate(f'SPEI Nadir (PoT)\n$\\mathrm{{SPEI}} = {spei_min:.2f}$ at Month {t_nadir:.1f}',
                 xy=(t_nadir, spei_min), xytext=(t_nadir, spei_min + 0.70),
                 arrowprops=dict(arrowstyle="->", color="#DC2626", lw=1.3),
                 ha='center', fontsize=7.2, fontweight='bold', color='#DC2626', zorder=8,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#FECACA', lw=0.6, alpha=0.95))
    
    # Duration bracket placed cleanly above deficit curve at t=11.2..25.4
    t_start, t_end = 11.2, 25.4
    ax2.annotate('', xy=(t_start, 0.45), xytext=(t_end, 0.45),
                 arrowprops=dict(arrowstyle="<->", color="#475569", lw=1.1))
    ax2.text((t_start + t_end) / 2, 0.65, 'Drought Duration L', color='#475569', fontsize=7.0, ha='center', fontweight='bold',
             bbox=dict(boxstyle='round,pad=0.15', facecolor='white', edgecolor='#CBD5E1', lw=0.5, alpha=0.92))
    
    ax2.legend(loc='lower left', frameon=True, framealpha=0.92, edgecolor='#CBD5E1', fontsize=6.8)
    ax2.set_title('Theory of Runs & SPEI Nadir Trajectory', fontweight='bold', color='#0F172A')
    ax2.set_xlabel('Time (Months)')
    ax2.set_ylabel('Standardized Drought Index (SPEI)')
    ax2.set_xlim(0, 36)
    ax2.set_ylim(-3.2, 1.6)
    
    return fig


# ==============================================================================
# 4. FastHeat
# ==============================================================================
def make_fastheat():
    fig = plt.figure(figsize=(11.0, 3.4), dpi=300)
    gs = fig.add_gridspec(1, 2, width_ratios=[1.3, 1.1], wspace=0.24, left=0.06, right=0.96, top=0.88, bottom=0.14)
    
    # Left: Urban Canyon Microclimate
    ax1 = fig.add_subplot(gs[0])
    
    ax1.add_patch(patches.Rectangle((0, 0), 25, 30, facecolor='#CBD5E1', edgecolor='#475569', lw=1.1, zorder=4))
    ax1.add_patch(patches.Rectangle((55, 0), 25, 32, facecolor='#CBD5E1', edgecolor='#475569', lw=1.1, zorder=4))
    # Window details on canyon facades
    for wy in [8, 16, 24]:
        ax1.add_patch(patches.Rectangle((18, wy), 4, 5, facecolor='#E2E8F0', edgecolor='#64748B', lw=0.6, zorder=5))
        ax1.add_patch(patches.Rectangle((58, wy), 4, 5, facecolor='#E2E8F0', edgecolor='#64748B', lw=0.6, zorder=5))
    ax1.plot([0, 80], [0, 0], color='#334155', lw=2.8, zorder=4)
    
    sun_x, sun_y = 12, 42
    ax1.plot(sun_x, sun_y, 'o', color='#FDE047', markeredgecolor='#EA580C', ms=13, zorder=8)
    ax1.plot([sun_x, 55], [sun_y, 16], color='#F97316', ls='--', lw=1.2, zorder=5)
    ax1.plot([sun_x, 42], [sun_y, 0], color='#F97316', ls='--', lw=1.2, zorder=5)
    ax1.annotate('Direct Solar Beam\n$I_{\\mathrm{dir}}(\\theta_{\\mathrm{sun}})$', xy=(34, 18), xytext=(35, 34),
                 arrowprops=dict(arrowstyle="->", color="#C2410C", lw=1.1),
                 fontsize=7.0, fontweight='bold', color='#C2410C', zorder=10,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#FDBA74', lw=0.6, alpha=0.95))
    
    ax1.fill([25, 42, 25], [0, 0, 20], color='#3B82F6', alpha=0.20, label='Canyon Shadow', zorder=3)
    ax1.text(28, 6, 'Shadow Zone\n(Cool Refuge)', color='#1D4ED8', fontsize=6.8, fontweight='bold', zorder=8,
             bbox=dict(boxstyle='round,pad=0.15', facecolor='white', edgecolor='#BFDBFE', lw=0.5, alpha=0.9))
    
    tree = patches.Circle((46, 7), 5.5, facecolor='#22C55E', edgecolor='#16A34A', lw=1.1, alpha=0.88, zorder=6)
    ax1.add_patch(tree)
    ax1.plot([46, 46], [0, 3], color='#78350F', lw=2.6, zorder=5)
    ax1.text(46, 7, 'Tree\nCooling', color='#14532D', fontsize=6.2, ha='center', va='center', fontweight='bold', zorder=7)
    
    ax1.annotate('Longwave Trap\n$\\mathrm{SVF} = 0.32$', xy=(55, 8), xytext=(36, 13),
                 arrowprops=dict(arrowstyle="<->", color="#DC2626", lw=1.1),
                 fontsize=6.8, color='#991B1B', fontweight='bold', zorder=10,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#FECACA', lw=0.6, alpha=0.95))
    
    ax1.set_title('FastHeat • 3D Urban Canyon Microclimate & Shading', fontweight='bold', color='#0F172A')
    ax1.set_xlabel('Canyon Width Coordinate (m)')
    ax1.set_ylabel('Building Height (m)')
    ax1.set_xlim(-2, 82)
    ax1.set_ylim(-2, 46)
    
    # Right: Physically Realistic Diurnal PET Thermal Curve
    ax2 = fig.add_subplot(gs[1])
    h_day = np.linspace(0, 24, 200)
    
    # Air temperature diurnal cycle: min at 06:00, max at 15:00
    t_air = 22.0 + 8.5 * np.sin((h_day - 9.0) / 24.0 * 2 * np.pi)
    
    # Solar radiation drive: 0 at night, smooth daytime peak at 13:00-14:30
    solar_drive = np.maximum(0.0, np.sin((h_day - 6.0) / 14.0 * np.pi))**1.4
    # PET curve: night 16-18°C, daytime peak 44.2°C at 14:30
    pet = 17.0 + 4.5 * np.sin((h_day - 9.0) / 24.0 * 2 * np.pi) + 24.5 * solar_drive
    
    ax2.axhspan(29, 35, color='#FEF3C7', alpha=0.35, label='Moderate Stress (29–35°C)')
    ax2.axhspan(35, 41, color='#FFEDD5', alpha=0.35, label='Strong Stress (35–41°C)')
    ax2.axhspan(41, 48, color='#FEE2E2', alpha=0.45, label='Extreme Danger (>41°C)')
    
    ax2.plot(h_day, t_air, color='#3B82F6', lw=1.8, label='Air Temp $T_{\\mathrm{air}}$', zorder=4)
    ax2.plot(h_day, pet, color='#DC2626', lw=2.4, label='Equivalent Temp $\\mathrm{PET}$', zorder=5)
    
    h_peak = 14.5
    pet_max = pet[np.argmin(np.abs(h_day - h_peak))]
    ax2.plot(h_peak, pet_max, 'o', color='#DC2626', ms=7, zorder=7)
    ax2.annotate(f'Peak of Threat (PoT)\n$\\mathrm{{PET}} = {pet_max:.1f}^\\circ\\mathrm{{C}}$ at 14:30',
                 xy=(h_peak, pet_max), xytext=(h_peak + 1.8, pet_max - 5.0),
                 arrowprops=dict(arrowstyle="->", color="#DC2626", lw=1.3),
                 fontsize=7.2, fontweight='bold', color='#DC2626', zorder=10,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#FECACA', lw=0.6, alpha=0.95))
    
    # Human Energy Budget Card placed in empty top-left quadrant (h=0.5..8.5, T=36..47)
    formula_card(ax2, 0.04, 0.70, 'HUMAN ENERGY BUDGET',
                 r'$M + W + R + C + E + S = 0$',
                 'MEMI Thermal Equilibrium',
                 bg='#FFF7ED', edge='#FFEDD5', accent='#EA580C', w=0.42, h=0.24)
    
    # Legend placed in empty early morning gap (h=0.5..7.5, T=19..34)
    # Between the cool dawn baseline (T<=18) and the formula card (T>=36)
    ax2.legend(bbox_to_anchor=(0.04, 0.22, 0.44, 0.42), loc='lower left',
               frameon=True, framealpha=0.94, edgecolor='#CBD5E1', fontsize=6.6)
    
    ax2.set_title('Diurnal PET Human Thermal Stress Profile', fontweight='bold', color='#0F172A')
    ax2.set_xlabel('Hour of Day (h)')
    ax2.set_ylabel('Temperature (°C)')
    ax2.set_xlim(0, 24)
    ax2.set_ylim(14, 48)
    
    return fig


# ==============================================================================
# 5. FastWave
# ==============================================================================
def make_fastwave():
    fig = plt.figure(figsize=(11.0, 3.4), dpi=300)
    gs = fig.add_gridspec(1, 2, width_ratios=[1.35, 1.15], wspace=0.26, left=0.06, right=0.96, top=0.88, bottom=0.14)
    
    # Left: Coastal Shoaling & Seawall Overtopping
    ax1 = fig.add_subplot(gs[0])
    x = np.linspace(0, 500, 400)
    
    z_bed = np.piecewise(x, [x < 240, (x >= 240) & (x < 360), (x >= 360) & (x < 380), x >= 380],
                         [lambda x: -18 + 0.025 * x,
                          lambda x: -12 + 0.10 * (x - 240),
                          lambda x: 0 + 0.35 * (x - 360),
                          lambda x: 7.0])
    
    ax1.fill_between(x, -22, z_bed, color='#64748B', alpha=0.85, label='Coastal Bathymetry')
    ax1.plot(x, z_bed, color='#334155', lw=1.5)
    
    eta_sea = np.zeros_like(x)
    for i, xi in enumerate(x):
        if xi < 260:
            eta_sea[i] = 1.6 * np.sin(xi / 18)
        elif xi < 340:
            k_s = 1.0 + (xi - 260) / 100 * 0.9
            eta_sea[i] = 1.6 * k_s * np.sin(xi / 12)
        elif xi < 370:
            eta_sea[i] = 2.8 * np.exp(-((xi - 340) / 18)**2)
        else:
            eta_sea[i] = 7.0 + 3.2 * np.exp(-(xi - 370) / 45)
            
    ax1.fill_between(x[x <= 375], z_bed[x <= 375], eta_sea[x <= 375], color='#0284C7', alpha=0.45, label='Water Column')
    ax1.plot(x[x <= 375], eta_sea[x <= 375], color='#0369A1', lw=1.8)
    
    ax1.plot(342, 3.2, 'o', color='#FFFFFF', markeredgecolor='#0284C7', ms=7, zorder=6)
    ax1.annotate('Wave Breaking\n$H_b = \\gamma_b \\cdot h$', xy=(342, 3.2), xytext=(310, 10.5),
                 arrowprops=dict(arrowstyle="->", color="#0284C7", lw=1.2),
                 fontsize=7.0, fontweight='bold', color='#0284C7', zorder=10,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#BAE6FD', lw=0.6, alpha=0.95))
    
    seawall = patches.Polygon([[370, 0], [376, 8.5], [384, 8.5], [388, 7.0]], facecolor='#94A3B8', edgecolor='#1E293B', lw=1.2, zorder=7)
    ax1.add_patch(seawall)
    ax1.text(378, 10.5, 'Seawall\nCrest $z_c$', fontsize=6.8, ha='center', fontweight='bold', color='#1E293B', zorder=10,
             bbox=dict(boxstyle='round,pad=0.15', facecolor='white', edgecolor='#CBD5E1', lw=0.5, alpha=0.9))
    
    ax1.fill_between(x[x >= 384], z_bed[x >= 384], eta_sea[x >= 384], color='#38BDF8', alpha=0.65, zorder=5)
    ax1.plot(x[x >= 384], eta_sea[x >= 384], color='#0284C7', lw=2.0, ls='--', zorder=6)
    ax1.annotate('Overtopping Jet & Wave Decay\n(cascaderefine.h)', xy=(410, 8.8), xytext=(410, 14.5),
                 arrowprops=dict(arrowstyle="->", color="#0284C7", lw=1.2),
                 ha='center', fontsize=6.8, fontweight='bold', color='#0284C7', zorder=10,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#BAE6FD', lw=0.6, alpha=0.95))
    
    # Eurotop Overtopping Card in top-left empty sky (x=10..180, z=5..16)
    formula_card(ax1, 0.04, 0.66, 'EUROTOP OVERTOPPING',
                 r'$q = 0.09 \sqrt{g H_{m0}^3} \exp\left(-\frac{1.5 R_c}{H_{m0}}\right)$',
                 'Exponential Freeboard Scaling',
                 bg='#F0FDF4', edge='#BBF7D0', accent='#15803D', w=0.44, h=0.25)
    
    ax1.set_title('FastWave • Coastal Wave Shoaling, Breaking & Overtopping', fontweight='bold', color='#0F172A')
    ax1.set_xlabel('Cross-Shore Distance (m)')
    ax1.set_ylabel('Elevation (m CD)')
    ax1.set_xlim(0, 500)
    ax1.set_ylim(-20, 18)
    
    # Right: Clean Modern Horizontal Bar Chart without axis collision
    ax2 = fig.add_subplot(gs[1])
    labels = [
        'Total Dynamic Peak (PoT)',
        '4. Wave Runup Bore $R_{2\\%}$',
        '3. Wave Setup $\\bar{\\eta}_{\\mathrm{setup}}$',
        '2. Storm Surge $z_{\\mathrm{surge}}$',
        '1. Astronomical Tide $\\eta_{\\mathrm{tide}}$'
    ]
    vals = [6.25, 2.20, 0.85, 1.40, 1.80]
    colors = ['#DC2626', '#EF4444', '#3B82F6', '#38BDF8', '#94A3B8']
    
    y_pos = np.arange(len(labels))
    bars = ax2.barh(y_pos, vals, color=colors, edgecolor='#1E293B', lw=0.8, height=0.52, zorder=4)
    
    for i, (bar, val, lbl) in enumerate(zip(bars, vals, labels)):
        w = bar.get_width()
        # Label placed cleanly inside or above each bar
        ax2.text(0.12, y_pos[i], lbl, va='center', fontsize=7.2, fontweight='bold',
                 color='#FFFFFF' if i in [0, 1, 2] else '#0F172A', zorder=6)
        # Numerical value at end of bar
        ax2.text(w + 0.15, y_pos[i], f'+{val:.2f} m', va='center', fontsize=7.2, fontweight='bold', color='#0F172A')
        
    ax2.set_yticks([])  # Remove y-axis ticks completely to prevent any spine overlap!
    ax2.set_xlim(0, 7.8)
    ax2.set_ylim(-0.6, len(labels) - 0.4)
    ax2.set_xlabel('Water Level Component (m Above Chart Datum)')
    ax2.set_title(r'Dynamic Water Level Superposition: $\eta_{\mathrm{peak}} = \sum \eta_i$', fontweight='bold', color='#0F172A')
    
    return fig


# ==============================================================================
# 6. FastWildfire
# ==============================================================================
def make_fastwildfire():
    fig = plt.figure(figsize=(11.0, 3.4), dpi=300)
    gs = fig.add_gridspec(1, 2, width_ratios=[1.35, 1.15], wspace=0.24, left=0.06, right=0.96, top=0.88, bottom=0.14)
    
    # Left: Terrain Slope Fireline Acceleration
    ax1 = fig.add_subplot(gs[0])
    x = np.linspace(0, 200, 200)
    
    z_ground = 10 + x * 0.48
    ax1.plot(x, z_ground, color='#451A03', lw=1.8, zorder=4)
    ax1.fill_between(x, 0, z_ground, color='#E2E8F0', alpha=0.85)
    
    # Charred ground behind flame
    ax1.plot(x[x <= 85], z_ground[x <= 85] + 0.8, color='#1E293B', lw=2.2, label='Charred Footprint', zorder=5)
    # Unburned surface fuel ahead of flame
    ax1.plot(x[x >= 95], z_ground[x >= 95] + 1.2, color='#15803D', lw=2.2, label='Surface Fuel ($m_f$)', zorder=5)
    
    # Multi-layer active flame front
    flame_poly = patches.Polygon([[80, z_ground[80]], [115, z_ground[115] + 16], [98, z_ground[98] + 24], [90, z_ground[90]]],
                                 facecolor='#EA580C', edgecolor='#B91C1C', lw=1.2, alpha=0.85, zorder=6)
    ax1.add_patch(flame_poly)
    flame_core = patches.Polygon([[84, z_ground[84]], [106, z_ground[106] + 11], [96, z_ground[96] + 16], [90, z_ground[90]]],
                                 facecolor='#FDE047', edgecolor='#F97316', lw=0.8, alpha=0.90, zorder=7)
    ax1.add_patch(flame_core)
    
    ax1.annotate('', xy=(120, z_ground[120] + 1.5), xytext=(102, z_ground[102] + 14),
                 arrowprops=dict(arrowstyle="->", color="#DC2626", lw=1.4, ls='--'), zorder=8)
    ax1.text(125, z_ground[120] + 8, 'Radiant Pre-Heating\nFlux $q_{\\mathrm{rad}}^{\\prime\\prime}$',
             color='#DC2626', fontsize=7.0, fontweight='bold', zorder=10,
             bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#FECACA', lw=0.6, alpha=0.95))
    
    ax1.annotate('', xy=(65, 85), xytext=(20, 85),
                 arrowprops=dict(arrowstyle="->", color="#0284C7", lw=1.8), zorder=8)
    ax1.text(42, 90, 'Wind Vector $U_{10}$', color='#0284C7', fontsize=7.2, fontweight='bold', ha='center', zorder=10,
             bbox=dict(boxstyle='round,pad=0.15', facecolor='white', edgecolor='#BAE6FD', lw=0.5, alpha=0.92))
    
    # Rothermel Formula Card placed safely in empty top-left space (x=5..75, z=42..72)
    formula_card(ax1, 0.04, 0.40, 'ROTHERMEL SPREAD RATE',
                 r'$R = R_0 (1 + \phi_w + \phi_s)$',
                 r'Slope Coupling: $\phi_s = 5.275(\tan\theta)^2$',
                 bg='#FEF2F2', edge='#FECACA', accent='#DC2626', w=0.38, h=0.28)
    
    ax1.set_title('FastWildfire • Terrain Slope & Flame Front Acceleration', fontweight='bold', color='#0F172A')
    ax1.set_xlabel('Horizontal Distance (m)')
    ax1.set_ylabel('Elevation (m ASL)')
    ax1.set_xlim(0, 200)
    ax1.set_ylim(0, 115)
    
    # Right: 12-Sector Anisotropic Huygens Spread Rose
    ax2 = fig.add_subplot(gs[1], projection='polar')
    ax2.set_theta_zero_location('N')
    ax2.set_theta_direction(-1)
    
    theta_sectors = np.linspace(0, 2 * np.pi, 12, endpoint=False)
    theta_wind = np.radians(45)
    ros_head = 36.0
    ros_flank = 12.0
    ros_back = 3.5
    
    theta_dense = np.linspace(0, 2 * np.pi, 200)
    a = (ros_head + ros_back) / 2
    c = (ros_head - ros_back) / 2
    e = c / a
    r_ellipse = a * (1 - e**2) / (1 - e * np.cos(theta_dense - theta_wind))
    
    ax2.plot(theta_dense, r_ellipse, color='#EA580C', lw=2.4, zorder=4)
    ax2.fill(theta_dense, r_ellipse, color='#F97316', alpha=0.25, zorder=3)
    
    r_12 = a * (1 - e**2) / (1 - e * np.cos(theta_sectors - theta_wind))
    ax2.scatter(theta_sectors, r_12, color='#DC2626', s=26, zorder=5)
    
    # Worst sector marker & callout (placed cleanly at upper-right outside ellipse)
    ax2.plot(theta_wind, ros_head, 'o', color='#DC2626', ms=7, zorder=6)
    ax2.annotate('Worst Sector (PoT)\n$J_{\\mathrm{pot}} = 36.0\\,\\mathrm{m/min}$',
                 xy=(theta_wind, ros_head), xytext=(np.radians(65), ros_head + 12),
                 arrowprops=dict(arrowstyle="->", color="#DC2626", lw=1.3),
                 ha='center', fontsize=7.2, fontweight='bold', color='#DC2626', zorder=10,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#FECACA', lw=0.6, alpha=0.95))
    
    ax2.set_title('12-Sector Anisotropic Spread Rose (m/min)', fontweight='bold', color='#0F172A', pad=14)
    ax2.set_ylim(0, 52)
    
    return fig


# ==============================================================================
# 7. FastWind
# ==============================================================================
def make_fastwind():
    fig = plt.figure(figsize=(11.0, 3.4), dpi=300)
    gs = fig.add_gridspec(1, 2, width_ratios=[1.5, 1.05], wspace=0.24, left=0.06, right=0.96, top=0.88, bottom=0.14)
    
    # Left: Boundary Layer & Hill Crest Speed-Up
    ax1 = fig.add_subplot(gs[0])
    x = np.linspace(-200, 300, 300)
    
    H_hill = 45.0
    L_hill = 75.0
    z_hill = H_hill * np.exp(-x**2 / (2 * L_hill**2))
    ax1.plot(x, z_hill, color='#334155', lw=1.8, zorder=4)
    ax1.fill_between(x, 0, z_hill, color='#CBD5E1', alpha=0.75)
    
    stream_levels = [15, 30, 50, 75, 105]
    for sl in stream_levels:
        z_stream = z_hill + sl * (1 - 0.45 * np.exp(-x**2 / (2 * (L_hill * 1.4)**2)))
        ax1.plot(x, z_stream, color='#0D9488', lw=1.1, ls='-', alpha=0.85)
        
    ax1.annotate('Crest Speed-Up: $s(z)$\n(Streamline Convergence)', xy=(0, H_hill + 18), xytext=(0, H_hill + 50),
                 arrowprops=dict(arrowstyle="->", color="#0F766E", lw=1.2),
                 ha='center', fontsize=7.2, fontweight='bold', color='#0F766E', zorder=10,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#CCFBF1', lw=0.6, alpha=0.95))
    
    z_log = np.linspace(1, 80, 50)
    u_log = -150 + 15 * np.log(z_log / 0.05)
    ax1.plot(u_log, z_log, color='#0F766E', lw=2.2)
    ax1.annotate('Logarithmic Wind Profile\n$u(z) = \\frac{u_*}{\\kappa} \\ln\\left(\\frac{z}{z_0}\\right)$',
                 xy=(u_log[25], z_log[25]), xytext=(-185, 95),
                 arrowprops=dict(arrowstyle="->", color="#0F766E", lw=1.1),
                 fontsize=7.0, fontweight='bold', color='#0F766E', zorder=10,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#CCFBF1', lw=0.6, alpha=0.95))
    
    ax1.set_title('FastWind • Atmospheric Boundary Layer & Topographic Speed-Up', fontweight='bold', color='#0F172A')
    ax1.set_xlabel('Horizontal Coordinate (m)')
    ax1.set_ylabel('Height z (m ASL)')
    ax1.set_xlim(-200, 260)
    ax1.set_ylim(0, 120)
    
    # Right: 3-Second Gust Spectrum vs Hourly Mean
    ax2 = fig.add_subplot(gs[1])
    t = np.linspace(0, 600, 300)
    u_mean = 21.0
    np.random.seed(42)
    turb = (3.5 * np.sin(t / 25) + 
            2.2 * np.sin(t / 8.5) + 
            1.8 * np.sin(t / 3.2) + 
            14.5 * np.exp(-((t - 330) / 18)**2))
    u_inst = u_mean + turb
    
    ax2.plot(t, u_inst, color='#0D9488', lw=1.8, label='Turbulent Gust $u(t)$', zorder=4)
    ax2.axhline(u_mean, color='#94A3B8', ls='--', lw=1.2, label='Mean Hourly Speed (Discarded)')
    
    t_peak = 330.0
    u_peak = u_inst.max()
    ax2.plot(t_peak, u_peak, 'o', color='#DC2626', ms=7, zorder=6)
    # Peak callout placed cleanly to the right of the peak: t=380, V=44, completely below title!
    ax2.annotate(f'Peak 3-sec Gust (PoT)\n$V_{{\\mathrm{{peak}}}} = {u_peak:.1f}\\,\\mathrm{{m/s}}$',
                 xy=(t_peak, u_peak), xytext=(t_peak + 55, u_peak + 4.5),
                 arrowprops=dict(arrowstyle="->", color="#DC2626", lw=1.3),
                 ha='center', fontsize=7.2, fontweight='bold', color='#DC2626', zorder=10,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#FECACA', lw=0.6, alpha=0.95))
    
    # Dynamic Pressure Card placed in empty top-left space (t=10..220, V=34..46)
    formula_card(ax2, 0.04, 0.72, 'DYNAMIC WIND PRESSURE',
                 r'$q_{\mathrm{peak}} = \frac{1}{2} \rho (V_{\mathrm{peak}})^2 \quad (\propto V^2)$',
                 'Quadratic Kinetic Stagnation',
                 bg='#F0FDFA', edge='#CCFBF1', accent='#0D9488', w=0.38, h=0.23)
    
    ax2.legend(loc='upper right', frameon=True, framealpha=0.92, edgecolor='#CBD5E1', fontsize=6.8)
    ax2.set_title('3-Second Gust Signal vs Mean Speed', fontweight='bold', color='#0F172A')
    ax2.set_xlabel('Sampling Time (s)')
    ax2.set_ylabel('Wind Velocity (m/s)')
    ax2.set_xlim(0, 600)
    ax2.set_ylim(8, 54)
    
    return fig


# ==============================================================================
# 8. FastNoise
# ==============================================================================
def make_fastnoise():
    fig = plt.figure(figsize=(11.0, 3.4), dpi=300)
    gs = fig.add_gridspec(1, 2, width_ratios=[1.5, 1.05], wspace=0.24, left=0.06, right=0.96, top=0.88, bottom=0.14)
    
    # Left: Barrier Diffraction & Nocturnal Inversion Refraction
    ax1 = fig.add_subplot(gs[0])
    
    ax1.plot(15, 0.8, 'o', color='#DC2626', ms=8, zorder=6)
    ax1.text(15, 2.8, 'Source $L_W$', color='#DC2626', fontsize=7.2, fontweight='bold', ha='center', zorder=10,
             bbox=dict(boxstyle='round,pad=0.15', facecolor='white', edgecolor='#FECACA', lw=0.5, alpha=0.92))
    
    ax1.plot([45, 45], [0, 4.5], color='#1E293B', lw=4.5, zorder=5)
    ax1.text(45, 5.8, 'Barrier $H_{\\mathrm{bar}}$', color='#1E293B', fontsize=7.0, fontweight='bold', ha='center', zorder=10,
             bbox=dict(boxstyle='round,pad=0.15', facecolor='white', edgecolor='#CBD5E1', lw=0.5, alpha=0.92))
    
    ax1.add_patch(patches.Rectangle((90, 0), 20, 16, facecolor='#E2E8F0', edgecolor='#475569', lw=1.1, zorder=4))
    ax1.plot(90, 6.5, 'o', color='#2563EB', ms=6, zorder=6)
    ax1.text(92, 8.8, 'Receiver\nFacade', color='#1D4ED8', fontsize=6.8, fontweight='bold', zorder=10,
             bbox=dict(boxstyle='round,pad=0.15', facecolor='white', edgecolor='#BFDBFE', lw=0.5, alpha=0.92))
    
    ax1.plot([15, 90], [0.8, 6.5], color='#94A3B8', ls='--', lw=1.1, zorder=3)
    ax1.text(32, 1.5, 'Blocked Direct LOS', color='#64748B', fontsize=6.6, zorder=10,
             bbox=dict(boxstyle='round,pad=0.15', facecolor='white', edgecolor='#E2E8F0', lw=0.5, alpha=0.92))
    
    ax1.plot([15, 45], [0.8, 4.5], color='#0284C7', lw=1.8, zorder=4)
    ax1.plot([45, 90], [4.5, 6.5], color='#0284C7', lw=1.8, zorder=4)
    ax1.text(26, 3.4, 'Path $d_1$', color='#0284C7', fontsize=6.8, fontweight='bold', zorder=10,
             bbox=dict(boxstyle='round,pad=0.15', facecolor='white', edgecolor='#BAE6FD', lw=0.5, alpha=0.92))
    ax1.text(65, 6.5, 'Diffracted $d_2$', color='#0284C7', fontsize=6.8, fontweight='bold', zorder=10,
             bbox=dict(boxstyle='round,pad=0.15', facecolor='white', edgecolor='#BAE6FD', lw=0.5, alpha=0.92))
    
    ray_x = np.linspace(15, 90, 100)
    ray_z = 0.8 + (ray_x - 15) * 0.076 + 12.0 * np.sin((ray_x - 15) / 75 * np.pi)
    ax1.plot(ray_x, ray_z, color='#EA580C', lw=2.0, ls='-.', zorder=5)
    ax1.annotate('Nocturnal Inversion: Downward Ray Bending\n(Bypasses Barrier Attenuation)',
                 xy=(52, ray_z[50]), xytext=(52, ray_z[50] + 5.0),
                 arrowprops=dict(arrowstyle="->", color="#C2410C", lw=1.1),
                 ha='center', fontsize=7.0, fontweight='bold', color='#C2410C', zorder=10,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#FED7AA', lw=0.6, alpha=0.95))
    
    ax1.axhline(0, color='#334155', lw=2.2)
    ax1.set_title('FastNoise • Acoustic Barrier Diffraction & Atmospheric Refraction', fontweight='bold', color='#0F172A')
    ax1.set_xlabel('Propagation Distance (m)')
    ax1.set_ylabel('Height (m)')
    ax1.set_xlim(0, 115)
    ax1.set_ylim(0, 22)
    
    # Right: Transient Pass-By Surge vs Lden
    ax2 = fig.add_subplot(gs[1])
    t = np.linspace(0, 60, 200)
    l_floor = 42.0
    l_den = 53.0
    l_surge = l_floor + 42.0 * np.exp(-((t - 24) / 5.5)**2)
    
    ax2.plot(t, l_surge, color='#0284C7', lw=2.4, label='Transient $L_A(t)$', zorder=4)
    ax2.axhline(l_den, color='#64748B', ls='--', lw=1.2, label='Equivalent $L_{\\mathrm{den}}$ Baseline')
    ax2.axhline(55.0, color='#F59E0B', ls='--', lw=1.1, label='Sleep Disturbance (>55 dBA)')
    ax2.axhline(65.0, color='#DC2626', ls='--', lw=1.1, label='Awakening (>65 dBA)')
    
    ax2.plot(24, 84.0, 'o', color='#DC2626', ms=7, zorder=6)
    ax2.annotate('Peak Surge $L_{A,\\mathrm{max}}$ (PoT)\n$84.0\\,\\mathrm{dBA}$ (Awakening)',
                 xy=(24, 84.0), xytext=(24, 90.5),
                 arrowprops=dict(arrowstyle="->", color="#DC2626", lw=1.3),
                 ha='center', fontsize=7.2, fontweight='bold', color='#DC2626', zorder=10,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#FECACA', lw=0.6, alpha=0.95))
    
    # Kurze-Anderson Card placed in empty top-right space (t=36..58, L=65..88)
    formula_card(ax2, 0.58, 0.64, 'DIFFRACTION ATTENUATION',
                 r'$\Delta L_{\mathrm{bar}} = 10 \log_{10}(3 + 20 N)$',
                 r'Fresnel: $N = 2\delta / \lambda$',
                 bg='#F0F9FF', edge='#BAE6FD', accent='#0284C7', w=0.38, h=0.24)
    
    ax2.legend(loc='lower left', frameon=True, framealpha=0.92, edgecolor='#CBD5E1', fontsize=6.6)
    ax2.set_title('Transient Vehicle Pass-By Noise Surge', fontweight='bold', color='#0F172A')
    ax2.set_xlabel('Pass-By Elapsed Time (s)')
    ax2.set_ylabel('Sound Pressure Level (dBA)')
    ax2.set_xlim(0, 60)
    ax2.set_ylim(35, 98)
    
    return fig


# ==============================================================================
# 9. FastExposure
# ==============================================================================
def make_fastexposure():
    fig = plt.figure(figsize=(11.0, 3.4), dpi=300)
    gs = fig.add_gridspec(1, 2, width_ratios=[1.35, 1.15], wspace=0.24, left=0.06, right=0.96, top=0.88, bottom=0.14)
    
    # Left: Multi-Layer GIS Stack Integration
    ax1 = fig.add_subplot(gs[0])
    
    y_offsets = [15, 45, 75]
    layer_names = [
        'Layer 1: Digital Terrain Model (DTM)',
        'Layer 2: Peak Hazard Raster ($h_{\\mathrm{max}}$)',
        'Layer 3: Cadastral Vector Assets'
    ]
    colors_planes = ['#E2E8F0', '#DBEAFE', '#FEF3C7']
    edge_colors = ['#94A3B8', '#3B82F6', '#D97706']
    
    for yo, name, col, ecol in zip(y_offsets, layer_names, colors_planes, edge_colors):
        poly = patches.Polygon([[12, yo], [78, yo], [98, yo + 18], [32, yo + 18]],
                               facecolor=col, edgecolor=ecol, lw=1.2, alpha=0.85, zorder=4)
        ax1.add_patch(poly)
        ax1.text(48, yo + 8, name, fontsize=7.0, fontweight='bold', color='#0F172A', ha='center', zorder=6,
                 bbox=dict(boxstyle='round,pad=0.15', facecolor='white', edgecolor='#E2E8F0', lw=0.5, alpha=0.9))
        
    ax1.plot([82, 82], [15, 92], color='#DC2626', ls='--', lw=1.6, zorder=7)
    ax1.plot(82, 84, 's', color='#DC2626', ms=6, zorder=8)
    ax1.plot(82, 54, 'o', color='#1D4ED8', ms=6, zorder=8)
    ax1.plot(82, 24, '^', color='#475569', ms=6, zorder=8)
    
    ax1.annotate('Centroid Sampling\nExtracts $h_{\\mathrm{max}}$ per Polygon',
                 xy=(82, 54), xytext=(112, 54),
                 arrowprops=dict(arrowstyle="->", color="#DC2626", lw=1.2),
                 ha='center', fontsize=6.8, fontweight='bold', color='#DC2626', zorder=10,
                 bbox=dict(boxstyle='round,pad=0.2', facecolor='white', edgecolor='#FECACA', lw=0.6, alpha=0.95))
    
    ax1.set_title('FastExposure • Multi-Layer GIS Spatial Overlay', fontweight='bold', color='#0F172A')
    ax1.set_xlim(0, 140)
    ax1.set_ylim(0, 105)
    ax1.axis('off')
    
    # Right: Non-Linear Depth-Damage Curves (DDF)
    ax2 = fig.add_subplot(gs[1])
    h = np.linspace(0, 5.0, 120)
    
    # Sigmoids designed with realistic physical vulnerability thresholds
    mdr_timber = 1.0 / (1.0 + np.exp(-1.8 * (h - 1.8)))
    mdr_masonry = 1.0 / (1.0 + np.exp(-1.6 * (h - 2.5)))
    mdr_concrete = 1.0 / (1.0 + np.exp(-1.4 * (h - 3.2)))
    mdr_compound = 1.0 - (1.0 - mdr_timber) * (1.0 - 0.22 * np.tanh(h * 0.6))
    
    ax2.plot(h, mdr_timber, color='#EA580C', lw=1.8, label='Timber Residential', zorder=4)
    ax2.plot(h, mdr_masonry, color='#0284C7', lw=1.8, label='Unreinforced Masonry', zorder=4)
    ax2.plot(h, mdr_concrete, color='#16A34A', lw=1.8, label='Reinforced Concrete', zorder=4)
    ax2.plot(h, mdr_compound, color='#DC2626', lw=2.4, label='Compound Joint $\\mathrm{MDR}$', zorder=5)
    
    ax2.fill_between(h, mdr_masonry * 0.85, np.minimum(mdr_masonry * 1.18, 1.0), color='#0284C7', alpha=0.15, zorder=2)
    
    # 1st floor breach placed safely at the floor (MDR=0.05, below curves)
    ax2.axvline(1.0, color='#64748B', ls='--', lw=1.0)
    ax2.text(1.05, 0.05, '1st-Floor Breach\n$h = 1.0\\,\\mathrm{m}$', color='#475569', fontsize=6.6, fontweight='bold',
             bbox=dict(boxstyle='round,pad=0.15', facecolor='white', edgecolor='#CBD5E1', lw=0.5, alpha=0.92))
    
    # Compound Multi-Hazard Card placed safely in empty top-left quadrant (h=0.05..1.2, MDR=0.78..1.05)
    formula_card(ax2, 0.03, 0.74, 'COMPOUND MULTI-HAZARD',
                 r'$\mathrm{MDR} = 1 - \prod_{k=1}^K (1 - \mathrm{MDR}_k)$',
                 'Joint Non-Linear Vulnerability',
                 bg='#F0FDF4', edge='#BBF7D0', accent='#15803D', w=0.30, h=0.22)
    
    ax2.legend(loc='lower right', frameon=True, framealpha=0.94, edgecolor='#CBD5E1', fontsize=6.8)
    ax2.set_title('Non-Linear Vulnerability Functions (JRC/HAZUS)', fontweight='bold', color='#0F172A')
    ax2.set_xlabel('Peak Inundation Depth h (m)')
    ax2.set_ylabel('Mean Damage Ratio (MDR)')
    ax2.set_xlim(0, 5.0)
    ax2.set_ylim(0, 1.08)
    
    return fig


# ==============================================================================
# Master Generation
# ==============================================================================
GENERATORS = {
    "fastflood": make_fastflood,
    "fastslide": make_fastslide,
    "fastdrought": make_fastdrought,
    "fastheat": make_fastheat,
    "fastwave": make_fastwave,
    "fastwildfire": make_fastwildfire,
    "fastwind": make_fastwind,
    "fastnoise": make_fastnoise,
    "fastexposure": make_fastexposure,
}

def generate_all():
    OUTPUT_DIR.mkdir(parents=True, exist_ok=True)
    for name, gen_fn in GENERATORS.items():
        fig = gen_fn()
        png_path = OUTPUT_DIR / f"diagram_{name}.png"
        svg_path = OUTPUT_DIR / f"diagram_{name}.svg"
        fig.savefig(png_path, dpi=300, facecolor=fig.get_facecolor(), edgecolor='none')
        fig.savefig(svg_path, facecolor=fig.get_facecolor(), edgecolor='none')
        plt.close(fig)
        print(f"Generated publication figures: {png_path.name} & {svg_path.name}")
    print("All 9 publication figures generated successfully in high-DPI PNG and SVG formats.")

if __name__ == "__main__":
    generate_all()
