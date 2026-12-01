# The new pictures of the theme "WiiMC Classic" (tools/look/theme_classic.py),
# drawn in the style of the old WiiMC (26/11; the user chose them on drafts).
# Icone nuove per "WiiMC Classic" nello stile di WiiMC originale (26/11):
# forma piena grigio chiaro, sfumata dal bianco (in alto) al grigio (in basso),
# bordo appena più scuro, dettagli incisi grigio scuro, ombra morbida sotto.
# Uso: python3 icone.py OUT_DIR   -> OUT_DIR/<nome>.png (48x48)
import sys, os, math
from PIL import Image, ImageDraw, ImageFilter, ImageChops

N = 48; S = 4; W = N * S
OUT = sys.argv[1]; os.makedirs(OUT, exist_ok=True)

def canvas(): return Image.new('L', (W, W), 0)

def gloss(body, detail=None):
    """body, detail: maschere 'L' W x W (255 = dentro). Restituisce l'icona RGBA N x N."""
    body = body.resize((N, N), Image.LANCZOS)
    detail = detail.resize((N, N), Image.LANCZOS) if detail else Image.new('L', (N, N), 0)
    out = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    # ombra morbida sotto (come le originali sul viola)
    sh = Image.new('RGBA', (N, N), (0, 0, 0, 0)); sh.putalpha(body.filter(ImageFilter.GaussianBlur(1.6)).point(lambda a: a * 0.45))
    out.alpha_composite(sh, (0, 1))
    # bordo un po' più scuro: il corpo intero grigio, poi l'interno (eroso) sfumato
    edge = Image.new('RGBA', (N, N), (150, 150, 158, 255)); edge.putalpha(body); out.alpha_composite(edge)
    inner = body.filter(ImageFilter.MinFilter(3))
    grad = Image.new('RGBA', (N, N)); g = ImageDraw.Draw(grad)
    ys = [y for y in range(N) if any(inner.getpixel((x, y)) for x in range(N))] or [0, N - 1]
    y0, y1 = min(ys), max(ys)
    for y in range(N):
        t = min(1, max(0, (y - y0) / max(1, y1 - y0)))
        c = int(252 - 58 * t); g.line([(0, y), (N, y)], fill=(c, c, c + 4, 255))
    grad.putalpha(inner); out.alpha_composite(grad)
    # dettagli incisi
    det = Image.new('RGBA', (N, N), (72, 72, 78, 255)); det.putalpha(ImageChops.multiply(detail, body)); out.alpha_composite(det)
    return out

def save(name, im): im.save(os.path.join(OUT, name + '.png'))
P = lambda v: int(round(v * S))   # da punti dell icona (0-48) a punti del disegno

# --- Schermo: un televisore (corpo pieno, lo schermo inciso, il piede) -------
b = canvas(); d = ImageDraw.Draw(b)
d.rounded_rectangle([P(4), P(8), P(44), P(36)], P(5), fill=255)
d.polygon([(P(18), P(36)), (P(30), P(36)), (P(33), P(42)), (P(15), P(42))], fill=255)
d.rounded_rectangle([P(12), P(41), P(36), P(44)], P(1.5), fill=255)
t = canvas(); dt = ImageDraw.Draw(t)
dt.rounded_rectangle([P(8), P(12), P(40), P(32)], P(3), outline=255, width=P(1.2))
save('set_screen', gloss(b, t))

# --- Sottotitoli: un riquadro con due righe di testo incise in basso ---------
b = canvas(); d = ImageDraw.Draw(b)
d.rounded_rectangle([P(4), P(9), P(44), P(39)], P(6), fill=255)
t = canvas(); dt = ImageDraw.Draw(t)
dt.rounded_rectangle([P(10), P(26), P(38), P(29)], P(1.5), fill=255)
dt.rounded_rectangle([P(15), P(32), P(33), P(35)], P(1.5), fill=255)
save('set_subs', gloss(b, t))

