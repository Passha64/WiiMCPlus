#!/usr/bin/env python3
# Builds the theme of the SD "WiiMC Classic" (user 26/11: a theme for the
# nostalgic, the structure of WiiMC+ with the pictures of the old WiiMC):
# its background, its icons (and new ones drawn in their style,
# classic_icons.py), its logo with the "+" in gold. The old pictures come from
# the branch master (the original WiiMC 1.3.4).
#   python3 tools/look/theme_classic.py OUT_DIR      -> OUT_DIR/theme.xml, background.jpg, logo.png, <name>.png
# OUT_DIR goes on the SD as apps/wiimcplus/themes/WiiMC Classic/.
import os, sys, subprocess, tempfile, struct
from PIL import Image, ImageDraw, ImageChops, ImageEnhance

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = sys.argv[1]; os.makedirs(OUT, exist_ok=True)
TMP = tempfile.mkdtemp(prefix='classic-')
ORIG = os.path.join(TMP, 'orig'); NEW = os.path.join(TMP, 'new'); os.makedirs(ORIG)

# the old pictures, from the branch master
names = subprocess.run(['git', '-C', ROOT, 'ls-tree', '--name-only', 'master', 'source/images/'],
                       capture_output=True, text=True, check=True).stdout.split()
for n in names:
    data = subprocess.run(['git', '-C', ROOT, 'show', 'master:' + n], capture_output=True, check=True).stdout
    open(os.path.join(ORIG, os.path.basename(n)), 'wb').write(data)
# the new ones, in their style
subprocess.run([sys.executable, '-I', os.path.join(ROOT, 'tools', 'look', 'classic_icons.py'), NEW],
               env=dict(os.environ, ORIG=ORIG), check=True, stdout=subprocess.DEVNULL)

def orig(n): return Image.open(os.path.join(ORIG, n)).convert('RGBA')
def new(n): return Image.open(os.path.join(NEW, n + '.png')).convert('RGBA')

def glossy(im):
    # a dark picture of the old one (the folder) painted in the light grey of the area icons
    a = im.split()[3]; w, h = a.size
    g = Image.new('RGBA', (w, h)); d = ImageDraw.Draw(g)
    for y in range(h):
        c = int(250 - 70 * y / max(1, h - 1)); d.line([(0, y), (w, y)], fill=(c, c, c + 8, 255))
    g.putalpha(a); return g

# which picture for each of ours (source/images/look_<name>.png); missing: ours stays
O, N = orig, new
MAP = {
    'area_dvd': O('nav_dvd_on.png'), 'area_music': O('nav_music_on.png'), 'area_online': O('nav_onlinemedia_on.png'),
    'area_settings': O('nav_settings_on.png'), 'area_video': O('nav_videos_on.png'),
    'arrow': O('arrow_right.png'),
    'ch_down': O('arrow_down.png'), 'ch_up': O('arrow_up.png'), 'ch_pen': N('pen'), 'ch_radio': N('radio'),
    'ch_star': N('star'), 'ch_tick': N('tick'), 'ch_trash': N('trash'), 'ch_tv': N('tv'),
    'icon_aspect': N('aspect'), 'icon_check': O('icon_check.png'), 'icon_dropdown': N('dropdown'),
    'icon_dvd': O('icon_dvd.png'), 'icon_file': O('icon_file.png'), 'icon_file_checked': O('icon_file_checked.png'),
    'icon_folder': glossy(O('icon_folder.png')), 'icon_folder_checked': O('icon_folder_checked.png'),
    'icon_ftp': O('icon_ftp.png'), 'icon_globe': O('nav_onlinemedia.png'), 'icon_info': N('info'), 'icon_list': N('list'),
    'icon_note': O('nav_music.png'), 'icon_play': O('icon_play.png'), 'icon_queue': N('queue'), 'icon_radio': N('radio'),
    'icon_radio_fav': N('radio_fav'), 'icon_sd': O('icon_sd.png'), 'icon_smb': O('icon_smb.png'), 'icon_star': N('star_full'),
    'icon_subtitles': N('set_subs'), 'icon_tv': N('tv'), 'icon_tv_fav': N('tv_fav'), 'icon_usb': O('icon_usb.png'),
    'icon_video': O('nav_videos.png'), 'icon_volume': O('actionbar_volume.png'), 'icon_warning': N('warning'),
    'key_back': N('key_back'), 'key_enter': N('key_enter'),
    'msg_info': N('info'), 'msg_warning': N('warning'), 'msg_wifi': N('set_network'),
    'pl_down': O('arrow_down.png'), 'pl_left': O('arrow_left.png'), 'pl_right': O('arrow_right.png'), 'pl_up': O('arrow_up.png'),
    'pl_next': N('next'), 'pl_prev': N('prev'), 'pl_note': O('nav_music_on.png'), 'pl_radio': N('radio'),
    'pl_pause': O('actionbar_pause.png'), 'pl_play': O('actionbar_play.png'), 'pl_repeat': O('actionbar_loop.png'),
    'pl_repeat_one': N('repeat_one'), 'pl_shuffle': O('actionbar_shuffle.png'), 'pl_star': N('star'),
    'pl_star_full': N('star_full'), 'pl_volume': O('actionbar_volume.png'),
    'plc_note': O('nav_music_on.png'), 'plm_next': N('next'), 'plm_note': N('note'), 'plm_pause': O('actionbar_pause.png'),
    'plm_play': O('actionbar_play.png'), 'plm_prev': N('prev'),
    'plus': N('plus'), 'row_note': O('nav_music.png'),
    'set_artwork': O('nav_pictures_on.png'), 'set_aspect': N('aspect'), 'set_dvd': O('nav_dvd_on.png'),
    'set_general': O('nav_settings_on.png'), 'set_more': N('set_more'), 'set_music': O('nav_music_on.png'),
    'set_network': N('set_network'), 'set_online': O('nav_onlinemedia_on.png'), 'set_pointer': N('set_pointer'),
    'set_screen': N('set_screen'), 'set_subs': N('set_subs'), 'set_system': N('system'), 'set_video': O('nav_videos_on.png'),
    'strip_open': N('expand'), 'tp_tracks': N('tracks'),
    'vb_aspect': N('aspect'), 'vb_back': O('actionbar_backward.png'), 'vb_fwd': O('actionbar_forward.png'),
    'vb_down': O('arrow_down.png'), 'vb_up': O('arrow_up.png'), 'vb_list': N('list'), 'vb_next': N('next'),
    'vb_prev': N('prev'), 'vb_pause': O('actionbar_pause.png'), 'vb_play': O('actionbar_play.png'), 'vb_tracks': N('tracks'),
    'vol_icon': O('actionbar_volume.png'), 'vol_muted': N('vol_muted'), 'x': O('actionbar_close.png'),
}

