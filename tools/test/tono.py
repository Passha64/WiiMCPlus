#!/usr/bin/env python3
"""Where there is sound in a Dolphin dump (PROVA_AUDIO=1) and which tone.

    python3 tono.py dspdump.wav [window_s]

One line per window: the time, the level of each channel and its frequency
(from the zero crossings), so a test can see that a file's two tones came
out, on the right sides, for as long as they should.
"""
import struct, sys, wave


def main():
    w = wave.open(sys.argv[1])
    win = float(sys.argv[2]) if len(sys.argv) > 2 else 1.0
    ch, rate, n = w.getnchannels(), w.getframerate(), w.getnframes()
    data = w.readframes(n)
    fmt = '<' if w.getsampwidth() == 2 else None
    samples = struct.unpack('<%dh' % (n * ch), data[:n * ch * 2])
    step = int(rate * win)
    print('%d Hz, %d channels, %.1f s' % (rate, ch, n / float(rate)))
    for start in range(0, n, step):
        row = ['%6.1f s' % (start / float(rate))]
        for c in range(ch):
            s = samples[start * ch + c:(start + step) * ch:ch]
            if not s:
                continue
            peak = max(abs(x) for x in s)
            cross = sum(1 for i in range(1, len(s)) if s[i - 1] < 0 <= s[i])
            row.append('ch%d %5d %5.0f Hz' % (c, peak, cross / (len(s) / float(rate))) if peak > 300 else 'ch%d  quiet' % c)
        print('  '.join(row))


if __name__ == '__main__':
    main()
