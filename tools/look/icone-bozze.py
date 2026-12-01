# Icons of the drafts (bozze, *.dc.html), drawn from their own SVG paths
# (viewBox 24, stroke 2.6, round ends): white on clear, the size the draft
# shows them at, on a canvas a multiple of 4 (textures). Drawn at size 1 in
# the menu, so they are as sharp as in the draft.
#   python3 tools/look/icone-bozze.py source/images
import os, subprocess, sys, tempfile
from PIL import Image

ICONS = {
    # name: (drawn size, canvas, paths)
    'look_pl_repeat':  (23, 24, ['M4 12V9a3 3 0 0 1 3-3h12l-3-3M20 12v3a3 3 0 0 1-3 3H5l3 3']),
    'look_pl_prev':    (26, 28, ['M18 6l-8 6 8 6zM6 6v12']),
    'look_pl_next':    (26, 28, ['M6 6l8 6-8 6zM18 6v12']),
    'look_pl_pause':   (31, 32, ['M8 5v14M16 5v14']),
    'look_pl_play':    (31, 32, ['M8 5l11 7-11 7z']),
    'look_pl_volume':  (23, 24, ['M4 10v4h4l5 4V6L8 10z', 'M16 9a4 4 0 0 1 0 6M19 6a8 8 0 0 1 0 12']),
    'look_pl_shuffle': (19, 20, ['M4 7h3l10 10h3M4 17h3l3-3M14 10l3-3h3M18 4l3 3-3 3M18 14l3 3-3 3']),
    'look_pl_note':    (67, 68, ['M9 18V6l11-2v12', 'circle:6.5,18,2.5', 'circle:17.5,16,2.5']),
    # the mini player (pl-Mini)
    'look_plm_prev':   (19, 20, ['M18 6l-8 6 8 6zM6 6v12']),
    'look_plm_next':   (19, 20, ['M6 6l8 6-8 6zM18 6v12']),
    'look_plm_pause':  (24, 24, ['M8 5v14M16 5v14']),
    'look_plm_play':   (24, 24, ['M8 5l11 7-11 7z']),
    'look_plm_note':   (19, 20, ['M9 18V6l11-2v12', 'circle:6.5,18,2.5', 'circle:17.5,16,2.5']),
    # the player with the queue (mu-Compatto)
    'look_plc_note':   (37, 40, ['M9 18V6l11-2v12', 'circle:6.5,18,2.5', 'circle:17.5,16,2.5']),
    'look_row_note':   (26, 28, ['M9 18V6l11-2v12', 'circle:6.5,18,2.5', 'circle:17.5,16,2.5']),
    # the messages (tema-Messaggio): 46 px on top (wifi as the draft; the
    # warning and the "i" drawn the same way)
    'look_msg_wifi':   (46, 48, ['M4 10a12 12 0 0 1 16 0M7 13.5a7 7 0 0 1 10 0', 'circle:12,17.5,1.6']),
    'look_msg_warning':(46, 48, ['M12 4L2.5 20h19z', 'M12 10v4', 'circle:12,17,0.4']),
    'look_msg_info':   (46, 48, ['circle:12,12,9', 'M12 11v5.5', 'circle:12,7.8,0.4']),
    # the sections of the settings (tema-Impostazioni): 34 px
    'look_set_screen':  (34, 36, ['<rect x="3" y="4" width="18" height="12" rx="2"/>', 'M8 20h8M12 16v4']),
    'look_set_video':   (34, 36, ['<rect x="3" y="5" width="18" height="14" rx="2"/>', 'M7 5v14M17 5v14M3 9h4M3 15h4M17 9h4M17 15h4']),
    'look_set_music':   (34, 36, ['M4 14v-2a8 8 0 0 1 16 0v2', '<rect x="3" y="14" width="4" height="6" rx="1.5"/>', '<rect x="17" y="14" width="4" height="6" rx="1.5"/>']),
    'look_set_subs':    (34, 36, ['<rect x="3" y="5" width="18" height="14" rx="2"/>', 'M7 15h4M13 15h4']),
    # the window of the Format button of the video bar (24/11): as look_vb_aspect
    'look_set_aspect':  (34, 36, ['<rect x="3" y="5" width="18" height="14" rx="1"/>', 'M7 9V8h2M17 9V8h-2M7 15v1h2M17 15v1h-2']),
    'look_set_online':  (34, 36, ['circle:12,12,9', 'M3 12h18M12 3a14 14 0 0 1 0 18M12 3a14 14 0 0 0 0 18']),
    'look_set_general': (34, 36, ['<rect x="3" y="4" width="18" height="16" rx="2"/>', 'M3 9h18']),
    'look_set_network': (34, 36, ['M4 10a12 12 0 0 1 16 0M7 13.5a7 7 0 0 1 10 0', 'circle:12,17.5,1.6']),
    'look_set_system':  (34, 36, ['<rect x="5" y="5" width="14" height="14" rx="2"/>', 'M9 2v3M15 2v3M9 19v3M15 19v3M2 9h3M2 15h3M19 9h3M19 15h3']),
    'look_set_pointer': (34, 36, ['M6 3l13 9-6 1.5-3 6z']),
    'look_set_artwork': (34, 36, ['<rect x="3" y="4" width="18" height="16" rx="2"/>', 'circle:8.5,9.5,1.5', 'M21 16l-5-5-9 9']),
    'look_set_dvd':     (34, 36, ['circle:12,12,9', 'circle:12,12,2.5']),
    'look_set_more':    (34, 36, ['M4 7h9M17 7h3M4 17h3M11 17h9', 'circle:15,7,2', 'circle:9,17,2']),
    # the radio (pl-Radio)
    'look_pl_radio':   (67, 68, ['<rect x="3" y="8" width="18" height="12" rx="2"/>', 'M7 8l10-5', 'circle:15,14,3', 'M6 12h4M6 16h4']),
    'look_pl_star':    (19, 20, ['M12 3l2.7 5.6 6.1.9-4.4 4.3 1 6.1L12 17l-5.4 2.9 1-6.1-4.4-4.3 6.1-.9z']),
    # the font has no ◀ ▶: filled triangles as the draft's
    'look_pl_left':    (24, 24, ['<path d="M18 4L5 12l13 8z" fill="#ffffff" stroke-width="1.5"/>']),
    'look_pl_right':   (24, 24, ['<path d="M6 4l13 8-13 8z" fill="#ffffff" stroke-width="1.5"/>']),
    # the volume window (vol-Finestra): 32 px, the accent colour
    'look_vol_icon':   (32, 32, ['M4 10v4h4l5 4V6L8 10z', 'M16 9a4 4 0 0 1 0 6M19 6a8 8 0 0 1 0 12']),
    # the rows of Online Media (pref-Online): a stream, as the area's globe
    'look_icon_globe': (32, 32, ['circle:12,12,9', 'M3 12h18M12 3a14 14 0 0 1 0 18M12 3a14 14 0 0 0 0 18']),
    # the wait (ProgressWindow, the status popup): a ring of the track's
    # colour and a quarter of it in the accent colour, turning (36 px)
    'look_throb_ring': (36, 36, ['circle:12,12,9']),
    'look_throb_arc':  (36, 36, ['M12 3a9 9 0 0 1 9 9']),
    # the keyboard (sec-Tastiera-A): delete and enter, 28 px
    'look_key_back':  (28, 28, ['M20 12H5', 'M10 6l-6 6 6 6']),
    'look_key_enter': (28, 28, ['M19 5v7a3 3 0 0 1-3 3H5', 'M9 11l-4 4 4 4']),
    # Add SMB / Add FTP (sec-Rete-B): the "+", 22 px
    'look_plus': (24, 24, ['M12 5v14M5 12h14']),
    # the Settings tab: a gear of 8 teeth (user 21/11: "the sun" → A)
    'look_area_settings': (32, 32, ['M10.63 4.52 L10.88 1.86 L13.12 1.86 L13.37 4.52 L16.32 5.75 L18.38 4.04 L19.96 5.62 L18.25 7.68 L19.48 10.63 L22.14 10.88 L22.14 13.12 L19.48 13.37 L18.25 16.32 L19.96 18.38 L18.38 19.96 L16.32 18.25 L13.37 19.48 L13.12 22.14 L10.88 22.14 L10.63 19.48 L7.68 18.25 L5.62 19.96 L4.04 18.38 L5.75 16.32 L4.52 13.37 L1.86 13.12 L1.86 10.88 L4.52 10.63 L5.75 7.68 L4.04 5.62 L5.62 4.04 L7.68 5.75Z', 'circle:12,12,3']),
    # the close button of the paused video's strip (pl-Mini): an x of 16
    # (was actionbar_close at 0.55, scaled around its middle: off centre)
    'look_x': (16, 16, ['M6 6l12 12M18 6L6 18']),
    # the volume window muted (vol-Finestra): the speaker with an x
    'look_vol_muted': (32, 32, ['M4 10v4h4l5 4V6L8 10z', 'M16 9.5l5 5M21 9.5l-5 5']),
    # the TV (pl-TV)
    'look_vb_up':      (23, 24, ['M6 15l6-6 6 6']),
    'look_vb_down':    (23, 24, ['M6 9l6 6 6-6']),
    'look_vb_list':    (22, 24, ['M8 6h12M8 12h12M8 18h12', 'circle:4,6,1', 'circle:4,12,1', 'circle:4,18,1']),
    'look_pl_up':      (24, 24, ['<path d="M4 18L12 5l8 13z" fill="#ffffff" stroke-width="1.5"/>']),
    'look_pl_down':    (24, 24, ['<path d="M4 6l8 13 8-13z" fill="#ffffff" stroke-width="1.5"/>']),
    # the video bar (pl-Video)
    'look_vb_prev':    (22, 24, ['M18 6l-8 6 8 6zM6 6v12']),
    'look_vb_back':    (22, 24, ['M11 6l-7 6 7 6zM20 6l-7 6 7 6z']),
    'look_vb_pause':   (28, 28, ['M8 5v14M16 5v14']),
    'look_vb_play':    (28, 28, ['M8 5l11 7-11 7z']),
    'look_vb_fwd':     (22, 24, ['M13 6l7 6-7 6zM4 6l7 6-7 6z']),
    'look_vb_next':    (22, 24, ['M6 6l8 6-8 6zM18 6v12']),
    'look_vb_aspect':  (22, 24, ['<rect x="3" y="5" width="18" height="14" rx="1"/>', 'M7 9V8h2M17 9V8h-2M7 15v1h2M17 15v1h-2']),
    # audio and subtitles (24/11, bozza bv-1/bv-2): two speech bubbles; the
    # bar's button and the title of its panel
    'look_vb_tracks':  (22, 24, ['M4 5h11a2 2 0 0 1 2 2v6a2 2 0 0 1-2 2H9l-4 3v-3H4a2 2 0 0 1-2-2V7a2 2 0 0 1 2-2z', 'M6 9h7M6 12h4', 'M19 9h1a2 2 0 0 1 2 2v5a2 2 0 0 1-2 2h-1v2l-3-2h-3']),
    'look_tp_tracks':  (26, 28, ['M4 5h11a2 2 0 0 1 2 2v6a2 2 0 0 1-2 2H9l-4 3v-3H4a2 2 0 0 1-2-2V7a2 2 0 0 1 2-2z', 'M6 9h7M6 12h4', 'M19 9h1a2 2 0 0 1 2 2v5a2 2 0 0 1-2 2h-1v2l-3-2h-3']),
    # the choice panels (24/11, bozze r2 and r4: "Save to a list", "Options"):
    # 22 px icons of the rows, the tick of their box (18)
    'look_ch_star':    (22, 24, ['<path d="M12 3l2.7 5.6 6.1.9-4.4 4.3 1 6.1L12 17l-5.4 2.9 1-6.1-4.4-4.3 6.1-.9z" fill="#ffffff"/>']),
    'look_ch_pen':     (22, 24, ['M4 20h4L19 9l-4-4L4 16z', 'M13 7l4 4']),
    'look_ch_trash':   (22, 24, ['M4 7h16M9 7V4h6v3M6 7l1 13h10l1-13']),
    'look_ch_up':      (22, 24, ['M12 19V5M6 11l6-6 6 6']),
    'look_ch_down':    (22, 24, ['M12 5v14M6 13l6 6 6-6']),
    # Favourites in My Lists (bozza r3): the star filled, as the rows' icons
    'look_icon_star':  (28, 32, ['<path d="M12 3l2.7 5.6 6.1.9-4.4 4.3 1 6.1L12 17l-5.4 2.9 1-6.1-4.4-4.3 6.1-.9z" fill="#ffffff"/>']),
    # the star of the radio full: the station is in a list (bozza r1)
    'look_pl_star_full': (19, 20, ['<path d="M12 3l2.7 5.6 6.1.9-4.4 4.3 1 6.1L12 17l-5.4 2.9 1-6.1-4.4-4.3 6.1-.9z" fill="#ffffff"/>']),
    # radio and TV lists (25/11, bozze t1/t3): the kind of a list in My Lists,
    # the favourites with a small star; the rows of "Save to a list" (22)
    'look_icon_tv':        (28, 32, ['M5 7h14a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V9a2 2 0 0 1 2-2z', 'M8 22h8M9 3l3 3 3-3']),
    'look_icon_radio_fav': (28, 32, ['M5 9h14a2 2 0 0 1 2 2v7a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-7a2 2 0 0 1 2-2z', 'M7 9l10-5', 'circle:15.5,14.5,2.5', 'M6.5 13h4M6.5 16h4'][:2] + ['M6.5 13h4M6.5 16h4', '<g transform="translate(12.5 12.5) scale(0.5)"><path d="M12 3l2.7 5.6 6.1.9-4.4 4.3 1 6.1L12 17l-5.4 2.9 1-6.1-4.4-4.3 6.1-.9z" fill="#ffffff" stroke-width="2"/></g>']),
    'look_icon_tv_fav':    (28, 32, [['M5 7h14a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V9a2 2 0 0 1 2-2z', 'M8 22h8M9 3l3 3 3-3'][0].replace('H5a2 2 0 0 1-2-2V9', 'H5a2 2 0 0 1-2-2V9'), 'M8 22h4M9 3l3 3 3-3', '<g transform="translate(12.5 12.5) scale(0.5)"><path d="M12 3l2.7 5.6 6.1.9-4.4 4.3 1 6.1L12 17l-5.4 2.9 1-6.1-4.4-4.3 6.1-.9z" fill="#ffffff" stroke-width="2"/></g>']),
    'look_ch_radio':       (22, 24, ['M5 9h14a2 2 0 0 1 2 2v7a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-7a2 2 0 0 1 2-2z', 'M7 9l10-5', 'circle:15.5,14.5,2.5', 'M6.5 13h4M6.5 16h4']),
    'look_ch_tv':          (22, 24, ['M5 7h14a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V9a2 2 0 0 1 2-2z', 'M8 22h8M9 3l3 3 3-3']),
    'look_ch_tick':    (18, 20, ['M5 12l5 5 9-10']),
}

