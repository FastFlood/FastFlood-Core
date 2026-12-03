#!/usr/bin/env python3
"""
FastHazard CLI Documentation to PDF Compiler
Compiles Markdown files in documentation/cli/ into clean, publication-ready PDFs.
Uses markdown-it-py for AST parsing and ReportLab for typesetting.
"""

import os
import sys
import re
import xml.sax.saxutils as saxutils
from pathlib import Path

from markdown_it import MarkdownIt

from reportlab.lib.pagesizes import A4
from reportlab.lib import colors
from reportlab.lib.units import inch, mm
from reportlab.lib.styles import getSampleStyleSheet, ParagraphStyle
from reportlab.platypus import (
    SimpleDocTemplate, Paragraph, Spacer, Table, TableStyle, Image, KeepTogether, HRFlowable, PageBreak
)
from reportlab.pdfgen import canvas
from PIL import Image as PILImage

try:
    from svglib.svglib import svg2rlg
    HAVE_SVGLIB = True
except ImportError:
    HAVE_SVGLIB = False


class NumberedCanvas(canvas.Canvas):
    """
    Two-pass canvas to calculate total page count and draw running header/footer.
    """
    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self._saved_page_states = []

    def showPage(self):
        self._saved_page_states.append(dict(self.__dict__))
        self._startPage()

    def save(self):
        num_pages = len(self._saved_page_states)
        for state in self._saved_page_states:
            self.__dict__.update(state)
            self.draw_page_decorations(num_pages)
            super().showPage()
        super().save()

    def draw_page_decorations(self, page_count):
        self.saveState()
        self.setFont(FONT_BODY, 8)
        self.setFillColor(colors.HexColor("#64748B"))  # Slate-500

        width, height = self._pagesize
        left_margin = 40
        right_margin = width - 40
        bottom_margin = 28
        top_margin = height - 28

        # Running header on pages 2+
        if self._pageNumber > 1:
            header_text = getattr(self, "doc_title", "FastHazard CLI Documentation")
            self.drawString(left_margin, top_margin, header_text)
            self.drawRightString(right_margin, top_margin, "FastHazard Kernel Reference")
            self.setStrokeColor(colors.HexColor("#E2E8F0"))
            self.setLineWidth(0.5)
            self.line(left_margin, top_margin - 4, right_margin, top_margin - 4)

        # Running footer on all pages
        footer_left = "FastHazard Commercial Property • All Rights Reserved"
        footer_right = f"Page {self._pageNumber} of {page_count}"
        self.drawString(left_margin, bottom_margin, footer_left)
        self.drawRightString(right_margin, bottom_margin, footer_right)
        self.setStrokeColor(colors.HexColor("#E2E8F0"))
        self.setLineWidth(0.5)
        self.line(left_margin, bottom_margin + 10, right_margin, bottom_margin + 10)

        self.restoreState()


from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfbase.pdfmetrics import registerFontFamily

# Setup typography fonts with fallback
FONT_BODY = "Helvetica"
FONT_BOLD = "Helvetica-Bold"
FONT_ITALIC = "Helvetica-Oblique"
FONT_BOLD_ITALIC = "Helvetica-BoldOblique"

windows_arial = Path("C:/Windows/Fonts/arial.ttf")
if windows_arial.exists():
    try:
        pdfmetrics.registerFont(TTFont("Arial", str(windows_arial)))
        pdfmetrics.registerFont(TTFont("Arial-Italic", "C:/Windows/Fonts/ariali.ttf"))
        pdfmetrics.registerFont(TTFont("Arial-Bold", "C:/Windows/Fonts/arialbd.ttf"))
        pdfmetrics.registerFont(TTFont("Arial-BoldItalic", "C:/Windows/Fonts/arialbi.ttf"))
        registerFontFamily("Arial", normal="Arial", bold="Arial-Bold", italic="Arial-Italic", boldItalic="Arial-BoldItalic")
        FONT_BODY = "Arial"
        FONT_BOLD = "Arial-Bold"
        FONT_ITALIC = "Arial-Italic"
        FONT_BOLD_ITALIC = "Arial-BoldItalic"
    except Exception as e:
        print(f"Font registration fallback: {e}")

