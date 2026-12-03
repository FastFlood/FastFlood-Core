#!/usr/bin/env python3
"""
Scientific Publication Graphics Generator for FastHazard CLI Documentation.
Uses Matplotlib + NumPy to generate Nature/ASCE-grade engineering figures for all 9 models.
Redirects to generate_publication_figures.
"""

from generate_publication_figures import generate_all, GENERATORS

if __name__ == "__main__":
    generate_all()


OUTPUT_DIR = Path("documentation/image")

def txt(x, y, text, color="#0F172A", size="5.8", weight="normal", anchor="middle"):
    """Clean, unboxed floating text for clear areas."""
    return f'<text x="{x}" y="{y}" fill="{color}" font-family="Arial, sans-serif" font-size="{size}" font-weight="{weight}" text-anchor="{anchor}">{text}</text>'

def halo_txt(x, y, text, color="#0F172A", size="5.8", weight="normal", anchor="middle", pad_x=2.5, halo_bg="#FFFFFF", halo_op="0.92"):
    """Text with a soft, borderless white backing to cleanly mask out lines behind it without looking like a boxed sticker."""
    approx_w = len(text) * float(size) * 0.58 + (pad_x * 2)
    h = float(size) + 3.0
    if anchor == "middle":
        rx = x - (approx_w / 2.0)
    elif anchor == "end":
        rx = x - approx_w + pad_x
    else:  # start
        rx = x - pad_x
    ry = y - float(size) - 0.5
    return f"""<g>
      <rect x="{rx:.1f}" y="{ry:.1f}" width="{approx_w:.1f}" height="{h:.1f}" rx="1.2" fill="{halo_bg}" fill-opacity="{halo_op}" />
      <text x="{x}" y="{y}" fill="{color}" font-family="Arial, sans-serif" font-size="{size}" font-weight="{weight}" text-anchor="{anchor}">{text}</text>
    </g>"""

def badge(x, y, w, h, title, sub, val="", border="#CBD5E1", bg="#FFFFFF", accent="#1E40AF"):
    """Crisp technical callout box for equations and primary envelopes."""
    res = f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="2" fill="{bg}" stroke="{border}" stroke-width="0.7" />\n'
    if accent:
        res += f'<line x1="{x}" y1="{y}" x2="{x}" y2="{y+h}" stroke="{accent}" stroke-width="2.5" />\n'
    mid_x = x + (w / 2.0)
    if val:
        res += f'<text x="{mid_x}" y="{y+8.5}" fill="#0F172A" font-family="Arial, sans-serif" font-size="5.2" font-weight="bold" text-anchor="middle">{title}</text>\n'
        res += f'<text x="{mid_x}" y="{y+17.5}" fill="{accent}" font-family="Arial, sans-serif" font-size="5.6" font-weight="bold" text-anchor="middle">{val}</text>\n'
        if sub:
            res += f'<text x="{mid_x}" y="{y+23.5}" fill="#64748B" font-family="Arial, sans-serif" font-size="4.5" text-anchor="middle">{sub}</text>\n'
    else:
        res += f'<text x="{mid_x}" y="{y+10.5}" fill="#0F172A" font-family="Arial, sans-serif" font-size="5.2" font-weight="bold" text-anchor="middle">{title}</text>\n'
        if sub:
            res += f'<text x="{mid_x}" y="{y+19.5}" fill="{accent}" font-family="Arial, sans-serif" font-size="4.6" text-anchor="middle">{sub}</text>\n'
    return res


def generate_fastflood_svg() -> str:
    """Rich, publication-quality catchment landscape cross-section with integrated hydrodynamic storage reservoirs and flux arrows."""
    return f"""<svg xmlns="http://www.w3.org/2000/svg" width="600" height="135" viewBox="0 0 600 135">
  <defs>
    <linearGradient id="ffSky" x1="0%" y1="0%" x2="0%" y2="100%">
      <stop offset="0%" stop-color="#F8FAFC" />
      <stop offset="100%" stop-color="#EFF6FF" />
    </linearGradient>
    <linearGradient id="ffHill" x1="0%" y1="0%" x2="0%" y2="100%">
      <stop offset="0%" stop-color="#D1FAE5" />
      <stop offset="25%" stop-color="#A7F3D0" />
      <stop offset="100%" stop-color="#15803D" />
    </linearGradient>
    <linearGradient id="ffSoil" x1="0%" y1="0%" x2="0%" y2="100%">
      <stop offset="0%" stop-color="#FEF3C7" />
      <stop offset="100%" stop-color="#B45309" />
    </linearGradient>
    <marker id="arrF" viewBox="0 0 10 10" refX="6" refY="5" markerWidth="5" markerHeight="5" orient="auto-start-reverse">
      <path d="M 0 1.5 L 7 5 L 0 8.5 z" fill="#1E40AF" />
    </marker>
    <marker id="arrD" viewBox="0 0 10 10" refX="6" refY="5" markerWidth="5" markerHeight="5" orient="auto-start-reverse">
      <path d="M 0 1.5 L 7 5 L 0 8.5 z" fill="#B45309" />
    </marker>
  </defs>

  <!-- Frame -->
  <rect x="1" y="1" width="598" height="133" rx="3" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="1" />
  
  <!-- Header Bar -->
  <rect x="1" y="1" width="598" height="20" fill="#F8FAFC" stroke="#CBD5E1" stroke-width="0.8" />
  <rect x="8" y="5.5" width="3" height="9" fill="#1E40AF" />
  <text x="16" y="13.5" fill="#0F172A" font-family="Arial, sans-serif" font-size="8.2" font-weight="bold">FastFlood • Catchment Hydrodynamics, Storage Reservoirs &amp; Overland Inundation Fluxes</text>
  <rect x="430" y="3.5" width="162" height="13" rx="2" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="0.7" />
  <text x="511" y="12.5" fill="#1E40AF" font-family="Arial, sans-serif" font-size="6.2" font-weight="bold" text-anchor="middle">PHYSICAL CATCHMENT • 2D SWE</text>

  <!-- Left: Visual Physical Catchment Cross-Section (Width 370) -->
  <g transform="translate(10, 24)">
    <rect x="0" y="0" width="370" height="101" rx="2" fill="url(#ffSky)" stroke="#CBD5E1" stroke-width="0.8" />

    <!-- Storm Rain Cloud with Hyetograph Pulse P(t) -->
    <path d="M 20 22 C 18 14, 32 10, 42 14 C 50 9, 65 12, 68 19 C 76 19, 78 26, 72 31 C 68 34, 20 34, 20 22 Z" fill="#94A3B8" stroke="#475569" stroke-width="0.8" />
    <line x1="28" y1="36" x2="28" y2="48" stroke="#1E40AF" stroke-width="1.2" stroke-dasharray="2,2" marker-end="url(#arrF)" />
    <line x1="42" y1="36" x2="42" y2="48" stroke="#1E40AF" stroke-width="1.2" stroke-dasharray="2,2" marker-end="url(#arrF)" />
    <line x1="56" y1="36" x2="56" y2="48" stroke="#1E40AF" stroke-width="1.2" stroke-dasharray="2,2" marker-end="url(#arrF)" />
    {txt(45, 9, "Rain Pulse P(t)", color="#1E40AF", size="5.4", weight="bold")}

    <!-- Mountain Slope & Subsurface Soil Strata -->
    <path d="M 0 101 L 0 55 Q 70 55 120 70 Q 180 85 240 85 L 260 92 L 280 92 L 290 85 L 370 85 L 370 101 Z" fill="url(#ffSoil)" stroke="#78350F" stroke-width="0.8" />
    <path d="M 0 55 Q 70 55 120 70 Q 180 85 240 85 L 260 85 L 260 92 L 280 92 L 280 85 L 370 85 L 370 88 L 290 88 L 280 94 L 260 94 L 240 88 Q 180 88 120 73 Q 70 58 0 58 Z" fill="url(#ffHill)" />

    <!-- Depression Storage Puddle on Slope -->
    <ellipse cx="85" cy="62" rx="14" ry="3.5" fill="#38BDF8" fill-opacity="0.8" stroke="#0284C7" stroke-width="0.8" />
    {halo_txt(85, 53, "Depression Storage Sdep", color="#0369A1", size="5.0", weight="bold")}

    <!-- Dynamic Infiltration Arrow Down into Soil -->
    <line x1="85" y1="66" x2="85" y2="79" stroke="#B45309" stroke-width="1.4" marker-end="url(#arrD)" />
    {halo_txt(85, 91, "f(t) Infiltration", color="#78350F", size="4.8", weight="bold")}

    <!-- Vadose Zone Label -->
    {halo_txt(38, 86, "Vadose θ(z)", color="#78350F", size="5.0")}

    <!-- 2D Overland Flow Layer (Dynamic Water Surface) -->
    <path d="M 98 63 Q 140 70 190 82 Q 220 84 240 84" fill="none" stroke="#2563EB" stroke-width="2.8" />
    <line x1="140" y1="73" x2="165" y2="78" stroke="#1D4ED8" stroke-width="1.6" marker-end="url(#arrF)" />
    {halo_txt(152, 66, "Runoff q_surf = h·u", color="#1E40AF", size="5.2", weight="bold")}
    {halo_txt(152, 88, "2D Overland SWE (h)", color="#1D4ED8", size="5.0")}

    <!-- Stream Channel Bed (x=260 to 280) with Water -->
    <polygon points="260,85 263,92 277,92 280,85" fill="#1D4ED8" stroke="#1E40AF" stroke-width="0.8" />
    {halo_txt(270, 80, "1D Stream A", color="#0369A1", size="4.8", weight="bold")}
    <path d="M 252 83 Q 260 76 268 83" fill="none" stroke="#0284C7" stroke-width="1.3" marker-end="url(#arrF)" />
    {halo_txt(270, 66, "q_weir", color="#0284C7", size="4.6", weight="bold")}

    <!-- Urban Floodplain: Realistic Slate Buildings Inundated with Water -->
    <rect x="280" y="81" width="90" height="4" fill="#60A5FA" fill-opacity="0.8" stroke="#2563EB" stroke-width="0.6" />
    
    <!-- Building 1 -->
    <rect x="300" y="65" width="22" height="20" fill="#CBD5E1" stroke="#334155" stroke-width="0.8" />
    <polygon points="300,65 311,57 322,65" fill="#64748B" stroke="#334155" stroke-width="0.7" />
    <rect x="304" y="69" width="4" height="5" fill="#F8FAFC" />
    <rect x="314" y="69" width="4" height="5" fill="#F8FAFC" />
    
    <!-- Building 2 -->
    <rect x="335" y="60" width="26" height="25" fill="#CBD5E1" stroke="#334155" stroke-width="0.8" />
    <polygon points="335,60 348,51 361,60" fill="#64748B" stroke="#334155" stroke-width="0.7" />
    <rect x="340" y="65" width="5" height="6" fill="#F8FAFC" />
    <rect x="350" y="65" width="5" height="6" fill="#F8FAFC" />

    <!-- Inundation Depth Gauge h_max on Building Facade with Clear Direct Label -->
    <line x1="295" y1="85" x2="295" y2="74" stroke="#DC2626" stroke-width="1.6" />
    <line x1="293" y1="85" x2="297" y2="85" stroke="#DC2626" stroke-width="1.6" />
    <line x1="293" y1="74" x2="297" y2="74" stroke="#DC2626" stroke-width="1.6" />
    {halo_txt(292, 71, "Peak Depth h_max (PoT)", color="#DC2626", size="5.0", weight="bold", anchor="end")}
  </g>

  <!-- Right: Transient Flood Hydrograph (Width 200) -->
  <g transform="translate(390, 24)">
    <rect x="0" y="0" width="200" height="101" rx="2" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="0.8" />
    <text x="100" y="11" fill="#0F172A" font-family="Arial, sans-serif" font-size="6.5" font-weight="bold" text-anchor="middle">TRANSIENT HYDROGRAPH &amp; FLUX</text>

    <!-- Axes -->
    <line x1="22" y1="84" x2="190" y2="84" stroke="#64748B" stroke-width="0.8" />
    <line x1="22" y1="18" x2="22" y2="84" stroke="#64748B" stroke-width="0.8" />
    {txt(182, 91, "Time (min)", color="#64748B", size="5.2")}
    {txt(18, 22, "Q (m³/s)", color="#64748B", size="5.2", anchor="end")}

    <!-- Steady-State Baseflow (Discarded) -->
    <line x1="22" y1="72" x2="190" y2="72" stroke="#94A3B8" stroke-width="0.8" stroke-dasharray="2,2" />
    {txt(26, 69, "Baseflow (Steady-State)", color="#64748B", size="4.8", anchor="start")}

    <!-- Outflow Callout Box placed in open upper-right quadrant above falling limb -->
    {badge(126, 22, 68, 25, "OUTFLOW FLUX", "Peak hydrograph rate", "Q_peak = v_max · A", border="#BFDBFE", bg="#F8FAFC", accent="#1E40AF")}

    <!-- Dynamic Hydrograph Curve Q(t) peaking at x=95 -->
    <path d="M 22 72 Q 50 72 70 54 Q 85 32 95 32 Q 112 32 130 54 Q 155 70 190 72" fill="none" stroke="#2563EB" stroke-width="2.0" />
    <path d="M 22 72 Q 50 72 70 54 Q 85 32 95 32 Q 112 32 130 54 Q 155 70 190 72 Z" fill="#3B82F6" fill-opacity="0.15" />

    <!-- Flash Peak Point (PoT) positioned cleanly with zero collision -->
    <circle cx="95" cy="32" r="3.2" fill="#DC2626" stroke="#FFFFFF" stroke-width="1.2" />
    {halo_txt(95, 24, "Flash Peak Q_peak (PoT)", color="#DC2626", size="5.4", weight="bold")}
  </g>
</svg>"""


