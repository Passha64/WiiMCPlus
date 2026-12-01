# White flat icons of the bars (new look): drawn big, scaled to 32x32.
import math, sys
from PIL import Image, ImageDraw
K = 8; N = 32 * K
W = (255, 255, 255, 255)
def P(x, y): return (x * K, y * K)
def new(): 
    im = Image.new('RGBA', (N, N), (255, 255, 255, 0)); return im, ImageDraw.Draw(im)
def line(d, pts, w=3.4):
    pts = [P(*p) for p in pts]
    d.line(pts, fill=W, width=int(w * K), joint='curve')
    r = w * K / 2
    for x, y in (pts[0], pts[-1]):
        d.ellipse([x - r, y - r, x + r, y + r], fill=W)
def tri(d, pts): d.polygon([P(*p) for p in pts], fill=W)
def rrect(d, x0, y0, x1, y1, r): d.rounded_rectangle([*P(x0, y0), *P(x1, y1)], radius=r * K, fill=W)
def arc(d, cx, cy, r, a0, a1, w=3.2):
    d.arc([*P(cx - r, cy - r), *P(cx + r, cy + r)], a0, a1, fill=W, width=int(w * K))
def save(im, name, out):
    im.resize((32, 32), Image.LANCZOS).save('%s/actionbar_%s.png' % (out, name))
out = sys.argv[1]

im, d = new(); tri(d, [(9, 6), (9, 26), (26, 16)]); save(im, 'play', out)
im, d = new(); rrect(d, 8, 6, 13.5, 26, 2); rrect(d, 18.5, 6, 24, 26, 2); save(im, 'pause', out)
im, d = new(); line(d, [(15, 8), (8, 16), (15, 24)]); line(d, [(24, 8), (17, 16), (24, 24)]); save(im, 'backward', out)
im, d = new(); line(d, [(8, 8), (15, 16), (8, 24)]); line(d, [(17, 8), (24, 16), (17, 24)]); save(im, 'forward', out)
im, d = new(); rrect(d, 6, 7, 9.5, 25, 1.5); tri(d, [(26, 7), (26, 25), (11, 16)]); save(im, 'prev', out)
im, d = new(); rrect(d, 22.5, 7, 26, 25, 1.5); tri(d, [(6, 7), (6, 25), (21, 16)]); save(im, 'next', out)
im, d = new(); line(d, [(9, 9), (23, 23)]); line(d, [(23, 9), (9, 23)]); save(im, 'close', out)
# volume: the speaker and two waves
im, d = new(); rrect(d, 4, 12, 10, 20, 1); tri(d, [(8, 12), (16, 6), (16, 26), (8, 20)])
arc(d, 16, 16, 5.5, -50, 50, 2.6); arc(d, 16, 16, 10, -50, 50, 2.6); save(im, 'volume', out)
# single: one song and stop (arrow to a bar)
im, d = new(); line(d, [(5, 16), (21, 16)]); line(d, [(16, 10), (22, 16), (16, 22)]); rrect(d, 25, 8, 28, 24, 1.5); save(im, 'single', out)
# through: down to the end of the list
im, d = new(); line(d, [(16, 4), (16, 22)]); line(d, [(10, 17), (16, 23), (22, 17)]); rrect(d, 8, 26, 24, 29, 1.5); save(im, 'through', out)
# continuous: repeat (two arrows round)
def repeat(d):
    line(d, [(7, 18), (7, 11), (24, 11)]); tri(d, [(22, 6.5), (28, 11), (22, 15.5)])
    line(d, [(25, 14), (25, 21), (8, 21)]); tri(d, [(10, 16.5), (4, 21), (10, 25.5)])
im, d = new(); repeat(d); save(im, 'continuous', out)
# loop: the same song again (repeat with a dot in the middle)
im, d = new(); repeat(d); d.ellipse([*P(13.5, 13.5), *P(18.5, 18.5)], fill=W); save(im, 'loop', out)
# shuffle: two crossing arrows
im, d = new()
line(d, [(4, 10), (10, 10), (20, 22), (24, 22)]); tri(d, [(23, 17.5), (29, 22), (23, 26.5)])
line(d, [(4, 22), (10, 22), (20, 10), (24, 10)]); tri(d, [(23, 5.5), (29, 10), (23, 14.5)])
save(im, 'shuffle', out)
# playlist: a page with a play sign
im, d = new(); rrect(d, 7, 4, 25, 28, 3)
d.rounded_rectangle([*P(9.5, 6.5), *P(22.5, 25.5)], radius=2 * K, fill=(255, 255, 255, 0))
tri(d, [(13, 11), (13, 21), (21, 16)]); save(im, 'playlist', out)
