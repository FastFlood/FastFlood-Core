#!/usr/bin/env python3
# data/fonts/NotoSansCJK-FastHazard.ttf: the Chinese and Japanese characters of the interface, for where no font of the
# system has them (the browser and the Android app have none; a Linux without CJK fonts). The characters of the
# translations (tools/i18n/translations.tsv) and the names of the languages, all kana, the CJK punctuation and the
# fullwidth forms, cut from Noto Sans CJK SC Regular (it has the kana too) and converted to TrueType outlines (Dear
# ImGui reads them with stb_truetype). Run it again when the translations change.
#
#   python3 tools/fonts/make_cjk_subset.py [NotoSansCJK-Regular.ttc]
#
# (pip install fonttools; the .ttc of Noto Sans CJK: fonts-noto-cjk on Debian and Ubuntu, or
# https://github.com/notofonts/noto-cjk; the licence of the result: data/fonts/NotoSansCJK-LICENSE.txt)

import os
import sys

from fontTools import subset
from fontTools.pens.cu2quPen import Cu2QuPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTCollection, newTable

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SOURCE = sys.argv[1] if len(sys.argv) > 1 else '/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc'
OUT = os.path.join(ROOT, 'data', 'fonts', 'NotoSansCJK-FastHazard.ttf')


def is_cjk(c):
    o = ord(c)
    return 0x2E80 <= o <= 0x9FFF or 0xF900 <= o <= 0xFAFF or 0xFF00 <= o <= 0xFFEF or 0x3000 <= o <= 0x303F


def main():
    with open(os.path.join(ROOT, 'tools', 'i18n', 'translations.tsv'), encoding='utf-8') as f:
        text = f.read()
    text += '中文日本語'   # the names of the languages (visualization/ui/fhi18n.cpp)
    chars = {c for c in text if is_cjk(c)}
    chars |= {chr(c) for c in range(0x3000, 0x3100)}   # punctuation, hiragana, katakana
    chars |= {chr(c) for c in range(0xFF01, 0xFF5F)}   # fullwidth forms

    font = None
    for face in TTCollection(SOURCE).fonts:
        if face['name'].getDebugName(4) == 'Noto Sans CJK SC':
            font = face
            break
    if font is None:
        sys.exit(SOURCE + ' has no Noto Sans CJK SC')

    opts = subset.Options()
    opts.layout_features = []
    opts.name_IDs = ['*']
    opts.notdef_outline = True
    opts.hinting = False
    opts.drop_tables += ['VORG', 'vhea', 'vmtx', 'GSUB', 'GPOS', 'GDEF', 'BASE']
    sub = subset.Subsetter(opts)
    sub.populate(text=''.join(sorted(chars)))
    sub.subset(font)

    # the cubic outlines (CFF) as quadratic ones (glyf)
    glyphs = font.getGlyphSet()
    order = font.getGlyphOrder()
    glyf = {}
    for name in order:
        pen = TTGlyphPen(glyphs)
        glyphs[name].draw(Cu2QuPen(pen, 1.0, reverse_direction=True))
        glyf[name] = pen.glyph()
    font['loca'] = newTable('loca')
    table = font['glyf'] = newTable('glyf')
    table.glyphOrder = order
    table.glyphs = glyf
    del font['CFF ']
    maxp = font['maxp'] = newTable('maxp')
    maxp.tableVersion = 0x00010000
    maxp.numGlyphs = len(order)
    for a in ('maxTwilightPoints', 'maxStorage', 'maxFunctionDefs', 'maxInstructionDefs', 'maxStackElements',
              'maxSizeOfInstructions', 'maxComponentElements'):
        setattr(maxp, a, 0)
    maxp.maxZones = 1
    font['head'].glyphDataFormat = 0
    font['post'].formatType = 3.0
    font.sfntVersion = '\x00\x01\x00\x00'
    font.save(OUT)
    print(f'{OUT}: {len(chars)} characters, {len(order)} glyphs, {os.path.getsize(OUT) // 1024} KB')


if __name__ == '__main__':
    main()
