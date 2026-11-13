#!/usr/bin/env python3
"""
make_logo.py - the WiiMC+ logos of the menu (fix245).

    python3 tools/make_logo.py

From the WiiMC logos (tools/logo/logo_base.png 152x32, logo_large_base.png
348x72) it adds the "+" in the style of the letters (rounded ends, stroke as
thick as the "I") and writes source/images/logo_{gold,blue}.png (180x32) and
logo_large_{gold,blue}.png (404x72): widths multiple of 4 (GX textures).
Gold for the cold themes, blue for the warm ones (menu/menu_themes.cpp).
Needs Pillow.
"""
import os
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
COLOURS = {"gold": (245, 184, 46, 255), "blue": (52, 190, 237, 255)}
# name: base picture, canvas, plus size, stroke, position (measured on the base)
LOGOS = {
    "logo": ("logo_base.png", (180, 32), 22, 4.5, (155, 8)),
    "logo_large": ("logo_large_base.png", (404, 72), 48, 10, (353, 19)),
}
SUPER = 8  # drawn 8 times larger, then reduced: smooth edges


def plus(size, stroke, colour):
    big = Image.new("RGBA", (size * SUPER, size * SUPER), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    s, c = stroke * SUPER, size * SUPER / 2
    half = c - s / 2
    d.rounded_rectangle([c - s / 2, c - half, c + s / 2, c + half], radius=s / 2, fill=colour)
    d.rounded_rectangle([c - half, c - s / 2, c + half, c + s / 2], radius=s / 2, fill=colour)
    return big.resize((size, size), Image.LANCZOS)


for name, (base, canvas, size, stroke, pos) in LOGOS.items():
    src = Image.open(os.path.join(ROOT, "tools", "logo", base)).convert("RGBA")
    for colour, rgba in COLOURS.items():
        out = Image.new("RGBA", canvas, (0, 0, 0, 0))
        out.paste(src, (0, 0))
        out.alpha_composite(plus(size, stroke, rgba), pos)
        path = os.path.join(ROOT, "source", "images", f"{name}_{colour}.png")
        out.save(path, optimize=True)
        print(path, out.size)