# --- Rete: il segnale (tre archi pieni e il punto) ----------------------------
b = canvas(); d = ImageDraw.Draw(b)
cx, cy = P(24), P(40)
for r, w in [(34, 6), (23, 6), (12, 6)]:
    d.arc([cx - P(r), cy - P(r), cx + P(r), cy + P(r)], 225, 315, fill=255, width=P(w))
d.ellipse([cx - P(4), cy - P(4), cx + P(4), cy + P(4)], fill=255)
save('set_network', gloss(b))

# --- Avanzate: tre cursori (barre e manopole tonde, il bordo delle manopole inciso)
b = canvas(); d = ImageDraw.Draw(b); t = canvas(); dt = ImageDraw.Draw(t)
for y, kx in [(12, 30), (24, 16), (36, 34)]:
    d.rounded_rectangle([P(5), P(y - 2), P(43), P(y + 2)], P(2), fill=255)
    d.ellipse([P(kx - 6), P(y - 6), P(kx + 6), P(y + 6)], fill=255)
    dt.ellipse([P(kx - 6), P(y - 6), P(kx + 6), P(y + 6)], outline=255, width=P(1.2))
save('set_more', gloss(b, t))

# --- Puntatore: la mano che indica (come quella della Wii), piena e lucida ----
b = canvas(); d = ImageDraw.Draw(b); t = canvas(); dt = ImageDraw.Draw(t)
d.rounded_rectangle([P(17), P(3), P(25), P(28)], P(4), fill=255)            # indice alzato
for x0, top in [(25, 18), (31.5, 19.5), (38, 22)]:                            # le tre dita piegate
    d.rounded_rectangle([P(x0), P(top), P(x0 + 7), P(32)], P(3.5), fill=255)
d.rounded_rectangle([P(15), P(24), P(45), P(41)], P(7), fill=255)             # palmo
d.polygon([(P(17), P(29)), (P(6), P(22)), (P(3.5), P(26)), (P(15), P(38))], fill=255)  # pollice
d.ellipse([P(2.5), P(21), P(8.5), P(27.5)], fill=255)
d.rounded_rectangle([P(19), P(38), P(41), P(46)], P(4), fill=255)            # polso
for x in (25, 31.5, 38):                                                      # le dita, incise
    dt.line([(P(x), P(top_y)), (P(x), P(27))] if (top_y := {25: 19, 31.5: 20.5, 38: 23}[x]) else [], fill=255, width=P(1))
save('set_pointer_mano', gloss(b, t))

# --- Puntatore A: la freccia, piena e lucida, con il bordo inciso --------------
b = canvas(); d = ImageDraw.Draw(b); t = canvas(); dt = ImageDraw.Draw(t)
arrow = [(12, 4), (12, 38), (20, 30.5), (25.5, 43), (31, 40.5), (25.5, 28.5), (36, 28.5)]
d.polygon([(P(x), P(y)) for x, y in arrow], fill=255)
d.line([(P(x), P(y)) for x, y in arrow + [arrow[0]]], fill=255, width=P(3), joint='curve')
save('set_pointer_a', gloss(b, t)); save('set_pointer', gloss(b, t))  # scelta A (utente 14:15)