windows_seguisym = Path("C:/Windows/Fonts/seguisym.ttf")
HAVE_SEGUI_SYM = False
if windows_seguisym.exists():
    try:
        pdfmetrics.registerFont(TTFont("SegoeUISymbol", str(windows_seguisym)))
        HAVE_SEGUI_SYM = True
    except Exception as e:
        print(f"SegoeUISymbol font registration fallback: {e}")

GREEK_AND_SYMBOLS = [
    (r'\\alpha', 'α'), (r'\\beta', 'β'), (r'\\gamma', 'γ'), (r'\\delta', 'δ'),
    (r'\\epsilon', 'ε'), (r'\\zeta', 'ζ'), (r'\\eta', 'η'), (r'\\theta', 'θ'),
    (r'\\iota', 'ι'), (r'\\kappa', 'κ'), (r'\\lambda', 'λ'), (r'\\mu', 'μ'),
    (r'\\nu', 'ν'), (r'\\xi', 'ξ'), (r'\\pi', 'π'), (r'\\rho', 'ρ'),
    (r'\\sigma', 'σ'), (r'\\tau', 'τ'), (r'\\phi', 'φ'), (r'\\chi', 'χ'),
    (r'\\psi', 'ψ'), (r'\\omega', 'ω'),
    (r'\\Gamma', 'Γ'), (r'\\Delta', 'Δ'), (r'\\Theta', 'Θ'), (r'\\Lambda', 'Λ'),
    (r'\\Xi', 'Ξ'), (r'\\Pi', 'Π'), (r'\\Sigma', 'Σ'), (r'\\Phi', 'Φ'),
    (r'\\Psi', 'Ψ'), (r'\\Omega', 'Ω'),
    (r'\\partial', '∂'), (r'\\infty', '∞'), (r'\\approx', '≈'),
    (r'\\le', '≤'), (r'\\leq', '≤'), (r'\\ge', '≥'), (r'\\geq', '≥'), (r'\\ne', '≠'),
    (r'\\times', '×'), (r'\\cdot', '·'), (r'\\pm', '±'), (r'\\sum', '∑'),
    (r'\\prod', '∏'), (r'\\int', '∫'), (r'\\sqrt', '√'),
    (r'\\to', '→'),
]

def parse_fractions(text: str) -> str:
    """Parses LaTeX fractions handling nested braces in numerator and denominator."""
    for _ in range(10):
        idx = text.find(r'\frac')
        if idx == -1:
            break
        b1_start = text.find('{', idx)
        if b1_start == -1:
            break
        count = 0
        b1_end = -1
        for i in range(b1_start, len(text)):
            if text[i] == '{':
                count += 1
            elif text[i] == '}':
                count -= 1
                if count == 0:
                    b1_end = i
                    break
        if b1_end == -1:
            break
        b2_start = text.find('{', b1_end)
        if b2_start == -1 or text[b1_end+1:b2_start].strip() != '':
            break
        count = 0
        b2_end = -1
        for i in range(b2_start, len(text)):
            if text[i] == '{':
                count += 1
            elif text[i] == '}':
                count -= 1
                if count == 0:
                    b2_end = i
                    break
        if b2_end == -1:
            break
        num = text[b1_start+1:b1_end]
        den = text[b2_start+1:b2_end]
        text = text[:idx] + f"({num} / {den})" + text[b2_end+1:]
    return text

