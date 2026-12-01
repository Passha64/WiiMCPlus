"""BNS sound (the sound.bin of a channel banner): mono DSP-ADPCM, as in
the 2013 WiiMC banner (codec 0, one channel, no loop).

DSP-ADPCM: frames of 8 bytes = 14 samples. The first byte picks one of
8 predictor pairs (high nibble) and a scale 2^n (low nibble); each 4-bit
value gives
    s = (v * scale * 2048 + 1024 + c1 * s[-1] + c2 * s[-2]) >> 11
The encoder tries every predictor and scale on each frame (with the
error carried, as the decoder sees it) and keeps the best one.
"""
import hashlib
import struct

import numpy as np

# predictor pairs (x/2048): silence/noise, then smoother and smoother sound
COEFS = [(0, 0), (2048, 0), (4096, -2048), (3072, -1024), (1024, 0), (3584, -1792), (3900, -1950), (-1024, 0)]


def _clamp(v):
    return np.clip(v, -32768, 32767)


def encode(samples):
    """int16 array -> (adpcm bytes, number of samples)."""
    x = np.asarray(samples, np.int64)
    n = len(x)
    nfr = (n + 13) // 14
    x = np.concatenate([x, np.zeros(nfr * 14 - n, np.int64)])
    c1 = np.array([c[0] for c in COEFS], np.int64)[:, None]
    c2 = np.array([c[1] for c in COEFS], np.int64)[:, None]
    scales = np.arange(12, dtype=np.int64)[None, :]
    out = bytearray()
    h1, h2 = 0, 0
    for f in range(nfr):
        seg = x[f * 14:f * 14 + 14]
        a1 = np.full((8, 12), h1, np.int64)
        a2 = np.full((8, 12), h2, np.int64)
        err = np.zeros((8, 12), np.int64)
        nib = np.zeros((8, 12, 14), np.int64)
        sc = (1 << scales) * 2048
        for i in range(14):
            pred = c1 * a1 + c2 * a2 + 1024
            v = np.round((seg[i] * 2048 - pred) / sc).astype(np.int64)
            v = np.clip(v, -8, 7)
            s = _clamp((v * sc + pred) >> 11)
            err += (s - seg[i]) ** 2
            nib[:, :, i] = v
            a2, a1 = a1, s
        p, k = np.unravel_index(np.argmin(err), err.shape)
        out.append((p << 4) | k)
        nb = nib[p, k] & 15
        for i in range(0, 14, 2):
            out.append(int((nb[i] << 4) | nb[i + 1]))
        h1, h2 = int(a1[p, k]), int(a2[p, k])
    return bytes(out), n


def decode(data, n):
    out = []
    h1 = h2 = 0
    for f in range(0, len(data), 8):
        ps = data[f]
        c1, c2 = COEFS[ps >> 4]
        sc = 1 << (ps & 15)
        for b in data[f + 1:f + 8]:
            for v in (b >> 4, b & 15):
                if v >= 8:
                    v -= 16
                s = max(-32768, min(32767, (v * sc * 2048 + 1024 + c1 * h1 + c2 * h2) >> 11))
                h2, h1 = h1, s
                out.append(s)
    return np.array(out[:n], np.int16)


def bns(samples, rate):
    data, n = encode(samples)
    coefs = b''.join(struct.pack('>hh', a, b) for a, b in COEFS)
    info = struct.pack('>BBBBHHIII', 0, 0, 1, 0, rate, 0, 0, n, 0x18) + struct.pack('>I', 0)
    info += struct.pack('>I', 0x1C) + struct.pack('>III', 0, 0x28, 0)
    info += coefs + bytes(16)                      # gain, pred/scale, history, loop: 0
    info = b'INFO' + struct.pack('>I', 8 + len(info)) + info
    assert len(info) == 0x60
    body = b'DATA' + struct.pack('>I', 8 + len(data)) + data
    head = b'BNS ' + struct.pack('>HHIHHIIII', 0xFEFF, 0x0100, 0x20 + len(info) + len(body), 0x20, 2,
                                 0x20, len(info), 0x20 + len(info), len(body))
    return head + info + body


def sound_bin(samples, rate):
    """IMD5 header + BNS: the meta/sound.bin of the channel."""
    b = bns(samples, rate)
    return b'IMD5' + struct.pack('>I', len(b)) + bytes(8) + hashlib.md5(b).digest() + b
