"""Writer and reader for the Wii banner layouts (BRLYT), animations (BRLAN)
and textures (TPL), in the subset the Wii Menu banners use.

Written like the 2013 WiiMC banner (version 8): every material has one
texture, one texture matrix, one coordinate generator and an "always"
alpha test (flags 0x00800111), so the Wii Menu draws it as
    colour = lerp(black, white, texture colour)
    alpha  = lerp(black alpha, white alpha, texture alpha)
times the vertex colours and the pane alpha. The reader returns the same
structures, so a file can be written, read back and drawn (preview.py).

Animation keys: RLPA (pane: 0 x, 1 y, 6 scale x, 7 scale y), RLVC (16 the
pane alpha), Hermite keys (frame, value, slope); RLTP (texture of a
material) step keys (frame, texture index). The banner runs at 60 frames
per second.
"""
import struct

TPL_FORMATS = {'I4': 0, 'I8': 1, 'IA4': 2, 'IA8': 3, 'RGB565': 4, 'RGB5A3': 5, 'RGBA8': 6}
WRAP = {'clamp': 0, 'repeat': 1}


def _pad(b, n=4):
    return b + bytes(-len(b) % n)


def _name(s, n):
    e = s.encode()
    assert len(e) < n, s
    return e.ljust(n, b'\0')


# ------------------------------------------------------------------ TPL

def write_tpl(img, fmt, wrap='clamp', linear=True):
    """One texture; img is RGBA (for I4/I8 the alpha is the intensity)."""
    import tpl
    f = TPL_FORMATS[fmt]
    w = WRAP[wrap]
    flt = 1 if linear else 0
    head = struct.pack('>III', 0x0020AF30, 1, 0x0C) + struct.pack('>II', 0x14, 0)
    head += struct.pack('>HHIIIIIIfBBBB', img.height, img.width, f, 0x40, w, w, flt, flt, 0.0, 0, 0, 0, 0)
    head = head.ljust(0x40, b'\0')
    return head + tpl.encode_data(img.convert('RGBA'), f)


# ------------------------------------------------------------------ layout

class Material:
    def __init__(self, name, tex, black=(0, 0, 0, 0), white=(255, 255, 255, 255), wrap='clamp'):
        self.name, self.tex, self.black, self.white, self.wrap = name, tex, black, white, wrap

    def bytes(self, tex_index):
        w = WRAP[self.wrap]
        b = _name(self.name, 20)
        b += struct.pack('>4h', *self.black) + struct.pack('>4h', *self.white) + struct.pack('>4h', 255, 255, 255, 255)
        b += b'\xff' * 16                              # TEV constant colours
        b += struct.pack('>I', 0x00800111)
        b += struct.pack('>HBB', tex_index, w, w)      # texture map
        b += struct.pack('>5f', 0, 0, 0, 1, 1)         # texture matrix
        b += bytes((1, 4, 0x1E, 0))                    # coordinate generator
        b += bytes((0x77, 0, 0, 0))                    # alpha test: always
        return b


class Pane:
    """A group (pan1) or a picture (pic1, when mat is given). Positions in
    the layout's units, origin in the middle, y upwards."""
    kind = 'pan1'

    def __init__(self, name, x=0.0, y=0.0, w=30.0, h=40.0, alpha=255, visible=True, children=(), sx=1.0, sy=1.0):
        assert len(name) < 16, name
        self.name, self.x, self.y, self.w, self.h = name, x, y, w, h
        self.alpha, self.visible, self.sx, self.sy = alpha, visible, sx, sy
        self.children = list(children)

    def head(self, kind, size):
        flags = 1 if self.visible else 0
        b = kind.encode() + struct.pack('>I', size)
        b += bytes((flags, 4, self.alpha, 0)) + _name(self.name, 16) + bytes(8)
        b += struct.pack('>3f', self.x, self.y, 0) + struct.pack('>3f', 0, 0, 0)
        b += struct.pack('>4f', self.sx, self.sy, self.w, self.h)
        return b

    def bytes(self, mats):
        return self.head('pan1', 0x4C)