def svg(paths, size, canvas=None):
    # drawn at the size of the canvas, the 24-unit picture scaled to size
    # and exactly in the middle: an odd margin (31 in 32, 23 in 24) put the
    # icon half a pixel up and left, and the photos of the CRT showed it in
    # the round buttons (user 21/11: pause and repeat not centred)
    canvas = canvas or size
    m = 24.0 * (canvas - size) / (2.0 * size)
    body = ''
    for p in paths:
        if p.startswith('<'):
            body += p # an SVG element as the draft writes it
        elif p.startswith('circle:'):
            cx, cy, r = p[7:].split(',')
            body += '<circle cx="%s" cy="%s" r="%s"/>' % (cx, cy, r)
        else:
            body += '<path d="%s"/>' % p
    return ('<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="%g %g %g %g" '
            'fill="none" stroke="#ffffff" stroke-width="%g" stroke-linecap="round" '
            'stroke-linejoin="round">%s</svg>' % (canvas, canvas, -m, -m, 24 + 2 * m, 24 + 2 * m, 2.6, body))

out = sys.argv[1]
with tempfile.TemporaryDirectory() as tmp:
    for name, (size, canvas, paths) in ICONS.items():
        s = os.path.join(tmp, name + '.svg'); p = os.path.join(tmp, name + '.png')
        open(s, 'w').write(svg(paths, size, canvas))
        subprocess.check_call(['rsvg-convert', '-o', p, s])
        c = Image.open(p).convert('RGBA')
        # white, the coverage in the alpha (tinted by the theme)
        px = c.load()
        for y in range(canvas):
            for x in range(canvas):
                px[x, y] = (255, 255, 255, px[x, y][3])
        c.save(os.path.join(out, name + '.png'))
        print(name, canvas)