# --- Puntatore B: il telecomando Wii (la croce e il tasto A incisi) -----------
b = canvas(); d = ImageDraw.Draw(b); t = canvas(); dt = ImageDraw.Draw(t)
r = Image.new('L', (W, W), 0); dr = ImageDraw.Draw(r)
dr.rounded_rectangle([P(17), P(2), P(31), P(46)], P(6), fill=255)
rt = Image.new('L', (W, W), 0); drt = ImageDraw.Draw(rt)
cx = 24
drt.rectangle([P(cx - 1.4), P(7), P(cx + 1.4), P(15)], fill=255); drt.rectangle([P(cx - 4), P(9.6), P(cx + 4), P(12.4)], fill=255)  # croce
drt.ellipse([P(cx - 3), P(19), P(cx + 3), P(25)], outline=255, width=P(1.2))       # A
for y in (31, 35): drt.ellipse([P(cx - 1.6), P(y), P(cx + 1.6), P(y + 3.2)], fill=255)  # - home +  (due puntini)
drt.ellipse([P(cx - 2), P(39.5), P(cx + 2), P(43.5)], outline=255, width=P(1))     # 1
rot = 28
b = r.rotate(-rot, resample=Image.BICUBIC, center=(W / 2, W / 2)); t = rt.rotate(-rot, resample=Image.BICUBIC, center=(W / 2, W / 2))
save('set_pointer_b', gloss(b, t))


# ============================================================================
# Le altre icone nuove (26/11, dopo la scelta del puntatore)
# ============================================================================
def poly(d, pts, **k): d.polygon([(P(x), P(y)) for x, y in pts], **k)
def star_pts(cx, cy, R, r, n=5):
    return [(cx + (R if i % 2 == 0 else r) * math.sin(i * math.pi / n), cy - (R if i % 2 == 0 else r) * math.cos(i * math.pi / n)) for i in range(2 * n)]

# stella piena e vuota (preferiti)
b = canvas(); d = ImageDraw.Draw(b); poly(d, star_pts(24, 25.5, 21, 8.6), fill=255)
save('star_full', gloss(b))
b2 = canvas(); d2 = ImageDraw.Draw(b2); poly(d2, star_pts(24, 25.5, 21, 8.6), fill=255); poly(d2, star_pts(24, 25.5, 13.5, 5.5), fill=0)
save('star', gloss(b2))

# radio: corpo, altoparlante inciso, la scala, l'antenna
def radio(b, t, dx=0, dy=0, k=1.0):
    d = ImageDraw.Draw(b); dt = ImageDraw.Draw(t)
    q = lambda x, y: (P(dx + x * k), P(dy + y * k))
    d.rounded_rectangle([*q(4, 16), *q(44, 42)], P(5 * k), fill=255)
    d.line([q(10, 16), q(32, 4)], fill=255, width=P(2.4 * k)); d.ellipse([*q(30, 2), *q(35, 7)], fill=255)
    dt.ellipse([*q(9, 21), *q(25, 37)], outline=255, width=P(1.3 * k)); dt.ellipse([*q(14.5, 26.5), *q(19.5, 31.5)], fill=255)
    dt.rounded_rectangle([*q(29, 22), *q(39, 27)], P(1), outline=255, width=P(1.1 * k))
    for x in (30, 33, 36): dt.line([q(x, 31), q(x, 37)], fill=255, width=P(1.1 * k))
b = canvas(); t = canvas(); radio(b, t); save('radio', gloss(b, t))

# televisore a tubo: corpo, schermo inciso, due antenne
def tv(b, t, dx=0, dy=0, k=1.0):
    d = ImageDraw.Draw(b); dt = ImageDraw.Draw(t)
    q = lambda x, y: (P(dx + x * k), P(dy + y * k))
    d.rounded_rectangle([*q(3, 13), *q(45, 43)], P(6 * k), fill=255)
    d.line([q(24, 13), q(14, 3)], fill=255, width=P(2.2 * k)); d.line([q(24, 13), q(34, 3)], fill=255, width=P(2.2 * k))
    dt.rounded_rectangle([*q(8, 18), *q(35, 38)], P(5 * k), outline=255, width=P(1.3 * k))
    dt.ellipse([*q(38, 21), *q(42, 25)], fill=255); dt.ellipse([*q(38, 29), *q(42, 33)], fill=255)
b = canvas(); t = canvas(); tv(b, t); save('tv', gloss(b, t))

