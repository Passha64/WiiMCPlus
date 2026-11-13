"""TPL texture reader/writer for the formats used in banners."""
import struct
from PIL import Image

BLOCK = {0: (8, 8, 4), 1: (8, 4, 8), 2: (8, 4, 8), 3: (4, 4, 16), 4: (4, 4, 16), 5: (4, 4, 16), 6: (4, 4, 32), 14: (8, 8, 4)}
NAMES = {0: 'I4', 1: 'I8', 2: 'IA4', 3: 'IA8', 4: 'RGB565', 5: 'RGB5A3', 6: 'RGBA8', 14: 'CMPR'}

def images(buf):
    magic, count, tab = struct.unpack('>III', buf[:12])
    assert magic == 0x0020AF30
    res = []
    for i in range(count):
        ih, ph = struct.unpack('>II', buf[tab+i*8:tab+i*8+8])
        h, w, fmt, doff = struct.unpack('>HHII', buf[ih:ih+12])
        res.append(dict(header=ih, w=w, h=h, fmt=fmt, data=doff, pal=ph))
    return res

def _c565(v):
    return ((v >> 11) & 31) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31

def _c5a3(v):
    if v & 0x8000:
        return ((v >> 10) & 31) * 255 // 31, ((v >> 5) & 31) * 255 // 31, (v & 31) * 255 // 31, 255
    return ((v >> 8) & 15) * 17, ((v >> 4) & 15) * 17, (v & 15) * 17, ((v >> 12) & 7) * 255 // 7

def data_size(w, h, fmt):
    bw, bh, bits = BLOCK[fmt]
    bx = (w + bw - 1) // bw; by = (h + bh - 1) // bh
    return bx * by * bw * bh * bits // 8 if fmt != 6 else bx * by * 64

def decode(buf, im):
    w, h, fmt, o = im['w'], im['h'], im['fmt'], im['data']
    img = Image.new('RGBA', (w, h)); px = img.load()
    bw, bh, bits = BLOCK[fmt]
    def put(x, y, c):
        if x < w and y < h: px[x, y] = c
    for by in range(0, h, bh):
        for bx in range(0, w, bw):
            if fmt == 6:
                blk = buf[o:o+64]; o += 64
                for k in range(16):
                    a, r = blk[2*k], blk[2*k+1]; g, b = blk[32+2*k], blk[33+2*k]
                    put(bx + k % 4, by + k // 4, (r, g, b, a))
                continue
            if fmt == 14:
                for sub in range(4):
                    sx = bx + (sub % 2) * 4; sy = by + (sub // 2) * 4
                    c0, c1, bitsv = struct.unpack('>HHI', buf[o:o+8]); o += 8
                    a = _c565(c0); b = _c565(c1)
                    if c0 > c1:
                        pal = [a + (255,), b + (255,), tuple((2*a[i]+b[i])//3 for i in range(3)) + (255,), tuple((a[i]+2*b[i])//3 for i in range(3)) + (255,)]
                    else:
                        pal = [a + (255,), b + (255,), tuple((a[i]+b[i])//2 for i in range(3)) + (255,), (0, 0, 0, 0)]
                    for k in range(16):
                        put(sx + k % 4, sy + k // 4, pal[(bitsv >> (30 - 2*k)) & 3])
                continue
            for y in range(bh):
                for x in range(bw):
                    if fmt == 0:
                        k = y*bw + x; v = buf[o + k//2]; v = (v >> 4) if k % 2 == 0 else (v & 15); v *= 17
                        put(bx+x, by+y, (v, v, v, v))
                    elif fmt == 1:
                        v = buf[o + y*bw + x]; put(bx+x, by+y, (v, v, v, v))
                    elif fmt == 2:
                        v = buf[o + y*bw + x]; i = (v & 15) * 17; put(bx+x, by+y, (i, i, i, (v >> 4) * 17))
                    elif fmt == 3:
                        k = 2*(y*bw + x); a, i = buf[o+k], buf[o+k+1]; put(bx+x, by+y, (i, i, i, a))
                    elif fmt == 4:
                        k = 2*(y*bw + x); put(bx+x, by+y, _c565(struct.unpack('>H', buf[o+k:o+k+2])[0]) + (255,))
                    elif fmt == 5:
                        k = 2*(y*bw + x); put(bx+x, by+y, _c5a3(struct.unpack('>H', buf[o+k:o+k+2])[0]))
            o += bw * bh * bits // 8
    return img

def encode_data(img, fmt):
    """Encode an RGBA image into raw texture data (formats 0-6; not CMPR)."""
    w, h = img.size; px = img.load(); bw, bh, bits = BLOCK[fmt]; out = bytearray()
    def get(x, y):
        return px[x, y] if x < w and y < h else (0, 0, 0, 0)
    lum = lambda c: (c[0]*299 + c[1]*587 + c[2]*114) // 1000
    for by in range(0, h, bh):
        for bx in range(0, w, bw):
            if fmt == 6:
                ar = bytearray(); gb = bytearray()
                for k in range(16):
                    r, g, b, a = get(bx + k % 4, by + k // 4); ar += bytes((a, r)); gb += bytes((g, b))
                out += ar + gb; continue
            nib = []
            for y in range(bh):
                for x in range(bw):
                    c = get(bx+x, by+y)
                    if fmt == 0: nib.append(round(lum(c) / 17) if False else round(c[3] / 17))
                    elif fmt == 1: out.append(c[3])
                    elif fmt == 2: out.append((round(c[3]/17) << 4) | round(lum(c)/17))
                    elif fmt == 3: out += bytes((c[3], lum(c)))
                    elif fmt == 4: out += struct.pack('>H', (round(c[0]*31/255) << 11) | (round(c[1]*63/255) << 5) | round(c[2]*31/255))
                    elif fmt == 5:
                        r, g, b, a = c
                        if a >= 0xF8:
                            v = 0x8000 | (round(r*31/255) << 10) | (round(g*31/255) << 5) | round(b*31/255)
                        else:
                            v = (round(a*7/255) << 12) | (round(r/17) << 8) | (round(g/17) << 4) | round(b/17)
                        out += struct.pack('>H', v)
            if fmt == 0:
                for k in range(0, len(nib), 2): out.append((nib[k] << 4) | nib[k+1])
    return bytes(out)