def format_latex_math(math_expr: str) -> str:
    """Translates LaTeX math equations into clean ReportLab XML markup."""
    s = math_expr.strip()
    if s.startswith('$$') and s.endswith('$$'):
        s = s[2:-2].strip()
    elif s.startswith('$') and s.endswith('$'):
        s = s[1:-1].strip()

    # Clean double bars \|...\|
    s = s.replace(r'\|', '|')

    # Remove LaTeX left/right bracket sizing
    s = re.sub(r'\\left\s*([\[\(\{\|])', r'\1', s)
    s = re.sub(r'\\right\s*([\]\)\}\|])', r'\1', s)

    # Text macros
    s = re.sub(r'\\(?:text|mathrm|operatorname)\{([^{}]+)\}', r'\1', s)
    s = re.sub(r'\\(?:mathbf|boldsymbol)\{([^{}]+)\}', r'<b>\1</b>', s)

    # Parse fractions before sub/sup
    s = parse_fractions(s)

    # Accents & special styles
    s = re.sub(r'\\bar\{([^{}]+)\}', lambda m: m.group(1) + '\u0304', s)
    s = re.sub(r'\\overline\{([^{}]+)\}', lambda m: m.group(1) + '\u0304', s)
    s = re.sub(r'\\mathcal\{([^{}]+)\}', r'\1', s)

    # Prime and degree
    s = s.replace(r'^\prime', '′').replace(r'^{\prime}', '′').replace(r'\prime', '′')
    s = s.replace(r'^\circ', '°').replace(r'^{\circ}', '°').replace(r'\circ', '°')

    # Segoe UI Symbol specials: ∇, ⊗, ∈, ∉
    if HAVE_SEGUI_SYM:
        segoe_symbols = [
            (r'\\nabla', '<font face="SegoeUISymbol">\u2207</font>'),
            (r'\\otimes', '<font face="SegoeUISymbol">\u2297</font>'),
            (r'\\in', '<font face="SegoeUISymbol">\u2208</font>'),
            (r'\\notin', '<font face="SegoeUISymbol">\u2209</font>'),
        ]
        for pat, sym in segoe_symbols:
            s = re.sub(pat + r'(?![a-zA-Z])', sym, s)
    else:
        s = s.replace(r'\nabla', '∇').replace(r'\otimes', '⊗').replace(r'\in', '∈')

    # Greek letters and standard symbols
    for pattern, sym in GREEK_AND_SYMBOLS:
        s = re.sub(pattern + r'(?![a-zA-Z])', sym, s)

    # Standard math functions
    s = re.sub(r'\\(min|max|sin|cos|tan|log|exp|det)(?![a-zA-Z])', r'\1', s)

    # Subscripts
    s = re.sub(r'_\{([^{}]+)\}', r'<sub>\1</sub>', s)
    s = re.sub(r'_([a-zA-Z0-9α-ωΑ-Ω])', r'<sub>\1</sub>', s)

    # Superscripts
    s = re.sub(r'\^\{([^{}]+)\}', r'<sup>\1</sup>', s)
    s = re.sub(r'\^([a-zA-Z0-9α-ωΑ-Ω\-+])', r'<sup>\1</sup>', s)

    # Clean spacing and primes
    s = s.replace(r'\,', ' ').replace(r'\;', ' ').replace(r'\ ', ' ')
    s = s.replace("'", '′')

    # Remove any remaining LaTeX backslashes
    s = re.sub(r'\\([a-zA-Z]+)', r'\1', s)
    s = s.replace('\\', '')

    return f'<i>{s}</i>'

CURRENT_MATH_STORE = {}

def clean_inline_html(text: str) -> str:
    """Restores formatted LaTeX math placeholders into clean ReportLab XML."""
    global CURRENT_MATH_STORE
    for key, raw_math in CURRENT_MATH_STORE.items():
        if key in text:
            formatted = format_latex_math(raw_math)
            text = text.replace(key, formatted)
    return text

def inline_to_xml(children) -> str:
    """Converts markdown-it inline token children to ReportLab Paragraph XML string."""
    if not children:
        return ""
    
    parts = []
    for c in children:
        if c.type == "text":
            parts.append(saxutils.escape(c.content))
        elif c.type == "code_inline":
            code_text = saxutils.escape(c.content)
            parts.append(f'<font face="Courier" color="#0F172A"><b>{code_text}</b></font>')
        elif c.type == "strong_open":
            parts.append("<b>")
        elif c.type == "strong_close":
            parts.append("</b>")
        elif c.type == "em_open":
            parts.append("<i>")
        elif c.type == "em_close":
            parts.append("</i>")
        elif c.type == "link_open":
            parts.append(f'<font color="#0284C7"><u>')
        elif c.type == "link_close":
            parts.append("</u></font>")
        elif c.type == "softbreak":
            parts.append(" ")
        elif c.type == "hardbreak":
            parts.append("<br/>")
        elif c.type == "image":
            pass
        elif hasattr(c, "children") and c.children:
            parts.append(inline_to_xml(c.children))
        else:
            if hasattr(c, "content") and c.content:
                parts.append(saxutils.escape(c.content))

    raw_html = "".join(parts)
    return clean_inline_html(raw_html)