# radio e TV preferite: la stessa forma più piccola con la stella
for name, fn in (('radio_fav', radio), ('tv_fav', tv)):
    b = canvas(); t = canvas(); fn(b, t, 0, 0, 0.86)
    d = ImageDraw.Draw(b); poly(d, star_pts(37, 36, 11, 4.6), fill=255)
    dt = ImageDraw.Draw(t); poly(dt, star_pts(37, 36, 13.5, 6.5), fill=0)   # stacca la stella dal disegno
    save(name, gloss(b, t))

# nota musicale (due crome)
b = canvas(); d = ImageDraw.Draw(b)
d.ellipse([P(5), P(32), P(19), P(43)], fill=255); d.ellipse([P(27), P(28), P(41), P(39)], fill=255)
d.rectangle([P(15.5), P(10), P(19), P(38)], fill=255); d.rectangle([P(37.5), P(6), P(41), P(34)], fill=255)
poly(d, [(15.5, 10), (41, 4), (41, 12), (15.5, 18)], fill=255)
save('note', gloss(b))

# elenco e coda
b = canvas(); d = ImageDraw.Draw(b)
for y in (11, 24, 37):
    d.ellipse([P(4), P(y - 4), P(12), P(y + 4)], fill=255); d.rounded_rectangle([P(16), P(y - 3.2), P(44), P(y + 3.2)], P(3), fill=255)
save('list', gloss(b))
b = canvas(); d = ImageDraw.Draw(b)
poly(d, [(4, 4), (16, 11), (4, 18)], fill=255)
for y, x0 in ((11, 20), (24, 4), (37, 4)): d.rounded_rectangle([P(x0), P(y - 3.2), P(44), P(y + 3.2)], P(3), fill=255)
save('queue', gloss(b))

# informazione e avviso
b = canvas(); d = ImageDraw.Draw(b); t = canvas(); dt = ImageDraw.Draw(t)
d.ellipse([P(3), P(3), P(45), P(45)], fill=255)
dt.ellipse([P(21), P(10), P(27), P(16)], fill=255); dt.rounded_rectangle([P(21), P(20), P(27), P(38)], P(2), fill=255)
save('info', gloss(b, t))
b = canvas(); d = ImageDraw.Draw(b); t = canvas(); dt = ImageDraw.Draw(t)
poly(d, [(24, 3), (46, 43), (2, 43)], fill=255); d.line([(P(24), P(3)), (P(46), P(43)), (P(2), P(43)), (P(24), P(3))], fill=255, width=P(4), joint='curve')
dt.rounded_rectangle([P(21.3), P(15), P(26.7), P(32)], P(2.5), fill=255); dt.ellipse([P(21.3), P(35), P(26.7), P(40.4)], fill=255)
save('warning', gloss(b, t))

# matita, cestino, spunta
b = canvas(); d = ImageDraw.Draw(b); t = canvas(); dt = ImageDraw.Draw(t)
poly(d, [(34, 4), (44, 14), (16, 42), (4, 44), (6, 32)], fill=255)
dt.line([(P(29), P(9)), (P(39), P(19))], fill=255, width=P(1.3)); dt.line([(P(8), P(33)), (P(15), P(40))], fill=255, width=P(1.3))
save('pen', gloss(b, t))
b = canvas(); d = ImageDraw.Draw(b); t = canvas(); dt = ImageDraw.Draw(t)
d.rounded_rectangle([P(6), P(9), P(42), P(14)], P(2), fill=255); d.rounded_rectangle([P(18), P(4), P(30), P(10)], P(2), fill=255)
poly(d, [(9, 16), (39, 16), (36, 45), (12, 45)], fill=255)
for x in (17, 24, 31): dt.line([(P(x), P(21)), (P(x), P(40))], fill=255, width=P(1.4))
save('trash', gloss(b, t))
b = canvas(); d = ImageDraw.Draw(b)
d.line([(P(5), P(26)), (P(18), P(39)), (P(43), P(10))], fill=255, width=P(8), joint='curve')
for x, y in ((5, 26), (18, 39), (43, 10)): d.ellipse([P(x - 4), P(y - 4), P(x + 4), P(y + 4)], fill=255)
save('tick', gloss(b))

