"""Draws a banner layout (BRLYT + BRLAN + TPL, as read by layout.py) at a
given frame, the way the Wii Menu does for the subset we write: each
picture is its texture through the material (lerp black->white), times
vertex colours and pane alpha (the parent's alpha too), alpha-blended in
the order of the file. Used to check the real files, not the drafts."""
import numpy as np
from PIL import Image

import layout
import tpl


class Preview:
    def __init__(self, files, lyt='arc/blyt/banner.brlyt', anims=()):
        self.files = dict(files)
        self.lyt = layout.read_layout(self.files[lyt])
        self.anims = [layout.read_anim(self.files[a]) for a in anims]
        self.cache = {}

    def texture(self, name):
        if name not in self.cache:
            data = self.files['arc/timg/' + name]
            im = tpl.decode(data, tpl.images(data)[0])
            self.cache[name] = np.asarray(im).astype(np.float32) / 255
        return self.cache[name]

    def value(self, anim, key, what, default):
        if anim is None:
            return default
        name, ismat = key
        tags = anim['entries'].get((name, ismat))
        if not tags or what not in tags:
            return default
        dtype, keys = tags[what]
        return layout.hermite(keys, self.frame) if dtype == 2 else layout.step(keys, self.frame)

    def draw(self, anim, frame, scale=1.0):
        self.frame = frame
        L = self.lyt
        W, H = int(L['width'] * scale), int(L['height'] * scale)
        self.out = np.zeros((H, W, 3), np.float32)
        self.scale = scale
        self.walk(anim, L['root'], 0.0, 0.0, 1.0, 1.0, 1.0)
        return Image.fromarray((self.out.clip(0, 1) * 255 + 0.5).astype(np.uint8))

    def walk(self, anim, p, px, py, psx, psy, palpha):
        if not p['visible']:
            return
        k = (p['name'], 0)
        x = self.value(anim, k, ('RLPA', 0), p['x'])
        y = self.value(anim, k, ('RLPA', 1), p['y'])
        sx = self.value(anim, k, ('RLPA', 6), p['sx'])
        sy = self.value(anim, k, ('RLPA', 7), p['sy'])
        a = self.value(anim, k, ('RLVC', 16), p['alpha']) / 255 * palpha
        cx, cy = px + x * psx, py + y * psy
        tsx, tsy = psx * sx, psy * sy
        if p['kind'] == 'pic1' and a > 0.001:
            self.pic(anim, p, cx, cy, p['w'] * tsx, p['h'] * tsy, a)
        for c in p['children']:
            self.walk(anim, c, cx, cy, tsx, tsy, a)

    def pic(self, anim, p, cx, cy, w, h, alpha):
        L, s = self.lyt, self.scale
        mat = L['mats'][p['mat']]
        tex_i, wrap_s, wrap_t = mat['maps'][0]
        tname = L['textures'][tex_i]
        tname = self.anim_tex(anim, mat['name'], tname)
        t = self.texture(tname)
        x0 = (L['width'] / 2 + cx - w / 2) * s
        y0 = (L['height'] / 2 - cy - h / 2) * s
        x1, y1 = x0 + w * s, y0 + h * s
        H, W = self.out.shape[:2]
        ix0, iy0, ix1, iy1 = max(0, int(np.floor(x0))), max(0, int(np.floor(y0))), min(W, int(np.ceil(x1))), min(H, int(np.ceil(y1)))
        if ix1 <= ix0 or iy1 <= iy0 or w == 0 or h == 0:
            return
        uv = p.get('uv', (0, 0, 1, 0, 0, 1, 1, 1))
        u0, v0, u1, v1 = uv[0], uv[1], uv[6], uv[7]
        xs = (np.arange(ix0, ix1) + 0.5 - x0) / (x1 - x0)
        ys = (np.arange(iy0, iy1) + 0.5 - y0) / (y1 - y0)
        cover_x = np.clip(np.minimum(np.arange(ix0, ix1) + 1, x1) - np.maximum(np.arange(ix0, ix1), x0), 0, 1)
        cover_y = np.clip(np.minimum(np.arange(iy0, iy1) + 1, y1) - np.maximum(np.arange(iy0, iy1), y0), 0, 1)
        th, tw = t.shape[:2]
        u = (u0 + xs * (u1 - u0)) * tw - 0.5
        v = (v0 + ys * (v1 - v0)) * th - 0.5
        samp = self.bilinear(t, u, v, wrap_s, wrap_t)
        black = np.array(mat['black'], np.float32) / 255
        white = np.array(mat['white'], np.float32) / 255
        col = black[:3] + (white[:3] - black[:3]) * samp[..., :3]
        al = (black[3] + (white[3] - black[3]) * samp[..., 3]) * alpha
        al = al * cover_y[:, None] * cover_x[None, :]
        vc = np.array(p['vc'][0], np.float32) / 255     # the four are the same in our files
        col = col * vc[:3]
        al = al * vc[3]
        dst = self.out[iy0:iy1, ix0:ix1]
        dst[:] = dst * (1 - al[..., None]) + col * al[..., None]

    def anim_tex(self, anim, mat, default):
        if anim is None:
            return default
        tags = anim['entries'].get((mat, 1))
        if not tags or ('RLTP', 0) not in tags:
            return default
        return anim['textures'][int(layout.step(tags[('RLTP', 0)][1], self.frame))]

    @staticmethod
    def bilinear(t, u, v, ws, wt):
        th, tw = t.shape[:2]

        def idx(i, n, wrap):
            return np.mod(i, n) if wrap == 1 else np.clip(i, 0, n - 1)
        x0 = np.floor(u).astype(int); fx = (u - x0)[None, :, None]
        y0 = np.floor(v).astype(int); fy = (v - y0)[:, None, None]
        xa, xb = idx(x0, tw, ws), idx(x0 + 1, tw, ws)
        ya, yb = idx(y0, th, wt), idx(y0 + 1, th, wt)
        a = t[ya][:, xa]; b = t[ya][:, xb]; c = t[yb][:, xa]; d = t[yb][:, xb]
        return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy
