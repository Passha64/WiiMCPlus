#!/usr/bin/env python3
# Regenerates source/utils/font_cover.c from hbc/fonts/jp.ttf: one bit per
# character between COVER_LO and COVER_HI, set when jp.ttf has it.
# FontLevelFor() uses the table to decide whether a name needs jp.ttf or the
# bigger cjk.ttf.
#
# usage (from the repo root), after tools/make_jp_font.py:
#   python3 tools/make_font_cover.py
# needs fontTools (pip install fonttools)
from fontTools.ttLib import TTFont

LO, HI = 0x2E80, 0x10000
HEAD = '/****************************************************************************\n * font_cover.c - which font a character needs (generated from hbc/fonts/jp.ttf by\n * tools/make_font_cover.py; run it again whenever jp.ttf changes)\n *\n * 0: the built-in menu font, 1: cyr.ttf (Cyrillic), 2: jp.ttf (Japanese),\n * 3: cjk.ttf (Japanese, Chinese, Korean); each has the ones before (fix275)\n ***************************************************************************/\n#define COVER_LO 0x2E80\n#define COVER_HI 0x10000\n\nstatic const unsigned char jp_cover[] = {\n'
TAIL = "\n};\n\nint FontLevelFor(unsigned int c)\n{\n\tif((c >= 0x0400 && c <= 0x052F) || c == 0x2116)\n\t\treturn 1; // Cyrillic (and No): cyr.ttf\n\tif((c >= 0x1100 && c <= 0x11FF) || (c >= 0x3130 && c <= 0x318F) || (c >= 0xAC00 && c <= 0xD7AF))\n\t\treturn 3; // hangul: only in cjk.ttf\n\tif(c < COVER_LO || c >= COVER_HI)\n\t\treturn 0;\n\tif(jp_cover[(c - COVER_LO) >> 3] & (1 << ((c - COVER_LO) & 7)))\n\t\treturn 2;\n\t// CJK characters and symbols that jp.ttf doesn't have\n\tif((c >= 0x2E80 && c <= 0x9FFF) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFF00 && c <= 0xFFEF))\n\t\treturn 3;\n\treturn 0;\n}\n"

cmap = TTFont('hbc/fonts/jp.ttf').getBestCmap()
bits = bytearray((HI - LO + 7) // 8)
for c in cmap:
    if LO <= c < HI:
        bits[(c - LO) >> 3] |= 1 << ((c - LO) & 7)
rows = ['\t' + ''.join('0x%02x,' % x for x in bits[i:i + 24]) for i in range(0, len(bits), 24)]
with open('source/utils/font_cover.c', 'w', newline='\n') as f:
    f.write(HEAD + '\n'.join(rows) + TAIL)
print('source/utils/font_cover.c: %d characters from fonts/jp.ttf' % sum(bin(x).count('1') for x in bits))
