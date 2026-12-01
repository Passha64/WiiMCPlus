#!/usr/bin/env python3
# The "enlarge" icon of the strip (user 25/11: the diagonal one of the drafts,
# without the line): two corners pointing out, top right and bottom left.
# White on transparent, 28x28 as the other icons of the strip (tinted by the theme). Run from the wiimc folder.
from PIL import Image, ImageDraw
S = 8                       # drawn 8 times bigger, then made smaller (smooth edges)
N = 28 * S
img = Image.new('RGBA', (N, N), (255, 255, 255, 0))
d = ImageDraw.Draw(img)
w = int(3.2 * S)            # the stroke, as the other icons of the strip
a, b = 3 * S, 25 * S        # the corners
l = 10 * S                  # the arms of each corner
d.line((b - l, a, b, a, b, a + l), fill='white', width=w, joint='curve')   # top right
d.line((a, b - l, a, b, a + l, b), fill='white', width=w, joint='curve')   # bottom left
for x, y in ((b, a), (a, b), (b - l, a), (b, a + l), (a, b - l), (a + l, b)):
    d.ellipse((x - w / 2, y - w / 2, x + w / 2, y + w / 2), fill='white') # round ends
img.resize((28, 28), Image.LANCZOS).save('source/images/look_strip_open.png', optimize=True)
