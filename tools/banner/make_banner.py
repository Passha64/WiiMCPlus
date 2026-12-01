#!/usr/bin/env python3
"""
make_banner.py - the WiiMC+ banner of the channel (picture, icon and name
shown by the Wii Menu), made from the banner of the 2013 WiiMC channel.

    python3 make_wad.py --extract-banner vecchio-canale-wiimc.wad banner-old.bin
    python3 tools/banner/make_banner.py banner-old.bin banner.bin [preview.png]
    python3 make_wad.py vecchio-canale-wiimc.wad boot.dol WiiMC+.wad banner.bin

What changes (everything else, sound and animations included, stays as it was):
  - Logo.tpl (318x128, two tones IA4 coloured red/white by the material)
    becomes 400x128 RGBA8 with its real colours, "WII" white, "MC" red,
    and a gold "+" after the "C" (stroke as thick as the "I", rounded ends,
    as in tools/make_logo.py); LogoMat no longer tints it;
  - LogoOutline and StaticLogo00-04 (512 wide) and LogoGlow (540 wide) get
    the outline, the "static" noise and the glow of the "+" (same distance,
    thickness and blur as the letters, measured on the old textures);
  - LogoPane moves left and shrinks a little so that bars, letters and "+"
    still fit inside the 4:3 part of the 16:9 banner (CRT televisions);
  - the icon (small picture in the Wii Menu grid) gets the "+" too;
  - the channel name becomes "WiiMC+" in every language that had "WiiMC";
  - the purple background (832x336, opaque) goes from RGBA8 to RGB565
    with a light ordered dither: 489 KB -> 166 KB compressed, the same to
    the eye (average error under 1 level of 255). Without this the WAD
    would not fit in the room of the old one inside Tantric's installer.
Sizes and MD5 in the IMET and IMD5 headers are recomputed.

Needs Python 3 and Pillow (pip install Pillow). The modules next to this
script read and write the Wii formats (u8, lz, tpl, brlyt).
"""

import hashlib
import os
import random
import struct
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lz   # noqa: E402
import tpl  # noqa: E402
import u8   # noqa: E402

NAME = os.environ.get("WIIMC_CHANNEL_NAME", "WiiMC+")  # "WiiMC+ test" for the test channel (fix302)
RED = (228, 31, 43)          # black colour of the old LogoMat: the "MC"
GOLD = (245, 184, 46)        # gold of the WiiMC+ logos (tools/make_logo.py)
SUPER = 4                    # shapes drawn 4 times larger, then reduced

# The "+" in the coordinates of the old Logo.tpl (318x128): the letters go
# from x 7 to 312 and y 34 to 116, the "I" is 15 wide, letters 12 apart.
PLUS_CX, PLUS_CY, PLUS_SIDE, PLUS_STROKE = 358, 75, 68, 15
LOGO_W = 400                 # new width of Logo.tpl (was 318)
# Offsets of the other textures from Logo.tpl, in the same pane (measured):
OUTLINE_DX = 194             # LogoOutline / StaticLogo00-04 (512 wide)
GLOW_DX, GLOW_DY = 208, 10   # LogoGlow (540x148)
WIDE_W = 592                 # new width of LogoOutline / StaticLogo (was 512)
GLOW_W = 624                 # new width of LogoGlow (was 540)
OUTLINE_RING = 1.5           # outline: ring this many pixels outside the shape
GLOW_GROW, GLOW_BLUR = 5, 6  # glow: shape grown by 5 pixels, blurred by 6
# LogoPane: bars and letters now go from x -250 to +330 around the pane
# (the "+" ends at 330). The old logo went from -250 to +250, and that is
# all a 4:3 CRT shows between the arrows of the Wii Menu (fix253 photo: with
# scale 0.94, i.e. +-275, the bars and the "+" went under the arrows and the
# rounded edge of the screen). So: scale 500/580 and centred again.
PANE_SCALE = 0.86
PANE_X = -40.0 * PANE_SCALE

TPL_FORMATS = {"I4": 0, "IA4": 2, "IA8": 3, "RGB565": 4, "RGB5A3": 5, "RGBA8": 6}


# ---------------------------------------------------------------- shapes

