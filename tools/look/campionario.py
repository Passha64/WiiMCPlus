#!/usr/bin/env python3
"""Campionario di un tema: tutti i suoi colori, a cosa servono, e come appare.

Per scartare o correggere un tema prima di applicarlo (utente 26/11).
Usa il simulatore (tools/sim/build/wiimc-sim) per i colori veri del tema
(SIM_DUMP_COLORS) e per le schermate; il CRT con /home/claude/proj/crt-sim.

  campionario.py OUT.png --variante N [--nome Blu]   un tema delle Impostazioni (THEME_*: 0 base, 1 Viola, ...)
  campionario.py OUT.png --file theme.xml [--nome X] un tema della SD
  campionario.py --tutti CARTELLA                    tutti i temi interni e quelli di tools/test/dati/themes
"""
import os, subprocess, sys, tempfile
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SIM = os.path.join(ROOT, 'tools/sim/build/wiimc-sim')
FONT = os.path.join(ROOT, 'source/fonts/font.ttf')
CRT = '/home/claude/proj/crt-sim/crt.py'

# i ruoli, nell'ordine di look_roles.h: nome nel theme.xml, nome italiano, a cosa serve
RUOLI = [
    ('background', 'Sfondo', 'il fondo delle schermate'),
    ('bar', 'Barra', 'la barra delle aree in alto'),
    ('barLine', 'Linea barra', 'la linea sotto la barra'),
    ('row', 'Riga', 'una riga di elenco'),
    ('rowAlt', 'Riga alterna', 'una riga sì e una no'),
    ('selection', 'Selezione', 'la riga scelta, l\'area mostrata'),
    ('selectionRing', 'Anello', 'il bordo della riga scelta'),
    ('text', 'Testo', 'le scritte'),
    ('text2', 'Testo piccolo', 'valori, percorso'),
    ('accent', 'Etichette', 'IN CODA, DOPO...'),
    ('panel', 'Pannelli', 'finestre, striscia di aiuto'),
    ('track', 'Binari', 'binari delle barre, bordi delle pillole'),
    ('fill', 'Avanzamento', 'la parte fatta di una barra'),
    ('logo1', 'Logo MC', 'il logo: MC'),
    ('logo2', 'Logo +', 'il logo: +'),
    ('bottomBar', 'Barra in basso', '"Indietro" in fondo'),
]
SCHERMATE = ['bozza-elenco', 'bozza-musica', 'bozza-impostazioni']
VARIANTI = ['Wii nera', 'Viola', 'Verde', 'Rosso', 'Arancio', 'Grigio', 'Grafite corallo', 'Grafite azzurro', 'Grafite oro', 'Notte', 'Wii', 'Wii nera rossa', 'Wii nera viola', 'Wii nera oro', 'Wii rossa', 'Wii viola', 'Wii oro']


def font(s):
    return ImageFont.truetype(FONT, s)


def sim(env, screen, out):
    e = dict(os.environ)
    e.update(env)
    subprocess.run([SIM, screen, out], env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def hexrgb(h):
    h = h.lstrip('#')
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def contrasto(a, b):
    # rapporto di contrasto WCAG fra due colori
    def lum(c):
        v = []
        for x in c:
            x /= 255
            v.append(x / 12.92 if x <= 0.03928 else ((x + 0.055) / 1.055) ** 2.4)
        return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2]
    la, lb = lum(a), lum(b)
    return (max(la, lb) + 0.05) / (min(la, lb) + 0.05)