# formato del video: lo schermo pieno con una freccia doppia incisa, a tratti
# spessi (27/11, bozza D: gli angoli sottili sul CRT erano una macchia bianca)
b = canvas(); d = ImageDraw.Draw(b); t = canvas(); dt = ImageDraw.Draw(t)
d.rounded_rectangle([P(2), P(9), P(46), P(39)], P(5), fill=255)
dt.line([(P(13), P(24)), (P(35), P(24))], fill=255, width=P(4.5))
poly(dt, [(7, 24), (16, 15.5), (16, 32.5)], fill=255)
poly(dt, [(41, 24), (32, 15.5), (32, 32.5)], fill=255)
save('aspect', gloss(b, t))

# tracce (audio e sottotitoli): un fumetto con una nota e una riga
b = canvas(); d = ImageDraw.Draw(b); t = canvas(); dt = ImageDraw.Draw(t)
d.rounded_rectangle([P(3), P(5), P(45), P(35)], P(7), fill=255); poly(d, [(12, 33), (12, 44), (22, 33)], fill=255)
dt.ellipse([P(10), P(19), P(16), P(25)], fill=255); dt.rectangle([P(14.6), P(10), P(16), P(22)], fill=255)
dt.rounded_rectangle([P(21), P(15), P(38), P(18)], P(1.5), fill=255); dt.rounded_rectangle([P(21), P(22), P(33), P(25)], P(1.5), fill=255)
save('tracks', gloss(b, t))

# precedente e successivo (|<< e >>|), ripeti uno
def nextprev(flip):
    b = canvas(); d = ImageDraw.Draw(b)
    poly(d, [(6, 8), (24, 24), (6, 40)], fill=255); poly(d, [(22, 8), (40, 24), (22, 40)], fill=255); d.rounded_rectangle([P(38), P(8), P(44), P(40)], P(2), fill=255)
    return b.transpose(Image.FLIP_LEFT_RIGHT) if flip else b
save('next', gloss(nextprev(False))); save('prev', gloss(nextprev(True)))
b = canvas(); d = ImageDraw.Draw(b); t = canvas(); dt = ImageDraw.Draw(t)
d.rounded_rectangle([P(4), P(10), P(44), P(38)], P(12), fill=255); d.rounded_rectangle([P(10), P(16), P(38), P(32)], P(7), fill=0)
poly(d, [(30, 4), (40, 10), (30, 16)], fill=255); poly(d, [(18, 32), (8, 38), (18, 44)], fill=255)
d.ellipse([P(17), P(17), P(31), P(31)], fill=255)
dt.rounded_rectangle([P(22.8), P(19.5), P(25.6), P(28.5)], P(1), fill=255); poly(dt, [(22.8, 19.5), (25.6, 19.5), (21, 22.5), (20.5, 21)], fill=255)
save('repeat_one', gloss(b, t))

# più, chip (sistema), cursore giù (menù a tendina), apri (la striscia)
b = canvas(); d = ImageDraw.Draw(b)
d.rounded_rectangle([P(19.5), P(5), P(28.5), P(43)], P(3), fill=255); d.rounded_rectangle([P(5), P(19.5), P(43), P(28.5)], P(3), fill=255)
save('plus', gloss(b))
b = canvas(); d = ImageDraw.Draw(b); t = canvas(); dt = ImageDraw.Draw(t)
d.rounded_rectangle([P(10), P(10), P(38), P(38)], P(4), fill=255)
for v in (16, 24, 32):
    for a, c in ((4, 10), (38, 44)):
        d.rounded_rectangle([P(v - 1.8), P(a), P(v + 1.8), P(c)], P(1), fill=255); d.rounded_rectangle([P(a), P(v - 1.8), P(c), P(v + 1.8)], P(1), fill=255)