class Pic(Pane):
    kind = 'pic1'

    def __init__(self, name, mat, uv=(0, 0, 1, 1), **kw):
        super().__init__(name, **kw)
        self.mat, self.uv = mat, uv

    def bytes(self, mats):
        u0, v0, u1, v1 = self.uv
        b = self.head('pic1', 0x80)
        b += b'\xff' * 16                                       # vertex colours
        b += struct.pack('>HBB', mats.index(self.mat), 1, 0)
        b += struct.pack('>8f', u0, v0, u1, v0, u0, v1, u1, v1)
        return b


class Layout:
    def __init__(self, width, height, root):
        self.width, self.height, self.root = width, height, root

    def pics(self, pane=None):
        pane = pane or self.root
        out = [pane] if isinstance(pane, Pic) else []
        for c in pane.children:
            out += self.pics(c)
        return out

    def bytes(self):
        mats = []
        for p in self.pics():
            if p.mat not in mats:
                mats.append(p.mat)
        texs = []
        for m in mats:
            if m.tex not in texs:
                texs.append(m.tex)
        secs = [b'lyt1' + struct.pack('>I', 0x14) + bytes((1, 0, 0, 0)) + struct.pack('>2f', self.width, self.height)]
        names = b''
        offs = []
        for t in texs:
            offs.append(len(names))
            names += t.encode() + b'\0'
        tab = b''.join(struct.pack('>II', 8 * len(texs) + o, 0) for o in offs)
        body = _pad(struct.pack('>HH', len(texs), 0) + tab + names)
        secs.append(b'txl1' + struct.pack('>I', 8 + len(body)) + body)
        mb = [m.bytes(texs.index(m.tex)) for m in mats]
        o = 12 + 4 * len(mats)
        tab = b''
        for m in mb:
            tab += struct.pack('>I', o)
            o += len(m)
        body = struct.pack('>HH', len(mats), 0) + tab + b''.join(mb)
        secs.append(b'mat1' + struct.pack('>I', 8 + len(body)) + body)

        def walk(p):
            secs.append(p.bytes(mats))
            if p.children:
                secs.append(b'pas1' + struct.pack('>I', 8))
                for c in p.children:
                    walk(c)
                secs.append(b'pae1' + struct.pack('>I', 8))
        walk(self.root)
        secs.append(b'grp1' + struct.pack('>I', 0x1C) + _name('RootGroup', 16) + struct.pack('>HH', 0, 0))
        data = b''.join(secs)
        return b'RLYT' + struct.pack('>HHIHH', 0xFEFF, 8, 16 + len(data), 0x10, len(secs)) + data


# ------------------------------------------------------------------ animation