def generate_fastslide_svg() -> str:
    """Authentic geotechnical slope failure cross-section with crown scarp, slip arc, bedrock hatching, and pore-pressure jack-up."""
    return f"""<svg xmlns="http://www.w3.org/2000/svg" width="600" height="135" viewBox="0 0 600 135">
  <defs>
    <linearGradient id="slBedrock" x1="0%" y1="0%" x2="0%" y2="100%">
      <stop offset="0%" stop-color="#94A3B8" />
      <stop offset="100%" stop-color="#475569" />
    </linearGradient>
    <linearGradient id="slSoil" x1="0%" y1="0%" x2="0%" y2="100%">
      <stop offset="0%" stop-color="#FEF3C7" />
      <stop offset="100%" stop-color="#D97706" />
    </linearGradient>
    <marker id="arrS" viewBox="0 0 10 10" refX="6" refY="5" markerWidth="5" markerHeight="5" orient="auto-start-reverse">
      <path d="M 0 1.5 L 7 5 L 0 8.5 z" fill="#0284C7" />
    </marker>
    <marker id="arrRed" viewBox="0 0 10 10" refX="6" refY="5" markerWidth="5" markerHeight="5" orient="auto-start-reverse">
      <path d="M 0 1.5 L 7 5 L 0 8.5 z" fill="#DC2626" />
    </marker>
    <marker id="arrD" viewBox="0 0 10 10" refX="6" refY="5" markerWidth="5" markerHeight="5" orient="auto-start-reverse">
      <path d="M 0 1.5 L 7 5 L 0 8.5 z" fill="#B45309" />
    </marker>
  </defs>

  <rect x="1" y="1" width="598" height="133" rx="3" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="1" />
  
  <!-- Header Bar -->
  <rect x="1" y="1" width="598" height="20" fill="#F8FAFC" stroke="#CBD5E1" stroke-width="0.8" />
  <rect x="8" y="5.5" width="3" height="9" fill="#B45309" />
  <text x="16" y="13.5" fill="#0F172A" font-family="Arial, sans-serif" font-size="8.2" font-weight="bold">FastSlide • Geotechnical Slope Failure, Pore-Water Pressure Jack-Up &amp; Avalanche Runout</text>
  <rect x="440" y="3.5" width="152" height="13" rx="2" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="0.7" />
  <text x="516" y="12.5" fill="#B45309" font-family="Arial, sans-serif" font-size="6.2" font-weight="bold" text-anchor="middle">TRANSIENT FS &lt; 1.0 • VOELLMY</text>

  <!-- Left: Authentic Geotechnical Slope Failure Profile (Width 370) -->
  <g transform="translate(10, 24)">
    <rect x="0" y="0" width="370" height="101" rx="2" fill="#F8FAFC" stroke="#E2E8F0" stroke-width="0.8" />

    <!-- Impermeable Bedrock Layer (Geological Strata) -->
    <path d="M 0 95 L 80 95 L 180 75 L 260 48 L 370 28 L 370 101 L 0 101 Z" fill="url(#slBedrock)" stroke="#334155" stroke-width="1.0" />
    <line x1="120" y1="92" x2="135" y2="101" stroke="#64748B" stroke-width="0.7" />
    <line x1="150" y1="86" x2="165" y2="101" stroke="#64748B" stroke-width="0.7" />
    <line x1="190" y1="80" x2="205" y2="95" stroke="#64748B" stroke-width="0.7" />
    <line x1="230" y1="65" x2="245" y2="80" stroke="#64748B" stroke-width="0.7" />
    <line x1="280" y1="50" x2="295" y2="65" stroke="#64748B" stroke-width="0.7" />
    <line x1="320" y1="38" x2="335" y2="53" stroke="#64748B" stroke-width="0.7" />
    {txt(160, 93, "Impermeable Bedrock Foundation", color="#E2E8F0", size="5.2", weight="bold")}

    <!-- Colluvial Soil Mantle -->
    <path d="M 80 95 L 180 75 L 260 48 L 320 22 L 370 20 L 370 28 L 260 48 L 180 75 L 80 95 Z" fill="url(#slSoil)" />

    <!-- Crown Scarp & Tension Cracks at Mountain Crest -->
    <line x1="318" y1="15" x2="318" y2="28" stroke="#DC2626" stroke-width="1.8" />
    <line x1="326" y1="17" x2="326" y2="27" stroke="#DC2626" stroke-width="1.4" />
    {halo_txt(320, 12, "Crown Scarp Tension Cracks", color="#DC2626", size="5.0", weight="bold")}

    <!-- Curved Shear Slip Plane Arc (Failure Surface) -->
    <path d="M 318 28 Q 230 45 160 70 Q 120 85 100 95" fill="none" stroke="#DC2626" stroke-width="2.2" stroke-dasharray="3,2" />
    {halo_txt(248, 38, "Critical Shear Slip Surface (FS &lt; 1.0)", color="#DC2626", size="5.2", weight="bold")}

    <!-- Sliding Soil Wedge displacing downslope -->
    <polygon points="318,28 300,18 200,42 120,72 100,95 160,70 230,45" fill="#F59E0B" fill-opacity="0.32" stroke="#D97706" stroke-width="0.8" />
    <line x1="210" y1="42" x2="185" y2="52" stroke="#B45309" stroke-width="2.0" marker-end="url(#arrD)" />
    {halo_txt(200, 32, "Mobilized Wedge", color="#78350F", size="5.0", weight="bold")}

    <!-- Perched Water Table & Hydraulic Pore-Water Pressure Arrows -->
    <path d="M 100 95 Q 160 62 230 38 Q 280 25 318 25" fill="none" stroke="#0284C7" stroke-width="1.4" />
    <line x1="140" y1="78" x2="132" y2="65" stroke="#0284C7" stroke-width="1.6" marker-end="url(#arrS)" />
    <line x1="180" y1="64" x2="172" y2="51" stroke="#0284C7" stroke-width="1.6" marker-end="url(#arrS)" />
    <line x1="220" y1="50" x2="212" y2="37" stroke="#0284C7" stroke-width="1.6" marker-end="url(#arrS)" />
    <line x1="260" y1="38" x2="252" y2="25" stroke="#0284C7" stroke-width="1.6" marker-end="url(#arrS)" />
    {halo_txt(175, 58, "Pore-Water Jack-Up: uw = γw·hw", color="#0369A1", size="5.2", weight="bold")}

    <!-- Toe Breakout & Debris Flow Avalanche Runout Fan into Valley Floor -->
    <path d="M 100 95 Q 70 94 40 97 Q 15 99 0 99 L 0 95 L 80 95 Z" fill="#D97706" stroke="#92400E" stroke-width="0.9" />
    <line x1="75" y1="94" x2="35" y2="96" stroke="#DC2626" stroke-width="2.0" marker-end="url(#arrRed)" />
    {halo_txt(50, 88, "Debris Flow Runout Fan (Voellmy)", color="#991B1B", size="5.2", weight="bold")}

    <!-- Effective Stress Callout Box -->
    {badge(15, 12, 115, 30, "EFFECTIVE NORMAL STRESS", "Pore water cancels grain friction", "σ′ = σ − uw", border="#CBD5E1", bg="#FFFFFF", accent="#B45309")}
  </g>

  <!-- Right: Transient Factor of Safety Decay Graph (Width 200) -->
  <g transform="translate(390, 24)">
    <rect x="0" y="0" width="200" height="101" rx="2" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="0.8" />
    <text x="100" y="11" fill="#0F172A" font-family="Arial, sans-serif" font-size="6.5" font-weight="bold" text-anchor="middle">TRANSIENT FACTOR OF SAFETY (FS)</text>

    <!-- Axes -->
    <line x1="22" y1="84" x2="190" y2="84" stroke="#64748B" stroke-width="0.8" />
    <line x1="22" y1="18" x2="22" y2="84" stroke="#64748B" stroke-width="0.8" />
    {txt(182, 91, "Time (h)", color="#64748B", size="5.2")}
    {txt(18, 22, "FS", color="#64748B", size="5.2", anchor="end")}

    <!-- Safe Baseline FS = 1.5 -->
    <line x1="22" y1="36" x2="190" y2="36" stroke="#16A34A" stroke-width="0.8" stroke-dasharray="2,2" />
    {txt(26, 33, "Dry Stable Slope (FS &gt; 1.5)", color="#166534", size="5.0", anchor="start")}

    <!-- Critical Failure Threshold FS = 1.0 -->
    <line x1="22" y1="60" x2="190" y2="60" stroke="#DC2626" stroke-width="0.8" stroke-dasharray="2,2" />
    {txt(26, 57, "Critical Failure Limit (FS = 1.0)", color="#DC2626", size="5.0", anchor="start")}

    <!-- Dynamic FS Decay Curve -->
    <path d="M 22 36 Q 60 38 85 50 Q 105 60 125 76 Q 145 76 190 76" fill="none" stroke="#DC2626" stroke-width="1.8" />

    <!-- Rupture Trigger Point (PoT) positioned clearly above baseline and x-axis -->
    <circle cx="125" cy="76" r="3.2" fill="#DC2626" stroke="#FFFFFF" stroke-width="1.2" />
    {halo_txt(125, 68, "Slope Rupture (PoT)", color="#DC2626", size="5.4", weight="bold")}
  </g>
</svg>"""


