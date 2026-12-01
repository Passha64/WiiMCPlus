#!/usr/bin/env python3
"""
canale_tv.py - the banner of the WiiMC+ channel, "old TV" (1.1.0).

    python3 canale_tv.py banner-old.bin banner.bin [preview-dir]

banner-old.bin is the banner of the 2013 channel (make_wad.py
--extract-banner): only its IMET header is kept (sizes, name and MD5 are
written again); banner, icon and sound are new.

The animation (approved by the user from the drafts of 26/11, style B,
ending M4): the TV switches on (a white line that opens), snow, then four
channels CH 01-04 (Video, Music, Radio, TV, each with its colour) with
snow between them, and the last channel CH 05: colour bars with a black
band and the logo, which stays (the number goes away after 2 s). On top:
scan lines (period 4, soft, so they do not beat with the lines of a CRT)
and a darker edge. Start plays once, Loop keeps the logo with a small
flicker. The icon in the Wii Menu grid is the same CH 05 screen.

Everything is drawn by the Wii from a few textures moved by the
animation (no video): the noise frames are the largest part. With a
preview directory the real files are read back and drawn (preview.py)
into frames, a WAV of the BNS and an MP4 with the Wii Menu frame.
"""
import os
import struct
import subprocess
import sys
import wave

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bns        # noqa: E402
import layout     # noqa: E402
import lz         # noqa: E402
import u8         # noqa: E402
from layout import Anim, Layout, Material, Pane, Pic, write_tpl   # noqa: E402

ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
ART = os.path.join(HERE, 'canale-tv')
FONT = os.path.join(ROOT, 'source', 'fonts', 'font.ttf')
OSD_FONT = os.path.join(ART, 'DejaVuSansMono-Bold.ttf')
NAME = os.environ.get('WIIMC_CHANNEL_NAME', 'WiiMC+')

W, H = 832, 456          # the banner (16:9); the 4:3 part is the middle 608
X0, X1 = (W - 608) // 2, (W + 608) // 2
CY = 178                 # middle of what is seen: the Wii Menu buttons cover the bottom
BG = (10, 10, 14)        # the tube
GLOWS = [(16, 90, 130), (80, 50, 150), (140, 35, 45), (130, 95, 15)]
COLS = [(0x34, 0xbd, 0xef), (0x9b, 0x7b, 0xf0), (0xef, 0x4a, 0x5a), (0xe8, 0xb8, 0x30)]
NAMES = ['Video', 'Music', 'Radio', 'TV']   # English: the banner is the same in every language (user 26/11)
ICONS = ['video', 'musica', 'radio', 'tv']
SR = 32000               # sound rate


def font(size, f=FONT):
    return ImageFont.truetype(f, size)


def at(cx, cy):
    """Picture coordinates (top-left origin) -> layout (middle, y up)."""
    return cx - W / 2, H / 2 - cy


# ------------------------------------------------------------------ timeline (60 frames per second)

class Timeline:
    ON = 18                      # 0.3 s black
    SNOW0 = ON + 30              # 0.5 s the tube switching on
    CH = [SNOW0 + 21, SNOW0 + 79, SNOW0 + 137, SNOW0 + 195]   # 0.75 s channel + 0.22 s snow (58)
    CH_LEN = 45
    LOGO = CH[3] + 58
    OSD_OFF = LOGO + 120         # the CH 05 number stays 2 s
    START = OSD_OFF + 10
    LOOP = 148                   # a flicker every ~2.5 s


# ------------------------------------------------------------------ textures

