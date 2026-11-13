"""Small BRLYT reader: sections, textures, materials (colors), panes."""
import struct

def sections(buf):
    magic, bom, ver, size, hoff, n = struct.unpack('>4sHHIHH', buf[:16])
    o = hoff; out = []
    for _ in range(n):
        m, s = struct.unpack('>4sI', buf[o:o+8]); out.append((m.decode(), o, s)); o += s
    return out

def dump(buf):
    for m, o, s in sections(buf):
        if m == 'txl1':
            n = struct.unpack('>H', buf[o+8:o+10])[0]; base = o + 12
            names = []
            for i in range(n):
                no = struct.unpack('>I', buf[base+i*8:base+i*8+4])[0]
                e = buf.index(b'\0', base+no); names.append(buf[base+no:e].decode())
            print('txl1', names)
        elif m == 'mat1':
            n = struct.unpack('>H', buf[o+8:o+10])[0]
            for i in range(n):
                mo = o + struct.unpack('>I', buf[o+12+4*i:o+16+4*i])[0]
                name = buf[mo:mo+20].split(b'\0')[0].decode()
                cols = struct.unpack('>12h', buf[mo+20:mo+44])
                kcol = buf[mo+44:mo+60]
                flags = struct.unpack('>I', buf[mo+60:mo+64])[0]
                ntex = flags & 15
                texmaps = [struct.unpack('>HBB', buf[mo+64+4*k:mo+68+4*k]) for k in range(ntex)]
                print(f'mat {i} {name}: black{cols[0:4]} white{cols[4:8]} c2{cols[8:12]} k{kcol.hex()} flags {flags:08x} tex {texmaps}')
        elif m in ('pic1', 'pan1', 'txt1', 'wnd1', 'bnd1'):
            name = buf[o+12:o+28].split(b'\0')[0].decode()
            x, y, z = struct.unpack('>3f', buf[o+0x24:o+0x30])
            sx, sy = struct.unpack('>2f', buf[o+0x3c:o+0x44])
            w, h = struct.unpack('>2f', buf[o+0x44:o+0x4c])
            extra = ''
            if m == 'pic1':
                mat = struct.unpack('>H', buf[o+0x5c:o+0x5e])[0]; extra = f' mat {mat}'
            print(f'{m} @{o:#x} {name:16s} origin {buf[o+9]} pos ({x:.0f},{y:.0f}) size {w:.0f}x{h:.0f} scale {sx:.2f},{sy:.2f} alpha {buf[o+11]}{extra}')
        else:
            print(m, s)
