#!/usr/bin/env python3
# A RiiTube with the videos of a YouTube channel (WiiMC+, 01/12/2026).
#
# RiiTube (riitube.rc24.xyz, github.com/RiiConnect24/RiiTube) gives WiiMC
# the search, "Most popular" and "Trending" of YouTube, and the videos
# themselves. It has no list of a channel's videos. This server adds it:
#
#   /wiimc/?channel=<name>[&page=N]
#       the videos of a channel, newest first, 20 per page, in the same
#       format as RiiTube's search (WiiMC's PLX: name, URL, thumb, duration,
#       "Previous page", "Next page", "New search"). <name> as the user
#       types it: "@MrBeast", "MrBeast", "Giorgio Vanni", a channel id
#       (UC...) or the address of the channel. A name with no "@" is looked
#       up among YouTube's channels (the first one found).
#
#   /video/wii/?q=<id>  (YouTube; no "site")
#       the video as an ordinary MP4: its length and byte ranges, so every
#       WiiMC (WiiMC, WiiMC-SS, WiiMC+: MPlayer's http reader) can go back
#       and forward in it, also past the part downloaded. yt-dlp gives the
#       file's own address (format 18, or another MP4 with sound and picture
#       in one file); its bytes are passed on as the Wii asks for them. If
#       that fails, the video comes from RiiTube as before (no seeking)
#
#   /subs/wii/?q=<id>[&lang=xx]
#       the video's subtitles as SRT (the ones written for it, else YouTube's
#       automatic ones), in the language asked (else English, else the first
#       there is). Every video of a page has its address in "subtitle=": a
#       field the players that do not know it ignore (WiiMC+ loads it)
#
#   anything else (/wiimc/?q=, /wiimc/, /wiimc/?trending=1, other sites)
#       asked to the real RiiTube and sent back as it is: this server can be
#       put in WiiMC's Online Media in place of RiiTube.
#
# The lists come from YouTube's own pages read by yt-dlp (no API key, no
# Invidious), the videos from RiiTube (they are downloaded there by yt-dlp
# as before). For RiiTube's owner the part to take is channel_page().
#
# Needs: Python 3, yt-dlp (pip install yt-dlp).
# Usage: python3 riitube_canali.py [port] [address of this server] [via-here]
#   port: 8096 by default
#   address: how the Wii reaches this server, for the "Next page" links
#            (the address of this PC on the home network, e.g. 192.168.1.10)
#   via-here: the videos and the pictures of the channel's list also pass
#            through this server (where the Wii cannot reach RiiTube or
#            YouTube's pictures itself, e.g. the WiiMC+ test bench)
# In WiiMC+: Online Media, a search entry with the address
#   http://<address>:<port>/wiimc/?channel=
import http.server
import socketserver
import sys
import threading
import time
import urllib.parse
import urllib.error
import urllib.request

from yt_dlp import YoutubeDL

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8096
HERE = sys.argv[2] if len(sys.argv) > 2 else None   # taken from the request when not given
VIA_HERE = len(sys.argv) > 3 and sys.argv[3] == 'via-here'
# test bench: every YouTube video is this file (a web server with byte
# ranges), sent at FAKE_RATE bytes a second as YouTube does: environment
# RIITUBE_FAKE_SOURCE=http://..., RIITUBE_FAKE_RATE=150000
import os
FAKE_SOURCE = os.environ.get('RIITUBE_FAKE_SOURCE')
FAKE_RATE = int(os.environ.get('RIITUBE_FAKE_RATE', '0') or 0)
FAKE_SUBS = os.environ.get('RIITUBE_FAKE_SUBS')  # test bench: every video has these WebVTT subtitles
VIDEO_FORMAT = '18/best[ext=mp4][height<=480][vcodec!=none][acodec!=none]/best[ext=mp4][vcodec!=none][acodec!=none]'
RESOLVE_KEEP = 3 * 3600  # YouTube's addresses last about 6 hours
RIITUBE = 'http://riitube.rc24.xyz'
VIDEO_URL = RIITUBE + '/video/wii/?q=%s'          # the video: RiiTube downloads it
THUMB_URL = 'http://i.ytimg.com/vi/%s/mqdefault.jpg'  # http, as RiiTube's own (the Wii has no modern https)
PER_PAGE = 20

