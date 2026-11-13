"""Minimal U8 archive reader/writer (Wii)."""
import struct

def unpack(buf):
    magic, root, hsz, doff = struct.unpack('>IIII', buf[:16])
    assert magic == 0x55AA382D
    n = struct.unpack('>I', buf[root+8:root+12])[0]
    st = root + n*12
    nodes = []
    for k in range(n):
        tn, o, sz = struct.unpack('>III', buf[root+k*12:root+k*12+12])
        t = tn >> 24; no = tn & 0xFFFFFF
        e = buf.index(b'\0', st+no); name = buf[st+no:e].decode()
        nodes.append((t, name, o, sz))
    files = {}  # path -> bytes ; dirs listed with None
    order = []
    def walk(i, end, prefix):
        while i < end:
            t, name, o, sz = nodes[i]
            p = prefix + name
            if t == 1:
                order.append((p, None)); walk(i+1, sz, p + '/'); i = sz
            else:
                order.append((p, buf[o:o+sz])); i += 1
    walk(1, nodes[0][3], '')
    return order

def pack(order):
    # order: list of (path, data or None for dir), in tree order
    names = [b'']; entries = []
    # build node list
    tree = []
    for p, d in order:
        tree.append((p, d))
    n = len(tree) + 1
    strtab = b'\0'
    name_off = []
    for p, d in tree:
        name_off.append(len(strtab)); strtab += p.split('/')[-1].encode() + b'\0'
    hdr_size = n*12 + len(strtab)
    data_off = (0x20 + hdr_size + 0x1F) & ~0x1F
    data = b''; nodes = [(1, 0, 0, n)]
    for idx, (p, d) in enumerate(tree):
        if d is None:
            depth = p.count('/')
            # parent index: nearest previous dir with depth-1
            parent = 0
            for j in range(idx-1, -1, -1):
                if tree[j][1] is None and tree[j][0].count('/') == depth-1 and p.startswith(tree[j][0] + '/'):
                    parent = j+1; break
            end = idx+1
            while end < len(tree) and tree[end][0].startswith(p + '/'):
                end += 1
            nodes.append((1, name_off[idx], parent, end+1))
        else:
            o = data_off + len(data)
            nodes.append((0, name_off[idx], o, len(d)))
            data += d
            data += bytes((-len(data)) % 32)
    out = struct.pack('>IIII', 0x55AA382D, 0x20, hdr_size, data_off) + bytes(16)
    for t, no, o, sz in nodes:
        out += struct.pack('>III', (t << 24) | no, o, sz)
    out += strtab
    out += bytes(data_off - len(out))
    return out + data
