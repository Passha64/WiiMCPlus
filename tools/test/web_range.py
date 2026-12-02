#!/usr/bin/env python3
# The "web" test server (server.sh): python's http.server plus byte ranges
# ("Range: bytes=N-" -> 206), as every real web server has. Without them a
# video could not go on from the middle after a lost connection (the
# video-web-* scenarios: the reconnection asks for the position it was at).
# "ferma" in the mode file: the transfers going stop sending (the
# connection stays open) until the mode changes.
# "muto" in the mode file: new connections are taken and never answered,
# as the user's DLNA server right after the network came back (19/11).
# Usage: web_range.py <folder> <port> [mode file]
import http.server
import os
import re
import socket
import socketserver
import sys
import time


MODE_FILE = None


def mode():
    try:
        with open(MODE_FILE) as f:
            return f.read().strip()
    except (OSError, TypeError):
        return 'normal'


class Handler(http.server.SimpleHTTPRequestHandler):
    # a list without an extension (passionstreamingwii's "news", PLX) is text,
    # as web hosting sends it, not application/octet-stream (01/12)
    def guess_type(self, path):
        import os
        if '.' not in os.path.basename(path):
            return 'text/plain'
        return super().guess_type(path)

    def handle(self):
        while mode() == 'muto':  # the connection is open, nothing is read or sent
            time.sleep(0.2)
            try:
                self.connection.settimeout(0)
                if self.connection.recv(1, socket.MSG_PEEK) == b'':
                    return  # the other side closed it
            except BlockingIOError:
                pass
            except OSError:
                return
            finally:
                self.connection.settimeout(None)
        super().handle()

    def translate_path(self, path):
        # /extra/...: /srv/prove-extra (the TV channel of the bench)
        if path.startswith('/extra/'):
            return '/srv/prove-extra/' + path[len('/extra/'):].split('?')[0]
        return super().translate_path(path)

    def send_head(self):
        # /extra/lento/...: a slow server, 3 s before every answer (the user's
        # Online Media sites, 01/12: the start of a video from there)
        if '/lento/' in self.path:
            time.sleep(3)
        return self.send_head_ranges()

    def send_head_ranges(self):
        rng = self.headers.get('Range')
        path = self.translate_path(self.path)
        m = re.match(r'bytes=(\d+)-(\d*)$', rng.strip()) if rng else None
        if not m or not os.path.isfile(path):
            return super().send_head()
        size = os.path.getsize(path)
        start = int(m.group(1))
        end = int(m.group(2)) if m.group(2) else size - 1
        if start >= size:
            self.send_response(416)
            self.send_header('Content-Range', f'bytes */{size}')
            self.send_header('Content-Length', '0')
            self.end_headers()
            return None
        end = min(end, size - 1)
        f = open(path, 'rb')
        f.seek(start)
        self.send_response(206)
        self.send_header('Content-Type', self.guess_type(path))
        self.send_header('Content-Range', f'bytes {start}-{end}/{size}')
        self.send_header('Content-Length', str(end - start + 1))
        self.end_headers()
        self.range_left = end - start + 1
        return f

    def end_headers(self):
        self.send_header('Accept-Ranges', 'bytes')  # MPlayer seeks only with it
        super().end_headers()

    def copyfile(self, source, outputfile):
        left = getattr(self, 'range_left', None)
        if left is None:
            return super().copyfile(source, outputfile)
        while left > 0:
            while mode() == 'ferma':  # the connection stays open, no data (the user's DLNA, 19/11)
                time.sleep(0.2)
            buf = source.read(min(64 * 1024, left))
            if not buf:
                break
            outputfile.write(buf)
            left -= len(buf)


class Server(socketserver.ThreadingMixIn, http.server.HTTPServer):
    daemon_threads = True
    allow_reuse_address = True


if __name__ == '__main__':
    MODE_FILE = sys.argv[3] if len(sys.argv) > 3 else None
    os.chdir(sys.argv[1])
    Server(('', int(sys.argv[2])), Handler).serve_forever()