# the pages made in the last 2 minutes: WiiMC asks for a list twice (HEAD to
# see what it is, then GET), and "Previous page" comes back to one
PAGE_KEEP = 120
_pages = {}

# the channel of a name, kept: looking it up takes some seconds
_found = {}
_found_lock = threading.Lock()


def log(msg):
    sys.stdout.write('%s %s\n' % (time.strftime('%H:%M:%S'), msg))
    sys.stdout.flush()


def find_channel(name):
    """The address of the channel's page for what the user typed; None if
    there is no such channel."""
    name = name.strip()
    if not name:
        return None
    if name.startswith('http://') or name.startswith('https://'):
        return name.rstrip('/')
    if name.startswith('@'):
        return 'https://www.youtube.com/' + urllib.parse.quote(name)
    if name.startswith('UC') and len(name) == 24 and ' ' not in name:
        return 'https://www.youtube.com/channel/' + name
    key = name.lower()
    with _found_lock:
        if key in _found:
            return _found[key]
    # YouTube's search, channels only (the filter "sp=EgIQAg==")
    url = ('https://www.youtube.com/results?search_query=%s&sp=EgIQAg%%253D%%253D'
           % urllib.parse.quote_plus(name))
    with YoutubeDL({'extract_flat': 'in_playlist', 'quiet': True, 'no_warnings': True,
                    'playlist_items': '1'}) as ydl:
        info = ydl.extract_info(url, download=False)
    entries = list(info.get('entries') or [])
    found = entries[0].get('url') if entries else None
    with _found_lock:
        _found[key] = found
    return found


def search_channels(query, n):
    """The first n channels YouTube finds for a search: (name, channel id)."""
    url = ('https://www.youtube.com/results?search_query=%s&sp=EgIQAg%%253D%%253D'
           % urllib.parse.quote_plus(query))
    with YoutubeDL({'extract_flat': 'in_playlist', 'quiet': True, 'no_warnings': True,
                    'playlist_items': '1-%d' % n}) as ydl:
        info = ydl.extract_info(url, download=False)
    found = []
    for e in info.get('entries') or []:
        cid = e.get('channel_id') or e.get('id')
        name = e.get('title') or e.get('channel')
        if cid and name and cid.startswith('UC'):
            found.append((name, cid))
    return found[:n]


SEARCH_CHANNELS = 2  # channels put on top of the first page of a search


def search_page(path, here):
    """RiiTube's search with, on its first page, the channels found for the
    same words on top ("Channel: <name>", a list that opens the channel's
    videos). The links of RiiTube's page (other pages, New search) are made
    to come back here, so the channels are there in the next searches too."""
    args = urllib.parse.parse_qs(urllib.parse.urlparse(path).query)
    query = args.get('q', [''])[0]
    page = args.get('page', ['1'])[0]
    result = {}

    def get_channels():
        try:
            result['channels'] = search_channels(query, SEARCH_CHANNELS)
        except Exception as e:
            log('channels for %r: %s' % (query, e))
            result['channels'] = []

    t = None
    if query.strip() and page in ('', '1'):
        t = threading.Thread(target=get_channels)
        t.start()
    req = urllib.request.Request(RIITUBE + path, headers={'User-Agent': 'WiiMC'})
    with urllib.request.urlopen(req, timeout=120) as r:
        text = r.read().decode('utf-8', 'replace')
    if t:
        t.join()
    text = text.replace(RIITUBE + '/wiimc/', here + '/wiimc/')
    if VIA_HERE:
        text = text.replace(RIITUBE + '/video/', here + '/video/')
        text = text.replace('http://i.ytimg.com/vi/', here + '/thumb/').replace('/mqdefault.jpg', '')
    text = add_subtitle_fields(text, here)
    channels = result.get('channels') or []
    if not channels:
        return text
    entries = ''.join('type=playlist\nname=Channel: %s\nURL=%s/wiimc/?channel=%s\n\n' % (name, here, cid)
                      for name, cid in channels)
    # after the head (version, title and the empty line), before the first entry
    cut = text.find('\ntype=')
    if cut < 0:
        return text + '\n' + entries
    return text[:cut + 1] + entries + text[cut + 1:]