def generate_fastheat_svg() -> str:
    """Includes 3D solar canyon ray-tracing, tree shading, SVF trapping, and the PET human thermal energy balance principle."""
    return f"""<svg xmlns="http://www.w3.org/2000/svg" width="600" height="135" viewBox="0 0 600 135">
  <defs>
    <marker id="arrH" viewBox="0 0 10 10" refX="6" refY="5" markerWidth="5" markerHeight="5" orient="auto-start-reverse">
      <path d="M 0 1.5 L 7 5 L 0 8.5 z" fill="#EA580C" />
    </marker>
    <marker id="arrB" viewBox="0 0 10 10" refX="6" refY="5" markerWidth="5" markerHeight="5" orient="auto-start-reverse">
      <path d="M 0 1.5 L 7 5 L 0 8.5 z" fill="#0284C7" />
    </marker>
    <marker id="arrG" viewBox="0 0 10 10" refX="6" refY="5" markerWidth="5" markerHeight="5" orient="auto-start-reverse">
      <path d="M 0 1.5 L 7 5 L 0 8.5 z" fill="#16A34A" />
    </marker>
  </defs>

  <rect x="1" y="1" width="598" height="133" rx="3" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="1" />
  
  <rect x="1" y="1" width="598" height="20" fill="#F8FAFC" stroke="#CBD5E1" stroke-width="0.8" />
  <rect x="8" y="5.5" width="3" height="9" fill="#DC2626" />
  <text x="16" y="13.5" fill="#0F172A" font-family="Arial, sans-serif" font-size="8.2" font-weight="bold">FastHeat • 3D Solar Ray-Tracing, Canyon Microclimate &amp; PET Human Thermal Energy Balance</text>
  <rect x="440" y="3.5" width="152" height="13" rx="2" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="0.7" />
  <text x="516" y="12.5" fill="#B91C1C" font-family="Arial, sans-serif" font-size="6.2" font-weight="bold" text-anchor="middle">PET PRINCIPLE • UTCI PEAK</text>

  <!-- Left: 3D Urban Radiation Balance & Street Canyon (Width 315) -->
  <g transform="translate(10, 24)">
    <rect x="0" y="0" width="315" height="101" rx="2" fill="#F8FAFC" stroke="#E2E8F0" stroke-width="0.8" />

    <!-- Sun Position with Angular Direct Beam -->
    <circle cx="45" cy="18" r="7" fill="#FDE047" stroke="#EA580C" stroke-width="1" />
    <line x1="45" y1="8" x2="45" y2="4" stroke="#EA580C" stroke-width="0.8" />
    <line x1="55" y1="18" x2="59" y2="18" stroke="#EA580C" stroke-width="0.8" />
    {txt(45, 8, "Direct Solar Beam Idir(θ)", color="#C2410C", size="5.2", weight="bold")}

    <!-- Direct Solar Rays -->
    <line x1="52" y1="22" x2="105" y2="60" stroke="#F97316" stroke-width="1.2" stroke-dasharray="2,2" />
    <line x1="52" y1="22" x2="200" y2="78" stroke="#F97316" stroke-width="1.2" stroke-dasharray="2,2" />

    <!-- Buildings forming Urban Canyon -->
    <rect x="95" y="45" width="35" height="42" fill="#CBD5E1" stroke="#475569" stroke-width="0.8" />
    <rect x="101" y="52" width="6" height="7" fill="#F8FAFC" />
    <rect x="117" y="52" width="6" height="7" fill="#F8FAFC" />
    {txt(112, 70, "Building", color="#475569", size="5.0")}
    
    <!-- Cast Building Shadow (Cool Zone) -->
    <polygon points="130,87 165,87 130,58" fill="#3B82F6" fill-opacity="0.16" />
    {halo_txt(145, 82, "Shadow", color="#1D4ED8", size="4.8")}

    <!-- Tree Canopy with Evapotranspirative Cooling: Two clean lines inside circle -->
    <circle cx="185" cy="56" r="15" fill="#22C55E" fill-opacity="0.8" stroke="#16A34A" stroke-width="0.8" />
    <rect x="183" y="71" width="4" height="16" fill="#78350F" />
    {txt(185, 54, "Canopy", color="#166534", size="4.8", weight="bold")}
    {txt(185, 61, "Shading", color="#166534", size="4.8", weight="bold")}

    <!-- Second Building creating Street Canyon -->
    <rect x="230" y="38" width="40" height="49" fill="#CBD5E1" stroke="#475569" stroke-width="0.8" />
    
    <!-- Sky View Factor SVF ray fan -->
    <line x1="160" y1="87" x2="140" y2="40" stroke="#94A3B8" stroke-width="0.6" stroke-dasharray="1,1" />
    <line x1="160" y1="87" x2="160" y2="30" stroke="#94A3B8" stroke-width="0.6" stroke-dasharray="1,1" />
    <line x1="160" y1="87" x2="195" y2="40" stroke="#94A3B8" stroke-width="0.6" stroke-dasharray="1,1" />
    {halo_txt(160, 34, "Sky View Factor (SVF)", color="#64748B", size="4.8")}

    <!-- Trapped Longwave Radiation in Canyon -->
    <path d="M 225 70 Q 200 78 225 82" fill="none" stroke="#DC2626" stroke-width="0.9" />
    {halo_txt(205, 76, "Longwave Trap", color="#DC2626", size="4.8")}

    <!-- Ground Pavement -->
    <line x1="0" y1="87" x2="315" y2="87" stroke="#334155" stroke-width="1.5" />
    {txt(50, 96, "Asphalt Ground Albedo", color="#475569", size="5.0")}
  </g>

  <!-- Right: PET (Physiological Equivalent Temperature) Principle (Width 255) -->
  <g transform="translate(335, 24)">
    <rect x="0" y="0" width="255" height="101" rx="2" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="0.8" />
    <text x="127" y="11" fill="#0F172A" font-family="Arial, sans-serif" font-size="6.5" font-weight="bold" text-anchor="middle">PET PRINCIPLE • HUMAN ENERGY BALANCE</text>

    <!-- MEMI Balance Equation Callout -->
    <rect x="8" y="15" width="239" height="12" rx="2" fill="#F8FAFC" stroke="#E2E8F0" stroke-width="0.6" />
    <text x="127" y="23" fill="#0F172A" font-family="Arial, sans-serif" font-size="5.2" font-weight="bold" text-anchor="middle">M + W + R + C + ED + ERe + ESw + S = 0</text>

    <!-- Human Body Silhouette -->
    <circle cx="50" cy="46" r="4.5" fill="#475569" />
    <line x1="50" y1="51" x2="50" y2="72" stroke="#475569" stroke-width="2.2" />
    <line x1="50" y1="56" x2="40" y2="66" stroke="#475569" stroke-width="1.8" />
    <line x1="50" y1="56" x2="60" y2="66" stroke="#475569" stroke-width="1.8" />
    <line x1="50" y1="72" x2="43" y2="87" stroke="#475569" stroke-width="1.8" />
    <line x1="50" y1="72" x2="57" y2="87" stroke="#475569" stroke-width="1.8" />

    <!-- Flux Arrows Around Body with Clean Padding -->
    <line x1="18" y1="46" x2="38" y2="52" stroke="#EA580C" stroke-width="1.4" marker-end="url(#arrH)" />
    {halo_txt(8, 42, "Radiation R (Tmrt)", color="#C2410C", size="4.8", weight="bold", anchor="start")}

    <line x1="18" y1="66" x2="38" y2="66" stroke="#0284C7" stroke-width="1.3" marker-end="url(#arrB)" />
    {halo_txt(8, 62, "Convection C", color="#0369A1", size="4.8", anchor="start")}

    <line x1="58" y1="56" x2="78" y2="50" stroke="#16A34A" stroke-width="1.3" marker-end="url(#arrG)" />
    {halo_txt(82, 48, "Evaporative Latent E", color="#166534", size="4.8", weight="bold", anchor="start")}

    <!-- Metabolism M positioned clearly beside body, free from legs -->
    {halo_txt(82, 66, "Metabolism M", color="#334155", size="4.8", anchor="start")}

    <!-- PET Stress Classification Scale Bar -->
    <g transform="translate(142, 32)">
      <rect x="0" y="0" width="103" height="10" fill="#22C55E" fill-opacity="0.3" stroke="#16A34A" stroke-width="0.6" />
      <text x="51" y="7" fill="#14532D" font-family="Arial, sans-serif" font-size="4.6" text-anchor="middle">&lt; 29°C: Comfortable</text>

      <rect x="0" y="12" width="103" height="10" fill="#F59E0B" fill-opacity="0.3" stroke="#D97706" stroke-width="0.6" />
      <text x="51" y="19" fill="#78350F" font-family="Arial, sans-serif" font-size="4.6" text-anchor="middle">29–35°C: Moderate Stress</text>

      <rect x="0" y="24" width="103" height="10" fill="#EA580C" fill-opacity="0.3" stroke="#C2410C" stroke-width="0.6" />
      <text x="51" y="31" fill="#7C2D12" font-family="Arial, sans-serif" font-size="4.6" text-anchor="middle">35–41°C: Strong Stress</text>

      <rect x="0" y="36" width="103" height="14" fill="#EF4444" fill-opacity="0.4" stroke="#DC2626" stroke-width="0.9" />
      <text x="51" y="46" fill="#991B1B" font-family="Arial, sans-serif" font-size="5.2" font-weight="bold" text-anchor="middle">&gt; 41°C: Extreme Heat (PoT)</text>
    </g>

    {txt(127, 96, "Equivalent Reference Room Indoor Temperature", color="#64748B", size="4.8")}
  </g>
</svg>"""