def plus_mask(size, cx, cy, side, stroke, scale=1.0):
    """Coverage (L image, 0-255) of the rounded "+" on a canvas of size."""
    w, h = size
    big = Image.new("L", (w * SUPER, h * SUPER), 0)
    d = ImageDraw.Draw(big)
    s = stroke * scale * SUPER
    half = side * scale * SUPER / 2
    x, y = cx * SUPER, cy * SUPER
    d.rounded_rectangle([x - s / 2, y - half, x + s / 2, y + half], radius=s / 2, fill=255)
    d.rounded_rectangle([x - half, y - s / 2, x + half, y + s / 2], radius=s / 2, fill=255)
    return big, big.resize((w, h), Image.LANCZOS)


def ring_mask(big):
    """Outline of a supersampled shape: a ring just outside it."""
    k = int(OUTLINE_RING * SUPER) * 2 + 1
    grown = big.filter(ImageFilter.MaxFilter(k))
    ring = ImageChops.subtract(grown, big)
    return ring.resize((big.width // SUPER, big.height // SUPER), Image.LANCZOS)


# ---------------------------------------------------------------- textures

def read_texture(files, path):
    data = files[path]
    return tpl.decode(data, tpl.images(data)[0])


def write_tpl(old, img, fmt):
    """A one-image TPL like the old one (same wrap/filter), new size and format."""
    ih = struct.unpack(">I", old[12:16])[0]
    head = bytearray(old[ih:ih + 0x24])
    struct.pack_into(">HHII", head, 0, img.height, img.width, TPL_FORMATS[fmt], 0x40)
    out = bytearray(old[:ih]) + head
    out += bytes(0x40 - len(out))
    return bytes(out + tpl.encode_data(img, TPL_FORMATS[fmt]))


def ia_to_rgba(img, black, white):
    """The colours an IA texture gets from a material black/white (lerp on I)."""
    out = Image.new("RGBA", img.size)
    src, dst = img.load(), out.load()
    for y in range(img.height):
        for x in range(img.width):
            i, _, _, a = src[x, y]
            t = i / 255
            dst[x, y] = tuple(round(black[k] + (white[k] - black[k]) * t) for k in range(3)) + (a,)
    return out


def dither565(img):
    """Ordered 4x4 dither before RGB565: no bands in the dark gradient."""
    bayer = ((0, 8, 2, 10), (12, 4, 14, 6), (3, 11, 1, 9), (15, 7, 13, 5))
    out = img.copy()
    px = out.load()
    for y in range(out.height):
        for x in range(out.width):
            t = bayer[y % 4][x % 4] / 16 - 0.5
            r, g, b, a = px[x, y]
            px[x, y] = (min(255, max(0, round(r + 8 * t))), min(255, max(0, round(g + 4 * t))),
                        min(255, max(0, round(b + 8 * t))), a)
    return out


def widen(img, width, height=None):
    out = Image.new("RGBA", (width, height or img.height), (0, 0, 0, 0))
    out.paste(img, (0, 0))
    return out


def new_logo(old_logo):
    logo = widen(ia_to_rgba(old_logo, RED, (255, 255, 255)), LOGO_W)
    _, cover = plus_mask(logo.size, PLUS_CX, PLUS_CY, PLUS_SIDE, PLUS_STROKE)
    gold = Image.new("RGBA", logo.size, GOLD + (255,))
    gold.putalpha(cover)
    logo.alpha_composite(gold)
    return logo


def new_outline(old):
    out = widen(old, WIDE_W)
    big, _ = plus_mask(out.size, PLUS_CX + OUTLINE_DX, PLUS_CY, PLUS_SIDE, PLUS_STROKE)
    ring = ring_mask(big)
    layer = Image.new("RGBA", out.size, (0, 0, 0, 255))   # intensity 0, like the letters
    layer.putalpha(ring)
    out.alpha_composite(layer)
    return out


def new_static(old, seed):
    out = widen(old, WIDE_W)
    _, cover = plus_mask(out.size, PLUS_CX + OUTLINE_DX, PLUS_CY, PLUS_SIDE, PLUS_STROKE)
    rnd = random.Random(seed)
    px, cv = out.load(), cover.load()
    for y in range(out.height):
        for x in range(OUTLINE_DX + PLUS_CX - PLUS_SIDE, out.width):
            c = cv[x, y]
            if c < 64:
                continue
            v = 255 if rnd.random() < 0.5 else 0           # half white, as measured
            px[x, y] = (v, v, v, 255 if c >= 192 else 68)  # 68: edge value of the old ones
    return out


def new_glow(old):
    out = widen(old, GLOW_W)
    _, cover = plus_mask(out.size, PLUS_CX + GLOW_DX, PLUS_CY + GLOW_DY, PLUS_SIDE, PLUS_STROKE)
    glow = cover.filter(ImageFilter.MaxFilter(GLOW_GROW * 2 + 1)).filter(ImageFilter.GaussianBlur(GLOW_BLUR))
    alpha = ImageChops.lighter(out.getchannel("A"), glow)
    white = Image.new("RGBA", out.size, (255, 255, 255, 255))
    white.putalpha(alpha)
    return white


def new_icon_logo(banner_logo, old_icon):
    """The banner logo with "+" reduced into the 78x28 of the old icon logo."""
    box = banner_logo.getchannel("A").getbbox()
    src = banner_logo.crop(box)
    w, h = old_icon.size
    scale = min((w - 2) / src.width, (h - 4) / src.height)
    small = src.resize((round(src.width * scale), round(src.height * scale)), Image.LANCZOS)
    out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    ob = old_icon.getchannel("A").getbbox()               # keep the old vertical centre
    cy = (ob[1] + ob[3]) / 2
    out.alpha_composite(small, ((w - small.width) // 2, round(cy - small.height / 2)))
    return out


# ---------------------------------------------------------------- layout

def find_pane(buf, name):
    o = 0
    while True:
        o = buf.find(name.encode() + b"\0", o)
        if o < 0:
            raise SystemExit(f"pane {name} not found")
        start = o - 12
        if buf[start:start + 4] in (b"pic1", b"pan1"):
            return start
        o += 1


def set_pane(buf, name, x=None, w=None, scale=None):
    o = find_pane(buf, name)
    if x is not None:
        struct.pack_into(">f", buf, o + 0x24, x)
    if scale is not None:
        struct.pack_into(">ff", buf, o + 0x3C, scale, scale)
    if w is not None:
        struct.pack_into(">f", buf, o + 0x44, w)


def untint_material(buf, name):
    """Black colour of a material to 0: the texture keeps its own colours."""
    o = buf.find(name.encode() + b"\0")
    if o < 0:
        raise SystemExit(f"material {name} not found")
    struct.pack_into(">4h", buf, o + 20, 0, 0, 0, 0)


# ---------------------------------------------------------------- archives

def open_bin(data):
    """IMD5 + LZ77 + U8 -> list of (path, data)."""
    assert data[:4] == b"IMD5"
    return u8.unpack(lz.decompress(data[0x20:]))


def close_bin(files):
    raw = u8.pack(files)
    comp = lz.compress(raw)
    head = b"IMD5" + struct.pack(">I", len(comp)) + bytes(8) + hashlib.md5(comp).digest()
    return head + comp, len(raw)


def edit_banner(files):
    d = dict(files)
    T = "arc/timg/"
    logo = new_logo(read_texture(d, T + "Logo.tpl"))
    d[T + "Logo.tpl"] = write_tpl(d[T + "Logo.tpl"], logo, "RGBA8")
    d[T + "LogoOutline.tpl"] = write_tpl(d[T + "LogoOutline.tpl"],
                                         new_outline(read_texture(d, T + "LogoOutline.tpl")), "IA4")
    for k in range(5):
        p = T + f"StaticLogo0{k}.tpl"
        d[p] = write_tpl(d[p], new_static(read_texture(d, p), 2026 + k), "IA4")
    d[T + "LogoGlow.tpl"] = write_tpl(d[T + "LogoGlow.tpl"],
                                      new_glow(read_texture(d, T + "LogoGlow.tpl")), "IA8")
    back = read_texture(d, T + "PurpleBack.tpl")
    d[T + "PurpleBack.tpl"] = write_tpl(d[T + "PurpleBack.tpl"], dither565(back), "RGB565")
    lyt = bytearray(d["arc/blyt/banner.brlyt"])
    untint_material(lyt, "LogoMat")
    set_pane(lyt, "LogoPic", x=97 + (LOGO_W - 318) / 2, w=LOGO_W)
    for pic in ("StaticLogo00Pic", "LogoOutlinePic"):
        set_pane(lyt, pic, x=(WIDE_W - 512) / 2, w=WIDE_W)
    set_pane(lyt, "LogoGlowPic", x=(GLOW_W - 540) / 2, w=GLOW_W)
    set_pane(lyt, "LogoPane", x=PANE_X, scale=PANE_SCALE)
    d["arc/blyt/banner.brlyt"] = bytes(lyt)
    return [(p, None if data is None else d[p]) for p, data in files], logo


def edit_icon(files, banner_logo):
    d = dict(files)
    p = "arc/timg/Logo.tpl"
    old = read_texture(d, p)
    icon_logo = new_icon_logo(banner_logo, old)
    d[p] = write_tpl(d[p], icon_logo, "RGBA8")
    lyt = bytearray(d["arc/blyt/icon.brlyt"])
    untint_material(lyt, "LogoMat")
    d["arc/blyt/icon.brlyt"] = bytes(lyt)
    return [(p2, None if data is None else d[p2]) for p2, data in files], icon_logo


def set_name(head):
    """Channel name in every language that has one (UTF-16, 42 characters)."""
    for k in range(10):
        o = 0x9C + k * 84 - 0x40
        if any(head[o:o + 84]):
            head[o:o + 84] = NAME.encode("utf-16-be").ljust(84, b"\0")


# ---------------------------------------------------------------- preview

def preview(files_b, path):
    """Rough picture of the banner at rest (no animation), with the 4:3 limits."""
    d = dict(files_b)
    T = "arc/timg/"
    canvas = read_texture(d, T + "PurpleBack.tpl").convert("RGBA")
    cx, cy = canvas.width / 2 + PANE_X, canvas.height / 2   # LogoPane is at y 53 like PurpleBack

    def put(img, x, alpha=1.0, tint=None):
        img = img.copy()
        if tint is not None:
            img = ia_to_rgba(img, (0, 0, 0), tint)
        if alpha < 1:
            img.putalpha(img.getchannel("A").point(lambda a: int(a * alpha)))
        img = img.resize((round(img.width * PANE_SCALE), round(img.height * PANE_SCALE)), Image.LANCZOS)
        canvas.alpha_composite(img, (round(cx + x * PANE_SCALE - img.width / 2), round(cy - img.height / 2)))

    put(read_texture(d, T + "LogoGlow.tpl"), (GLOW_W - 540) / 2, 0.75)
    put(read_texture(d, T + "LogoOutline.tpl"), (WIDE_W - 512) / 2)
    put(read_texture(d, T + "Logo.tpl"), 97 + (LOGO_W - 318) / 2)
    bars = ia_to_rgba(read_texture(d, T + "Bars03.tpl"), RED, (255, 255, 255))
    for x in (-230, -186, -142, -97):
        put(bars, x)
    draw = ImageDraw.Draw(canvas)
    for x in (canvas.width / 2 - 250, canvas.width / 2 + 250):   # where the old logo ended
        draw.line([(x, 0), (x, canvas.height)], fill=(255, 255, 0, 255))
    canvas.save(path)


# ---------------------------------------------------------------- main

def main():
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    src = open(sys.argv[1], "rb").read()
    if src[0x80:0x84] != b"IMET":
        sys.exit("not a channel banner (no IMET at 0x80): stopped")
    head = bytearray(src[0x40:0x640])
    outer = u8.unpack(src[0x640:])
    new_outer, sizes = [], {}
    banner_logo = None
    for path, data in outer:
        if path == "meta/banner.bin":
            files, banner_logo = edit_banner(open_bin(data))
            data, sizes["banner"] = close_bin(files)
            banner_files = files
        elif path == "meta/icon.bin":
            icon_src = data
        elif path == "meta/sound.bin":
            sizes["sound"] = len(data) - 0x20
        new_outer.append((path, data))
    # icon after the banner: it uses the new banner logo
    files, icon_logo = edit_icon(open_bin(icon_src), banner_logo)
    icon_bin, sizes["icon"] = close_bin(files)
    new_outer = [(p, icon_bin if p == "meta/icon.bin" else d) for p, d in new_outer]

    struct.pack_into(">III", head, 0x4C, sizes["icon"], sizes["banner"], sizes["sound"])
    set_name(head)
    head[0x5F0:0x600] = bytes(16)
    head[0x5F0:0x600] = hashlib.md5(head).digest()
    arc = u8.pack(new_outer)
    out = src[:0x40] + bytes(head) + arc
    open(sys.argv[2], "wb").write(out)
    print(f"written {sys.argv[2]}: {len(out)} bytes (old {len(src)}), "
          f"name {NAME!r}, icon {sizes['icon']}, banner {sizes['banner']}, sound {sizes['sound']}")
    if len(sys.argv) == 4:
        preview(banner_files, sys.argv[3])
        icon_logo.resize((icon_logo.width * 4, icon_logo.height * 4), Image.NEAREST).save(
            os.path.splitext(sys.argv[3])[0] + "-icon.png")


if __name__ == "__main__":
    main()
