#!/usr/bin/env python3
# "Repeat one song" (user 25/11, the Repeat switch): the repeat icon with a
# small "1" in its middle, as in the music apps. White (tinted). 24x24 as
# look_pl_repeat.png. Run from the wiimc folder.
from PIL import Image, ImageDraw, ImageFont
S = 8
src = Image.open('source/images/look_pl_repeat.png').convert('RGBA').resize((24 * S, 24 * S), Image.LANCZOS)
d = ImageDraw.Draw(src)
f = ImageFont.truetype('source/fonts/font.ttf', 11 * S)
d.text((12 * S, 12 * S + S // 2), '1', font=f, fill='white', anchor='mm')
src.resize((24, 24), Image.LANCZOS).save('source/images/look_pl_repeat_one.png', optimize=True)
