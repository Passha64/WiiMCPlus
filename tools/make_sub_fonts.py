# Builds the subtitle fonts, one per language (docs/SUBTITLES.md): each file
# has only the letters of its language (plus the basic Latin letters, numbers
# and punctuation that turn up in every subtitle), so a video loads only the
# one it needs. TrueType outlines (glyf), no hinting.
#   latin.ttf  Noto Sans Bold: Western and Central European, Turkish, Vietnamese...
#   cyr.ttf    Noto Sans Bold: Russian, Ukrainian, Bulgarian, Serbian...
#   greek.ttf  Noto Sans Bold
#   jp.ttf     Noto Sans CJK JP Bold: kana + all of JIS X 0208 (levels 1 and 2)
#   sc.ttf     Noto Sans CJK SC Bold: all of GB2312 (simplified Chinese)
#   tc.ttf     Noto Sans CJK TC Bold: Big5 (traditional Chinese)
#   ko.ttf     Noto Sans CJK KR Bold: all modern hangul (11172 syllables)
#   mono.ttf   Noto Sans Mono Bold: the closed captions of US TV (tracks "CC")
# usage (from the repo root): python3 tools/make_sub_fonts.py <noto dir> <out dir>
#   <noto dir> has NotoSans-Bold.ttf and NotoSansMono-Bold.ttf (notofonts.github.io,
#   OFL); the CJK ones come from the Debian package fonts-noto-cjk (NotoSansCJK-Bold.ttc)
import sys, os
from fontTools.ttLib import TTFont, TTCollection, newTable
from fontTools import subset
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.pens.cu2quPen import Cu2QuPen

src, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
CJK = '/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc'

def rng(a, b): return set(range(a, b + 1))
def enc(codec, r1, r2):
    o = set()
    for b1 in range(*r1):
        for b2 in range(*r2):
            try:
                c = bytes([b1, b2]).decode(codec)
                if len(c) == 1: o.add(ord(c))
            except Exception: pass
    return o

BASIC = rng(0x20, 0x7E) | rng(0xA0, 0xFF) | rng(0x2010, 0x2027) | rng(0x2030, 0x203A) | {0x20AC, 0x2122, 0x266A, 0x266B}
LATIN = BASIC | rng(0x100, 0x24F) | rng(0x300, 0x36F) | rng(0x1E00, 0x1EFF) | rng(0x2000, 0x206F) | rng(0x20A0, 0x20CF) | rng(0x2100, 0x214F)
CYR = BASIC | rng(0x400, 0x52F) | rng(0x1C80, 0x1C8F) | rng(0x2DE0, 0x2DFF) | rng(0xA640, 0xA69F) | {0x2116}
GREEK = BASIC | rng(0x370, 0x3FF) | rng(0x1F00, 0x1FFF)
CJKPUNCT = BASIC | rng(0x3000, 0x303F) | rng(0xFF00, 0xFFEF) | rng(0x2000, 0x206F) | rng(0x2460, 0x24FF) | rng(0x25A0, 0x25FF) | rng(0x2600, 0x26FF)
JP = CJKPUNCT | rng(0x3040, 0x30FF) | rng(0x31F0, 0x31FF) | enc('shift_jis', (0x81, 0xF0), (0x40, 0xFD))
SC = CJKPUNCT | enc('gb2312', (0xA1, 0xF8), (0xA1, 0xFF))
TC = CJKPUNCT | rng(0x3100, 0x312F) | enc('big5', (0xA1, 0xFA), (0x40, 0xFF))
KO = CJKPUNCT | rng(0xAC00, 0xD7A3) | rng(0x3130, 0x318F) | rng(0x1100, 0x11FF)

def to_glyf(f):
    """CFF outlines -> TrueType quadratic ones (as the menu fonts, tools/make_jp_font.py)"""
    order = f.getGlyphOrder()
    gs = f.getGlyphSet()
    glyf = newTable('glyf'); glyf.glyphOrder = order; glyf.glyphs = {}
    for name in order:
        pen = TTGlyphPen(gs)
        gs[name].draw(Cu2QuPen(pen, 1.0, reverse_direction=True))
        glyf.glyphs[name] = pen.glyph()
    f['glyf'] = glyf; f['loca'] = newTable('loca')
    maxp = newTable('maxp'); maxp.tableVersion = 0x00010000
    for k in ('maxZones', 'maxTwilightPoints', 'maxStorage', 'maxFunctionDefs', 'maxInstructionDefs',
              'maxStackElements', 'maxSizeOfInstructions', 'maxComponentElements', 'maxComponentDepth',
              'maxPoints', 'maxContours', 'maxCompositePoints', 'maxCompositeContours', 'numGlyphs'):
        setattr(maxp, k, 0)
    maxp.maxZones = 1; maxp.numGlyphs = len(order)
    f['maxp'] = maxp
    for t in ('CFF ', 'VORG'):
        if t in f: del f[t]
    f['head'].glyphDataFormat = 0
    f['post'].formatType = 3.0
    f.sfntVersion = '\0\1\0\0'

def make(font, chars, name):
    have = set(font.getBestCmap())
    opts = subset.Options()
    opts.hinting = False
    opts.layout_features = ['kern', 'locl', 'ccmp', 'liga', 'mark', 'mkmk', 'vert']
    opts.name_IDs = [0, 1, 2, 3, 4, 5, 6]   # copyright, names, version: the OFL wants them kept
    opts.notdef_outline = True
    opts.glyph_names = False
    s = subset.Subsetter(opts)
    s.populate(unicodes=chars & have)
    s.subset(font)
    if 'CFF ' in font:
        to_glyf(font)
    path = os.path.join(out, name)
    font.save(path)
    miss = len(chars - have)
    print('%-10s %5d characters, %6d KB%s' % (name, len(chars & have), os.path.getsize(path) // 1024,
          ('  (%d not in the source font)' % miss) if miss else ''))

ttc = TTCollection(CJK)
make(TTFont(os.path.join(src, 'NotoSans-Bold.ttf')), LATIN, 'latin.ttf')
make(TTFont(os.path.join(src, 'NotoSans-Bold.ttf')), CYR, 'cyr.ttf')
make(TTFont(os.path.join(src, 'NotoSans-Bold.ttf')), GREEK, 'greek.ttf')
make(TTFont(os.path.join(src, 'NotoSansMono-Bold.ttf')), BASIC, 'mono.ttf')
make(TTCollection(CJK).fonts[0], JP, 'jp.ttf')
make(TTCollection(CJK).fonts[2], SC, 'sc.ttf')
make(TTCollection(CJK).fonts[3], TC, 'tc.ttf')
make(TTCollection(CJK).fonts[1], KO, 'ko.ttf')