def create_code_block_flowable(code_text: str, usable_width: float) -> Table:
    """Creates a beautifully styled code block box."""
    lines = code_text.strip().split("\n")
    escaped_lines = [saxutils.escape(line) for line in lines]
    formatted_code = "<br/>".join(escaped_lines)
    # Replace spaces with non-breaking spaces for indentation
    formatted_code = formatted_code.replace("  ", "&nbsp;&nbsp;")

    code_style = ParagraphStyle(
        name="CodeBlockText",
        fontName="Courier",
        fontSize=7.0,
        leading=9.0,
        textColor=colors.HexColor("#0F172A")
    )
    p = Paragraph(formatted_code, code_style)
    
    table = Table([[p]], colWidths=[usable_width])
    table.setStyle(TableStyle([
        ('BACKGROUND', (0, 0), (-1, -1), colors.HexColor("#F8FAFC")),
        ('BOX', (0, 0), (-1, -1), 0.75, colors.HexColor("#CBD5E1")),
        ('TOPPADDING', (0, 0), (-1, -1), 5),
        ('BOTTOMPADDING', (0, 0), (-1, -1), 5),
        ('LEFTPADDING', (0, 0), (-1, -1), 8),
        ('RIGHTPADDING', (0, 0), (-1, -1), 8),
    ]))
    return table