def generate_fastdrought_svg() -> str:
    return f"""<svg xmlns="http://www.w3.org/2000/svg" width="600" height="135" viewBox="0 0 600 135">
  <defs>
    <linearGradient id="skyGrad" x1="0%" y1="0%" x2="0%" y2="100%">
      <stop offset="0%" stop-color="#F8FAFC" />
      <stop offset="100%" stop-color="#EFF6FF" />
    </linearGradient>
    <linearGradient id="soilGrad" x1="0%" y1="0%" x2="0%" y2="100%">
      <stop offset="0%" stop-color="#FAF5EB" />
      <stop offset="100%" stop-color="#E7DFC9" />
    </linearGradient>
    <marker id="arrD" viewBox="0 0 10 10" refX="6" refY="5" markerWidth="5" markerHeight="5" orient="auto-start-reverse">
      <path d="M 0 1.5 L 7 5 L 0 8.5 z" fill="#D97706" />
    </marker>
    <marker id="arrB" viewBox="0 0 10 10" refX="6" refY="5" markerWidth="5" markerHeight="5" orient="auto-start-reverse">
      <path d="M 0 1.5 L 7 5 L 0 8.5 z" fill="#0284C7" />
    </marker>
  </defs>

  <rect x="1" y="1" width="598" height="133" rx="3" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="1" />
  
  <rect x="1" y="1" width="598" height="20" fill="#F8FAFC" stroke="#CBD5E1" stroke-width="0.8" />
  <rect x="8" y="5.5" width="3" height="9" fill="#D97706" />
  <text x="16" y="13.5" fill="#0F172A" font-family="Arial, sans-serif" font-size="8.2" font-weight="bold">FastDrought • Atmospheric Evapotranspiration, Soil Moisture Balance &amp; Deficit Accumulation</text>
  <rect x="440" y="3.5" width="152" height="13" rx="2" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="0.7" />
  <text x="516" y="12.5" fill="#B45309" font-family="Arial, sans-serif" font-size="6.2" font-weight="bold" text-anchor="middle">THEORY OF RUNS • TRANSIENT NADIR</text>

  <!-- Left: Hydrological Soil & Atmosphere Evapotranspiration Column -->
  <g transform="translate(10, 24)">
    <rect x="0" y="0" width="370" height="48" rx="2" fill="url(#skyGrad)" stroke="#E2E8F0" stroke-width="0.8" />
    
    <!-- Precipitation Cloud P(t) -->
    <path d="M 25 20 C 22 14, 35 10, 45 14 C 52 10, 65 13, 65 19 C 72 19, 74 26, 68 30 C 65 32, 22 32, 25 20 Z" fill="#E2E8F0" stroke="#94A3B8" stroke-width="0.8" />
    <line x1="38" y1="34" x2="38" y2="44" stroke="#0284C7" stroke-width="1.3" stroke-dasharray="2,2" marker-end="url(#arrB)" />
    <line x1="52" y1="34" x2="52" y2="44" stroke="#0284C7" stroke-width="1.3" stroke-dasharray="2,2" marker-end="url(#arrB)" />
    {txt(45, 9, "Precipitation P(t)", color="#0369A1", size="5.4", weight="bold")}

    <!-- Sun & Solar Radiation Flux Rn -->
    <circle cx="135" cy="16" r="7" fill="#FDE047" stroke="#EAB308" stroke-width="0.9" />
    <line x1="135" y1="7" x2="135" y2="3" stroke="#EAB308" stroke-width="0.9" />
    <line x1="145" y1="16" x2="149" y2="16" stroke="#EAB308" stroke-width="0.9" />
    <line x1="125" y1="16" x2="121" y2="16" stroke="#EAB308" stroke-width="0.9" />
    <line x1="135" y1="25" x2="135" y2="29" stroke="#EAB308" stroke-width="0.9" />
    {txt(135, 38, "Solar Flux Rn", color="#B45309", size="5.2", weight="bold")}

    <!-- Evapotranspiration PET(t) Wavy Arrows with Text Above -->
    <path d="M 195 44 C 192 37, 198 34, 195 27 C 192 20, 198 16, 195 12" fill="none" stroke="#D97706" stroke-width="1.2" marker-end="url(#arrD)" />
    <path d="M 215 44 C 212 37, 218 34, 215 27 C 212 20, 218 16, 215 12" fill="none" stroke="#D97706" stroke-width="1.2" marker-end="url(#arrD)" />
    {txt(205, 9, "PET(t) Evapotranspiration", color="#D97706", size="5.4", weight="bold")}

    <!-- Water Deficit Callout Box -->
    {badge(248, 6, 115, 36, "CLIMATIC MOISTURE DEFICIT", "When PET > P → Moisture Debt", "D(t) = P(t) − PET(t)", border="#CBD5E1", bg="#FFFFFF", accent="#B45309")}

    <!-- Stratified Root-Zone Soil Profile -->
    <rect x="0" y="51" width="370" height="50" rx="2" fill="url(#soilGrad)" stroke="#CBD5E1" stroke-width="0.8" />
    
    <!-- Plant & Root Extraction -->
    <path d="M 50 51 Q 48 38 55 35 Q 62 38 60 51" fill="#16A34A" stroke="#15803D" stroke-width="0.6" />
    <path d="M 55 51 C 55 64, 42 70, 36 78 M 55 58 C 62 67, 68 73, 72 81 M 55 64 C 52 75, 50 83, 50 91" fill="none" stroke="#78350F" stroke-width="0.9" />
    {txt(50, 48, "Canopy", color="#166534", size="4.8", weight="bold")}
    {txt(80, 60, "Root-Zone Soil Column (FAO-56)", color="#451A03", size="5.2", weight="bold", anchor="start")}

    <!-- Soil Moisture Thresholds with clear right side placement -->
    <line x1="180" y1="68" x2="365" y2="68" stroke="#94A3B8" stroke-width="0.7" stroke-dasharray="2,2" />
    {halo_txt(265, 68, "θfc = 0.32: Field Capacity Threshold", color="#475569", size="5.0")}

    <line x1="180" y1="80" x2="365" y2="80" stroke="#F59E0B" stroke-width="0.7" stroke-dasharray="2,2" />
    {halo_txt(265, 80, "θcrit = 0.18: Moisture Stress Inception", color="#D97706", size="5.0")}

    <rect x="180" y="86" width="185" height="12" fill="#EF4444" fill-opacity="0.12" stroke="#F87171" stroke-width="0.5" />
    {halo_txt(265, 93, "θwp = 0.08: Permanent Wilting Point (Failure)", color="#DC2626", size="5.0", weight="bold")}
  </g>

  <!-- Right: Theory of Runs & SPEI Nadir Graph -->
  <g transform="translate(390, 24)">
    <rect x="0" y="0" width="200" height="101" rx="2" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="0.8" />
    <text x="100" y="11" fill="#0F172A" font-family="Arial, sans-serif" font-size="6.5" font-weight="bold" text-anchor="middle">THEORY OF RUNS &amp; SPEI NADIR</text>

    <!-- Axes -->
    <line x1="22" y1="84" x2="190" y2="84" stroke="#64748B" stroke-width="0.8" />
    <line x1="22" y1="18" x2="22" y2="84" stroke="#64748B" stroke-width="0.8" />
    {txt(182, 91, "Time (mo)", color="#64748B", size="5.2")}
    {txt(18, 22, "SPEI", color="#64748B", size="5.2", anchor="end")}

    <!-- Baseline D0 = 0 -->
    <line x1="22" y1="38" x2="190" y2="38" stroke="#94A3B8" stroke-width="0.7" stroke-dasharray="2,2" />
    {txt(26, 35, "D0 = 0 (Normal Baseline)", color="#475569", size="5.0", anchor="start")}

    <!-- Moderate Drought Threshold SPEI = -1.0 -->
    <line x1="22" y1="52" x2="190" y2="52" stroke="#F59E0B" stroke-width="0.6" stroke-dasharray="2,2" />
    {txt(26, 49, "SPEI = −1.0 (Drought Inception)", color="#D97706", size="5.0", anchor="start")}

    <!-- Cumulative Deficit Shaded Area -->
    <path d="M 45 38 Q 70 38 85 52 Q 105 72 120 72 Q 140 62 165 38 Z" fill="#F59E0B" fill-opacity="0.22" />
    {halo_txt(85, 62, "Deficit Volume Vdef", color="#B45309", size="5.0", weight="bold")}

    <!-- Duration Bracket -->
    <line x1="45" y1="43" x2="165" y2="43" stroke="#475569" stroke-width="0.6" />
    <line x1="45" y1="41" x2="45" y2="45" stroke="#475569" stroke-width="0.6" />
    <line x1="165" y1="41" x2="165" y2="45" stroke="#475569" stroke-width="0.6" />
    {halo_txt(142, 43, "Duration L", color="#475569", size="4.8")}

    <!-- SPEI Trajectory Curve -->
    <path d="M 25 32 Q 38 30 45 38 Q 65 52 85 52 Q 105 72 120 72 Q 140 62 165 38 Q 178 28 188 32" fill="none" stroke="#D97706" stroke-width="1.8" />

    <!-- Peak of Threat Nadir Marker placed cleanly inside the valley curve -->
    <circle cx="120" cy="72" r="3.2" fill="#DC2626" stroke="#FFFFFF" stroke-width="1.2" />
    {halo_txt(120, 64, "SPEI Nadir (PoT)", color="#DC2626", size="5.4", weight="bold")}
  </g>
</svg>"""