class Anim:
    """Keys per pane/material: pane(name, target, [(frame, value)]) for
    RLPA/RLVC (Hermite keys (frame, value) with slope 0, or (frame, value, slope)) and texture(material, [(frame, index)])."""
    PANE_TARGETS = {'x': ('RLPA', 0), 'y': ('RLPA', 1), 'sx': ('RLPA', 6), 'sy': ('RLPA', 7),
                    'w': ('RLPA', 8), 'h': ('RLPA', 9), 'alpha': ('RLVC', 16)}

    def __init__(self, frames, loop=True):
        self.frames, self.loop = frames, loop
        self.entries = {}     # (name, is_mat) -> {tag: [(target, dtype, keys)]}
        self.textures = []

    def pane(self, name, what, keys):
        tag, target = self.PANE_TARGETS[what]
        keys = sorted(tuple(k) + (0.0,) * (3 - len(k)) for k in keys)   # (frame, value[, slope])
        self.entries.setdefault((name, 0), {}).setdefault(tag, []).append((target, 2, keys))

    def texture(self, mat, tex_names, keys):
        for t in tex_names:
            if t not in self.textures:
                self.textures.append(t)
        keys = [(f, self.textures.index(tex_names[i])) for f, i in sorted(keys)]
        self.entries.setdefault((mat, 1), {}).setdefault('RLTP', []).append((0, 1, keys))

    def bytes(self):
        names = b''
        offs = []
        for t in self.textures:
            offs.append(len(names))
            names += t.encode() + b'\0'
        ttab = _pad(b''.join(struct.pack('>I', 4 * len(self.textures) + o) for o in offs) + names)
        ents = []
        for (name, ismat), tags in self.entries.items():
            tagb = []
            for tag, subs in tags.items():
                sb = []
                for target, dtype, keys in subs:
                    if dtype == 2:
                        kb = b''.join(struct.pack('>3f', f, v, sl) for f, v, sl in keys)
                    else:
                        kb = b''.join(struct.pack('>fHH', f, v, 0) for f, v in keys)
                    sb.append(struct.pack('>BBBBHHI', 0, target, dtype, 0, len(keys), 0, 12) + kb)
                o = 8 + 4 * len(sb)
                tab = b''
                for s in sb:
                    tab += struct.pack('>I', o)
                    o += len(s)
                tagb.append(tag.encode() + bytes((len(sb), 0, 0, 0)) + tab + b''.join(sb))
            o = 20 + 4 + 4 * len(tagb)
            tab = b''
            for t in tagb:
                tab += struct.pack('>I', o)
                o += len(t)
            ents.append(_name(name, 20) + bytes((len(tagb), ismat, 0, 0)) + tab + b''.join(tagb))
        etab_off = 20 + len(ttab)
        o = etab_off + 4 * len(ents)
        etab = b''
        for e in ents:
            etab += struct.pack('>I', o)
            o += len(e)
        body = struct.pack('>HBBHHI', self.frames, 1 if self.loop else 0, 0, len(self.textures), len(ents), etab_off)
        body += ttab + etab + b''.join(ents)
        pai = b'pai1' + struct.pack('>I', 8 + len(body)) + body
        return b'RLAN' + struct.pack('>HHIHH', 0xFEFF, 8, 16 + len(pai), 0x10, 1) + pai


# ------------------------------------------------------------------ readers

def read_layout(buf):
    """-> dict(width, height, textures, mats, root) with plain dicts."""
    magic, bom, ver, size, hoff, n = struct.unpack('>4sHHIHH', buf[:16])
    assert magic == b'RLYT'
    o = hoff
    out = {'textures': [], 'mats': []}
    stack, root, last = [], None, None
    for _ in range(n):
        m, s = struct.unpack('>4sI', buf[o:o + 8])
        m = m.decode()
        if m == 'lyt1':
            out['width'], out['height'] = struct.unpack('>2f', buf[o + 12:o + 20])
        elif m == 'txl1':
            cnt = struct.unpack('>H', buf[o + 8:o + 10])[0]
            base = o + 12
            for i in range(cnt):
                no = struct.unpack('>I', buf[base + 8 * i:base + 8 * i + 4])[0]
                e = buf.index(b'\0', base + no)
                out['textures'].append(buf[base + no:e].decode())
        elif m == 'mat1':
            cnt = struct.unpack('>H', buf[o + 8:o + 10])[0]
            for i in range(cnt):
                mo = o + struct.unpack('>I', buf[o + 12 + 4 * i:o + 16 + 4 * i])[0]
                cols = struct.unpack('>12h', buf[mo + 20:mo + 44])
                flags = struct.unpack('>I', buf[mo + 60:mo + 64])[0]
                maps = [struct.unpack('>HBB', buf[mo + 64 + 4 * k:mo + 68 + 4 * k]) for k in range(flags & 15)]
                out['mats'].append({'name': buf[mo:mo + 20].split(b'\0')[0].decode(),
                                    'black': cols[0:4], 'white': cols[4:8], 'maps': maps})
        elif m in ('pan1', 'pic1', 'bnd1', 'wnd1', 'txt1'):
            p = {'kind': m, 'name': buf[o + 12:o + 28].split(b'\0')[0].decode(),
                 'visible': buf[o + 8] & 1, 'origin': buf[o + 9], 'alpha': buf[o + 10],
                 'x': struct.unpack('>f', buf[o + 0x24:o + 0x28])[0],
                 'y': struct.unpack('>f', buf[o + 0x28:o + 0x2C])[0],
                 'sx': struct.unpack('>f', buf[o + 0x3C:o + 0x40])[0],
                 'sy': struct.unpack('>f', buf[o + 0x40:o + 0x44])[0],
                 'w': struct.unpack('>f', buf[o + 0x44:o + 0x48])[0],
                 'h': struct.unpack('>f', buf[o + 0x48:o + 0x4C])[0], 'children': []}
            if m == 'pic1':
                p['vc'] = [tuple(buf[o + 0x4C + 4 * k:o + 0x50 + 4 * k]) for k in range(4)]
                p['mat'] = struct.unpack('>H', buf[o + 0x5C:o + 0x5E])[0]
                if buf[o + 0x5E]:
                    p['uv'] = struct.unpack('>8f', buf[o + 0x60:o + 0x80])
            if stack:
                stack[-1]['children'].append(p)
            else:
                root = p
            last = p
        elif m == 'pas1':
            stack.append(last)
        elif m == 'pae1':
            stack.pop()
        o += s
    out['root'] = root
    return out