def build_pdf_from_markdown(md_path: Path, output_pdf_path: Path):
    """Parses a Markdown documentation file and compiles it into a styled PDF."""
    print(f"Compiling {md_path.name} -> {output_pdf_path.name}...")
    
    with open(md_path, "r", encoding="utf-8") as f:
        md_text = f.read()

    global CURRENT_MATH_STORE
    CURRENT_MATH_STORE = {}

    def protect_display_math(match):
        key = f"DISPMATHPH{len(CURRENT_MATH_STORE)}PH"
        CURRENT_MATH_STORE[key] = match.group(0)
        return f"\n\n{key}\n\n"
        
    def protect_inline_math(match):
        key = f"INLMATHPH{len(CURRENT_MATH_STORE)}PH"
        CURRENT_MATH_STORE[key] = match.group(0)
        return key

    # First protect display equations ($$...$$)
    md_text = re.sub(r'\$\$([^\$]+)\$\$', protect_display_math, md_text, flags=re.DOTALL)
    # Then protect inline equations ($...$)
    md_text = re.sub(r'\$([^\$]+)\$', protect_inline_math, md_text)

    md = MarkdownIt().enable('table')
    tokens = md.parse(md_text)

    # Document Geometry
    page_width, page_height = A4
    margin = 40  # ~0.55 inch
    usable_width = page_width - (2 * margin)

    # Styles
    base_styles = getSampleStyleSheet()
    
    title_style = ParagraphStyle(
        "DocTitle",
        parent=base_styles["Heading1"],
        fontName=FONT_BOLD,
        fontSize=18,
        leading=22,
        textColor=colors.HexColor("#1E3A8A"),  # Deep Navy
        spaceBefore=0,
        spaceAfter=3,
        keepWithNext=True
    )

    h1_style = ParagraphStyle(
        "CustomH1",
        parent=base_styles["Heading1"],
        fontName=FONT_BOLD,
        fontSize=13,
        leading=16,
        textColor=colors.HexColor("#1E3A8A"),
        spaceBefore=10,
        spaceAfter=4,
        keepWithNext=True
    )

    h2_style = ParagraphStyle(
        "CustomH2",
        parent=base_styles["Heading2"],
        fontName=FONT_BOLD,
        fontSize=10.5,
        leading=13.5,
        textColor=colors.HexColor("#1E40AF"),
        spaceBefore=8,
        spaceAfter=3,
        keepWithNext=True
    )

    h3_style = ParagraphStyle(
        "CustomH3",
        parent=base_styles["Heading3"],
        fontName=FONT_BOLD,
        fontSize=9,
        leading=11.5,
        textColor=colors.HexColor("#0D9488"),  # Teal
        spaceBefore=6,
        spaceAfter=2,
        keepWithNext=True
    )

    body_style = ParagraphStyle(
        "CustomBody",
        parent=base_styles["Normal"],
        fontName=FONT_BODY,
        fontSize=8.0,
        leading=10.5,
        textColor=colors.HexColor("#334155"),  # Slate-700
        spaceBefore=2,
        spaceAfter=2
    )

    bullet_style = ParagraphStyle(
        "CustomBullet",
        parent=body_style,
        leftIndent=12,
        firstLineIndent=-8,
        spaceBefore=1,
        spaceAfter=1
    )

    table_header_style = ParagraphStyle(
        "TableHeader",
        parent=base_styles["Normal"],
        fontName=FONT_BOLD,
        fontSize=7.0,
        leading=8.5,
        textColor=colors.white
    )

    table_cell_style = ParagraphStyle(
        "TableCell",
        parent=base_styles["Normal"],
        fontName=FONT_BODY,
        fontSize=7.0,
        leading=8.5,
        textColor=colors.HexColor("#1E293B")
    )

    # Document Flowables
    flowables = []
    doc_title = md_path.stem.capitalize()

    # Pre-scan for logos in first 10 tokens
    company_logo_path = None
    model_logo_path = None
    first_h1_text = None

    for i, t in enumerate(tokens[:15]):
        if t.type == "heading_open" and t.tag == "h1":
            if i + 1 < len(tokens) and tokens[i + 1].type == "inline":
                first_h1_text = tokens[i + 1].content.strip()
                doc_title = first_h1_text.replace("CLI Documentation", "").strip()
        elif t.type == "inline":
            for c in (t.children or []):
                if c.type == "image":
                    src = c.attrs.get("src", "")
                    img_path = (md_path.parent / src).resolve()
                    if "fasthazard" in src.lower():
                        company_logo_path = img_path
                    else:
                        model_logo_path = img_path

    # Construct Header Banner
    header_cells = []
    # Left: Company Logo
    if company_logo_path and company_logo_path.exists():
        im_comp = Image(str(company_logo_path), width=105, height=48)
        header_cells.append(im_comp)
    else:
        header_cells.append(Paragraph("<b>FastHazard</b>", title_style))

    # Center: Title
    title_p = Paragraph(f"<b>{first_h1_text or doc_title}</b><br/><font size=7.5 color='#64748B'>Technical CLI Reference &amp; Adaptation Guide</font>", title_style)
    header_cells.append(title_p)

    # Right: Model Logo
    if model_logo_path and model_logo_path.exists():
        im_model = Image(str(model_logo_path), width=48, height=48)
        header_cells.append(im_model)
    else:
        header_cells.append(Paragraph("", body_style))

    header_table = Table([header_cells], colWidths=[115, usable_width - 170, 55])
    header_table.setStyle(TableStyle([
        ('VALIGN', (0, 0), (-1, -1), 'MIDDLE'),
        ('ALIGN', (0, 0), (0, 0), 'LEFT'),
        ('ALIGN', (1, 0), (1, 0), 'LEFT'),
        ('ALIGN', (2, 0), (2, 0), 'RIGHT'),
        ('BOTTOMPADDING', (0, 0), (-1, -1), 4),
        ('TOPPADDING', (0, 0), (-1, -1), 0),
        ('LEFTPADDING', (0, 0), (-1, -1), 0),
        ('RIGHTPADDING', (0, 0), (-1, -1), 0),
    ]))
    flowables.append(header_table)
    flowables.append(HRFlowable(width="100%", thickness=1.0, color=colors.HexColor("#1E3A8A"), spaceBefore=4, spaceAfter=6))

    # Parser State Machine
    idx = 0
    in_list = False
    list_type = None  # 'bullet' or 'ordered'
    ordered_counter = 1
    in_table = False
    table_rows = []
    current_row = []
    is_table_header = False

    while idx < len(tokens):
        token = tokens[idx]

        # Skip H1 and header image tokens since they are handled in banner
        if token.type == "heading_open" and token.tag == "h1":
            idx += 1
            while idx < len(tokens) and tokens[idx].type != "heading_close":
                idx += 1
            idx += 1
            continue

        # Check for HTML comments or blocks like <!-- pagebreak -->
        if token.type == "html_block":
            if "pagebreak" in token.content.lower() or "newpage" in token.content.lower() or "page-break" in token.content.lower():
                flowables.append(PageBreak())
            idx += 1
            continue

        if token.type == "paragraph_open":
            # Check if this paragraph contains pagebreak or images
            if idx + 1 < len(tokens) and tokens[idx + 1].type == "inline":
                inline_tok = tokens[idx + 1]
                # Check for pagebreak in inline html
                has_pagebreak = any(
                    c.type == "html_inline" and ("pagebreak" in c.content.lower() or "newpage" in c.content.lower() or "page-break" in c.content.lower())
                    for c in (inline_tok.children or [])
                )
                if has_pagebreak:
                    flowables.append(PageBreak())
                    idx += 3
                    continue

                # Check for images
                images = [c for c in (inline_tok.children or []) if c.type == "image"]
                if images:
                    # If this paragraph contains the top banner logos, skip them (they are in header banner)
                    is_banner = any(
                        "fasthazard" in (c.attrs.get("src", "")).lower() or 
                        "house_" in (c.attrs.get("src", "")).lower() or 
                        "housen_" in (c.attrs.get("src", "")).lower()
                        for c in images
                    ) and idx < 20

                    if is_banner:
                        idx += 3
                        continue
                    
                    # Otherwise, render content images!
                    for img_node in images:
                        src = img_node.attrs.get("src", "")
                        img_path = (md_path.parent / src).resolve()
                        if not img_path.exists():
                            continue
                        
                        # If a 300-DPI PNG companion exists for SVG, prefer it for ReportLab
                        # to ensure pixel-perfect anti-aliasing, exact LaTeX math, and no svglib font drops
                        png_companion = img_path.with_suffix(".png")
                        if png_companion.exists():
                            img_path = png_companion

                        if img_path.suffix.lower() == ".svg" and HAVE_SVGLIB:
                            try:
                                drawing = svg2rlg(str(img_path))
                                if drawing:
                                    max_w = min(usable_width, 480.0)
                                    max_h = 148.0
                                    scale = min(max_w / float(drawing.width), max_h / float(drawing.height))
                                    drawing.width = drawing.width * scale
                                    drawing.height = drawing.height * scale
                                    drawing.scale(scale, scale)
                                    tbl = Table([[drawing]], colWidths=[usable_width])
                                    tbl.setStyle(TableStyle([
                                        ('ALIGN', (0, 0), (-1, -1), 'CENTER'),
                                        ('VALIGN', (0, 0), (-1, -1), 'MIDDLE'),
                                        ('LEFTPADDING', (0, 0), (-1, -1), 0),
                                        ('RIGHTPADDING', (0, 0), (-1, -1), 0),
                                        ('TOPPADDING', (0, 0), (-1, -1), 2),
                                        ('BOTTOMPADDING', (0, 0), (-1, -1), 4),
                                    ]))
                                    flowables.append(tbl)
                            except Exception as e:
                                print(f"Error rendering SVG {img_path}: {e}")
                        else:
                            try:
                                pil_img = PILImage.open(img_path)
                                w, h = pil_img.size
                                aspect = h / w
                                target_w = min(usable_width, 480.0)
                                target_h = target_w * aspect
                                if target_h > 150.0:
                                    target_h = 150.0
                                    target_w = target_h / aspect
                                if "explainers" in img_path.parts:
                                    # Illustrated explainer figures: use the full text width, keep aspect ratio
                                    target_w = usable_width
                                    target_h = target_w * aspect
                                    max_h_expl = 0.50 * (A4[1] - 2 * margin)
                                    if target_h > max_h_expl:
                                        target_h = max_h_expl
                                        target_w = target_h / aspect
                                rl_img = Image(str(img_path), width=target_w, height=target_h)
                                tbl = Table([[rl_img]], colWidths=[usable_width])
                                tbl.setStyle(TableStyle([
                                    ('ALIGN', (0, 0), (-1, -1), 'CENTER'),
                                    ('VALIGN', (0, 0), (-1, -1), 'MIDDLE'),
                                    ('LEFTPADDING', (0, 0), (-1, -1), 0),
                                    ('RIGHTPADDING', (0, 0), (-1, -1), 0),
                                    ('TOPPADDING', (0, 0), (-1, -1), 2),
                                    ('BOTTOMPADDING', (0, 0), (-1, -1), 4),
                                ]))
                                flowables.append(tbl)
                            except Exception as e:
                                print(f"Error rendering image {img_path}: {e}")
                    
                    idx += 3
                    continue

        # Heading 2, 3, 4
        if token.type == "heading_open":
            tag = token.tag
            idx += 1
            heading_content = ""
            if idx < len(tokens) and tokens[idx].type == "inline":
                heading_content = inline_to_xml(tokens[idx].children)
                idx += 1
            
            style = h1_style if tag == "h2" else (h2_style if tag == "h3" else h3_style)
            p = Paragraph(heading_content, style)
            flowables.append(p)
            idx += 1
            continue

        # Paragraph
        if token.type == "paragraph_open":
            idx += 1
            para_content = ""
            if idx < len(tokens) and tokens[idx].type == "inline":
                inline_content = tokens[idx].content.strip()
                if (inline_content.startswith("$$") and inline_content.endswith("$$")) or (inline_content in CURRENT_MATH_STORE and "DISPMATHPH" in inline_content) or (inline_content.startswith("DISPMATHPH") and inline_content.endswith("PH")):
                    # Display math equation callout
                    raw_math = CURRENT_MATH_STORE.get(inline_content, inline_content)
                    math_xml = format_latex_math(raw_math)
                    math_style = ParagraphStyle(
                        "DisplayMath",
                        parent=body_style,
                        fontName=FONT_BODY,
                        fontSize=8.0,
                        leading=10.5,
                        alignment=1,
                        textColor=colors.HexColor("#0F172A")
                    )
                    p_math = Paragraph(math_xml, math_style)
                    tbl_math = Table([[p_math]], colWidths=[usable_width])
                    tbl_math.setStyle(TableStyle([
                        ('BACKGROUND', (0, 0), (-1, -1), colors.HexColor("#F8FAFC")),
                        ('BOX', (0, 0), (-1, -1), 0.5, colors.HexColor("#E2E8F0")),
                        ('LINEBEFORE', (0, 0), (0, -1), 2.5, colors.HexColor("#1E40AF")),
                        ('ALIGN', (0, 0), (-1, -1), 'CENTER'),
                        ('VALIGN', (0, 0), (-1, -1), 'MIDDLE'),
                        ('TOPPADDING', (0, 0), (-1, -1), 2.5),
                        ('BOTTOMPADDING', (0, 0), (-1, -1), 2.5),
                        ('LEFTPADDING', (0, 0), (-1, -1), 6),
                        ('RIGHTPADDING', (0, 0), (-1, -1), 6),
                    ]))
                    flowables.append(Spacer(1, 1))
                    flowables.append(tbl_math)
                    flowables.append(Spacer(1, 2))
                    idx += 2
                    continue
                para_content = inline_to_xml(tokens[idx].children)
                idx += 1
            
            if para_content.strip():
                if in_list:
                    bullet_char = f"{ordered_counter}. " if list_type == "ordered" else "&bull; "
                    p = Paragraph(f"{bullet_char}{para_content}", bullet_style)
                else:
                    p = Paragraph(para_content, body_style)
                flowables.append(p)
            idx += 1
            continue

        # Bullet and Ordered Lists
        if token.type == "bullet_list_open":
            in_list = True
            list_type = "bullet"
            idx += 1
            continue
        elif token.type == "bullet_list_close":
            in_list = False
            list_type = None
            flowables.append(Spacer(1, 2))
            idx += 1
            continue
        elif token.type == "ordered_list_open":
            in_list = True
            list_type = "ordered"
            ordered_counter = 1
            idx += 1
            continue
        elif token.type == "ordered_list_close":
            in_list = False
            list_type = None
            flowables.append(Spacer(1, 2))
            idx += 1
            continue
        elif token.type == "list_item_open":
            if list_type == "ordered":
                ordered_counter += 1
            idx += 1
            continue
        elif token.type == "list_item_close":
            idx += 1
            continue

        # Code Block (fence)
        if token.type == "fence":
            code_content = token.content
            flowables.append(Spacer(1, 1))
            flowables.append(create_code_block_flowable(code_content, usable_width))
            flowables.append(Spacer(1, 2))
            idx += 1
            continue

        # Horizontal Rule (hr)
        if token.type == "hr":
            flowables.append(HRFlowable(width="100%", thickness=0.5, color=colors.HexColor("#E2E8F0"), spaceBefore=4, spaceAfter=4))
            idx += 1
            continue

        # Table parsing
        if token.type == "table_open":
            in_table = True
            table_rows = []
            idx += 1
            continue
        elif token.type == "table_close":
            in_table = False
            if table_rows:
                num_cols = len(table_rows[0])
                # Calculate smart proportional column widths
                if num_cols == 2:
                    col_widths = [usable_width * 0.30, usable_width * 0.70]
                elif num_cols == 3:
                    col_widths = [usable_width * 0.25, usable_width * 0.20, usable_width * 0.55]
                elif num_cols == 4:
                    col_widths = [usable_width * 0.22, usable_width * 0.16, usable_width * 0.14, usable_width * 0.48]
                else:
                    col_widths = [usable_width / num_cols] * num_cols

                t = Table(table_rows, colWidths=col_widths, repeatRows=1)
                t.setStyle(TableStyle([
                    ('BACKGROUND', (0, 0), (-1, 0), colors.HexColor("#1E3A8A")),
                    ('TEXTCOLOR', (0, 0), (-1, 0), colors.white),
                    ('ALIGN', (0, 0), (-1, -1), 'LEFT'),
                    ('VALIGN', (0, 0), (-1, -1), 'TOP'),
                    ('TOPPADDING', (0, 0), (-1, -1), 2.5),
                    ('BOTTOMPADDING', (0, 0), (-1, -1), 2.5),
                    ('LEFTPADDING', (0, 0), (-1, -1), 4),
                    ('RIGHTPADDING', (0, 0), (-1, -1), 4),
                    ('GRID', (0, 0), (-1, -1), 0.5, colors.HexColor("#CBD5E1")),
                    ('ROWBACKGROUNDS', (0, 1), (-1, -1), [colors.white, colors.HexColor("#F8FAFC")]),
                ]))
                flowables.append(Spacer(1, 2))
                flowables.append(t)
                flowables.append(Spacer(1, 3))
            idx += 1
            continue
        elif token.type == "thead_open":
            is_table_header = True
            idx += 1
            continue
        elif token.type == "thead_close":
            is_table_header = False
            idx += 1
            continue
        elif token.type == "tr_open":
            current_row = []
            idx += 1
            continue
        elif token.type == "tr_close":
            table_rows.append(current_row)
            idx += 1
            continue
        elif token.type in ("th_open", "td_open"):
            idx += 1
            cell_content = ""
            if idx < len(tokens) and tokens[idx].type == "inline":
                cell_content = inline_to_xml(tokens[idx].children)
                idx += 1
            
            style = table_header_style if is_table_header else table_cell_style
            cell_p = Paragraph(cell_content, style)
            current_row.append(cell_p)
            idx += 1
            continue

        # Catch-all
        idx += 1

    # Build Document with NumberedCanvas
    doc = SimpleDocTemplate(
        str(output_pdf_path),
        pagesize=A4,
        leftMargin=margin,
        rightMargin=margin,
        topMargin=margin,
        bottomMargin=margin
    )
    
    # Store doc_title on canvas class attribute
    NumberedCanvas.doc_title = f"FastHazard CLI • {doc_title}"
    doc.build(flowables, canvasmaker=NumberedCanvas)
    
    # Read page count from generated PDF
    page_count = "?"
    try:
        content = output_pdf_path.read_bytes()
        counts = re.findall(rb'/Count\s+(\d+)', content)
        if counts:
            page_count = str(max(int(c) for c in counts))
    except Exception:
        pass

    file_size_kb = output_pdf_path.stat().st_size // 1024
    print(f"Generated {output_pdf_path.name} ({page_count} pages, {file_size_kb} KB)")
    return output_pdf_path


