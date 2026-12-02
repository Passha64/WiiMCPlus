# Builds fonts/subtitles/emoji.ttf, the subtitle font for what the language
# fonts do not have (docs/SUBTITLES.md):
#   - the common emoji of the menu (source/fonts/emoji.ttf, Noto Emoji 700, OFL)
#   - the music notes U+266A and U+266B, from DejaVu Sans Bold (free license),
#     which YouTube's subtitles put around the lyrics
#   - empty glyphs, without width, for what is not drawn: variation selectors,
#     joiners, skin tones, tags (otherwise each is a box)
# usage (from the repo root):
#   python3 tools/make_sub_emoji.py source/fonts/emoji.ttf DejaVuSans-Bold.ttf hbc/fonts/subtitles/emoji.ttf
import sys
from fontTools.ttLib import TTFont
from fontTools.pens.ttGlyphPen import TTGlyphPen

src, dejavu, out = sys.argv[1:4]
f = TTFont(src)
d = TTFont(dejavu)
assert f['head'].unitsPerEm == d['head'].unitsPerEm  # both 2048: the glyphs go over as they are

order = f.getGlyphOrder()
glyf, hmtx = f['glyf'], f['hmtx']
cmaps = [t for t in f['cmap'].tables if t.isUnicode()]
dcmap = d.getBestCmap()

def add(name, glyph, width, codes):
    if name not in glyf.glyphs:
        order.append(name)
        glyf.glyphs[name] = glyph
        hmtx.metrics[name] = (width, 0)
    for t in cmaps:
        for c in codes:
            if c <= 0xFFFF or t.format == 12:
                t.cmap[c] = name

for cp in (0x266A, 0x266B):
    g = d['glyf'][dcmap[cp]]
    g.expand(d['glyf'])
    if g.isComposite():
        pen = TTGlyphPen(d.getGlyphSet())
        d.getGlyphSet()[dcmap[cp]].draw(pen)
        g = pen.glyph()
    add('uni%04X' % cp, g, d['hmtx'][dcmap[cp]][0], [cp])

empty = TTGlyphPen(None).glyph()
invisible = [0x200D, 0xFE0E, 0xFE0F, 0x20E3] + list(range(0x1F3FB, 0x1F400)) + list(range(0xE0020, 0xE0080))
add('invisible', empty, 0, invisible)

# formats 4 can't hold code points over 0xFFFF: a format 12 table is needed for them
if not any(t.format == 12 for t in cmaps):
    from fontTools.ttLib.tables._c_m_a_p import cmap_format_12
    t12 = cmap_format_12(12); t12.platformID, t12.platEncID, t12.language = 3, 10, 0
    t12.cmap = dict(f.getBestCmap()); t12.cmap.update({c: 'invisible' for c in invisible})
    t12.cmap.update({0x266A: 'uni266A', 0x266B: 'uni266B'})
    f['cmap'].tables.append(t12)

f.setGlyphOrder(order)
f['maxp'].numGlyphs = len(order)
f.save(out)
c = TTFont(out).getBestCmap()
print(out, len(c), 'code points;', 'notes' if 0x266A in c else 'NO NOTES', 'invisible' if 0x1F3FB in c else 'NO INVISIBLE')