def read_anim(buf):
    """-> dict(frames, loop, textures, entries{(name, is_mat): {(tag, target): (dtype, keys)}})."""
    assert buf[:4] == b'RLAN'
    o = struct.unpack('>H', buf[12:14])[0]
    frames, loop, _, ntex, nent, eoff = struct.unpack('>HBBHHI', buf[o + 8:o + 20])
    texs = []
    for i in range(ntex):
        no = struct.unpack('>I', buf[o + 20 + 4 * i:o + 24 + 4 * i])[0]
        e = buf.index(b'\0', o + 20 + no)
        texs.append(buf[o + 20 + no:e].decode())
    ents = {}
    for i in range(nent):
        eo = o + struct.unpack('>I', buf[o + eoff + 4 * i:o + eoff + 4 * i + 4])[0]
        name = buf[eo:eo + 20].split(b'\0')[0].decode()
        ntag, ismat = buf[eo + 20], buf[eo + 21]
        d = ents.setdefault((name, ismat), {})
        for t in range(ntag):
            to = eo + struct.unpack('>I', buf[eo + 24 + 4 * t:eo + 28 + 4 * t])[0]
            tag = buf[to:to + 4].decode()
            for k in range(buf[to + 4]):
                so = to + struct.unpack('>I', buf[to + 8 + 4 * k:to + 12 + 4 * k])[0]
                idx, target, dtype, _, nkey, _, koff = struct.unpack('>BBBBHHI', buf[so:so + 12])
                keys = []
                for j in range(nkey):
                    if dtype == 2:
                        keys.append(struct.unpack('>3f', buf[so + koff + 12 * j:so + koff + 12 * j + 12]))
                    else:
                        f, v, _ = struct.unpack('>fHH', buf[so + koff + 8 * j:so + koff + 8 * j + 8])
                        keys.append((f, v))
                d[(tag, target)] = (dtype, keys)
    return {'frames': frames, 'loop': loop, 'textures': texs, 'entries': ents}


def hermite(keys, f):
    """Value of Hermite keys (frame, value, slope) at frame f."""
    if f <= keys[0][0]:
        return keys[0][1]
    if f >= keys[-1][0]:
        return keys[-1][1]
    for (f0, v0, s0), (f1, v1, s1) in zip(keys, keys[1:]):
        if f0 <= f <= f1:
            d = f1 - f0
            if d <= 0:
                return v1
            t = (f - f0) / d
            return ((2 * t ** 3 - 3 * t ** 2 + 1) * v0 + (t ** 3 - 2 * t ** 2 + t) * d * s0 +
                    (-2 * t ** 3 + 3 * t ** 2) * v1 + (t ** 3 - t ** 2) * d * s1)
    return keys[-1][1]


def step(keys, f):
    v = keys[0][1]
    for k in keys:
        if k[0] <= f:
            v = k[1]
    return v