class Textures:
    def __init__(self):
        self.t = {}              # name -> (image, format, wrap, linear)
        self.box = {}            # name -> (cx, cy, w, h) in picture coordinates
        rng = np.random.default_rng(7)
        self.add('White.tpl', Image.new('RGBA', (8, 8), (255, 255, 255, 255)), 'I4')
        self.glow()
        self.vignette()
        self.scan()
        self.soft()
        for k in range(4):
            self.channel(k)
        self.osd()
        for k in range(3):
            n = rng.integers(0, 256, (H // 2, W // 2), dtype=np.uint8)
            img = Image.new('RGBA', (W // 2, H // 2), (255, 255, 255, 255))
            img.putalpha(Image.fromarray(n, 'L'))
            self.add(f'Snow{k}.tpl', img, 'I4', linear=False)
        self.add('Mono.tpl', self.mono(), 'RGB565')

    def add(self, name, img, fmt, wrap='clamp', linear=True):
        self.t[name] = (img, fmt, wrap, linear)

    def files(self):
        return {name: write_tpl(img, fmt, wrap, lin) for name, (img, fmt, wrap, lin) in self.t.items()}

    @staticmethod
    def alpha_image(a):
        img = Image.new('RGBA', a.size, (255, 255, 255, 255))
        img.putalpha(a)
        return img

    def glow(self):
        m = Image.new('L', (W, H), 0)
        ImageDraw.Draw(m).ellipse([W / 2 - 330, CY - 150, W / 2 + 330, CY + 150], fill=255)
        m = m.filter(ImageFilter.GaussianBlur(90)).resize((W // 4, H // 4), Image.LANCZOS)
        self.add('Glow.tpl', self.alpha_image(m), 'I8')

    def vignette(self):
        yy, xx = np.mgrid[0:H // 4, 0:W // 4] * 4 + 2
        v = (1 - 0.45 * (((xx - W / 2) / (W / 2)) ** 2 + ((yy - CY) / (H * 0.62)) ** 2)).clip(0.35, 1)
        self.add('Vign.tpl', self.alpha_image(Image.fromarray(((1 - v) * 255).astype(np.uint8), 'L')), 'I8')

    def scan(self):
        rows = [0, 0.19, 0.38, 0.19] * 2           # period 4, soft (see the top)
        a = np.array([[r * 255] * 8 for r in rows], np.uint8)
        self.add('Scan.tpl', self.alpha_image(Image.fromarray(a, 'L')), 'I4', wrap='repeat')

    def soft(self):
        a = np.zeros((8, 64), np.float32)
        x = np.minimum(np.arange(64) + 0.5, 64 - np.arange(64) - 0.5) / 6
        y = np.minimum(np.arange(8) + 0.5, 8 - np.arange(8) - 0.5) / 2.5
        a[:] = np.minimum(1, y[:, None]) * np.minimum(1, x[None, :])
        self.add('Soft.tpl', self.alpha_image(Image.fromarray((a * 255).astype(np.uint8), 'L')), 'I8')

    def crop(self, img, box=None):
        """Crop to the content (sizes multiple of 4), remember the place."""
        box = box or img.getchannel('A').getbbox()
        x0, y0, x1, y1 = box
        x0 -= 2; y0 -= 2
        x1 = x0 + (x1 + 2 - x0 + 3) // 4 * 4
        y1 = y0 + (y1 + 2 - y0 + 3) // 4 * 4
        return img.crop((x0, y0, x1, y1)), ((x0 + x1) / 2, (y0 + y1) / 2, x1 - x0, y1 - y0)

    def channel(self, k):
        c = Image.new('RGBA', (W, H), (255, 255, 255, 0))
        ic = Image.open(os.path.join(ART, f'i-{ICONS[k]}.png')).convert('RGBA')
        a = Image.new('L', (W, H), 0)
        a.paste(ic.getchannel('A'), (W // 2 - ic.width // 2, CY - 105))
        ImageDraw.Draw(a).text((W / 2, CY + 78), NAMES[k], font=font(44), fill=255, anchor='mm')
        # the glow of the bright parts (bloom of the drafts): a soft white edge
        blur = np.asarray(a.filter(ImageFilter.GaussianBlur(3))).astype(np.float32)
        halo = 0.25 * np.maximum(0, blur - 90)
        al = np.maximum(np.asarray(a).astype(np.float32), halo)
        c.putalpha(Image.fromarray(al.clip(0, 255).astype(np.uint8), 'L'))
        img, self.box[f'Chan{k}'] = self.crop(c)
        self.add(f'Chan{k}.tpl', img, 'IA8')

    def osd(self):
        imgs = []
        for n in range(1, 6):
            im = Image.new('RGBA', (W, H), (0, 0, 0, 0))
            d = ImageDraw.Draw(im)
            d.text((582, 40), f'CH {n:02d}', font=font(34, OSD_FONT), fill=(0, 40, 0, 255))
            d.text((580, 38), f'CH {n:02d}', font=font(34, OSD_FONT), fill=(80, 255, 90, 255))
            imgs.append(im)
        box = [min(i.getbbox()[0] for i in imgs), min(i.getbbox()[1] for i in imgs),
               max(i.getbbox()[2] for i in imgs), max(i.getbbox()[3] for i in imgs)]
        for n, im in enumerate(imgs):
            img, self.box['Osd'] = self.crop(im, box)
            self.add(f'Osd{n + 1}.tpl', img, 'RGB5A3')

    @staticmethod
    def mono():
        """CH 05 (M4): full colour bars, a black band with the logo, the four words."""
        logo = Image.open(os.path.join(ROOT, 'source', 'images', 'look_logo_large.png')).convert('RGBA')
        logo = logo.resize((340, 67), Image.LANCZOS)
        im = Image.new('RGB', (W, H), BG)
        d = ImageDraw.Draw(im)
        bars = [(200, 200, 200)] + COLS + [(60, 60, 70)]
        bw = 608 / len(bars)
        for i, c in enumerate(bars):
            d.rectangle([X0 + i * bw, 0, X0 + (i + 1) * bw, H], fill=tuple(int(v * 0.55) for v in c))
        d.rectangle([X0, CY - 82, X1, CY + 62], fill=(10, 11, 14))
        d.line([(X0, CY - 82), (X1, CY - 82)], fill=(235, 235, 240), width=3)
        d.line([(X0, CY + 62), (X1, CY + 62)], fill=(235, 235, 240), width=3)
        im.paste(logo, (W // 2 - logo.width // 2, CY - 62), logo)
        f = font(22)
        tot = sum(f.getlength(n) for n in NAMES) + 3 * 26
        x = W / 2 - tot / 2
        for i, n in enumerate(NAMES):
            d.text((x, CY + 32), n, font=f, fill=COLS[i], anchor='lm')
            x += f.getlength(n) + 26
        a = np.asarray(im).astype(np.float32)          # bloom, as in the drafts
        bloom = np.asarray(im.filter(ImageFilter.GaussianBlur(3))).astype(np.float32)
        a = a + 0.25 * np.maximum(0, bloom - 90)
        return Image.fromarray(a.clip(0, 255).astype(np.uint8)).crop((X0, 0, X1, H)).convert('RGBA')


# ------------------------------------------------------------------ the layout and its animations

class Scene:
    def __init__(self, tex):
        self.tex = tex
        flat = lambda name, col, a=255: Material(name, 'White.tpl', col + (a,), col + (a,))
        self.m = {
            'Bg': flat('BgMat', BG), 'Black': flat('BlackMat', (0, 0, 0)),
            'Line': flat('LineMat', (60, 64, 70)), 'Flash': flat('FlashMat', (255, 255, 255)),
            'Mono': Material('MonoMat', 'Mono.tpl'), 'Osd': Material('OsdMat', 'Osd1.tpl'),
            'Snow': Material('SnowMat', 'Snow0.tpl', (0, 0, 0, 255), (255, 255, 255, 255)),
            'On': Material('OnMat', 'Soft.tpl', (235, 242, 255, 0), (235, 242, 255, 255)),
            'Scan': Material('ScanMat', 'Scan.tpl', (0, 0, 0, 0), (0, 0, 0, 255), wrap='repeat'),
            'Vign': Material('VignMat', 'Vign.tpl', (0, 0, 0, 0), (0, 0, 0, 255)),
        }
        for k in range(4):
            col = tuple(min(255, BG[i] + GLOWS[k][i]) for i in range(3))
            self.m[f'Glow{k}'] = Material(f'Glow{k}Mat', 'Glow.tpl', col + (0,), col + (255,))
            self.m[f'Chan{k}'] = Material(f'Chan{k}Mat', f'Chan{k}.tpl')

    def pic(self, name, mat, cx, cy, w, h, alpha=0, **kw):
        x, y = at(cx, cy)
        return Pic(name + 'Pic', self.m[mat], x=x, y=y, w=w, h=h, alpha=alpha, **kw)

    def layout(self):
        b = self.tex.box
        kids = [self.pic('Bg', 'Bg', W / 2, H / 2, W + 40, H + 40, 255)]
        kids += [self.pic(f'Glow{k}', f'Glow{k}', W / 2, H / 2, W, H) for k in range(4)]
        for k in range(4):
            cx, cy, w, h = b[f'Chan{k}']
            kids.append(self.pic(f'Chan{k}', f'Chan{k}', cx, cy, w, h))
        kids.append(self.pic('Mono', 'Mono', W / 2, H / 2, 608, H, 255))
        kids.append(self.pic('Line', 'Line', W / 2, 0, W, 6))
        kids.append(self.pic('Osd', 'Osd', *b['Osd']))
        kids.append(self.pic('Snow', 'Snow', W / 2, H / 2, W, H + 16))
        kids.append(self.pic('Black', 'Black', W / 2, H / 2, W + 40, H + 40))
        kids.append(self.pic('On', 'On', W / 2, CY, W, 8))
        kids.append(self.pic('Flash', 'Flash', W / 2, H / 2, W + 40, H + 40))
        kids.append(self.pic('Scan', 'Scan', W / 2, H / 2, W, H, 255, uv=(0, 0, W / 8, H / 8)))
        kids.append(self.pic('Vign', 'Vign', W / 2, H / 2, W, H, 255))
        return Layout(W, H, Pane('RootPane', w=W, h=H, children=kids))

    @staticmethod
    def steps(anim, pane, what, first, changes):
        """A value that jumps: first, then (frame, value) changes."""
        keys, prev = [(0, first)], first
        for f, v in changes:
            keys += [(f - 1, prev), (f, v)]
            prev = v
        anim.pane(pane, what, keys)

    def start(self):
        T = Timeline
        a = Anim(T.START, loop=False)
        rng = np.random.default_rng(11)
        self.steps(a, 'BlackPic', 'alpha', 255, [(T.SNOW0, 0)])
        # the tube: a line that opens across, then opens up to the whole screen
        self.steps(a, 'OnPic', 'alpha', 0, [(T.ON, 255), (T.SNOW0, 0)])
        a.pane('OnPic', 'sx', [(T.ON, 0.1), (T.ON + 10, 1.0)])
        a.pane('OnPic', 'sy', [(T.ON + 10, 3 / 8), (T.SNOW0 - 1, H * 1.2 / 8)])
        # snow: before every channel and before the logo, fading into it
        snow = [(0, 0), (T.SNOW0 - 1, 0), (T.SNOW0, 255)]
        for k, f in enumerate(T.CH):
            snow += [(f, 255), (f + 6, 0), (f + T.CH_LEN - 1, 0), (f + T.CH_LEN, 255)]
        snow += [(T.LOGO, 255), (T.LOGO + 8, 0)]
        a.pane('SnowPic', 'alpha', snow)
        names = [f'Snow{k}.tpl' for k in range(3)]
        a.texture('SnowMat', names, [(f, (f // 2) % 3) for f in range(T.SNOW0, T.LOGO + 10, 2)])
        a.pane('SnowPic', 'y', [(f, at(0, H / 2)[1] + float(rng.integers(-4, 5) * 2))
                                for f in range(T.SNOW0, T.LOGO + 10)])
        # the channels: glow, icon and name; the line of interference running down
        for k, f in enumerate(T.CH):
            for p in (f'Glow{k}Pic', f'Chan{k}Pic'):
                self.steps(a, p, 'alpha', 0, [(f, 255), (f + T.CH_LEN, 0)])
        line = []
        _, ytop = at(0, 0)
        _, ybot = at(0, H)
        for f in T.CH:
            down = T.CH_LEN / 1.3                    # top to bottom in 1/1.3 of the channel
            speed = (ybot - ytop) / down
            line += [(f, ytop, speed), (f + down, ybot, speed), (f + down + 0.01, ytop, speed),
                     (f + T.CH_LEN, ytop + speed * (T.CH_LEN - down), speed)]
        a.pane('LinePic', 'y', line)
        self.steps(a, 'LinePic', 'alpha', 0, sum(([(f, 255), (f + T.CH_LEN, 0)] for f in T.CH), []))
        # the logo (CH 05) and the number of the channel
        self.steps(a, 'MonoPic', 'alpha', 0, [(T.LOGO, 255)])
        self.steps(a, 'OsdPic', 'alpha', 0, [(T.CH[0], 255), (T.OSD_OFF, 0)])
        a.texture('OsdMat', [f'Osd{n}.tpl' for n in range(1, 6)],
                  [(0, 0)] + [(f, k) for k, f in enumerate(T.CH)] + [(T.LOGO, 4)])
        return a

    @staticmethod
    def loop():
        a = Anim(Timeline.LOOP, loop=True)
        a.pane('FlashPic', 'alpha', [(0, 0), (72, 0), (73, 16), (74, 16), (75, 0)])
        return a


# ------------------------------------------------------------------ icon (Wii Menu grid)

# The icon is CH 05 "alive" (user 26/11, draft C): a light band runs down
# slowly and, at irregular times, the signal gets lost in different ways
# (the picture slides sideways in strips, jumps up and down, darkens, snow),
# in a 30 s loop so it does not look repeated. The picture is 12 strips of
# 8 lines (one texture), each moved by the animation.
ICON_LOOP = 1800
ICON_STRIPS = 12
# (start s, length s, tearing, rolling, snow, darkening): each 0..1
ICON_LOSSES = [(2.6, 0.35, 0.8, 0.0, 0.0, 0.10), (6.9, 0.55, 0.2, 0.0, 0.9, 0.30),
               (11.2, 1.0, 1.0, 1.0, 0.6, 0.35), (15.8, 0.2, 0.6, 0.3, 0.0, 0.0),
               (19.0, 0.7, 0.4, 0.8, 0.4, 0.20), (24.3, 0.45, 0.9, 0.0, 0.3, 0.15),
               (27.4, 0.15, 0.0, 0.0, 0.7, 0.10)]


def icon_files():
    m = Textures.mono()                                  # 608x456, the 4:3 part
    full = Image.new('RGBA', (W, H), BG + (255,))
    full.paste(m, (X0, 0))
    crop = full.crop((W / 2 - 238, CY - 178, W / 2 + 238, CY + 179))   # 4:3 around the logo
    small = crop.resize((128, 96), Image.LANCZOS)
    rng = np.random.default_rng(5)
    snow = []
    for k in range(3):
        img = Image.new('RGBA', (64, 48), (255, 255, 255, 255))
        img.putalpha(Image.fromarray(rng.integers(0, 256, (48, 64), dtype=np.uint8), 'L'))
        snow.append(write_tpl(img, 'I4', linear=False))
    band = np.exp(-((np.arange(32) + 0.5 - 16) / 7) ** 2)
    band_img = Textures.alpha_image(Image.fromarray(np.repeat((band * 255).astype(np.uint8)[:, None], 8, 1), 'L'))
    mats = {'Bg': Material('BgMat', 'White.tpl', BG + (255,), BG + (255,)),
            'Icon': Material('IconMat', 'Icon.tpl'),
            'Band': Material('BandMat', 'Band.tpl', (255, 255, 255, 0), (255, 255, 255, 255)),
            'Dim': Material('DimMat', 'White.tpl', (0, 0, 0, 255), (0, 0, 0, 255)),
            'Snow': Material('SnowMat', 'Snow0.tpl', (0, 0, 0, 255), (255, 255, 255, 255))}
    strips = [Pic(f'Strip{k:02d}Pic', mats['Icon'], y=48 - 8 * k - 4, w=128, h=8,
                  uv=(0, k / ICON_STRIPS, 1, (k + 1) / ICON_STRIPS)) for k in range(ICON_STRIPS)]
    root = Pane('RootPane', w=128, h=96, children=[
        Pic('BgPic', mats['Bg'], w=170, h=96), Pane('ImgPane', w=128, h=96, children=strips),
        Pic('BandPic', mats['Band'], w=128, h=24, alpha=40), Pic('DimPic', mats['Dim'], w=170, h=96, alpha=0),
        Pic('SnowPic', mats['Snow'], w=128, h=96, alpha=0)])
    a = Anim(ICON_LOOP, loop=True)
    # the light band: from above the picture to below it, three times
    sl = -120 / 599
    a.pane('BandPic', 'y', [(c * 600 + d, v, sl) for c in range(3) for d, v in ((0, 60), (599, -60))])
    tear = {k: [(0, 0.0)] for k in range(ICON_STRIPS)}
    roll, dim, snw, tex = [(0, 0.0)], [(0, 0.0)], [(0, 0.0)], [(0, 0)]
    for t0, d, kt, kr, ks, kd in ICON_LOSSES:
        f0, f1 = int(t0 * 60), int((t0 + d) * 60)
        for f in range(f0, f1 + 1, 2):
            L = np.sin(np.pi * (f - f0) / (f1 - f0))
            t = f / 60
            for k in range(ICON_STRIPS):
                tear[k].append((f, float(L * kt * (14 * np.sin(t * 23 + k * 0.9) + rng.normal(0, 4)))))
            roll.append((f, float(L * kr * 10 * np.sin(t * 9))))
            dim.append((f, float(L * kd * 255)))
            snw.append((f, float(L * ks * 0.45 * 255)))
            tex.append((f, (f // 2) % 3))
    for k in range(ICON_STRIPS):
        a.pane(f'Strip{k:02d}Pic', 'x', tear[k] + [(ICON_LOOP - 1, 0.0)])
    a.pane('ImgPane', 'y', roll + [(ICON_LOOP - 1, 0.0)])
    a.pane('DimPic', 'alpha', dim + [(ICON_LOOP - 1, 0.0)])
    a.pane('SnowPic', 'alpha', snw + [(ICON_LOOP - 1, 0.0)])
    a.texture('SnowMat', [f'Snow{k}.tpl' for k in range(3)], tex)
    files = [('arc', None), ('arc/anim', None), ('arc/anim/icon.brlan', a.bytes()),
             ('arc/blyt', None), ('arc/blyt/icon.brlyt', Layout(128, 96, root).bytes()),
             ('arc/timg', None), ('arc/timg/Band.tpl', write_tpl(band_img, 'I8')),
             ('arc/timg/Icon.tpl', write_tpl(small, 'RGB565'))]
    files += [(f'arc/timg/Snow{k}.tpl', snow[k]) for k in range(3)]
    files.append(('arc/timg/White.tpl', write_tpl(Image.new('RGBA', (8, 8), (255,) * 4), 'I4')))
    return files, small


# ------------------------------------------------------------------ sound

def sound():
    T = Timeline
    rng = np.random.default_rng(7)
    total = T.LOGO / 60 + 0.4
    a = np.zeros(int(total * SR))

    def put(t, sig):
        i = int(t * SR)
        a[i:i + len(sig)] += sig[:len(a) - i]

    def env(n, att=0.005, rel=0.08):
        e = np.ones(n)
        na, nr = int(att * SR), int(rel * SR)
        e[:na] = np.linspace(0, 1, na)
        e[-nr:] = np.linspace(1, 0, nr)
        return e

    # the switch and the "thump" of the tube, with its whistle
    t = T.ON / 60
    n = int(0.06 * SR)
    put(t, rng.normal(0, 1, n) * np.exp(-np.linspace(0, 12, n)) * 0.6)
    n = int(0.5 * SR)
    tt = np.arange(n) / SR
    put(t + 0.02, np.sin(2 * np.pi * (60 + 40 * np.exp(-tt * 8)) * tt) * np.exp(-tt * 5) * 0.5 +
        np.sin(2 * np.pi * 15625 / 2 * tt) * 0.03 * np.exp(-tt * 2))
    snows = [(T.SNOW0, T.CH[0])] + [(f + T.CH_LEN, f + 58) for f in T.CH]
    for f0, f1 in snows:
        n = int((f1 - f0) / 60 * SR)
        s = np.convolve(rng.normal(0, 1, n), np.ones(3) / 3, 'same')
        put(f0 / 60, s * 0.22 * env(n, 0.003, 0.05))
    for f in T.CH:                                   # the click of the channel change
        n = int(0.04 * SR)
        put(f / 60, rng.normal(0, 1, n) * np.exp(-np.linspace(0, 20, n)) * 0.5)
    a = a / max(1e-6, np.abs(a).max()) * 0.8
    return (a * 32767).astype(np.int16)


# ------------------------------------------------------------------ banner.bin

def imd5_lz(files):
    import hashlib
    raw = u8.pack(files)
    comp = lz.compress(raw)
    return b'IMD5' + struct.pack('>I', len(comp)) + bytes(8) + hashlib.md5(comp).digest() + comp, len(raw)


def build(old_path, out_path, preview_dir=None):
    import hashlib
    src = open(old_path, 'rb').read()
    if src[0x80:0x84] != b'IMET':
        sys.exit('not a channel banner (no IMET at 0x80): stopped')
    tex = Textures()
    scene = Scene(tex)
    lyt, start, loop = scene.layout(), scene.start(), scene.loop()
    files = [('arc', None), ('arc/anim', None),
             ('arc/anim/banner_start.brlan', start.bytes()), ('arc/anim/banner_loop.brlan', loop.bytes()),
             ('arc/blyt', None), ('arc/blyt/banner.brlyt', lyt.bytes()), ('arc/timg', None)]
    files += [('arc/timg/' + n, d) for n, d in sorted(tex.files().items())]
    banner_bin, banner_raw = imd5_lz(files)
    ifiles, icon_img = icon_files()
    icon_bin, icon_raw = imd5_lz(ifiles)
    samples = sound()
    sound_bin = bns.sound_bin(samples, SR)
    head = bytearray(src[0x40:0x640])
    struct.pack_into('>III', head, 0x4C, icon_raw, banner_raw, len(sound_bin) - 0x20)
    for k in range(10):                                  # the name in every language that has one
        o = 0x9C + k * 84 - 0x40
        if any(head[o:o + 84]):
            head[o:o + 84] = NAME.encode('utf-16-be').ljust(84, b'\0')
    head[0x5F0:0x600] = bytes(16)
    head[0x5F0:0x600] = hashlib.md5(head).digest()
    arc = u8.pack([('meta', None), ('meta/banner.bin', banner_bin), ('meta/icon.bin', icon_bin),
                   ('meta/sound.bin', sound_bin)])
    out = src[:0x40] + bytes(head) + arc
    open(out_path, 'wb').write(out)
    print(f'written {out_path}: {len(out)} bytes (banner {len(banner_bin)}, icon {len(icon_bin)}, '
          f'sound {len(sound_bin)}), name {NAME!r}')
    for n, d in sorted(tex.files().items()):
        print(f'  {n:14s} {len(d):7d}')
    if preview_dir:
        make_preview(files, ifiles, sound_bin, preview_dir)


# ------------------------------------------------------------------ preview from the real files

def wii_frame(im):
    """The 4:3 part as a CRT shows it in the Wii Menu (rounded corners, buttons)."""
    v = im.crop((X0, 0, X1, H)).resize((640, 480), Image.LANCZOS)
    out = Image.new('RGB', (640, 480), (0, 0, 0))
    m = Image.new('L', (640, 480), 0)
    ImageDraw.Draw(m).rounded_rectangle([18, 14, 622, 470], 44, fill=255)
    out.paste(v, (0, 0), m)
    d = ImageDraw.Draw(out)
    d.rounded_rectangle([18, 378, 622, 470], 30, fill=(236, 240, 244))
    d.rectangle([18, 378, 622, 400], fill=(236, 240, 244))
    for x0, t in ((70, 'Menu Wii'), (340, 'Avvia')):
        d.rounded_rectangle([x0, 396, x0 + 230, 448], 26, fill=(250, 250, 252), outline=(80, 180, 230), width=3)
        d.text((x0 + 115, 422), t, font=font(26), fill=(70, 70, 80), anchor='mm')
    return out


def make_preview(files, ifiles, sound_bin, out):
    import preview
    os.makedirs(os.path.join(out, 'frames'), exist_ok=True)
    pv = preview.Preview(files, anims=['arc/anim/banner_start.brlan', 'arc/anim/banner_loop.brlan'])
    start, loop = pv.anims
    k = 0
    for f in range(start['frames']):
        if f % 2 == 0:
            wii_frame(pv.draw(start, f)).save(os.path.join(out, 'frames', f'f{k:04d}.png'))
            k += 1
    for f in range(0, loop['frames'] * 2, 2):
        wii_frame(pv.draw(loop, f % loop['frames'])).save(os.path.join(out, 'frames', f'f{k:04d}.png'))
        k += 1
    pv.draw(start, start['frames'] - 1).save(os.path.join(out, 'banner-fine.png'))
    for f in Timeline.CH:
        pv.draw(start, f + 20).save(os.path.join(out, f'banner-{f}.png'))
    ip = preview.Preview(ifiles, lyt='arc/blyt/icon.brlyt', anims=['arc/anim/icon.brlan'])
    ip.draw(None, 0, 4).save(os.path.join(out, 'icona.png'))
    os.makedirs(os.path.join(out, 'icona'), exist_ok=True)
    for k, f in enumerate(range(0, ICON_LOOP, 2)):
        ip.draw(ip.anims[0], f, 3).save(os.path.join(out, 'icona', f'f{k:04d}.png'))
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-framerate', '30', '-i', os.path.join(out, 'icona', 'f%04d.png'),
                    '-c:v', 'libx264', '-preset', 'veryfast', '-pix_fmt', 'yuv420p',
                    os.path.join(out, 'anteprima-icona.mp4')], check=True)
    b = sound_bin[0x20:]
    n = struct.unpack('>I', b[0x34:0x38])[0]
    rate = struct.unpack('>H', b[0x2C:0x2E])[0]
    pcm = bns.decode(b[0x88:], n)
    with wave.open(os.path.join(out, 'suono.wav'), 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate)
        w.writeframes(pcm.tobytes())
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-framerate', '30', '-i', os.path.join(out, 'frames', 'f%04d.png'),
                    '-i', os.path.join(out, 'suono.wav'), '-c:v', 'libx264', '-preset', 'veryfast',
                    '-pix_fmt', 'yuv420p', '-c:a', 'aac', os.path.join(out, 'anteprima-banner.mp4')], check=True)
    print('preview in', out)


if __name__ == '__main__':
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    build(*sys.argv[1:])
