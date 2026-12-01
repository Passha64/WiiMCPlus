#!/usr/bin/env python3
# The logo of the program as ONE picture (user 25/11: not written with the
# font, so a new font does not change it, and a theme can bring its own).
# "WII" in the colour of the text, "MC" and "+" in the two colours of the
# logo, drawn once from the font of the program at 64 px, cut to the letters,
# sides multiple of 4 (the Wii's textures).
#   python3 tools/look/logo.py                 -> source/images/look_logo.png (built in),
#       and its two parts for the video screensaver (user 25/11: the logo
#       bounces, only WII changes colour): look_logo_wii.png (WII, white, to
#       be tinted) and look_logo_mcplus.png (MC and +), the same size
#   python3 tools/look/logo.py --large         -> source/images/look_logo_large.png
#       (the screensaver with nothing playing, about 404 px wide)
#   python3 tools/look/logo.py OUT.png TEXT LOGO1 LOGO2   (colours #rrggbb):
#       the logo of a theme with other colours (its folder, logo.png)
# Run from the wiimc folder.
import sys
from PIL import Image, ImageDraw, ImageFont

LARGE = len(sys.argv) == 2 and sys.argv[1] == '--large'

out, text, logo1, logo2 = 'source/images/look_logo.png', '#ffffff', '#ff5a6a', '#ffc845'
if LARGE: # the screensaver's (user 25/11: the new logo there too), about 404 wide as the old one
    out = 'source/images/look_logo_large.png'
if len(sys.argv) == 5:
    out, text, logo1, logo2 = sys.argv[1:5]

SIZE = 106 if LARGE else 64
font = ImageFont.truetype('source/fonts/font.ttf', SIZE)
parts = (('WII', text, 0), ('MC', logo1, 0), ('+', logo2, 1)) # "+" one point further, as on the bar before
w = sum(int(round(font.getlength(t))) + gap for t, c, gap in parts) + 8
img = Image.new('RGBA', (w, SIZE * 2), (0, 0, 0, 0))
d = ImageDraw.Draw(img)
x = 0
for t, c, gap in parts:
    x += gap
    d.text((x, 0), t, font=font, fill=c)
    x += int(round(font.getlength(t)))
box = img.getbbox()
img = img.crop(box)
W, H = (img.width + 3) // 4 * 4, (img.height + 3) // 4 * 4
pad = Image.new('RGBA', (W, H), (0, 0, 0, 0))
pad.paste(img, ((W - img.width) // 2, (H - img.height) // 2))
pad.save(out, optimize=True)
print(out, W, 'x', H)

# the two parts (only for the built-in logo): drawn again alone, cut and
# placed as in the whole one
if len(sys.argv) == 1:
    for name, keep in (('wii', ('WII',)), ('mcplus', ('MC', '+'))):
        part = Image.new('RGBA', (w, SIZE * 2), (0, 0, 0, 0))
        d = ImageDraw.Draw(part)
        x = 0
        for t, c, gap in parts:
            x += gap
            if t in keep:
                d.text((x, 0), t, font=font, fill=c)
            x += int(round(font.getlength(t)))
        part = part.crop(box)
        p4 = Image.new('RGBA', (W, H), (0, 0, 0, 0))
        p4.paste(part, ((W - part.width) // 2, (H - part.height) // 2))
        p4.save('source/images/look_logo_%s.png' % name, optimize=True)
        print('source/images/look_logo_%s.png' % name, W, 'x', H)
