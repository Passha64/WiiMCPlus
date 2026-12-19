#!/usr/bin/env python3
# A server that behaves as RiiTube (riitube.rc24.xyz) does for WiiMC, as
# measured on 28/11/2026 (samples in test-liste/riitube-vero of the project):
#   /wiimc/, /wiimc/?trending=1  "Most popular", "Trending": an M3U, every
#                                row "#EXTINF:<seconds>="<thumb>",<title>"
#   /wiimc/?q=...                a search: a PLX, "type=video" rows with
#                                "duration=<seconds>"
#   (the durations since 28/11 22:40: the server's owner added them when the
#   user asked; before, -1 and none)
#   /wiimc/vimeo|dailymotion|iptv/?q=  in RiiTube's old code on GitHub (gone
#                                on the real server: 404); kept as the old
#                                code wrote them, PLS, to try those formats
#   /video/wii/?q=<id>[&site=]   the video: GET answered only after a wait
#                                (yt-dlp, ~20 s), "application/octet-stream",
#                                no length, no byte ranges, closed at its end.
#                                HEAD answered at once, the same type.
#                                YouTube and Vimeo: an MP4 (riitube.mp4);
#                                Dailymotion: MPEG-TS (riitube.ts); IPTV:
#                                ffmpeg's live fragmented MP4 (riitube.ismv)
# Every request is written to the log with its time and method, so the
# requests can be counted.
# The mode file (server.sh modo riitube <m>): "veloce" sends as fast as the
# network takes it (as RiiTube does: 9 MB in about 1 s), "lento" at 1.5
# times the video's bit rate (the download is not far ahead), "taglia" closes
# the video being sent and answers a new one after 60 s, "vuoto" answers
# "200 OK" to every video and closes without a byte (the real one with a live
# it does not send, user's log 02/12).
# Usage: riitube_finto.py <video file> <port> <host the links point to> <mode file> [wait s]
import http.server
import os
import socketserver
import sys
import time

VIDEO, PORT, HOST, MODE_FILE = sys.argv[1], int(sys.argv[2]), sys.argv[3], sys.argv[4]
WAIT = float(sys.argv[5]) if len(sys.argv) > 5 else 6.0
TITLES = ['Video di prova uno', 'Video di prova due', 'Video di prova tre']


def mode():
    try:
        with open(MODE_FILE) as f:
            return f.read().strip()
    except OSError:
        return 'veloce'


