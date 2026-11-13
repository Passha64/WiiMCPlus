#!/usr/bin/env python3
# Draws the "Sort" icons of the top bar (fix203), in the style of the other
# area icons (nav_*.png): 48x48, light grey, alpha 128 (over: 204).
# Ascending: the lines grow downwards; descending: they get shorter.
# Usage: python3 tools/make_sort_icons.py source/images
import sys
from PIL import Image, ImageDraw

S = 4  # drawn 4 times bigger, then shrunk: smooth edges

def icon(ascending, alpha):
    big = Image.new("RGBA", (48*S, 48*S), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    col = (225, 225, 225, alpha)
    widths = [10, 16, 22, 28] if ascending else [28, 22, 16, 10]
    for i, w in enumerate(widths):
        y = 9 + i*8
        d.rounded_rectangle([5*S, y*S, (5+w)*S, (y+4)*S], radius=2*S, fill=col)
    d.rectangle([38*S, 8*S, 41*S, 32*S], fill=col)                      # arrow shaft
    d.polygon([(32*S, 31*S), (47*S, 31*S), (39.5*S, 42*S)], fill=col)  # arrow head (down)
    return big.resize((48, 48), Image.LANCZOS)

out = sys.argv[1]
for name, asc in (("asc", True), ("desc", False)):
    icon(asc, 128).save(f"{out}/nav_sort_{name}.png")
    icon(asc, 204).save(f"{out}/nav_sort_{name}_over.png")
print("ok")