def generate_fastwave_svg() -> str:
    return f"""<svg xmlns="http://www.w3.org/2000/svg" width="600" height="135" viewBox="0 0 600 135">
  <defs>
    <linearGradient id="seaGrad" x1="0%" y1="0%" x2="100%" y2="0%">
      <stop offset="0%" stop-color="#0284C7" />
      <stop offset="65%" stop-color="#38BDF8" />
      <stop offset="100%" stop-color="#BAE6FD" />
    </linearGradient>
    <linearGradient id="bathyGrad" x1="0%" y1="0%" x2="0%" y2="100%">
      <stop offset="0%" stop-color="#94A3B8" />
      <stop offset="100%" stop-color="#475569" />
    </linearGradient>
    <marker id="arrC" viewBox="0 0 10 10" refX="6" refY="5" markerWidth="5" markerHeight="5" orient="auto-start-reverse">
      <path d="M 0 1.5 L 7 5 L 0 8.5 z" fill="#0284C7" />
    </marker>
  </defs>

  <rect x="1" y="1" width="598" height="133" rx="3" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="1" />
  
  <rect x="1" y="1" width="598" height="20" fill="#F8FAFC" stroke="#CBD5E1" stroke-width="0.8" />
  <rect x="8" y="5.5" width="3" height="9" fill="#0284C7" />
  <text x="16" y="13.5" fill="#0F172A" font-family="Arial, sans-serif" font-size="8.2" font-weight="bold">FastWave • Cross-Shore Coastal Shoaling, Seawall Overtopping &amp; Overland Wave Decay</text>
  <rect x="440" y="3.5" width="152" height="13" rx="2" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="0.7" />
  <text x="516" y="12.5" fill="#0284C7" font-family="Arial, sans-serif" font-size="6.2" font-weight="bold" text-anchor="middle">TRANSIENT WAVE DECAY • EURoTOP</text>

  <!-- Left: Cross-Shore Bathymetric Profile -->
  <g transform="translate(10, 24)">
    <rect x="0" y="0" width="370" height="101" rx="2" fill="#F8FAFC" stroke="#E2E8F0" stroke-width="0.8" />

    <!-- Bathymetry Bed -->
    <path d="M 0 92 L 140 85 L 210 65 L 250 48 L 255 42 L 265 42 L 270 48 L 370 48 L 370 101 L 0 101 Z" fill="url(#bathyGrad)" />
    {txt(70, 96, "Offshore Bathymetry h(x)", color="#E2E8F0", size="5.2", weight="bold")}

    <!-- Deep Water Swell Waves -->
    <path d="M 0 68 Q 15 62 30 68 Q 45 74 60 68 Q 75 62 90 68 Q 105 74 120 68 Q 135 60 150 68 Q 165 74 180 64 Q 195 50 205 60" fill="none" stroke="#0284C7" stroke-width="1.8" />
    <path d="M 0 68 Q 15 62 30 68 Q 45 74 60 68 Q 75 62 90 68 Q 105 74 120 68 Q 135 60 150 68 Q 165 74 180 64 Q 195 50 205 60 L 205 80 L 0 92 Z" fill="url(#seaGrad)" fill-opacity="0.25" />
    {txt(50, 60, "Incident Swell (Hs, Tp)", color="#0284C7", size="5.4", weight="bold")}

    <!-- Shoaling & Breaker Zone -->
    <path d="M 205 60 Q 212 40 218 55 Q 225 65 235 52" fill="none" stroke="#0284C7" stroke-width="2.2" />
    <circle cx="218" cy="45" r="2.5" fill="#FFFFFF" stroke="#0284C7" stroke-width="1.2" />
    {halo_txt(205, 34, "Breaking (Hb = γb·h)", color="#0369A1", size="5.2", weight="bold")}

    <!-- Seawall / Barrier -->
    <polygon points="250,48 255,38 265,38 270,48" fill="#CBD5E1" stroke="#334155" stroke-width="1" />
    {halo_txt(255, 26, "Seawall Crest zc", color="#1E293B", size="5.2", weight="bold")}

    <!-- Overtopping Jet & Runup Bore -->
    <path d="M 245 46 Q 255 30 272 45" fill="none" stroke="#38BDF8" stroke-width="2.2" stroke-dasharray="2,1" />
    {halo_txt(290, 36, "q_over (EurOtop)", color="#0284C7", size="5.0", weight="bold")}

    <!-- Inland Wave Decay -->
    <path d="M 270 46 Q 300 44 325 47 Q 350 48 370 48" fill="none" stroke="#0284C7" stroke-width="1.8" />
    <rect x="290" y="38" width="10" height="10" fill="#94A3B8" stroke="#475569" stroke-width="0.6" />
    <rect x="330" y="38" width="12" height="10" fill="#94A3B8" stroke="#475569" stroke-width="0.6" />
    {txt(330, 22, "Overland Wave Decay", color="#0F172A", size="5.4", weight="bold")}
    {txt(330, 30, "do_fill_ocean_wave_decay", color="#0369A1", size="4.8")}
  </g>

  <!-- Right: Dynamic Water Level Superposition -->
  <g transform="translate(390, 24)">
    <rect x="0" y="0" width="200" height="101" rx="2" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="0.8" />
    <text x="100" y="11" fill="#0F172A" font-family="Arial, sans-serif" font-size="6.5" font-weight="bold" text-anchor="middle">TOTAL DYNAMIC WATER LEVEL</text>

    <!-- PoT Total Marker -->
    <line x1="20" y1="30" x2="180" y2="30" stroke="#DC2626" stroke-width="1.2" stroke-dasharray="2,2" />
    <circle cx="175" cy="30" r="3" fill="#DC2626" stroke="#FFFFFF" stroke-width="1" />
    {halo_txt(100, 22, "Total Water Level Peak (PoT)", color="#DC2626", size="5.6", weight="bold")}

    <!-- Component Stack Bars with Distinct Colors -->
    <rect x="25" y="30" width="150" height="14" fill="#F87171" fill-opacity="0.3" stroke="#DC2626" stroke-width="0.8" />
    {halo_txt(100, 39, "4. Dynamic Wave Bore Runup R2%", color="#B91C1C", size="5.0", weight="bold")}

    <rect x="25" y="46" width="150" height="12" fill="#60A5FA" fill-opacity="0.3" stroke="#2563EB" stroke-width="0.7" />
    {halo_txt(100, 54, "3. Wave Setup η̄_setup", color="#1D4ED8", size="5.0")}

    <rect x="25" y="60" width="150" height="12" fill="#38BDF8" fill-opacity="0.3" stroke="#0284C7" stroke-width="0.7" />
    {halo_txt(100, 68, "2. Barometric Wind Surge z_surge", color="#0369A1", size="5.0")}

    <rect x="25" y="74" width="150" height="12" fill="#64748B" fill-opacity="0.3" stroke="#475569" stroke-width="0.7" />
    {halo_txt(100, 82, "1. Astronomical Tide η_tide", color="#1E293B", size="5.0")}

    {txt(100, 96, "η_peak = Tide + Surge + Setup + R2%", color="#0F172A", size="5.2", weight="bold")}
  </g>
</svg>"""


