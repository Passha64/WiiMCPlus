#!/usr/bin/env python3
"""Makes a small THP video (GameCube/Wii: JPEG frames + DSP ADPCM audio) for
the bench, without Nintendo's tools.

    python3 make_thp.py out.thp [seconds] [--mute]

The picture is ffmpeg's test pattern with a running clock, the sound a tone
that changes every second (stereo, 32000 Hz). The ADPCM uses zero predictor
coefficients (each sample is nibble << scale): rough, but a real DSP-ADPCM
stream that any THP player decodes. THP JPEGs keep 0xFF in the scan data
without the 0x00 after it (the format's own rule), so it is taken out here.
"""
import math, os, struct, subprocess, sys, tempfile

W, H, FPS, RATE = 320, 240, 25.0, 32000


def jpeg_frames(seconds, tmp):
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "lavfi", "-i",
                    "testsrc=size=%dx%d:rate=%d" % (W, H, FPS), "-t", str(seconds),
                    "-pix_fmt", "yuvj420p", "-q:v", "4", "-f", "image2",
                    os.path.join(tmp, "f%05d.jpg")], check=True)
    names = sorted(n for n in os.listdir(tmp) if n.endswith(".jpg"))
    return [thp_jpeg(open(os.path.join(tmp, n), "rb").read()) for n in names]


def thp_jpeg(j):
    """the scan data without the stuffed 0x00 bytes, as THP stores it"""
    out = bytearray()
    i = 2
    out += j[:2]  # SOI
    while i < len(j):
        assert j[i] == 0xFF
        m = j[i + 1]
        if m == 0xD9:
            out += j[i:i + 2]
            break
        ln = struct.unpack(">H", j[i + 2:i + 4])[0]
        seg = j[i:i + 2 + ln]
        i += 2 + ln
        if 0xE0 <= m <= 0xEF or m == 0xFE:  # APPn, COM: not in THP frames
            continue
        out += seg
        if m == 0xDA:  # scan data up to the next marker
            k = i
            while k < len(j):
                if j[k] == 0xFF and j[k + 1] == 0x00:
                    out.append(0xFF)
                    k += 2
                    continue
                if j[k] == 0xFF and j[k + 1] != 0x00:
                    break
                out.append(j[k])
                k += 1
            i = k
    return bytes(out)


def adpcm(samples):
    """DSP ADPCM with zero coefficients: 8 bytes for 14 samples"""
    out = bytearray()
    for b in range(0, len(samples), 14):
        blk = samples[b:b + 14] + [0] * (14 - len(samples[b:b + 14]))
        peak = max(max(blk), -min(blk), 1)
        exp = 0
        while exp < 12 and (peak >> exp) > 7:
            exp += 1
        nibs = [max(-8, min(7, int(round(s / float(1 << exp))))) & 15 for s in blk]
        out.append(exp)  # predictor 0, scale exp
        for k in range(0, 14, 2):
            out.append((nibs[k] << 4) | nibs[k + 1])
    rem = len(samples) % 14  # the last frame only as long as its samples (as Nintendo's files)
    if rem:
        out = out[:len(out) - 8 + 1 + (rem + 1) // 2]
    return bytes(out)


def tone(start, count, ch):
    out = []
    for n in range(start, start + count):
        sec = n // RATE
        f = (440 if sec % 2 == 0 else 660) * (1.5 if ch else 1.0)
        out.append(int(6000 * math.sin(2 * math.pi * f * n / RATE)))
    return out


def main():
    out = sys.argv[1]
    seconds = float(sys.argv[2]) if len(sys.argv) > 2 and not sys.argv[2].startswith("-") else 10
    mute = "--mute" in sys.argv
    with tempfile.TemporaryDirectory() as tmp:
        frames = jpeg_frames(seconds, tmp)
    spf = int(RATE / FPS)
    bodies = []
    pos = 0
    for img in frames:
        img = img + b"\0" * (-len(img) % 4)
        aud = b""
        if not mute:
            chans = [adpcm(tone(pos, spf, c)) for c in (0, 1)]
            pos += spf
            aud = struct.pack(">II", len(chans[0]), spf) + b"\0" * 64 + b"\0" * 8 + chans[0] + chans[1]
        hdr = struct.pack(">I", len(img)) + (struct.pack(">I", len(aud)) if not mute else b"")
        body = hdr + img + aud
        total = 8 + len(body)
        total += -total % 32
        bodies.append((body, total))
    comp_off = 0x30
    comp = struct.pack(">I", 1 if mute else 2) + bytes([0] + ([] if mute else [1])) + b"\xff" * (15 if not mute else 15)
    comp = comp[:4 + 16]
    comp += struct.pack(">III", W, H, 0)  # video: width, height, progressive
    if not mute:
        comp += struct.pack(">IIII", 2, RATE, pos, 1)  # audio: channels, rate, samples, data count
    movie_off = comp_off + len(comp)
    movie_off += -movie_off % 32
    movie_size = sum(t for _, t in bodies)
    last_off = movie_off + movie_size - bodies[-1][1]
    maxbuf = max(t for _, t in bodies)
    header = b"THP\0" + struct.pack(">IIIfIIIIIII", 0x11000, maxbuf, 0 if mute else spf + 14,
                                       FPS, len(bodies), bodies[0][1], movie_size,
                                       comp_off, 0, movie_off, last_off)
    data = bytearray(header + b"\0" * (comp_off - len(header)) + comp)
    data += b"\0" * (movie_off - len(data))
    prev = bodies[-1][1]
    for i, (body, total) in enumerate(bodies):
        nxt = bodies[i + 1][1] if i + 1 < len(bodies) else bodies[0][1]
        fr = struct.pack(">II", nxt, prev) + body
        data += fr + b"\0" * (total - len(fr))
        prev = total
    open(out, "wb").write(data)
    print("%s: %d frames %dx%d, %s" % (out, len(bodies), W, H, "no sound" if mute else "stereo ADPCM"))


if __name__ == "__main__":
    main()