class Handler(http.server.BaseHTTPRequestHandler):
    # header names in small letters, as Cloudflare (in front of the real
    # RiiTube) sends them: WiiMC+ read only "Content-Length" and waited for
    # the answer until its time ran out (02/12). RIITUBE_CF_HEADERS=0: as written
    def send_header(self, keyword, value):
        if os.environ.get('RIITUBE_CF_HEADERS', '1') != '0':
            keyword = keyword.lower()
        super().send_header(keyword, value)

    protocol_version = 'HTTP/1.0'

    def log_message(self, fmt, *args):
        sys.stdout.write('%.1f %s\n' % (time.time(), fmt % args))
        sys.stdout.flush()

    def do_HEAD(self):
        sys.stdout.write('%.1f HEAD %s\n' % (time.time(), self.path))
        sys.stdout.flush()
        self.send_response(200)
        if self.path.startswith('/video/'):
            self.send_header('Content-Type', 'application/octet-stream')
        else:
            self.send_header('Content-Type', 'text/plain;charset=UTF-8')
        self.end_headers()

    def do_GET(self):
        sys.stdout.write('%.1f request %s (range %s)\n' % (time.time(), self.path, self.headers.get('Range')))
        sys.stdout.flush()
        old_code = any(self.path.startswith('/wiimc/%s/' % n) for n in ('vimeo', 'dailymotion', 'iptv'))
        if self.path.startswith('/wiimc/') and not old_code:
            time.sleep(1.0)
            if 'q=' in self.path:  # a search: PLX
                body = 'version=1\ntitle=YouTube search - page 1\n\n'
                if 'q=lunga' in self.path:  # lines longer than 1024 (a Passion episode,
                    # user 29/11): they wrote past the parser's buffers, crash
                    body += 'description=' + 'Episodio%20' * 300 + '\n' + 'x' * 3000 + '\n\n'
                for i, t in enumerate(TITLES, 1):
                    body += 'type=video\nname=%s\nURL=http://%s:%d/video/wii/?q=id%d\nthumb=http://%s:%d/thumb%d.jpg\nduration=120\n\n' % (
                        t, HOST, PORT, i, HOST, PORT, i)
            elif 'grande=' in self.path:  # a list over 8 KB, read from the copy
                # already downloaded: it wrote over stream_t.capture_file (user 29/11)
                body = '#EXTM3U\n'
                for i in range(1, 301):
                    body += '#EXTINF:-1,Episodio%%20numero%%20%d%%20della%%20serie\nhttp://%s:%d/video/wii/?q=id%d\n' % (i, HOST, PORT, 1 + i % 3)
            else:  # most popular, trending: M3U
                body = '#EXTM3U\n'
                for i, t in enumerate(TITLES, 1):
                    body += '#EXTINF:120="http://%s:%d/thumb%d.jpg",%s\nhttp://%s:%d/video/wii/?q=id%d\n' % (
                        HOST, PORT, i, t, HOST, PORT, i)
            data = body.encode('utf-8')
            self.send_response(200)
            self.send_header('Content-Type', 'text/plain;charset=UTF-8')
            self.end_headers()
            self.wfile.write(data)
            return
        if self.path.startswith('/wiimc/'):
            time.sleep(1.0)
            site, length = '', 120
            for name, l in (('vimeo', 120), ('dailymotion', 0), ('iptv', 9999999)):
                if self.path.startswith('/wiimc/%s/' % name):
                    site, length = '&site=' + name, l
            body = '[Playlist]\n'
            for i, t in enumerate(TITLES, 1):
                body += 'File%d=http://%s:%d/video/wii/?q=id%d%s\n' % (i, HOST, PORT, i, site)
                body += 'Title%d=%s\n' % (i, t)
                body += 'Length%d=%d\n' % (i, length)
            data = body.encode('utf-8')
            self.send_response(200)
            self.send_header('Content-Type', 'text/plain;charset=UTF-8;')
            self.end_headers()
            self.wfile.write(data)
            return
        if self.path.startswith('/video/wii/'):
            time.sleep(WAIT)  # yt-dlp looking for the video
            # "taglia": the server has closed the connection (a long pause)
            # and answers a new one only after 60 s (the real one took 32 s
            # to answer a reconnection, user's log 01/12)
            if mode() == 'taglia':
                time.sleep(60)
            self.send_response(200)
            self.send_header('Content-Type', 'application/octet-stream')
            self.end_headers()
            if mode() == 'vuoto':
                sys.stdout.write('%.1f vuoto: answered, closed without data\n' % time.time())
                sys.stdout.flush()
                return
            slow = mode() == 'lento'
            video = VIDEO
            if 'q=id3' in self.path and 'site=' not in self.path:
                video = VIDEO[:-4] + '-iso5.mp4'  # the third video: fragmented, iso5
            elif 'site=dailymotion' in self.path:
                video = VIDEO[:-4] + '.ts'
            elif 'site=iptv' in self.path:
                video = VIDEO[:-4] + '.ismv'
            # 1.5 times the video's bit rate (2 minutes)
            import os
            rate = os.path.getsize(video) / 120.0 * 1.5
            chunk, pause = (4096, 4096 / rate) if slow else (65536, 0)
            sent = 0
            try:
                with open(video, 'rb') as f:
                    while True:
                        b = f.read(chunk)
                        if not b:
                            break
                        if mode() == 'taglia':
                            # dropped, not closed (a reset, as a connection
                            # lost while paused: "nop_streaming_read error")
                            import socket, struct
                            self.connection.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack('ii', 1, 0))
                            self.connection.close()
                            sys.stdout.write('%.1f taglia: connection dropped after %d bytes\n' % (time.time(), sent))
                            sys.stdout.flush()
                            return
                        self.wfile.write(b)
                        sent += len(b)
                        if pause:
                            time.sleep(pause)
            except (BrokenPipeError, ConnectionResetError):
                sys.stdout.write('%.1f closed by the Wii after %d bytes\n' % (time.time(), sent))
                return
            sys.stdout.write('%.1f sent all %d bytes, closing\n' % (time.time(), sent))
            sys.stdout.flush()
            return
        self.send_error(404)


class Server(socketserver.ThreadingMixIn, http.server.HTTPServer):
    daemon_threads = True
    allow_reuse_address = True


Server(('', PORT), Handler).serve_forever()
