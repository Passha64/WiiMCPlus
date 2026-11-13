"""Small BRLAN reader: which panes/materials are animated, and how."""
import struct

def dump(buf, detail=False):
    magic, bom, ver, size, hoff, n = struct.unpack('>4sHHIHH', buf[:16])
    o = hoff
    m, s = struct.unpack('>4sI', buf[o:o+8])
    frames, loop, pad, ntex, nent, eoff = struct.unpack('>HBBHHI', buf[o+8:o+20])
    print('frames', frames, 'loop', loop, 'entries', nent)
    for i in range(nent):
        eo = o + struct.unpack('>I', buf[o+eoff+4*i:o+eoff+4*i+4])[0]
        name = buf[eo:eo+20].split(b'\0')[0].decode()
        ntag, ismat = buf[eo+20], buf[eo+21]
        tags = []
        for t in range(ntag):
            to = eo + struct.unpack('>I', buf[eo+24+4*t:eo+28+4*t])[0]
            tag = buf[to:to+4].decode(); cnt = buf[to+4]
            subs = []
            for k in range(cnt):
                so = to + struct.unpack('>I', buf[to+8+4*k:to+12+4*k])[0]
                idx, target, dtype, _, nkey = struct.unpack('>BBBBH', buf[so:so+6])
                keys = []
                for j in range(nkey):
                    ko = so + 12 + j * (12 if dtype == 2 else 4)
                    if dtype == 2:
                        keys.append(struct.unpack('>3f', buf[ko:ko+12])[:2])
                    else:
                        f, v = struct.unpack(">Hh", buf[ko:ko+4]); keys.append((f, v))
                subs.append((target, keys if detail else len(keys)))
            tags.append((tag, subs))
        print(f'  {name}{" (mat)" if ismat else ""}: {tags}')