def channel_page(name, page, here):
    """The PLX of one page of a channel's videos (newest first). here: the
    beginning of this server's addresses, e.g. http://192.168.1.10:8096"""
    q = urllib.parse.quote_plus(name)
    lines = ['version=1']
    channel = find_channel(name)
    videos, title = [], name
    if channel:
        first = (page - 1) * PER_PAGE + 1
        # one more than the page: tells if there is a next page
        with YoutubeDL({'extract_flat': 'in_playlist', 'quiet': True, 'no_warnings': True,
                        'playlist_items': '%d-%d' % (first, first + PER_PAGE)}) as ydl:
            info = ydl.extract_info(channel + '/videos', download=False)
        title = info.get('channel') or info.get('uploader') or name
        videos = [e for e in (info.get('entries') or []) if e.get('id')]
    if not channel:
        lines.append('title=Channel not found: %s' % name)
    else:
        lines.append('title=%s - page %d' % (title, page))
    lines.append('')
    if page > 1:
        lines += ['type=playlist', 'name=Previous page (%d)' % (page - 1),
                  'URL=%s/wiimc/?channel=%s&page=%d' % (here, q, page - 1), '']
    for e in videos[:PER_PAGE]:
        lines += ['type=video',
                  'name=%s' % (e.get('title') or e['id']).replace('\n', ' '),
                  'URL=' + (here + '/video/wii/?q=%s' if VIA_HERE else VIDEO_URL) % e['id'],
                  'thumb=' + (here + '/thumb/%s' if VIA_HERE else THUMB_URL) % e['id']]
        if e.get('duration'):
            lines.append('duration=%d' % int(e['duration']))
        lines.append('subtitle=%s/subs/wii/?q=%s' % (here, e['id']))
        lines.append('')
    if len(videos) > PER_PAGE:
        lines += ['type=playlist', 'name=Next page (%d)' % (page + 1),
                  'URL=%s/wiimc/?channel=%s&page=%d' % (here, q, page + 1), '']
    lines += ['type=search', 'name=New search', 'URL=%s/wiimc/?channel=' % here, '']
    return '\n'.join(lines) + '\n'


# the file's own address of a video, kept: (time, url, headers, size)
_videos = {}
_videos_lock = threading.Lock()


def resolve_video(vid, again=False):
    """(url, headers, total size) of the video's MP4, or None."""
    with _videos_lock:
        kept = _videos.get(vid)
    if kept and not again and time.time() - kept[0] < RESOLVE_KEEP:
        return kept[1:]
    if FAKE_SOURCE:
        url, headers = FAKE_SOURCE, {}
    else:
        with YoutubeDL({'quiet': True, 'no_warnings': True, 'format': VIDEO_FORMAT}) as ydl:
            info = ydl.extract_info('https://www.youtube.com/watch?v=' + vid, download=False)
        if info.get('is_live') or not info.get('url') or info.get('protocol', 'https') not in ('http', 'https'):
            return None  # a live, or a format in pieces (HLS, DASH): as before
        url, headers = info['url'], dict(info.get('http_headers') or {})
    # the total: the first byte asked for, its Content-Range says the size
    h = dict(headers)
    h['Range'] = 'bytes=0-0'
    with urllib.request.urlopen(urllib.request.Request(url, headers=h), timeout=30) as r:
        cr = r.headers.get('Content-Range') or ''
        if r.status != 206 or '/' not in cr:
            return None  # no byte ranges there: as before
        size = int(cr.rsplit('/', 1)[1])
    with _videos_lock:
        _videos[vid] = (time.time(), url, headers, size)
    return url, headers, size


_subs = {}  # (id, lang) -> (time, srt text or None)


