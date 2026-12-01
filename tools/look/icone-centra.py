# Centres the white icons of the rows in their 32x32 square, all with the
# same largest side (26 px): drawn by different hands they had different
# margins and sat at different heights in the rows (the user, 20/11).
import sys
from PIL import Image
BOX = 26
for f in sys.argv[1:]:
    im = Image.open(f).convert('RGBA')
    bb = im.getchannel('A').getbbox()
    c = im.crop(bb)
    w, h = c.size
    k = BOX / max(w, h)
    big = im.resize((im.width * 8, im.height * 8), Image.LANCZOS).crop(tuple(v * 8 for v in bb))
    c = big.resize((max(1, round(w * k)), max(1, round(h * k))), Image.LANCZOS)
    out = Image.new('RGBA', (32, 32), (255, 255, 255, 0))
    out.alpha_composite(c, ((32 - c.width) // 2, (32 - c.height) // 2))
    out.save(f)
    print(f, bb, '->', out.getchannel('A').getbbox())
