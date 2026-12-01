#!/usr/bin/env python3
"""A live web radio for the bench (docs/NETWORK.md): http://HOST:8090/live
sends an MP3 in a loop, at its own speed (128 kbit/s), with the ICY headers
of a real station (icy-metaint 8192 and a song title every block), and never
ends. Its behaviour is read every 0.1 s from the file given as argument
(server.sh modo radio <x>):
  normal  sends
  stall   keeps the connections open and sends nothing
  drop    closes the open connections now (then: normal)
  dropoff closes them and stays off (the station is gone)
  off     answers nothing: every new connection is closed at once
  mute    takes new connections and never answers them (open ones: as stall)
  stereo  sends /srv/prove-extra/tono-stereo.mp3 (stereo) instead of the mono
          tone, on the open connections: the sound changes channels
  flap    answers and closes after 2 KB of sound, every connection (the open
          ones too): as the user's station that answered and closed at once
  jp      sends as normal, the song titles in Japanese (a bigger font is
          loaded while the network is on: mem2 areas, 26/11)
Usage: radio_live.py <mp3> <mode file> [port]"""
import socket, sys, threading, time, os

MP3, MODEFILE = sys.argv[1], sys.argv[2]
PORT = int(sys.argv[3]) if len(sys.argv) > 3 else 8090
RATE = 16000          # bytes/s (128 kbit/s)
METAINT = 8192
data = open(MP3, 'rb').read()
STEREO = '/srv/prove-extra/tono-stereo.mp3'
data2 = open(STEREO, 'rb').read() if os.path.exists(STEREO) else data
gen = 0               # "drop" closes every connection older than this

def mode():
    try:
        return open(MODEFILE).read().strip() or 'normal'
    except OSError:
        return 'normal'

def log(m):
    print(time.strftime('%H:%M:%S'), m, flush=True)

def meta(n):
    if mode() == 'jp':
        t = f"StreamTitle='東京の歌 {n}';".encode('utf-8')
    else:
        t = f"StreamTitle='Tono di prova {n}';".encode()
    t += b'\0' * ((16 - len(t) % 16) % 16)
    return bytes([len(t) // 16]) + t

def serve(c, addr):
    my = gen
    try:
        c.settimeout(10)
        req = b''
        while b'\r\n\r\n' not in req:
            d = c.recv(4096)
            if not d:
                return
            req += d
        if mode() == 'off':
            log(f'{addr} refused (off)')
            return
        if mode() == 'mute':
            log(f'{addr} taken, no answer (mute)')
            while mode() == 'mute':
                time.sleep(0.1)
            return
        icy = b'icy-metadata: 1' in req.lower()
        h = 'ICY 200 OK\r\n' if False else 'HTTP/1.0 200 OK\r\n'
        h += 'Content-Type: audio/mpeg\r\nicy-name: Radio dal vivo di prova\r\nicy-br: 128\r\n'
        if icy:
            h += f'icy-metaint: {METAINT}\r\n'
        c.sendall((h + '\r\n').encode())
        log(f'{addr} connected (icy {icy})')
        pos, sent, blocks, start = 0, 0, 0, time.time()
        inblock = 0
        while True:
            if gen != my:
                log(f'{addr} dropped')
                return
            m = mode()
            if m in ('stall', 'mute'):
                time.sleep(0.1)
                start = time.time() - sent / RATE  # no burst after the stall
                continue
            # at the speed of the sound, a little ahead
            if sent > (time.time() - start) * RATE + RATE // 2:
                time.sleep(0.05)
                continue
            n = 2048
            if icy:
                n = min(n, METAINT - inblock)
            if m == 'flap' and sent >= 2048:
                log(f'{addr} closed after {sent} bytes (flap)')
                return
            d = data2 if m == 'stereo' else data
            chunk = d[pos % len(d):pos % len(d) + n]
            if len(chunk) < n:
                chunk += d[:n - len(chunk)]
            pos = (pos + n) % len(d)
            c.sendall(chunk)
            sent += n
            inblock += n
            if icy and inblock == METAINT:
                blocks += 1
                c.sendall(meta(blocks // 10 + 1))
                inblock = 0
    except OSError as e:
        log(f'{addr} closed ({e})')
    finally:
        c.close()

def watch():
    global gen
    while True:
        m = mode()
        if m in ('drop', 'dropoff'):
            gen += 1
            log(f'{m}: connections closed')
            open(MODEFILE, 'w').write('normal' if m == 'drop' else 'off')
        time.sleep(0.1)

s = socket.socket()
s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
s.bind(('', PORT))
s.listen(8)
threading.Thread(target=watch, daemon=True).start()
log(f'radio on :{PORT}, mode {mode()}')
while True:
    c, a = s.accept()
    threading.Thread(target=serve, args=(c, a[0]), daemon=True).start()
