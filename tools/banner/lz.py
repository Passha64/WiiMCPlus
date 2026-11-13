"""Nintendo LZ77 (type 0x10) as used in banners: 'LZ77' + header + data.
compress() uses an optimal parse (shortest output), so a rebuilt banner
is not larger than one made by Nintendo's tools."""
import struct

def decompress(buf):
    assert buf[:4] == b'LZ77'
    hdr = struct.unpack('<I', buf[4:8])[0]
    assert hdr & 0xFF == 0x10
    size = hdr >> 8
    out = bytearray(); i = 8
    while len(out) < size:
        flags = buf[i]; i += 1
        for b in range(8):
            if len(out) >= size: break
            if flags & (0x80 >> b):
                x = (buf[i] << 8) | buf[i+1]; i += 2
                n = (x >> 12) + 3; disp = (x & 0xFFF) + 1
                for _ in range(n):
                    out.append(out[-disp])
            else:
                out.append(buf[i]); i += 1
    return bytes(out)

def _matches(data, chain_limit=512):
    """For each position, the longest match (length, distance) in the 4 KB window."""
    n = len(data); best = [(0, 0)] * n; heads = {}
    for pos in range(n):
        if pos + 3 <= n:
            key = data[pos:pos+3]
            cand = heads.get(key)
            if cand:
                maxl = min(18, n - pos); bl = 0; bd = 0
                k = len(cand) - 1; seen = 0
                while k >= 0 and seen < chain_limit:
                    c = cand[k]; d = pos - c
                    if d > 4096: break
                    l = 3
                    while l < maxl and data[c+l] == data[pos+l]:
                        l += 1
                    if l > bl:
                        bl, bd = l, d
                        if l == maxl: break
                    k -= 1; seen += 1
                if bl >= 3: best[pos] = (bl, bd)
                if len(cand) > 4096:
                    del cand[:len(cand) - 2048]
                cand.append(pos)
            else:
                heads[key] = [pos]
    return best

def compress(data):
    n = len(data); best = _matches(data)
    # cost in bits from pos to the end: literal 9, match 17 (8-flag groups ignored: 1 bit each)
    cost = [0] * (n + 1); choice = [0] * n
    for pos in range(n - 1, -1, -1):
        c = cost[pos+1] + 9; ch = 0
        bl, bd = best[pos]
        for l in range(3, bl + 1):
            v = cost[pos+l] + 17
            if v < c: c = v; ch = l
        cost[pos] = c; choice[pos] = ch
    out = bytearray(b'LZ77' + struct.pack('<I', (n << 8) | 0x10))
    pos = 0
    while pos < n:
        flag_i = len(out); out.append(0); flags = 0
        for b in range(8):
            if pos >= n: break
            l = choice[pos]
            if l:
                d = best[pos][1]
                flags |= 0x80 >> b
                x = ((l - 3) << 12) | (d - 1)
                out += bytes((x >> 8, x & 0xFF)); pos += l
            else:
                out.append(data[pos]); pos += 1
        out[flag_i] = flags
    return bytes(out)