def our_size(name):
    with open(os.path.join(ROOT, 'source', 'images', 'look_%s.png' % name), 'rb') as f:
        return struct.unpack('>II', f.read(24)[16:24])

def fit(im, w, h):
    # the drawing without its empty edges, as big as fits in 90% of ours, in the middle
    im = im.crop(im.getbbox()); k = min(w * 0.9 / im.width, h * 0.9 / im.height)
    im = im.resize((max(1, round(im.width * k)), max(1, round(im.height * k))), Image.LANCZOS)
    out = Image.new('RGBA', (w, h), (0, 0, 0, 0)); out.alpha_composite(im, ((w - im.width) // 2, (h - im.height) // 2))
    return out

def brighter(im, k=1.5):
    # the old icons are light grey: lit up (the drafts, 27/11: brightness 1.5)
    r, g, b, a = im.split()
    r, g, b = (ch.point(lambda v: min(255, int(v * k))) for ch in (r, g, b))
    return Image.merge('RGBA', (r, g, b, a))

for name, im in MAP.items():
    w, h = our_size(name)
    brighter(fit(im, w, h)).save(os.path.join(OUT, name + '.png'), optimize=True)

# the area shown: a stretch of the line lit white, with a soft glow (the
# drafts, 27/11: "linea accesa"); 128x8, stretched under the tab
mark = Image.new('RGBA', (128, 8), (0, 0, 0, 0))
for x in range(128):
    edge = min(1.0, min(x, 127 - x) / 24.0)          # fades at the ends
    for y, a in enumerate((50, 110, 255, 255, 255, 255, 110, 50)):
        mark.putpixel((x, y), (255, 255, 255, int(a * edge)))
mark.save(os.path.join(OUT, 'area_mark.png'), optimize=True)

def lifted(pic, top, bottom):
    # the old background lifted with its own colour (screen), so the dark
    # buttons show on a CRT (user 27/11), never with a grey veil
    im = Image.open(os.path.join(ORIG, pic)).convert('RGB')
    w, h = im.size
    t = [int(top[i:i + 2], 16) for i in (1, 3, 5)]
    u = [int(bottom[i:i + 2], 16) for i in (1, 3, 5)]
    grad = Image.new('RGB', (1, h))
    for y in range(h):
        k = y / (h - 1)
        grad.putpixel((0, y), tuple(int(t[i] + (u[i] - t[i]) * k) for i in range(3)))
    return ImageChops.screen(im, grad.resize((w, h)))

def c(r, g, b, a=1.0):
    return '#%02x%02x%02x%02x' % (r, g, b, round(a * 255))

# the colours of the drafts (canvas "WiiMC Classic - bozze", 27/11), one set
# per colour of the old WiiMC. Orange and yellow left out (user 27/11)
PAL = {
  # name: picture, lift, line, selection, glass, box, back bar, key on, text2, accent, smoke, field, track
  None:    ('bg.jpg',       ('#1a1646', '#22123c'), ('#4a7ff0', '#d05ad0'), (c(104,136,214,.52), c(190,122,196,.44)),
            (c(70,48,130,.8), c(18,10,42,.9)), ('#241c46', '#07040f'), ('#9844ac', '#4a1a5c'), c(138,114,200,.6),
            '#d8d0f0', '#dcd4f4', (c(10,8,22,.45), c(4,2,10,.7)), ('#07040f', '#160e30'), c(18,10,42,.8)),
  'Blue':  ('bg_blue.jpg',  ('#0c2238', '#0c1a32'), ('#3dd3e3', '#4172bd'), (c(80,176,206,.52), c(96,112,196,.44)),
            (c(36,88,148,.8), c(6,22,42,.9)), ('#13284a', '#030a14'), ('#2a659b', '#18395a'), c(80,150,206,.6),
            '#cfdcec', '#cfe6f4', (c(6,14,26,.45), c(2,6,12,.7)), ('#030a14', '#0c1e36'), c(6,18,36,.8)),
  'Green': ('bg_green.jpg', ('#142410', '#10200c'), ('#a8c83c', '#48a030'), (c(150,190,80,.5), c(80,150,90,.42)),
            (c(76,110,30,.8), c(12,22,6,.9)), ('#1e2e12', '#040803'), ('#80a117', '#485b0d'), c(130,176,70,.6),
            '#dce8cc', '#e0f0c8', (c(8,14,4,.45), c(3,5,2,.7)), ('#040803', '#122010'), c(12,20,6,.8)),
  'Grey':  ('bg_grey.jpg',  ('#1a1e26', '#161a22'), ('#c8d2e0', '#34bdef'), (c(120,170,210,.44), c(64,172,232,.4)),
            (c(60,96,128,.8), c(10,14,20,.9)), ('#20262e', '#050608'), ('#5f6a76', '#353c42'), c(90,160,210,.6),
            '#d2d8e0', '#cfe6f6', (c(8,9,12,.45), c(3,3,5,.7)), ('#050608', '#141820'), c(10,12,16,.8)),
  'Red':   ('bg_red.jpg',   ('#2a0e14', '#24100a'), ('#e0304e', '#c86c20'), (c(214,96,110,.5), c(200,132,90,.42)),
            (c(140,30,48,.8), c(36,6,10,.9)), ('#3a1418', '#0c0304'), ('#a91b2d', '#660f19'), c(200,90,100,.6),
            '#f0d4d0', '#f4d6d0', (c(22,6,8,.45), c(10,2,3,.7)), ('#0c0304', '#2a0c10'), c(40,8,12,.8)),
}

HALO = {None: (225, 210, 255), 'Blue': (190, 230, 255), 'Green': (220, 245, 190), 'Grey': (200, 235, 255), 'Red': (255, 215, 200)}
def halo(v, a=.35):
    # a button pointed at: a light veil of the theme's tint (the drafts: a halo)
    return c(*HALO[v], a)

def colours(v):
    pic, lift, line, sel, glass, box, back, keyon, text2, accent, smoke, field, track = PAL[v]
    G = '%s %s' % glass
    return [('barLine', '%s>%s' % line), ('selection', '%s>%s' % sel), ('text2', text2), ('accent', accent),
            ('panel', '%sf2 %sf2' % box), ('popup', '%sf2 %sf2' % box), ('track', track),
            ('bottomBar', '%s %s' % back), ('button', G), ('pill', G), ('pillAlt', G), ('pillOn', G),
            ('keyOn', keyon), ('key', '%s %s' % smoke),
            ('field', '%s %s' % field), ('capsule', '%s %s' % smoke), ('buttonAlt', '%s %s' % smoke),
            ('roundButton', '%s %s' % smoke), ('roundOn', halo(v)), ('nextStrip', '%s %s' % smoke),
            ('stripHover', halo(v, .22))]

# how bright each background stays after the lift: the violet one a bit
# darker (user 28/11: "un po' troppo chiaro", draft B of the variants)
DIM = {None: 0.75}

for v, row in PAL.items():
    pic, lift = row[0], row[1]
    name = 'background%s.jpg' % ('-' + v.lower() if v else '')
    im = lifted(pic, *lift)
    if DIM.get(v, 1.0) != 1.0:
        im = ImageEnhance.Brightness(im).enhance(DIM[v])
    im.save(os.path.join(OUT, name), quality=90)

def attrs(pairs, indent):
    return ('\n' + indent).join('%s="%s"' % kv for kv in pairs)

VARIANTS = [v for v in PAL if v]
VTPL = ('  <variant name="%s">\n    <colors %s />\n'
        '    <images background="background-%s.jpg" />\n  </variant>\n')
variants_xml = ''.join(VTPL % (v, attrs(colours(v), '            '), v.lower()) for v in VARIANTS)
BASE_COLOURS = attrs(colours(None), '    ')

# the logo: the old one with the "+" in gold (user 26/11), twice as big (it is fitted into our place)
l = orig('logo.png'); w, h = l.size
logo = Image.new('RGBA', (w + 16, h), (0, 0, 0, 0)); logo.alpha_composite(l, (0, 0))
plus = Image.new('L', (16, h), 0); d = ImageDraw.Draw(plus); cx, cy = 8, h // 2 + 1
d.rectangle([cx - 6, cy - 2, cx + 6, cy + 1], fill=255); d.rectangle([cx - 2, cy - 6, cx + 1, cy + 5], fill=255)
gold = Image.new('RGBA', (16, h)); g = ImageDraw.Draw(gold)
for y in range(h):
    t = min(1, max(0, (y - (cy - 6)) / 12.0)); g.line([(0, y), (16, y)], fill=(255, int(214 - 40 * t), int(90 - 50 * t), 255))
gold.putalpha(plus); logo.alpha_composite(gold, (w, 0))
logo.resize((logo.width * 2, logo.height * 2), Image.LANCZOS).save(os.path.join(OUT, 'logo.png'), optimize=True)

with open(os.path.join(OUT, 'theme.xml'), 'w', encoding='utf-8') as f:
    f.write('''<?xml version="1.0" encoding="UTF-8"?>
<!-- WiiMC Classic: the structure of WiiMC+ with the pictures of the old
     WiiMC (its background, its icons, its logo with the + in gold). Built by
     tools/look/theme_classic.py. The pictures named as ours (area_video.png,
     pl_play.png...) replace ours: see docs/themes/README.md. -->
<theme name="WiiMC Classic" author="WiiMC+ (pictures of WiiMC)" version="1">
  <!-- topBar="none": no bar under the areas, the picture shows (the old
       WiiMC); the colour "bar" is still the one of the popups -->
  <!-- noteBox: the boxes of the help of a setting and of the radio of
       Non-stop music: "ring" (a thin ring, the default), "flat" (one
       colour, the "panel" strip's), "stripe" (flat, the accent on the left);
       noteOpacity: how opaque, in % (the ring was lost on a CRT) -->
  <structure name="modern" topBar="none" noteBox="flat" noteOpacity="40" />
  <!-- #rrggbbaa: the last two digits are how opaque (00 none - ff full).
       Two colours: the first fades into the second, top to bottom
       ("#aaaaaa #bbbbbb") or left to right ("#aaaaaa>#bbbbbb"). The drafts
       of 27/11: the chosen row a band of the line's colours, no ring; the
       pills and the main button violet glass, the many buttons (keys,
       players) smoke; panels nearly black with a veil of colour; every
       ring 2 px or more (CRT) -->
  <colors
    background="#1a1630" bar="#00000000" row="#00000000" rowAlt="#00000000"
    selectionRing="#00000000" text="#ffffff" fill="#ffffff #c4c4d0"
    logo1="#e22228" logo2="#ffc845" areaOn="#00000000"
    popupLine="#ffffff8c" buttonRing="#ffffff" pillRing="#ffffff8c" pillRingOn="#ffffff"
    roundBg="#00000000" mainRing="#ffffff" mainRingOn="#ffffff" panelRing="#ffffff48"
    nextRing="#ffffff73"
    ''' + BASE_COLOURS + ''' />
  <!-- the rows with square corners, as the lists of the old WiiMC -->
  <sizes radius="0" />
  <!-- logoSize: the logo in % of the room of ours: 125, the MC as tall as
       the one of WiiMC+ (the equalizer is over the letters) -->
  <images background="background.jpg" logo="logo.png" logoSize="125" />
  <!-- the other colours of the old WiiMC: in the list of the themes as
       "WiiMC Classic Blue"...; each changes only what it writes -->
''' + variants_xml + '''</theme>
''')
print('%s: theme.xml, background.jpg + %d variants, logo.png, area_mark.png, %d pictures' % (OUT, len(VARIANTS), len(MAP)))