def main():
    cli_dir = Path(__file__).resolve().parent / "cli"
    if not cli_dir.exists():
        print(f"Error: {cli_dir} does not exist.")
        sys.exit(1)

    # Ensure hazard-specific diagrams are generated and up to date
    try:
        from generate_publication_figures import generate_all
        generate_all()
    except Exception as e:
        print(f"Diagram generation note: {e}")

    target_models = sys.argv[1:] if len(sys.argv) > 1 else None

    md_files = sorted(cli_dir.glob("*.md"))
    if not md_files:
        print(f"No markdown files found in {cli_dir}")
        sys.exit(1)

    compiled_count = 0
    for md_file in md_files:
        model_name = md_file.stem.lower()
        if target_models:
            match = any(
                t.lower() == model_name or 
                model_name in t.lower() or 
                Path(t).stem.lower() == model_name
                for t in target_models
            )
            if not match:
                continue

        pdf_path = cli_dir / f"{md_file.stem}.pdf"
        try:
            build_pdf_from_markdown(md_file, pdf_path)
            compiled_count += 1
        except Exception as e:
            print(f"Error compiling {md_file.name}: {e}")
            import traceback
            traceback.print_exc()

    print(f"\nSuccessfully compiled {compiled_count} document(s) to PDF in {cli_dir}.")


if __name__ == "__main__":
    main()