def campionario(out, env, nome):
    tmp = tempfile.mkdtemp()
    dump = os.path.join(tmp, 'colori.txt')
    e = dict(env)
    e['SIM_DUMP_COLORS'] = dump
    shots = []
    for i, s in enumerate(SCHERMATE):
        p = os.path.join(tmp, s + '.png')
        sim(e if i == 0 else env, s, p)
        shots.append(p)
    col = {}
    for line in open(dump):
        k, v = line.split()
        col[k] = hexrgb(v)

    W, H = 1960, 1110
    im = Image.new('RGB', (W, H), (28, 28, 30))
    d = ImageDraw.Draw(im)
    d.text((30, 20), 'Tema: ' + nome, font=font(36), fill=(255, 255, 255))
    d.text((30, 66), 'tutti i colori usati, a cosa servono, contrasto del testo (4,5 o più: si legge bene)',
           font=font(20), fill=(170, 170, 170))

    # i colori: 4 colonne x 4 righe
    cw, ch = 470, 110
    for i, (k, it, uso) in enumerate(RUOLI):
        x, y = 30 + (i % 4) * (cw + 10), 110 + (i // 4) * (ch + 10)
        c = col[k]
        d.rounded_rectangle([x, y, x + 100, y + ch - 10], 10, fill=c, outline=(90, 90, 90))
        d.text((x + 115, y + 4), it, font=font(22), fill=(255, 255, 255))
        d.text((x + 115, y + 34), uso, font=font(17), fill=(190, 190, 190))
        d.text((x + 115, y + 60), '#%02x%02x%02x  (%s)' % (c + (k,)), font=font(16), fill=(140, 140, 140))

    # contrasti che contano: testo sui fondi
    y = 110 + 4 * (ch + 10) + 6
    prove = [('Testo su Sfondo', 'text', 'background'), ('Testo su Riga', 'text', 'row'),
             ('Testo su Selezione', 'text', 'selection'), ('Testo piccolo su Sfondo', 'text2', 'background'),
             ('Etichette su Sfondo', 'accent', 'background'), ('Testo su Barra', 'text', 'bar'),
             ('Testo su Barra in basso', 'text', 'bottomBar')]
    x = 30
    for t, a, b in prove:
        r = contrasto(col[a], col[b])
        ok = (120, 220, 120) if r >= 4.5 else (240, 200, 80) if r >= 3 else (240, 100, 100)
        d.rounded_rectangle([x, y, x + 262, y + 44], 8, fill=col[b])
        d.text((x + 10, y + 22), t, font=font(16), fill=col[a], anchor='lm')
        d.text((x + 12, y + 56), '%.1f : 1' % r, font=font(18), fill=ok)
        x += 272

    # le schermate, e la prima com'è sul CRT
    y = 700
    for i, p in enumerate(shots):
        s = Image.open(p).convert('RGB').resize((480, 360), Image.LANCZOS)
        im.paste(s, (30 + i * 490, y))
    crt_in = os.path.splitext(shots[0])[0]
    if os.path.exists(CRT):
        subprocess.run(['python3', CRT, crt_in], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if os.path.exists(crt_in + '-crt.png'):
            s = Image.open(crt_in + '-crt.png').convert('RGB').resize((480, 360), Image.LANCZOS)
            im.paste(s, (30 + 3 * 490, y))
            d.text((30 + 3 * 490, y + 368), 'sul CRT', font=font(18), fill=(170, 170, 170))
    for i, s in enumerate(['elenco', 'musica', 'impostazioni']):
        d.text((30 + i * 490, y + 368), s, font=font(18), fill=(170, 170, 170))
    im.save(out)
    print(out)


def main():
    a = sys.argv[1:]
    if a and a[0] == '--tutti':
        cart = a[1]
        os.makedirs(cart, exist_ok=True)
        for n, nome in enumerate(VARIANTI):
            if n not in (0, 10, 11, 12, 13, 14, 15, 16):
                continue  # not offered (user 26/11)
            campionario(os.path.join(cart, 'tema-%d-%s.png' % (n, nome.split()[0].lower())),
                        {'SIM_THEME_VARIANT': str(n)}, nome)
        dt = os.path.join(ROOT, 'tools/test/dati/themes')
        for f in sorted(os.listdir(dt)):
            if f.endswith('.xml') and os.environ.get('CAMPIONARIO_SD'):
                campionario(os.path.join(cart, 'tema-sd-' + f[:-4] + '.png'),
                            {'SIM_THEME_FILE': os.path.join(dt, f)}, f[:-4].capitalize() + ' (SD)')
        return
    out = a[0]
    env, nome = {}, None
    if '--variante' in a:
        n = a[a.index('--variante') + 1]
        env['SIM_THEME_VARIANT'] = n
        nome = VARIANTI[int(n)]
    if '--file' in a:
        f = a[a.index('--file') + 1]
        env['SIM_THEME_FILE'] = os.path.abspath(f)
        nome = os.path.basename(os.path.dirname(os.path.abspath(f))) or f
    if '--nome' in a:
        nome = a[a.index('--nome') + 1]
    campionario(out, env, nome or 'tema')


if __name__ == '__main__':
    main()