dt.rounded_rectangle([P(16), P(16), P(32), P(32)], P(2), outline=255, width=P(1.3))
save('system', gloss(b, t))
b = canvas(); d = ImageDraw.Draw(b); poly(d, [(8, 16), (40, 16), (24, 34)], fill=255); save('dropdown', gloss(b))
# apri (la striscia -> il lettore): come la nostra, due angoli spessi (utente
# 26/11: le frecce erano minuscole), pieni e lucidi
b = canvas(); d = ImageDraw.Draw(b)
T = 8
d.rounded_rectangle([P(24), P(4), P(44), P(4 + T)], P(2), fill=255); d.rounded_rectangle([P(44 - T), P(4), P(44), P(24)], P(2), fill=255)
d.rounded_rectangle([P(4), P(44 - T), P(24), P(44)], P(2), fill=255); d.rounded_rectangle([P(4), P(24), P(4 + T), P(44)], P(2), fill=255)
save('expand', gloss(b))

# tasti della tastiera: cancella (freccia con la x) e invio
b = canvas(); d = ImageDraw.Draw(b); t = canvas(); dt = ImageDraw.Draw(t)
poly(d, [(2, 24), (15, 9), (45, 9), (45, 39), (15, 39)], fill=255)
dt.line([(P(23), P(17)), (P(37), P(31))], fill=255, width=P(2.4)); dt.line([(P(37), P(17)), (P(23), P(31))], fill=255, width=P(2.4))
save('key_back', gloss(b, t))
b = canvas(); d = ImageDraw.Draw(b)
d.rounded_rectangle([P(36), P(6), P(42), P(30)], P(2), fill=255); d.rounded_rectangle([P(14), P(25), P(42), P(31)], P(2), fill=255)
poly(d, [(4, 28), (17, 17), (17, 39)], fill=255)
save('key_enter', gloss(b))

# volume spento: l'altoparlante con la x
b = canvas(); d = ImageDraw.Draw(b)
d.rectangle([P(4), P(17), P(13), P(31)], fill=255); poly(d, [(12, 17), (24, 7), (24, 41), (12, 31)], fill=255)
d.line([(P(30), P(17)), (P(43), P(30))], fill=255, width=P(4.2)); d.line([(P(43), P(17)), (P(30), P(30))], fill=255, width=P(4.2))
save('vol_muted', gloss(b))

# ripeti uno (utente 14:21 "l'originale andava bene, mancava solo l'uno"):
# actionbar_loop originale, alla sua grandezza (32x32), con un "1" nel vuoto
# in mezzo al giro (x 8-22, y 12-17), dello stesso grigio chiaro del giro
ORIG = os.environ['ORIG']   # the old pictures (theme_classic.py takes them from the branch master)
lp = Image.open(os.path.join(ORIG, 'actionbar_loop.png')).convert('RGBA')
K = 8; big = lp.resize((32 * K, 32 * K), Image.LANCZOS)
one = Image.new('L', (32 * K, 32 * K), 0); d = ImageDraw.Draw(one)
q = lambda v: int(round(v * K))
d.rectangle([q(15.2), q(11.2), q(17.4), q(18.0)], fill=255)
d.polygon([(q(15.2), q(11.2)), (q(17.4), q(11.2)), (q(13.6), q(13.6)), (q(13.2), q(12.6))], fill=255)
col = Image.new('RGBA', (32 * K, 32 * K), (236, 236, 240, 255)); col.putalpha(one)
big.alpha_composite(col)
big.resize((32, 32), Image.LANCZOS).save(os.path.join(OUT, 'repeat_one.png'))
for f in ('repeat.png',):
    if os.path.exists(os.path.join(OUT, f)): os.remove(os.path.join(OUT, f))

print('ok')