def vtt_to_srt(vtt):
    """WebVTT (YouTube's) to SRT. YouTube's automatic subtitles say each line
    twice: a cue with the words timed one by one (<00:00:01.234><c> word</c>)
    under the line before, then a 10 ms cue with the two lines. Kept: each line
    once, from when it starts until the next one."""
    import re
    cues = []
    # blocks end at an empty line; YouTube's lines of a single space are text
    blocks = re.split(r'\n\n+', vtt.replace('\r', ''))
    for b in blocks:
        lines = b.strip().split('\n')
        for i, l in enumerate(lines):
            m = re.match(r'(\d+:)?(\d\d):(\d\d)\.(\d{3})\s+-->\s+(\d+:)?(\d\d):(\d\d)\.(\d{3})', l)
            if m:
                def ms(h, mi, se, f):
                    return ((int(h[:-1]) if h else 0) * 3600 + int(mi) * 60 + int(se)) * 1000 + int(f)
                start, end = ms(*m.group(1, 2, 3, 4)), ms(*m.group(5, 6, 7, 8))
                text = [re.sub(r'<[^>]*>', '', t).strip() for t in lines[i + 1:]]
                text = [t for t in text if t]
                if text and end - start > 50:  # the 10 ms repeats out
                    cues.append([start, end, text])
                break
    out, prev = [], []
    for start, end, text in cues:
        new = [t for t in text if t not in prev]  # the line rolled up from before: once
        prev = text
        if not new:
            continue
        if out and out[-1][1] > start:
            out[-1][1] = start  # until the next line
        out.append([start, end, new])

    def ts(v):
        return '%02d:%02d:%02d,%03d' % (v // 3600000, v // 60000 % 60, v // 1000 % 60, v % 1000)
    return ''.join('%d\n%s --> %s\n%s\n\n' % (n, ts(a), ts(b), '\n'.join(t))
                   for n, (a, b, t) in enumerate(out, 1))


def video_subtitles(vid, lang):
    """(SRT, language code) of a video's subtitles, or None."""
    key = (vid, lang or '')
    kept = _subs.get(key)
    if kept and time.time() - kept[0] < RESOLVE_KEEP:
        return kept[1]
    srt, code = None, None
    if FAKE_SUBS:
        with open(FAKE_SUBS, encoding='utf-8') as f:
            srt = vtt_to_srt(f.read())
        code = os.environ.get('RIITUBE_FAKE_SUBS_LANG', 'it')
        time.sleep(float(os.environ.get('RIITUBE_FAKE_SUBS_DELAY', '0')))  # test bench: a slow YouTube
    else:
        import glob, tempfile
        langs = ([lang, lang + '-*'] if lang else []) + ['en', 'en-*', '.*']
        with tempfile.TemporaryDirectory() as tmp:
            opts = {'quiet': True, 'no_warnings': True, 'skip_download': True,
                    'writesubtitles': True, 'writeautomaticsub': True,
                    'subtitleslangs': langs, 'subtitlesformat': 'vtt',
                    'outtmpl': os.path.join(tmp, 's.%(ext)s')}
            with YoutubeDL(opts) as ydl:
                info = ydl.extract_info('https://www.youtube.com/watch?v=' + vid, download=True)
            # the language asked first, written ones before automatic ones
            files = glob.glob(os.path.join(tmp, '*.vtt'))
            def rank(path):
                code = path.rsplit('.', 2)[-2]
                manual = code in (info.get('subtitles') or {})
                asked = bool(lang) and code.split('-')[0] == lang
                return (0 if asked else 1, 0 if manual else 1)
            files.sort(key=rank)
            if files:
                code = files[0].rsplit('.', 2)[-2].replace('-orig', '')
                with open(files[0], encoding='utf-8') as f:
                    srt = vtt_to_srt(f.read())
    found = (srt, code) if srt else None
    _subs[key] = (time.time(), found)
    return found


def add_subtitle_fields(text, here):
    """A "subtitle=" after each YouTube video of a PLX page."""
    import re
    return re.sub(r'(URL=[^\n]*?/video/wii/\?q=([A-Za-z0-9_-]{11})(?![^\n]*site=)[^\n]*\n)',
                  lambda m: m.group(1) + 'subtitle=%s/subs/wii/?q=%s\n' % (here, m.group(2)), text)


def parse_range(value, size):
    """(first, last) of a "bytes=a-b" / "bytes=a-" / "bytes=-n" header."""
    try:
        unit, spec = value.split('=', 1)
        if unit.strip() != 'bytes' or ',' in spec:
            return None
        a, b = spec.strip().split('-', 1)
        if a == '':
            n = int(b)
            return (max(0, size - n), size - 1) if n > 0 else None
        first = int(a)
        last = int(b) if b else size - 1
        if first >= size or last < first:
            return None
        return first, min(last, size - 1)
    except ValueError:
        return None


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
        log(fmt % args)

    def here(self):
        if HERE:
            return 'http://%s:%d' % (HERE, PORT)
        return 'http://%s' % (self.headers.get('Host') or 'localhost:%d' % PORT)

    def send_text(self, text, code=200):
        data = text.encode('utf-8')
        self.send_response(code)
        self.send_header('Content-Type', 'text/plain;charset=UTF-8')
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        if self.command != 'HEAD':
            self.wfile.write(data)

    def do_HEAD(self):
        self.do_GET()

    def do_GET(self):
        u = urllib.parse.urlparse(self.path)
        args = urllib.parse.parse_qs(u.query)
        if u.path.rstrip('/') == '/wiimc' and 'channel' in args:
            name = args['channel'][0]
            try:
                page = max(1, int(args.get('page', ['1'])[0]))
            except ValueError:
                page = 1
            t = time.time()
            key = (name.strip().lower(), page, self.here())
            kept = _pages.get(key)
            try:
                if kept and t - kept[0] < PAGE_KEEP:
                    text = kept[1]
                else:
                    text = channel_page(name, page, self.here())
                    _pages[key] = (t, text)
            except Exception as e:  # YouTube changed, no network...: a list that says so
                log('channel %r: %s' % (name, e))
                text = 'version=1\ntitle=Error: %s\n\ntype=search\nname=New search\nURL=%s/wiimc/?channel=\n' % (
                    str(e).splitlines()[0][:80], self.here())
            log('channel %r page %d: %.1f s' % (name, page, time.time() - t))
            self.send_text(text)
            return
        # the subtitles of a YouTube video, as SRT
        if u.path.rstrip('/') == '/subs/wii' and 'q' in args:
            import re
            vid, lang = args['q'][0], args.get('lang', [''])[0][:8]
            if not re.match(r'^[A-Za-z0-9_-]{11}$', vid) or not re.match(r'^[A-Za-z-]*$', lang):
                self.send_text('', 400)
                return
            try:
                found = video_subtitles(vid, lang)
            except Exception as e:
                log('subtitles %s: %s' % (vid, str(e).splitlines()[0][:100]))
                found = None
            srt, code = found if found else (None, None)
            log('subtitles %s (%s): %s' % (vid, lang or 'any', '%s, %d bytes' % (code, len(srt)) if srt else 'none'))
            if srt:
                data = srt.encode('utf-8')
                self.send_response(200)
                self.send_header('Content-Type', 'text/plain;charset=UTF-8')  # .srt: old servers send this
                if code:
                    self.send_header('Content-Language', code)  # WiiMC+ names the track by it
                self.send_header('Content-Length', str(len(data)))
                self.end_headers()
                if self.command != 'HEAD':
                    self.wfile.write(data)
            else:
                self.send_text('', 404)
            return
        # a YouTube video: an MP4 with its length and byte ranges
        if u.path.rstrip('/') == '/video/wii' and 'q' in args and 'site' not in args:
            if self.send_video(args['q'][0]):
                return
        # a search: RiiTube's, with the channels on top
        if u.path.rstrip('/') == '/wiimc' and 'q' in args and self.command == 'GET':
            t = time.time()
            key = ('q', self.path, self.here())
            kept = _pages.get(key)
            try:
                if kept and t - kept[0] < PAGE_KEEP:
                    text = kept[1]
                else:
                    text = search_page(self.path, self.here())
                    _pages[key] = (t, text)
                log('search %r: %.1f s' % (args['q'][0], time.time() - t))
                self.send_text(text)
                return
            except Exception as e:
                log('search %r: %s, RiiTube as it is' % (args['q'][0], e))
        # the rest: the real RiiTube (a picture: YouTube's)
        target = RIITUBE + self.path
        if u.path.startswith('/thumb/'):
            target = 'https://i.ytimg.com/vi/%s/mqdefault.jpg' % urllib.parse.quote(u.path[7:])
        try:
            req = urllib.request.Request(target, method=self.command,
                                         headers={'User-Agent': self.headers.get('User-Agent', 'WiiMC')})
            with urllib.request.urlopen(req, timeout=120) as r:
                self.send_response(r.status)
                for k in ('Content-Type', 'Content-Length'):
                    if r.headers.get(k):
                        self.send_header(k, r.headers[k])
                self.end_headers()
                if self.command == 'HEAD':
                    return
                while True:
                    b = r.read(65536)
                    if not b:
                        break
                    self.wfile.write(b)
        except (BrokenPipeError, ConnectionResetError):
            pass
        except Exception as e:
            log('RiiTube %s: %s' % (self.path, e))
            try:
                self.send_error(502)
            except Exception:
                pass


def _send_video(self, vid):
    """True if sent (or the Wii went away); False: RiiTube as before."""
    import re
    if not re.match(r'^[A-Za-z0-9_-]{11}$', vid):
        return False
    try:
        got = resolve_video(vid)
    except Exception as e:
        log('video %s: %s, RiiTube as before' % (vid, str(e).splitlines()[0][:100]))
        return False
    if not got:
        log('video %s: no single MP4 with byte ranges, RiiTube as before' % vid)
        return False
    url, headers, size = got
    rng = self.headers.get('Range')
    part = parse_range(rng, size) if rng else None
    if rng and not part:
        self.send_response(416)
        self.send_header('Content-Range', 'bytes */%d' % size)
        self.end_headers()
        return True
    first, last = part if part else (0, size - 1)
    log('video %s: %s bytes %d-%d of %d' % (vid, self.command, first, last, size))
    for attempt in (1, 2):
        h = dict(headers)
        h['Range'] = 'bytes=%d-%d' % (first, last)
        try:
            r = urllib.request.urlopen(urllib.request.Request(url, headers=h), timeout=30)
            break
        except urllib.error.HTTPError as e:
            if e.code == 403 and attempt == 1 and not FAKE_SOURCE:
                url, headers, size = resolve_video(vid, again=True)  # the address expired
                continue
            log('video %s: the source answered %d' % (vid, e.code))
            return False
    with r:
        self.send_response(206 if part else 200)
        self.send_header('Content-Type', 'application/octet-stream')  # as RiiTube
        self.send_header('Accept-Ranges', 'bytes')
        self.send_header('Content-Length', str(last - first + 1))
        if part:
            self.send_header('Content-Range', 'bytes %d-%d/%d' % (first, last, size))
        self.end_headers()
        if self.command == 'HEAD':
            return True
        try:
            sent, t0 = 0, time.time()
            while True:
                b = r.read(16384)
                if not b:
                    break
                self.wfile.write(b)
                sent += len(b)
                if FAKE_RATE:  # the test bench: as slow as YouTube
                    ahead = sent / FAKE_RATE - (time.time() - t0)
                    if ahead > 0:
                        time.sleep(ahead)
        except (BrokenPipeError, ConnectionResetError):
            log('video %s: the Wii closed after %d bytes' % (vid, sent))
    return True


Handler.send_video = _send_video


class Server(socketserver.ThreadingMixIn, http.server.HTTPServer):
    daemon_threads = True
    allow_reuse_address = True


if __name__ == '__main__':
    log('RiiTube with channels on port %d (the rest from %s)' % (PORT, RIITUBE))
    Server(('', PORT), Handler).serve_forever()
