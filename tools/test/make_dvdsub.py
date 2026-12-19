#!/usr/bin/env python3
# A .vob (MPEG-PS) with a DVD subtitle (picture, private stream 1, sub 0x20)
# for the bench: the same path as the subtitles of a disc (spudec), which
# Dolphin cannot read from a real DVD. ffmpeg cannot encode text into DVD
# subtitles, so the SPU packets are written here by hand.
#   make_dvdsub.py OUT.vob
# Video 720x576 25 fps 60 s (ffmpeg); two subtitles: a white bar at the
# bottom from 1 to 25 s, a smaller one at the top from 31 to 55 s.
import struct, subprocess, sys, tempfile, os

def pts_bytes(pts, first=0x2):
    return bytes([(first << 4) | (((pts >> 30) & 7) << 1) | 1,
                  (pts >> 22) & 0xff, (((pts >> 15) & 0x7f) << 1) | 1,
                  (pts >> 7) & 0xff, ((pts & 0x7f) << 1) | 1])

def pack_header(scr=0):
    # MPEG-2 pack header, SCR 0, mux rate 10080 kbit/s, no stuffing
    b = 0x44 | ((scr >> 27) & 0x38) | ((scr >> 28) & 3)
    return (b'\x00\x00\x01\xba' + bytes([b, (scr >> 20) & 0xff, ((scr >> 12) & 0xf8) | 4 | ((scr >> 13) & 3),
            (scr >> 5) & 0xff, ((scr << 3) & 0xf8) | 4, 1]) + b'\x01\x89\xc3\xf8')

def spu(x1, y1, w, h, seconds):
    # each line one code "fill to the end of the line with colour 1"
    line = b'\x00\x01'
    top = line * ((h + 1) // 2)          # lines 0, 2, 4...
    bottom = line * (h // 2)             # lines 1, 3, 5...
    data_off = 4
    top_off, bot_off = data_off, data_off + len(top)
    pixels = top + bottom
    dcsq1 = data_off + len(pixels)
    # DCSQ 1: start, colours (rle 1 -> palette[2]), alpha, area, offsets
    x2, y2 = x1 + w - 1, y1 + h - 1
    area = bytes([x1 >> 4, ((x1 & 0xf) << 4) | (x2 >> 8), x2 & 0xff,
                  y1 >> 4, ((y1 & 0xf) << 4) | (y2 >> 8), y2 & 0xff])
    cmds1 = (b'\x01' + b'\x03\x00\x10' + b'\x04\x00\xf0' + b'\x05' + area +
             b'\x06' + struct.pack('>HH', top_off, bot_off) + b'\xff')
    dcsq2 = dcsq1 + 4 + len(cmds1)
    if dcsq2 & 1:
        cmds1 += b'\xff'
        dcsq2 += 1
    delay = int(seconds * 90000 / 1024)
    body = (pixels + struct.pack('>HH', 0, dcsq2) + cmds1 +
            struct.pack('>HH', delay, dcsq2) + b'\x02\xff')
    total = 4 + len(body)
    return struct.pack('>HH', total, dcsq1) + body

def pes(payload, pts):
    data = b'\x20' + payload            # substream 0x20: subtitles 0
    hdr = b'\x81\x80\x05' + pts_bytes(pts)
    return b'\x00\x00\x01\xbd' + struct.pack('>H', len(hdr) + len(data)) + hdr + data

def main(out):
    tmp = tempfile.mkdtemp()
    video = os.path.join(tmp, 'v.vob')
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'lavfi', '-i', 'testsrc=size=720x576:rate=25',
                    '-f', 'lavfi', '-i', 'sine=frequency=440', '-t', '60', '-c:v', 'mpeg2video',
                    '-b:v', '4M', '-c:a', 'ac3', '-f', 'vob', video], check=True)
    data = open(video, 'rb').read()
    base = 0
    # ffmpeg starts the PTS at about 0.5 s (90000 * 0.5): find the first pack's SCR is not needed
    subs = (pack_header() + pes(spu(160, 500, 400, 40, 24), 90000 * 1 + 45000) +
            pack_header() + pes(spu(260, 40, 200, 24, 24), 90000 * 31 + 45000))
    # after the first pack (2048 bytes: the sequence headers stay first)
    open(out, 'wb').write(data[:2048] + subs + data[2048:])
    print('scritto', out, len(data) + len(subs))

if __name__ == '__main__':
    main(sys.argv[1])