def generate_fastwildfire_svg() -> str:
    return f"""<svg xmlns="http://www.w3.org/2000/svg" width="600" height="135" viewBox="0 0 600 135">
  <defs>
    <linearGradient id="fireGrad" x1="0%" y1="0%" x2="100%" y2="0%">
      <stop offset="0%" stop-color="#DC2626" />
      <stop offset="60%" stop-color="#EA580C" />
      <stop offset="100%" stop-color="#FBBF24" />
    </linearGradient>
    <marker id="arrFire" viewBox="0 0 10 10" refX="6" refY="5" markerWidth="5" markerHeight="5" orient="auto-start-reverse">
      <path d="M 0 1.5 L 7 5 L 0 8.5 z" fill="#DC2626" />
    </marker>
    <marker id="arrB" viewBox="0 0 10 10" refX="6" refY="5" markerWidth="5" markerHeight="5" orient="auto-start-reverse">
      <path d="M 0 1.5 L 7 5 L 0 8.5 z" fill="#0284C7" />
    </marker>
  </defs>

  <rect x="1" y="1" width="598" height="133" rx="3" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="1" />
  
  <rect x="1" y="1" width="598" height="20" fill="#F8FAFC" stroke="#CBD5E1" stroke-width="0.8" />
  <rect x="8" y="5.5" width="3" height="9" fill="#EA580C" />
  <text x="16" y="13.5" fill="#0F172A" font-family="Arial, sans-serif" font-size="8.2" font-weight="bold">FastWildfire • Terrain Slope Fireline Acceleration &amp; 12-Sector Anisotropic Spread</text>
  <rect x="440" y="3.5" width="152" height="13" rx="2" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="0.7" />
  <text x="516" y="12.5" fill="#C2410C" font-family="Arial, sans-serif" font-size="6.2" font-weight="bold" text-anchor="middle">12-SECTOR EIKONAL • WORST FLANK</text>

  <!-- Left: Topographic Slope & Flame Front Acceleration -->
  <g transform="translate(10, 24)">
    <rect x="0" y="0" width="370" height="101" rx="2" fill="#F8FAFC" stroke="#E2E8F0" stroke-width="0.8" />

    <!-- Mountain Slope Profile -->
    <path d="M 0 95 L 80 95 L 260 40 L 370 40 L 370 101 L 0 101 Z" fill="#E2E8F0" stroke="#94A3B8" stroke-width="0.8" />
    {halo_txt(170, 74, "Slope Angle θ", color="#475569", size="5.2", weight="bold")}

    <!-- Surface Fuel Bed (Clean spacing below slope line) -->
    <line x1="80" y1="94" x2="260" y2="39" stroke="#15803D" stroke-width="2.5" />
    {halo_txt(215, 58, "Surface Fuels (mf)", color="#166534", size="5.0")}

    <!-- Wind Vector -->
    <line x1="90" y1="22" x2="160" y2="22" stroke="#0284C7" stroke-width="1.8" marker-end="url(#arrB)" />
    {txt(125, 17, "Wind Vector U10", color="#0284C7", size="5.4", weight="bold")}

    <!-- Tilted Flame Front with Radiant Pre-Heating -->
    <path d="M 140 76 Q 160 55 185 45 Q 175 62 165 69 Z" fill="url(#fireGrad)" stroke="#B91C1C" stroke-width="0.8" />
    
    <!-- Radiant Preheating Waves -->
    <path d="M 175 52 Q 185 46 195 44" fill="none" stroke="#DC2626" stroke-width="1.2" stroke-dasharray="2,1" marker-end="url(#arrFire)" />
    <path d="M 170 58 Q 180 52 190 50" fill="none" stroke="#DC2626" stroke-width="1.2" stroke-dasharray="2,1" marker-end="url(#arrFire)" />
    {halo_txt(215, 36, "Radiant Preheating", color="#DC2626", size="5.2", weight="bold")}

    <!-- Formula Callout Box -->
    {badge(20, 30, 105, 34, "ROTHERMEL ACCELERATION", "φs = 5.275 (tan θ)²", "R(θ) = R0 · (1 + φs + φw)", border="#CBD5E1", bg="#FFFFFF", accent="#EA580C")}
  </g>

  <!-- Right: 12-Sector Anisotropic Wind Rose Spread (Shifted slightly left to give room for right labels) -->
  <g transform="translate(390, 24)">
    <rect x="0" y="0" width="200" height="101" rx="2" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="0.8" />
    <text x="100" y="11" fill="#0F172A" font-family="Arial, sans-serif" font-size="6.5" font-weight="bold" text-anchor="middle">12-SECTOR ANISOTROPIC SPREAD</text>

    <!-- 12 Compass Radials centered at (90, 56) -->
    <g transform="translate(90, 56)">
      <circle cx="0" cy="0" r="30" fill="none" stroke="#E2E8F0" stroke-width="0.8" />
      <circle cx="0" cy="0" r="18" fill="none" stroke="#E2E8F0" stroke-width="0.8" />
      
      <line x1="0" y1="-32" x2="0" y2="32" stroke="#CBD5E1" stroke-width="0.6" />
      <line x1="-32" y1="0" x2="32" y2="0" stroke="#CBD5E1" stroke-width="0.6" />
      <line x1="-22" y1="-22" x2="22" y2="22" stroke="#CBD5E1" stroke-width="0.6" stroke-dasharray="1,1" />
      <line x1="-22" y1="22" x2="22" y2="-22" stroke="#CBD5E1" stroke-width="0.6" stroke-dasharray="1,1" />

      <!-- Huygens/Eikonal Elliptical Fire Spread Perimeter -->
      <ellipse cx="5" cy="-7" rx="24" ry="13" transform="rotate(-35, 5, -7)" fill="#EA580C" fill-opacity="0.25" stroke="#EA580C" stroke-width="1.6" />
      
      <circle cx="0" cy="0" r="2.5" fill="#0F172A" />
      <line x1="0" y1="0" x2="22" y2="-22" stroke="#DC2626" stroke-width="2" marker-end="url(#arrFire)" />
    </g>

    <!-- Cardinal Directions Clearly Positioned Outside Circle -->
    {txt(90, 20, "N", color="#64748B", size="5.0")}
    {txt(126, 58, "E", color="#64748B", size="5.0")}
    {txt(90, 94, "S", color="#64748B", size="5.0")}
    {txt(54, 58, "W", color="#64748B", size="5.0")}

    <!-- Worst-Sector Annotation anchored at end to prevent clipping on right border -->
    {halo_txt(192, 24, "Worst-Sector (PoT)", color="#DC2626", size="5.4", weight="bold", anchor="end")}
    {halo_txt(192, 33, "J_env = max_θ [I_fire(θ)]", color="#C2410C", size="4.8", weight="bold", anchor="end")}
  </g>
</svg>"""


