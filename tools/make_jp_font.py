# Builds the menu fonts with more characters, loaded only when needed
# (source/menu/menu_fonts.cpp), all with the Latin letters of WiiMC's built-in
# font and the Cyrillic of Exo 2 (fix275):
#   fonts/cyr.ttf  Latin + Cyrillic (Russian, Ukrainian, Bulgarian...), ~60 KB
#   fonts/jp.ttf   + Japanese (Noto Sans CJK JP: kana, JIS level 1 kanji)
#   fonts/cjk.ttf  + Chinese and Korean
# usage (from the repo root):
#   python3 tools/make_jp_font.py Bold 0.9 -40 hbc/fonts/cyr.ttf cyr
#   python3 tools/make_jp_font.py Bold 0.9 -40 hbc/fonts/jp.ttf
#   python3 tools/make_jp_font.py Bold 0.9 -40 hbc/fonts/cjk.ttf cjk
# needs fontTools, the Noto Sans CJK .ttc files (Debian package
# fonts-noto-cjk; not for cyr) and fonts/Exo2-wght.ttf (Google Fonts, OFL)
import sys,re
from fontTools.ttLib import TTFont, TTCollection
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.pens.cu2quPen import Cu2QuPen
from fontTools.pens.transformPen import TransformPen
from fontTools.pens.boundsPen import BoundsPen
from fontTools.pens.recordingPen import DecomposingRecordingPen
from fontTools.varLib import instancer
weight, scale, yshift, out = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), sys.argv[4]
which = sys.argv[5] if len(sys.argv) > 5 else 'jp'
base=TTFont('source/fonts/font.ttf')
def jis(lo,hi):
    o=set()
    for b1 in range(0x81,0xF0):
        for b2 in range(0x40,0xFD):
            c=(b1<<8)|b2
            if lo<=c<=hi:
                try:o.add(ord(bytes([b1,b2]).decode('shift_jis')))
                except:pass
    return o
def enc(codec,r1,r2):
    o=set()
    for b1 in range(*r1):
        for b2 in range(*r2):
            try:
                c=bytes([b1,b2]).decode(codec)
                if len(c)==1: o.add(ord(c))
            except: pass
    return o
want=set()
if which!='cyr':
    noto=TTCollection(f'/usr/share/fonts/opentype/noto/NotoSansCJK-{weight}.ttc').fonts[0]
    want=jis(0x889F,0x9872)|set(range(0x3000,0x3100))|set(range(0xFF01,0xFF61))|set(range(0x2010,0x2070))|set(range(0x2190,0x2200))|set(range(0x25A0,0x2700))|set(range(0x2460,0x2500))
    want|=set(map(ord,open('source/lang/jp.lang',encoding='utf-8').read()))
if which=='cjk':
    want|=enc('gb2312',(0xA1,0xF8),(0xA1,0xFF))   # simplified Chinese (all of GB2312)
    want|=enc('big5',(0xA1,0xC7),(0x40,0xFF))     # traditional Chinese, common characters
    want|=enc('euc_kr',(0xA1,0xC9),(0xA1,0xFF))   # Korean: KS X 1001 hangul and symbols
    want|=set(range(0x3130,0x3190))               # hangul compatibility jamo
# Cyrillic from Exo 2 (bold), as tall as the Latin capitals of the menu font
exo=instancer.instantiateVariableFont(TTFont('fonts/Exo2-wght.ttf'),{'wght':700})
def caph(f):
    gs=f.getGlyphSet(); p=BoundsPen(gs); gs[f.getBestCmap()[ord('H')]].draw(p); return p.bounds[3]/f['head'].unitsPerEm
cyrscale=1000.0*caph(base)/caph(exo)/exo['head'].unitsPerEm
ecmap=exo.getBestCmap(); egs=exo.getGlyphSet()
cyr=[c for c in list(range(0x400,0x530))+[0x2116] if c in ecmap]
bcmap=base.getBestCmap()
ncmap=noto.getBestCmap() if which!='cyr' else {}
add=sorted(c for c in want if c not in bcmap and c in ncmap)
bgs=base.getGlyphSet()
ngs=noto.getGlyphSet() if which!='cyr' else None
order=list(base.getGlyphOrder()); glyphs={}; metrics={}
for g in order:
    p=TTGlyphPen(None); bgs[g].draw(Cu2QuPen(p,1.0,reverse_direction=True)); glyphs[g]=p.glyph()
    metrics[g]=base['hmtx'][g]
cmap=dict(bcmap)
for c in add:
    g='uni%04X'%c if c<0x10000 else 'u%X'%c
    p=TTGlyphPen(None)
    ng=ncmap[c]
    ngs[ng].draw(TransformPen(Cu2QuPen(p,1.0,reverse_direction=True),(scale,0,0,scale,0,yshift)))
    glyphs[g]=p.glyph(); order.append(g); cmap[c]=g
    adv=round(noto['hmtx'][ng][0]*scale)
    metrics[g]=(adv,0)
for c in cyr:
    if c in cmap: continue
    g='uni%04X'%c
    p=TTGlyphPen(None)
    eg=ecmap[c]
    rec=DecomposingRecordingPen(egs); egs[eg].draw(rec)  # Ё = Е + dieresis...: plain outlines
    rec.replay(TransformPen(Cu2QuPen(p,1.0,reverse_direction=True),(cyrscale,0,0,cyrscale,0,0)))
    glyphs[g]=p.glyph(); order.append(g); cmap[c]=g
    metrics[g]=(round(exo['hmtx'][eg][0]*cyrscale),0)
fb=FontBuilder(1000,isTTF=True)
fb.setupGlyphOrder(order); fb.setupCharacterMap(cmap); fb.setupGlyf(glyphs)
# lsb from glyph bounds
hm={}
gt=fb.font['glyf']
for g in order:
    gl=gt[g]; gl.recalcBounds(gt)
    hm[g]=(metrics[g][0], getattr(gl,'xMin',0) if gl.numberOfContours else 0)
fb.setupHorizontalMetrics(hm)
fb.setupHorizontalHeader(ascent=base['hhea'].ascent, descent=base['hhea'].descent)
fb.setupNameTable({'familyName':'WiiMC Plus '+which,'styleName':'Regular','copyright':'Latin: WiiMC built-in font. Cyrillic: Exo 2, Copyright 2013 The Exo 2 Project Authors. Japanese, Chinese, Korean: Noto Sans CJK, Copyright 2014-2021 Adobe. SIL Open Font License 1.1'})
o=base['OS/2']
fb.setupOS2(sTypoAscender=o.sTypoAscender,sTypoDescender=o.sTypoDescender,sTypoLineGap=o.sTypoLineGap,usWinAscent=o.usWinAscent,usWinDescent=o.usWinDescent,sxHeight=getattr(o,'sxHeight',500),sCapHeight=getattr(o,'sCapHeight',690),fsType=0)
fb.setupPost(); fb.setupMaxp()
fb.save(out)
import os; print(out,len(order),os.path.getsize(out))