def generate_fastwind_svg() -> str:
    return f"""<svg xmlns="http://www.w3.org/2000/svg" width="600" height="135" viewBox="0 0 600 135">
  <defs>
    <marker id="arrWd" viewBox="0 0 10 10" refX="6" refY="5" markerWidth="5" markerHeight="5" orient="auto-start-reverse">
      <path d="M 0 1.5 L 7 5 L 0 8.5 z" fill="#0D9488" />
    </marker>
  </defs>

  <rect x="1" y="1" width="598" height="133" rx="3" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="1" />
  
  <rect x="1" y="1" width="598" height="20" fill="#F8FAFC" stroke="#CBD5E1" stroke-width="0.8" />
  <rect x="8" y="5.5" width="3" height="9" fill="#0D9488" />
  <text x="16" y="13.5" fill="#0F172A" font-family="Arial, sans-serif" font-size="8.2" font-weight="bold">FastWind • Atmospheric Boundary Layer Speed-Up &amp; 3-Second Gust Stagnation Pressure</text>
  <rect x="440" y="3.5" width="152" height="13" rx="2" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="0.7" />
  <text x="516" y="12.5" fill="#0F766E" font-family="Arial, sans-serif" font-size="6.2" font-weight="bold" text-anchor="middle">PEAK 3-SEC GUST • DYNAMIC PRESSURE</text>

  <!-- Left: Boundary Layer & Hilltop Speed-Up -->
  <g transform="translate(10, 24)">
    <rect x="0" y="0" width="370" height="101" rx="2" fill="#F8FAFC" stroke="#E2E8F0" stroke-width="0.8" />

    <!-- Logarithmic Velocity Profile on Upwind Plain -->
    <path d="M 15 90 L 15 20 M 15 85 Q 35 83 45 75 Q 60 62 65 20" fill="none" stroke="#0D9488" stroke-width="1.6" />
    <line x1="15" y1="85" x2="35" y2="85" stroke="#0D9488" stroke-width="0.9" marker-end="url(#arrWd)" />
    <line x1="15" y1="65" x2="52" y2="65" stroke="#0D9488" stroke-width="0.9" marker-end="url(#arrWd)" />
    <line x1="15" y1="40" x2="62" y2="40" stroke="#0D9488" stroke-width="0.9" marker-end="url(#arrWd)" />
    {txt(40, 15, "u(z) = (u*/κ) ln(z/z0)", color="#0F766E", size="5.2", weight="bold")}

    <!-- Hill Topography -->
    <path d="M 70 90 Q 150 90 190 55 Q 230 90 370 90 L 370 101 L 70 101 Z" fill="#E2E8F0" stroke="#94A3B8" stroke-width="0.8" />
    
    <!-- Compressed Streamlines Over Crest -->
    <path d="M 120 70 Q 160 55 190 42 Q 220 55 260 70" fill="none" stroke="#0D9488" stroke-width="1.8" />
    <path d="M 120 55 Q 160 42 190 32 Q 220 42 260 55" fill="none" stroke="#0D9488" stroke-width="1.8" />
    {halo_txt(190, 22, "Crest Speed-Up: s(z)", color="#0F766E", size="5.6", weight="bold")}

    <!-- Urban Canyon Venturi Jet & Leeward Wake -->
    <rect x="270" y="68" width="18" height="22" fill="#CBD5E1" stroke="#475569" stroke-width="0.8" />
    <rect x="305" y="62" width="22" height="28" fill="#CBD5E1" stroke="#475569" stroke-width="0.8" />
    <line x1="288" y1="78" x2="305" y2="78" stroke="#0D9488" stroke-width="1.6" stroke-dasharray="2,2" marker-end="url(#arrWd)" />
    {halo_txt(296, 73, "Venturi", color="#0D9488", size="4.8", weight="bold")}

    <!-- Leeward Recirculation Eddy -->
    <path d="M 330 75 Q 345 68 345 80 Q 345 86 330 86" fill="none" stroke="#64748B" stroke-width="1.0" />
    {halo_txt(348, 80, "Wake Eddy", color="#64748B", size="4.8")}
  </g>

  <!-- Right: 3-Second Gust Signal & Dynamic Wind Pressure -->
  <g transform="translate(390, 24)">
    <rect x="0" y="0" width="200" height="101" rx="2" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="0.8" />
    <text x="100" y="11" fill="#0F172A" font-family="Arial, sans-serif" font-size="6.5" font-weight="bold" text-anchor="middle">3-SECOND GUST PROFILE &amp; PRESSURE</text>

    <!-- Axes -->
    <line x1="22" y1="84" x2="190" y2="84" stroke="#64748B" stroke-width="0.8" />
    <line x1="22" y1="18" x2="22" y2="84" stroke="#64748B" stroke-width="0.8" />
    {txt(182, 91, "Time (s)", color="#64748B", size="5.2")}
    {txt(18, 22, "v (m/s)", color="#64748B", size="5.2", anchor="end")}

    <!-- Hourly Mean Baseline (Discarded) placed at calm right end -->
    <line x1="22" y1="60" x2="190" y2="60" stroke="#94A3B8" stroke-width="0.8" stroke-dasharray="2,2" />
    {halo_txt(188, 56, "Mean Hourly Baseline", color="#64748B", size="4.8", anchor="end")}

    <!-- Dynamic Stagnation Pressure Callout Box cleanly in upper-right open quadrant -->
    {badge(120, 20, 74, 25, "DYNAMIC PRESSURE", "Stagnation impact", "q_peak = ½ · ρ · (Vpeak)²", border="#99F6E4", bg="#F0FDFA", accent="#0D9488")}

    <!-- Turbulent High-Frequency Gust Signal (Scaled to leave space below title) -->
    <path d="M 22 60 Q 35 52 45 62 Q 55 68 65 52 Q 78 34 90 28 Q 102 42 115 65 Q 128 54 140 58 Q 155 68 170 56 Q 180 54 190 60" fill="none" stroke="#0D9488" stroke-width="1.8" />

    <!-- 3-Second Peak Gust Point (PoT) with zero collision -->
    <circle cx="90" cy="28" r="3.2" fill="#0D9488" stroke="#FFFFFF" stroke-width="1.2" />
    {halo_txt(90, 20, "Peak Gust Vpeak (PoT)", color="#0F766E", size="5.4", weight="bold")}
  </g>
</svg>"""


def generate_fastnoise_svg() -> str:
    return f"""<svg xmlns="http://www.w3.org/2000/svg" width="600" height="135" viewBox="0 0 600 135">
  <defs>
    <marker id="arrN" viewBox="0 0 10 10" refX="6" refY="5" markerWidth="5" markerHeight="5" orient="auto-start-reverse">
      <path d="M 0 1.5 L 7 5 L 0 8.5 z" fill="#0284C7" />
    </marker>
  </defs>

  <rect x="1" y="1" width="598" height="133" rx="3" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="1" />
  
  <rect x="1" y="1" width="598" height="20" fill="#F8FAFC" stroke="#CBD5E1" stroke-width="0.8" />
  <rect x="8" y="5.5" width="3" height="9" fill="#0284C7" />
  <text x="16" y="13.5" fill="#0F172A" font-family="Arial, sans-serif" font-size="8.2" font-weight="bold">FastNoise • Environmental Acoustic Barrier Diffraction &amp; Nocturnal Inversion Bending</text>
  <rect x="440" y="3.5" width="152" height="13" rx="2" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="0.7" />
  <text x="516" y="12.5" fill="#0369A1" font-family="Arial, sans-serif" font-size="6.2" font-weight="bold" text-anchor="middle">CNOSSOS-EU • ISO 9613-2 • LAMAX</text>

  <!-- Left: Acoustic Wave Propagation & Diffraction -->
  <g transform="translate(10, 24)">
    <rect x="0" y="0" width="370" height="101" rx="2" fill="#F8FAFC" stroke="#E2E8F0" stroke-width="0.8" />

    <!-- Road Noise Line Source Lw -->
    <circle cx="35" cy="80" r="5" fill="#DC2626" />
    {txt(35, 72, "Source Lw", color="#B91C1C", size="5.2", weight="bold")}

    <!-- Noise Barrier Wall -->
    <rect x="120" y="50" width="6" height="37" fill="#475569" stroke="#1E293B" stroke-width="0.8" />
    {txt(123, 44, "Barrier Hbar", color="#1E293B", size="5.2", weight="bold")}

    <!-- Diffracted Path d1 + d2 (Kurze-Anderson) -->
    <line x1="35" y1="80" x2="123" y2="50" stroke="#0284C7" stroke-width="1.4" />
    <line x1="123" y1="50" x2="250" y2="72" stroke="#0284C7" stroke-width="1.4" />
    {halo_txt(78, 62, "Path d1", color="#0284C7", size="5.0")}
    {halo_txt(185, 58, "Diffracted Path d2", color="#0284C7", size="5.0")}

    <!-- Direct Line of Sight (Blocked) -->
    <line x1="35" y1="80" x2="250" y2="72" stroke="#94A3B8" stroke-width="0.8" stroke-dasharray="2,2" />
    {halo_txt(185, 80, "Direct Line d (Blocked)", color="#64748B", size="4.8")}

    <!-- Nocturnal Inversion Downward Curved Rays (Clean clearance above ray) -->
    <path d="M 35 75 Q 140 25 250 70" fill="none" stroke="#EA580C" stroke-width="1.3" stroke-dasharray="3,1" />
    {halo_txt(140, 18, "Nocturnal Inversion: Downward Ray Bending", color="#C2410C", size="5.2", weight="bold")}

    <!-- Receiver Building Facade -->
    <rect x="250" y="40" width="40" height="47" fill="#CBD5E1" stroke="#475569" stroke-width="0.8" />
    <circle cx="250" cy="72" r="3" fill="#DC2626" />
    {txt(270, 60, "Receiver", color="#1E293B", size="5.0")}

    <!-- Ground Level -->
    <line x1="0" y1="87" x2="370" y2="87" stroke="#334155" stroke-width="1.4" />
    {txt(70, 96, "Ground Absorption Agr", color="#475569", size="5.0")}
  </g>

  <!-- Right: Transient Pass-By Noise Profile (LAmax) -->
  <g transform="translate(390, 24)">
    <rect x="0" y="0" width="200" height="101" rx="2" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="0.8" />
    <text x="100" y="11" fill="#0F172A" font-family="Arial, sans-serif" font-size="6.5" font-weight="bold" text-anchor="middle">TRANSIENT ACOUSTIC PASS-BY SURGE</text>

    <!-- Axes -->
    <line x1="22" y1="84" x2="190" y2="84" stroke="#64748B" stroke-width="0.8" />
    <line x1="22" y1="18" x2="22" y2="84" stroke="#64748B" stroke-width="0.8" />
    {txt(182, 91, "Time (s)", color="#64748B", size="5.2")}
    {txt(18, 22, "dBA", color="#64748B", size="5.2", anchor="end")}

    <!-- Sleep Disturbance Threshold (55 dBA) placed cleanly on right end -->
    <line x1="22" y1="50" x2="190" y2="50" stroke="#F59E0B" stroke-width="0.8" stroke-dasharray="2,2" />
    {halo_txt(188, 47, "Sleep Disturbance (&gt; 55 dBA)", color="#D97706", size="4.8", anchor="end")}

    <!-- Background Noise Floor placed cleanly on right end -->
    <line x1="22" y1="66" x2="190" y2="66" stroke="#94A3B8" stroke-width="0.8" stroke-dasharray="2,2" />
    {halo_txt(188, 63, "Lden Baseline", color="#64748B", size="4.8", anchor="end")}

    <!-- Pass-By Acoustic Surge Curve scaled cleanly below title -->
    <path d="M 22 66 Q 60 66 85 48 Q 105 28 115 28 Q 125 28 145 48 Q 170 66 190 66" fill="none" stroke="#0284C7" stroke-width="1.8" />

    <!-- Peak Surge Point (PoT) positioned with zero collision -->
    <circle cx="115" cy="28" r="3.2" fill="#DC2626" stroke="#FFFFFF" stroke-width="1.2" />
    {halo_txt(115, 20, "Peak Surge LAmax (PoT)", color="#DC2626", size="5.4", weight="bold")}
  </g>
</svg>"""


def generate_fastexposure_svg() -> str:
    return f"""<svg xmlns="http://www.w3.org/2000/svg" width="600" height="135" viewBox="0 0 600 135">
  <defs>
    <linearGradient id="expGrad" x1="0%" y1="0%" x2="100%" y2="0%">
      <stop offset="0%" stop-color="#059669" />
      <stop offset="100%" stop-color="#10B981" />
    </linearGradient>
  </defs>

  <rect x="1" y="1" width="598" height="133" rx="3" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="1" />
  
  <rect x="1" y="1" width="598" height="20" fill="#F8FAFC" stroke="#CBD5E1" stroke-width="0.8" />
  <rect x="8" y="5.5" width="3" height="9" fill="#059669" />
  <text x="16" y="13.5" fill="#0F172A" font-family="Arial, sans-serif" font-size="8.2" font-weight="bold">FastExposure • Multi-Layer GIS Spatial Overlay &amp; Non-Linear Compound Vulnerability</text>
  <rect x="440" y="3.5" width="152" height="13" rx="2" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="0.7" />
  <text x="516" y="12.5" fill="#065F46" font-family="Arial, sans-serif" font-size="6.2" font-weight="bold" text-anchor="middle">JRC • HAZUS-MH • COMPOUND MDR</text>

  <!-- Left: Multi-Layer GIS Stack Integration -->
  <g transform="translate(10, 24)">
    <rect x="0" y="0" width="370" height="101" rx="2" fill="#F8FAFC" stroke="#E2E8F0" stroke-width="0.8" />

    <!-- 3D Perspective GIS Layer 1: Digital Elevation Model (Terrain) -->
    <polygon points="50,90 200,90 250,75 100,75" fill="#E2E8F0" stroke="#94A3B8" stroke-width="0.8" />
    {txt(170, 84, "Layer 1: Terrain Surface (DTM)", color="#475569", size="5.2", weight="bold")}

    <!-- 3D Perspective GIS Layer 2: Peak of Threat Hazard Raster -->
    <polygon points="50,65 200,65 250,50 100,50" fill="#DBEAFE" stroke="#3B82F6" stroke-width="0.8" />
    {txt(170, 59, "Layer 2: PoT Hazard Raster (hmax, vmax)", color="#1E40AF", size="5.2", weight="bold")}

    <!-- 3D Perspective GIS Layer 3: Vector Assets (Polygons moved left to clear text space) -->
    <polygon points="50,40 200,40 250,25 100,25" fill="#FEF3C7" stroke="#D97706" stroke-width="0.8" />
    <polygon points="75,34 95,34 100,29 80,29" fill="#DC2626" fill-opacity="0.75" />
    <polygon points="105,36 125,36 130,31 110,31" fill="#DC2626" fill-opacity="0.75" />
    {txt(180, 34, "Layer 3: Vector Buildings &amp; Infrastructure", color="#B45309", size="5.2", weight="bold")}

    <!-- Spatial Overlay Projection Arrow -->
    <line x1="115" y1="33" x2="115" y2="83" stroke="#DC2626" stroke-width="1.2" stroke-dasharray="2,2" />
    {txt(295, 52, "Direct Vector-Raster Intersection", color="#0F172A", size="5.4", weight="bold")}
    {txt(295, 62, "Extracts PoT Intensity per Building", color="#059669", size="4.8")}
  </g>

  <!-- Right: Non-Linear Depth-Damage Curve (DDF) -->
  <g transform="translate(390, 24)">
    <rect x="0" y="0" width="200" height="101" rx="2" fill="#FFFFFF" stroke="#CBD5E1" stroke-width="0.8" />
    <text x="100" y="11" fill="#0F172A" font-family="Arial, sans-serif" font-size="6.5" font-weight="bold" text-anchor="middle">NON-LINEAR VULNERABILITY (DDF)</text>

    <!-- Axes -->
    <line x1="22" y1="84" x2="190" y2="84" stroke="#64748B" stroke-width="0.8" />
    <line x1="22" y1="18" x2="22" y2="84" stroke="#64748B" stroke-width="0.8" />
    {txt(182, 91, "Intensity (m)", color="#64748B", size="5.2")}
    {txt(18, 22, "MDR", color="#64748B", size="5.2", anchor="end")}

    <!-- Compound Damage Callout Box placed cleanly in upper-left quadrant (Width 72 to clear peak text) -->
    {badge(26, 20, 72, 26, "COMPOUND DAMAGE", "Joint vulnerability", "MDR = 1 − ∏(1 − MDRk)", border="#A7F3D0", bg="#F0FDF4", accent="#059669")}

    <!-- S-shaped Non-Linear Damage Function (JRC / HAZUS) -->
    <path d="M 22 84 Q 50 84 75 78 Q 110 50 140 26 Q 155 24 185 24" fill="none" stroke="#059669" stroke-width="2" />
    
    <!-- Shaded Compound Damage Area -->
    <path d="M 22 84 Q 50 84 75 78 Q 110 50 140 26 Q 155 24 185 24 L 185 84 Z" fill="#10B981" fill-opacity="0.15" />

    <!-- Peak Loss Point positioned in open right quadrant free of badge collision -->
    <circle cx="140" cy="26" r="3.2" fill="#059669" stroke="#FFFFFF" stroke-width="1.2" />
    {halo_txt(140, 18, "Peak Loss Point (PoT)", color="#065F46", size="5.4", weight="bold")}
  </g>
</svg>"""


GENERATORS = {
    "fastdrought": generate_fastdrought_svg,
    "fastflood": generate_fastflood_svg,
    "fastwave": generate_fastwave_svg,
    "fastwildfire": generate_fastwildfire_svg,
    "fastwind": generate_fastwind_svg,
    "fastheat": generate_fastheat_svg,
    "fastslide": generate_fastslide_svg,
    "fastnoise": generate_fastnoise_svg,
    "fastexposure": generate_fastexposure_svg,
}

def generate_all():
    OUTPUT_DIR.mkdir(parents=True, exist_ok=True)
    for name, gen_fn in GENERATORS.items():
        svg_content = gen_fn()
        file_path = OUTPUT_DIR / f"diagram_{name}.svg"
        with open(file_path, "w", encoding="utf-8") as f:
            f.write(svg_content)
        print(f"Generated hazard-specific diagram: {file_path}")
    print("All 9 custom hazard-specific diagrams generated successfully.")

if __name__ == "__main__":
    generate_all()
