/*
 * HLS (HTTP Live Streaming) for WiiMC (fix211)
 *
 * A TV channel in an IPTV list is an address ending in .m3u8: a text list of
 * short pieces (segments, usually MPEG-TS of 2-10 s) that the server keeps
 * renewing, the oldest pieces being deleted. MPlayer read that list once as
 * an ordinary playlist and played the pieces listed at that moment; when the
 * Wii (slower than real time) asked for a piece already deleted, the server
 * answered 404 and the video closed (user's report, DeA Kids).
 *
 * This stream gives the demuxer one continuous MPEG-TS stream:
 *  - a master list (#EXT-X-STREAM-INF: the same channel in several
 *    qualities) is resolved to the quality chosen in Settings - Online
 *    Media and Radio - Channel Quality (wii_hls_max_height, set by
 *    playback.cpp): the highest picture up to that many lines, otherwise
 *    the smallest; 0 = always the smallest (fix216);
 *  - the pieces are downloaded one after the other with MPlayer's own http
 *    stream and their bytes passed on;
 *  - a live list (no #EXT-X-ENDLIST) is read again when the pieces run out;
 *    pieces already gone are skipped instead of ending the video.
 *  - pieces encrypted with AES-128 (#EXT-X-KEY:METHOD=AES-128, e.g. Pluto
 *    TV) are decrypted while they arrive: the key (16 bytes) is downloaded
 *    once and kept until the list names another one (fix268).
 * Not handled (the opening fails, the reason is in the log): other
 * encryptions (SAMPLE-AES, DRM: KEYFORMAT other than "identity") and
 * fragmented MP4 pieces (#EXT-X-MAP).
 *
 * It answers only to http and https addresses whose path ends in .m3u8; everything
 * else goes on to the plain http stream (STREAM_UNSUPPORTED).
 * Runs in the thread that reads the stream (the cache thread while playing).
 *
 * This file is part of WiiMC; the licence is the one of MPlayer (GPL).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include "config.h"
#include "mp_msg.h"
#include "stream.h"
#include "network.h"
#include "http.h"
#include "ts_fix.h"
#include "url.h"
#include "libmpdemux/demuxer.h"
#include "osdep/timer.h"
#include "../../utils/tls.h" // AES-128 (fix268)
#include "../../main/errors.h" // WII_ERROR_LOST (docs/ERRORS.md)
#include "../../devices/netmanager.h" // a lost connection: the rule of netretry.cpp

#define HLS_MAX_TEXT      (512*1024)   // biggest list read
#define HLS_LIVE_START    3            // a live list starts this many pieces from its end
#define HLS_MAX_FAILURES  10           // pieces in a row that cannot be opened: give up
#define HLS_CIPHER_BUF    (32*1024)    // encrypted bytes decrypted at a time

// one piece of the list
typedef struct {
    char *url;
    char *key;              // address of its AES-128 key, NULL = not encrypted
    unsigned char iv[16];
    int has_iv;             // IV given in the list; otherwise its sequence number
} hls_seg_t;

extern int controlledbygui;     // mplayer.c: 2 = the file must end (B, stop, next)
extern int stop_cache_thread;   // cache2.c: the cache is being closed
extern volatile int stream_net_in_cache; // stream.c/cache2.c: we are in the cache thread's read
extern volatile int wii_stream_closing; // stream.c: the player is closing the file
extern stream_t *wii_hls_text_stream;   // stream.c: read whole, closing = end (fix270)

typedef struct {
    char *media_url;   // the list of pieces (after choosing the quality)
    hls_seg_t *segs;   // the pieces of the last reading
    int nsegs;
    long long first_seq; // sequence number of segs[0] (#EXT-X-MEDIA-SEQUENCE)
    long long next_seq;  // the piece to play next
    int target;          // #EXT-X-TARGETDURATION, seconds
    int endlist;         // the list is complete (not live)
    u64 reload_ms;       // when the list was last read (GetTimerMS)
    stream_t *cur;       // the piece being read
    int failures;        // pieces in a row that could not be opened

    // AES-128 (fix268): the key in use, and the piece being decrypted
    char *key_url;
    unsigned char key[16];
    void *aes;           // tls_aes128_new(key)
    int encrypted;       // the current piece must be decrypted
    unsigned char iv[16];
    unsigned char cbuf[HLS_CIPHER_BUF + 16]; // encrypted bytes not yet decrypted
    int clen;
    unsigned char pbuf[HLS_CIPHER_BUF + 16]; // decrypted bytes not yet given
    int ppos, plen;
    int checked;         // the first decrypted piece was checked (log)

    // Pluto TV (user 01/12): its packets made steady before MPlayer reads
    // them (ts_fix.h): whole packets in tsb, tsout of them ready to give
    ts_fix_t *fix;
    unsigned char *tsb;
    int tslen, tsout, tspos;
} hls_priv_t;

#define HLS_TS_BUF (128 * 188)

static int hls_inner = 0; // our own requests must not come back here

// 1 while a Pluto TV channel plays: video larger than 640x480 decodes only
// its key frames (vd_ffmpeg.c, ts_fix.h)
int wii_large_keyframes_only = 0;

// the highest picture wanted from a master list, in lines (playback.cpp:
// Channel Quality). 0 = the smallest. 360 by default: the Wii plays H.264
// up to about this smoothly
int wii_hls_max_height = 360;

// 1 while a channel is open: PauseAndGotoGUI() (mplayer.c) then wakes the
// connection of the piece being read, so that B goes to the menu at once
// (fix218, user's report: B on DeA Kids, black screen)
int wii_hls_active = 0;

// 1 while a live channel waits for the server's next piece (fix272): the
// player's "Buffering" stops waiting then, more data cannot come sooner
volatile int wii_hls_waiting = 0;

// stop_cache_thread counts only inside the cache thread's read: it is 1
// while the file opens (no cache yet), and checked there it made every
// list read empty: no channel opened at all (fix212, "format not
// recognised" for every channel with fix211)
static int hls_stop(void)
{
    return controlledbygui == 2 || wii_stream_closing ||
           (stream_net_in_cache && stop_cache_thread);
}

static bool hls_stop_wait(void)
{
    return hls_stop() != 0;
}

// a piece or the list could not be read: if the Wii's network or the
// internet is missing, wait for them as the network manager's rule says
// (up to 10 minutes, "Connection lost" on the screen) and count no failure:
// 1, try again now. 0: the way is there (the server's failure: counted as
// before) or the wait was given up / stopped (wii_net_gave_up says which).
// Before (user, 19/11): "Buffering" all along, the failures counted while
// the cable was out
static int hls_wait_connection(hls_priv_t *h)
{
    extern volatile int wii_stream_reconnecting; // stream.c: the player keeps drawing the wait
    extern volatile int wii_net_gave_up;         // stream.c: the message at the end (mplayer.c)
    char host[128];
    const char *p = h->media_url ? strstr(h->media_url, "://") : NULL;
    int n = 0;
    NetRetry r;
    NetRetryResult res;

    if(!p)
        return 0;
    p += 3;
    while(p[n] && p[n] != ':' && p[n] != '/' && n < (int)sizeof(host) - 1) {
        host[n] = p[n];
        n++;
    }
    host[n] = 0;
    if(NetCheckPath(host) == NET_PATH_OK)
        return 0;
    mp_msg(MSGT_NETWORK, MSGL_WARN, "hls: the connection is missing, waiting for it\n");
    NetRetryBegin(&r, host);
    wii_stream_reconnecting = 1;
    res = NetRetryWait(&r, hls_stop_wait); // back: NET_RETRY_AGAIN
    wii_stream_reconnecting = 0;
    NetRetryEnd(&r);
    if(res == NET_RETRY_NO_NETWORK)
        wii_net_gave_up = res;
    return res == NET_RETRY_AGAIN;
}

// an http stream of MPlayer, freed completely (free_stream leaves the
// connection data: one leak per piece would add up over hours of TV)
static void hls_close_http(stream_t *s)
{
    if(!s)
        return;
    streaming_ctrl_t *sc = s->streaming_ctrl;
    s->streaming_ctrl = NULL;
    {
        // the socket number is freed now and may be reused by another
        // connection (SMB...): nobody must wake it any more (fix218)
        extern volatile int stream_net_active_fd;
        if(stream_net_active_fd == s->fd)
            stream_net_active_fd = -1;
    }
    free_stream(s);
    if(sc) {
        if(sc->data) {
            http_free((HTTP_header_t *)sc->data);
            sc->data = NULL;
        }
        streaming_ctrl_free(sc);
    }
}

static stream_t *hls_open_http(const char *url)
{
    int fmt = 0;
    hls_inner++;
    stream_t *s = open_stream_full(url, STREAM_READ, NULL, &fmt);
    hls_inner--;
    return s;
}

// reads a whole list; *final gets the address after redirects (to resolve
// the relative addresses inside it). NULL on failure.
static char *hls_fetch_text(const char *url, char **final)
{
    stream_t *s = hls_open_http(url);
    if(!s)
        return NULL;

    int size = 0, cap = 16384;
    char *text = malloc(cap + 1);
    wii_hls_text_stream = s;
    while(text && !hls_stop()) {
        if(size == cap) {
            if(cap >= HLS_MAX_TEXT)
                break;
            char *t = realloc(text, cap * 2 + 1);
            if(!t) { free(text); text = NULL; break; }
            text = t;
            cap *= 2;
        }
        int n = stream_read(s, text + size, cap - size);
        if(n <= 0)
            break;
        size += n;
    }
    wii_hls_text_stream = NULL;
    if(text)
        text[size] = 0;

    if(final) {
        const char *u = url;
        if(s->streaming_ctrl && s->streaming_ctrl->url && s->streaming_ctrl->url->url)
            u = s->streaming_ctrl->url->url;
        *final = strdup(u);
    }
    hls_close_http(s);
    return text;
}

// an address inside a list, made absolute from the list's own address
static char *hls_resolve(const char *base, const char *ref)
{
    if(strstr(ref, "://"))
        return strdup(ref);

    const char *host = strstr(base, "://");
    if(!host)
        return strdup(ref);
    host += 3;

    int keep;
    if(ref[0] == '/') {
        const char *slash = strchr(host, '/');
        keep = slash ? (int)(slash - base) : (int)strlen(base);
    } else {
        int len = strcspn(base, "?#");
        while(len > 0 && base[len-1] != '/')
            len--;
        keep = len;
        if(keep <= (int)(host - base)) { // "http://host" with no path
            keep = strlen(base);
            char *r = malloc(keep + strlen(ref) + 2);
            if(r) sprintf(r, "%s/%s", base, ref);
            return r;
        }
    }
    char *r = malloc(keep + strlen(ref) + 1);
    if(r) {
        memcpy(r, base, keep);
        strcpy(r + keep, ref);
    }
    return r;
}

// next line of a list (handles \r\n); NULL at the end. Changes the text.
static char *hls_line(char **p)
{
    char *s = *p;
    if(!s || !*s)
        return NULL;
    char *e = strchr(s, '\n');
    if(e) { *e = 0; *p = e + 1; } else *p = s + strlen(s);
    int n = strlen(s);
    while(n > 0 && (s[n-1] == '\r' || s[n-1] == ' ' || s[n-1] == '\t'))
        s[--n] = 0;
    while(*s == ' ' || *s == '\t')
        s++;
    return s;
}

// master list: the address of the quality chosen for the Wii, or NULL if
// the text is not a master list
static char *hls_pick_variant(char *text, const char *base)
{
    char *p = text, *l;
    int pending = 0, height = 0, audio_only = 0, hevc = 0;
    long bw = 0;
    char *best = NULL;
    int best_h = -1, best_score = -1;
    long best_bw = 0;

    while((l = hls_line(&p)) != NULL) {
        if(strncmp(l, "#EXT-X-STREAM-INF:", 18) == 0) {
            pending = 1;
            height = 0; bw = 0; audio_only = 0; hevc = 0;
            char *a = strstr(l, "BANDWIDTH=");
            if(a) bw = atol(a + 10);
            a = strstr(l, "RESOLUTION=");
            if(a) { char *x = strchr(a, 'x'); if(x) height = atoi(x + 1); }
            a = strstr(l, "CODECS=\"");
            if(a) {
                char codecs[128];
                snprintf(codecs, sizeof(codecs), "%s", a + 8);
                char *q = strchr(codecs, '"'); if(q) *q = 0;
                if(!strstr(codecs, "avc") && !strstr(codecs, "hvc") && !strstr(codecs, "hev") &&
                   !strstr(codecs, "mp4v") && height == 0)
                    audio_only = 1;
                if(strstr(codecs, "hvc") || strstr(codecs, "hev"))
                    hevc = 1; // HEVC: the Wii cannot decode it in time
            }
            continue;
        }
        if(!pending || l[0] == 0 || l[0] == '#')
            continue;
        pending = 0;

        // score: 3 picture up to the height wanted, 2 bigger picture, 1 no
        // size given, 0 sound only or HEVC. With 0 wanted every picture is
        // "bigger": the smallest wins
        int maxh = wii_hls_max_height;
        int score = (audio_only || hevc) ? 0 : height == 0 ? 1 : height <= maxh ? 3 : 2;
        int better = 0;
        if(score > best_score)
            better = 1;
        else if(score == best_score) {
            if(score == 3) better = height > best_h || (height == best_h && bw < best_bw);
            else if(score == 2) better = height < best_h || (height == best_h && bw < best_bw);
            // no sizes given: the lightest stream, unless "Highest" was chosen
            else if(maxh >= 100000) better = bw > best_bw;
            else better = bw > 0 && (best_bw == 0 || bw < best_bw);
        }
        if(better) {
            free(best);
            best = hls_resolve(base, l);
            best_score = score; best_h = height; best_bw = bw;
        }
    }
    if(best)
        mp_msg(MSGT_NETWORK, MSGL_INFO, "hls: quality %d lines, %ld bit/s: %s\n", best_h, best_bw, best);
    return best;
}

// value of NAME=... in an #EXT-X-KEY line (quotes removed); "" if absent
static void hls_attr(const char *l, const char *name, char *out, int size)
{
    out[0] = 0;
    char pat[32];
    snprintf(pat, sizeof(pat), "%s=", name);
    const char *a = l;
    while((a = strstr(a, pat)) != NULL) {
        if(a == l || a[-1] == ':' || a[-1] == ',')
            break;
        a++;
    }
    if(!a)
        return;
    a += strlen(pat);
    int o = 0;
    if(*a == '"') {
        a++;
        while(*a && *a != '"' && o < size - 1) out[o++] = *a++;
    } else {
        while(*a && *a != ',' && o < size - 1) out[o++] = *a++;
    }
    out[o] = 0;
}

// an #EXT-X-KEY line: *key = absolute address of an AES-128 key (NULL for
// METHOD=NONE). -1 if the pieces are encrypted in a way not supported
static int hls_parse_key(const char *l, const char *base, char **key, unsigned char iv[16], int *has_iv)
{
    char method[32], uri[1024], ivs[64], format[64];
    hls_attr(l, "METHOD", method, sizeof(method));
    hls_attr(l, "URI", uri, sizeof(uri));
    hls_attr(l, "IV", ivs, sizeof(ivs));
    hls_attr(l, "KEYFORMAT", format, sizeof(format));

    if(strcasecmp(method, "NONE") == 0 || method[0] == 0)
        return 0;
    if(strcasecmp(method, "AES-128") != 0 || !uri[0] ||
       (format[0] && strcasecmp(format, "identity") != 0)) {
        mp_msg(MSGT_NETWORK, MSGL_ERR, "hls: pieces encrypted with %s%s%s, not supported\n",
               method, format[0] ? ", key format " : "", format);
        return -1;
    }
    *key = hls_resolve(base, uri);
    if(ivs[0] == '0' && (ivs[1] == 'x' || ivs[1] == 'X')) {
        // 0x + 32 hex digits; fewer digits are the low end of the number
        const char *hx = ivs + 2;
        int n = strlen(hx);
        memset(iv, 0, 16);
        for(int i = 0; i < n && i < 32; i++) {
            char c = hx[n - 1 - i];
            int v = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 :
                    (c >= 'A' && c <= 'F') ? c - 'A' + 10 : 0;
            iv[15 - i/2] |= (i & 1) ? v << 4 : v;
        }
        *has_iv = 1;
    }
    return 0;
}

// the 16 bytes of a key. 1 ok
static int hls_fetch_key(const char *url, unsigned char key[16])
{
    stream_t *s = hls_open_http(url);
    if(!s)
        return 0;
    int got = 0;
    wii_hls_text_stream = s;
    while(got < 16 && !hls_stop()) {
        int n = stream_read(s, (char *)key + got, 16 - got);
        if(n <= 0)
            break;
        got += n;
    }
    wii_hls_text_stream = NULL;
    hls_close_http(s);
    return got == 16;
}

// gets ready to decrypt piece g (sequence number seq). 1 ok
static int hls_start_decrypt(hls_priv_t *h, hls_seg_t *g, long long seq)
{
    h->encrypted = 0;
    h->clen = h->ppos = h->plen = 0;
    if(!g->key)
        return 1;

    if(!h->aes || !h->key_url || strcmp(h->key_url, g->key) != 0) {
        tls_aes128_free(h->aes);
        h->aes = NULL;
        free(h->key_url);
        h->key_url = NULL;
        mp_msg(MSGT_NETWORK, MSGL_INFO, "hls: reading the key %s\n", g->key);
        if(!hls_fetch_key(g->key, h->key)) {
            mp_msg(MSGT_NETWORK, MSGL_WARN, "hls: key %s could not be read\n", g->key);
            return 0;
        }
        h->aes = tls_aes128_new(h->key);
        if(!h->aes)
            return 0;
        h->key_url = strdup(g->key);
        mp_msg(MSGT_NETWORK, MSGL_INFO, "hls: pieces encrypted with AES-128, key read\n");
    }

    if(g->has_iv)
        memcpy(h->iv, g->iv, 16);
    else { // the sequence number, big-endian, as the HLS rules say
        memset(h->iv, 0, 16);
        for(int i = 0; i < 8; i++)
            h->iv[15 - i] = (unsigned char)(seq >> (8 * i));
    }
    h->encrypted = 1;
    return 1;
}

// reads and decrypts some of the current piece into pbuf. The last 16
// bytes are kept until the piece ends, to take away the padding.
// 1 bytes ready (or more to read), 0 the piece is over
static int hls_decrypt_more(hls_priv_t *h)
{
    int n = stream_read(h->cur, (char *)h->cbuf + h->clen, HLS_CIPHER_BUF - h->clen);
    if(n > 0) {
        h->clen += n;
        int take = ((h->clen - 16) / 16) * 16; // keep the last block
        if(take > 0) {
            tls_aes128_cbc_decrypt(h->aes, h->iv, h->cbuf, h->pbuf, take);
            memmove(h->cbuf, h->cbuf + take, h->clen - take);
            h->clen -= take;
            h->ppos = 0;
            h->plen = take;
            if(!h->checked) {
                // an MPEG-TS piece starts with 0x47: otherwise key or IV are wrong
                h->checked = 1;
                mp_msg(MSGT_NETWORK, MSGL_INFO, "hls: first decrypted bytes %02x %02x %02x %02x (%s)\n",
                       h->pbuf[0], h->pbuf[1], h->pbuf[2], h->pbuf[3],
                       h->pbuf[0] == 0x47 ? "MPEG-TS, key right" : "not MPEG-TS");
            }
        }
        return 1;
    }

    // the end of the piece: the rest, without the padding (PKCS#7)
    int take = h->clen & ~15;
    if(h->clen & 15)
        mp_msg(MSGT_NETWORK, MSGL_WARN, "hls: encrypted piece of a wrong length, end dropped\n");
    h->ppos = h->plen = 0;
    if(take > 0) {
        tls_aes128_cbc_decrypt(h->aes, h->iv, h->cbuf, h->pbuf, take);
        int pad = h->pbuf[take - 1];
        if(pad >= 1 && pad <= 16)
            take -= pad;
        h->plen = take;
    }
    h->clen = 0;
    h->encrypted = 0; // nothing more to read from this piece
    return 0;
}

static void hls_free_segs(hls_priv_t *h)
{
    for(int i = 0; i < h->nsegs; i++) {
        free(h->segs[i].url);
        free(h->segs[i].key);
    }
    free(h->segs);
    h->segs = NULL;
    h->nsegs = 0;
}

// the pieces of a list already read (base: its address, for relative
// pieces). 1 ok, -1 not playable here. Changes the text.
static int hls_parse_media(hls_priv_t *h, char *text, const char *base)
{
    hls_free_segs(h);
    h->first_seq = 0;
    h->endlist = 0;
    int cap = 0, ret = 1, pending = 0;
    char *key = NULL;            // the key in force for the next pieces
    unsigned char iv[16];
    int has_iv = 0;
    char *p = text, *l;
    while((l = hls_line(&p)) != NULL) {
        if(strncmp(l, "#EXT-X-TARGETDURATION:", 22) == 0)
            h->target = atoi(l + 22);
        else if(strncmp(l, "#EXT-X-MEDIA-SEQUENCE:", 22) == 0)
            h->first_seq = atoll(l + 22);
        else if(strncmp(l, "#EXT-X-ENDLIST", 14) == 0)
            h->endlist = 1;
        else if(strncmp(l, "#EXT-X-KEY:", 11) == 0) {
            free(key);
            key = NULL;
            has_iv = 0;
            if(hls_parse_key(l, base, &key, iv, &has_iv) < 0)
                ret = -1;
        }
        else if(strncmp(l, "#EXT-X-MAP:", 11) == 0) {
            mp_msg(MSGT_NETWORK, MSGL_ERR, "hls: fragmented MP4 pieces, not supported\n");
            ret = -1;
        }
        else if(strncmp(l, "#EXTINF:", 8) == 0)
            pending = 1;
        else if(pending && l[0] && l[0] != '#') {
            pending = 0;
            if(h->nsegs == cap) {
                cap = cap ? cap * 2 : 16;
                hls_seg_t *t = realloc(h->segs, cap * sizeof(hls_seg_t));
                if(!t) break;
                h->segs = t;
            }
            char *u = hls_resolve(base, l);
            if(u) {
                hls_seg_t *g = &h->segs[h->nsegs++];
                g->url = u;
                g->key = key ? strdup(key) : NULL;
                g->has_iv = has_iv;
                memcpy(g->iv, iv, 16);
            }
        }
    }
    free(key);
    if(h->target <= 0)
        h->target = 6;
    h->reload_ms = GetTimerMS();
    return ret;
}

// reads the list of pieces again. 1 ok, 0 failed, -1 not playable here
static int hls_load_media(hls_priv_t *h)
{
    char *final = NULL;
    char *text = hls_fetch_text(h->media_url, &final);
    int r = 0;
    if(text && strncmp(text, "#EXTM3U", 7) == 0)
        r = hls_parse_media(h, text, final ? final : h->media_url);
    free(text);
    free(final);
    return r;
}

// the next piece, opened. 1 ok, 0 nothing more (end of a complete list or
// stop)
static int hls_open_next(hls_priv_t *h)
{
    while(!hls_stop()) {
        long long idx = h->next_seq - h->first_seq;

        if(idx < 0) {
            // we fell behind: those pieces are gone from the server
            mp_msg(MSGT_NETWORK, MSGL_WARN, "hls: %lld pieces already gone, skipped\n", -idx);
            h->next_seq = h->first_seq;
            idx = 0;
        }

        if(idx < h->nsegs) {
            hls_seg_t *g = &h->segs[idx];
            const char *url = g->url;
            long long seq = h->next_seq;
            h->next_seq++;
            h->cur = NULL;
            if(hls_start_decrypt(h, g, seq))
                h->cur = hls_open_http(url);
            if(h->cur) {
                h->failures = 0;
                return 1;
            }
            if(hls_wait_connection(h)) {
                h->next_seq--; // the same piece again, the network is back
                continue;
            }
            mp_msg(MSGT_NETWORK, MSGL_WARN, "hls: piece %s could not be opened, next\n", url);
            if(++h->failures >= HLS_MAX_FAILURES)
                return 0;
            continue;
        }

        if(h->endlist)
            return 0;

        // live: wait for new pieces (half a piece's length between readings,
        // as the HLS rules ask), then read the list again
        u64 wait = h->target * 500;
        wii_hls_waiting = 1;
        while(!hls_stop() && GetTimerMS() - h->reload_ms < wait)
            usleep(100000);
        if(hls_stop()) {
            wii_hls_waiting = 0;
            return 0;
        }
        int r = hls_load_media(h);
        wii_hls_waiting = 0;
        if(r <= 0 && hls_wait_connection(h))
            continue; // the list again, the network is back
        if(r < 0)
            return 0;
        if(r == 0 && ++h->failures >= HLS_MAX_FAILURES)
            return 0;
    }
    return 0;
}

static int hls_fill_raw(stream_t *s, char *buffer, int max_len)
{
    hls_priv_t *h = s->priv;
    while(!hls_stop()) {
        // decrypted bytes waiting (also after the end of their piece)
        if(h->ppos < h->plen) {
            int n = h->plen - h->ppos;
            if(n > max_len) n = max_len;
            memcpy(buffer, h->pbuf + h->ppos, n);
            h->ppos += n;
            return n;
        }
        if(h->cur && h->encrypted) {
            if(hls_decrypt_more(h))
                continue;
            hls_close_http(h->cur); // piece over; its last bytes are in pbuf
            h->cur = NULL;
            continue;
        }
        if(h->cur) {
            int n = stream_read(h->cur, buffer, max_len);
            if(n > 0)
                return n;
            hls_close_http(h->cur);
            h->cur = NULL;
        }
        if(!hls_open_next(h)) {
            if(stream_net_in_cache && stop_cache_thread && !wii_stream_closing && controlledbygui != 2)
                return 0; // only a pause (B to the menu): not the end, go on later
            // a live channel never ends by itself: if it was not stopped by
            // the user, the server stopped giving pieces or lists. Said to
            // the user (fix217: Boing Plus closed without a word)
            extern volatile int wii_net_gave_up;
            if(!h->endlist && !hls_stop() && !wii_net_gave_up) { // given up for the network: its own message
                extern int wii_error;
                mp_msg(MSGT_NETWORK, MSGL_ERR, "hls: the channel stopped sending\n");
                wii_error = WII_ERROR_LOST; // main/errors.h
            }
            break;
        }
    }
    if(stream_net_in_cache && stop_cache_thread && !wii_stream_closing && controlledbygui != 2)
        return 0; // paused: the cache thread is asked to rest, the channel goes on later
    s->eof = 1;
    return 0;
}

// Pluto TV: the bytes of the pieces gathered in whole packets of 188
// bytes, rewritten by ts_fix, then given
static int hls_fill_buffer(stream_t *s, char *buffer, int max_len)
{
    hls_priv_t *h = s->priv;
    if(!h->fix)
        return hls_fill_raw(s, buffer, max_len);
    for(;;) {
        if(h->tspos < h->tsout) {
            int n = h->tsout - h->tspos;
            if(n > max_len) n = max_len;
            memcpy(buffer, h->tsb + h->tspos, n);
            h->tspos += n;
            return n;
        }
        // all given: the bytes of a packet not yet whole go to the start
        int left = h->tslen - h->tsout;
        if(left > 0 && h->tsout > 0)
            memmove(h->tsb, h->tsb + h->tsout, left);
        h->tslen = left;
        h->tsout = h->tspos = 0;

        int n = hls_fill_raw(s, (char *)h->tsb + h->tslen, HLS_TS_BUF - h->tslen);
        if(n <= 0)
            return n; // end, or a pause (see hls_fill_raw)
        h->tslen += n;

        int st = 0; // a packet starts with 0x47
        while(st < h->tslen && h->tsb[st] != 0x47)
            st++;
        if(st > 0) {
            memmove(h->tsb, h->tsb + st, h->tslen - st);
            h->tslen -= st;
        }
        int whole = h->tslen / 188 * 188;
        int kept = ts_fix_packets(h->fix, h->tsb, whole);
        if(h->tslen > whole)
            memmove(h->tsb + kept, h->tsb + whole, h->tslen - whole);
        h->tslen = kept + (h->tslen - whole);
        h->tsout = kept;
    }
}

static void hls_close(stream_t *s)
{
    hls_priv_t *h = s->priv;
    wii_hls_active = 0;
    wii_hls_waiting = 0;
    if(!h)
        return;
    hls_close_http(h->cur);
    hls_free_segs(h);
    free(h->media_url);
    ts_fix_free(h->fix);
    wii_large_keyframes_only = 0;
    free(h->tsb);
    tls_aes128_free(h->aes);
    free(h->key_url);
    free(h);
    s->priv = NULL;
}

// an http or https address whose path (before ? or #) ends in .m3u8
static int hls_is_m3u8(const char *url)
{
    if(strncasecmp(url, "http://", 7) != 0 && strncasecmp(url, "https://", 8) != 0)
        return 0;
    int len = strcspn(url, "?#");
    return len > 5 && strncasecmp(url + len - 5, ".m3u8", 5) == 0;
}

static int hls_open(stream_t *stream, int mode, void *opts, int *file_format)
{
    if(hls_inner || mode != STREAM_READ || !hls_is_m3u8(stream->url))
        return STREAM_UNSUPPORTED;

    char *final = NULL;
    char *text = hls_fetch_text(stream->url, &final);
    if(!text) {
        free(final);
        return STREAM_ERROR; // the server did not give the list (error shown as usual)
    }
    if(strncmp(text, "#EXTM3U", 7) != 0) {
        free(text); free(final);
        return STREAM_UNSUPPORTED; // not an HLS list after all: plain http
    }

    hls_priv_t *h = calloc(1, sizeof(hls_priv_t));
    if(!h) { free(text); free(final); return STREAM_ERROR; }

    int ok;
    if(strstr(text, "#EXT-X-STREAM-INF")) {
        // a master list: the chosen quality's own list is read next
        h->media_url = hls_pick_variant(text, final ? final : stream->url);
        ok = h->media_url && hls_load_media(h) == 1;
    } else {
        // already the list of pieces: no second request
        h->media_url = strdup(final ? final : stream->url);
        ok = h->media_url && hls_parse_media(h, text, h->media_url) == 1;
    }
    free(text);
    free(final);

    if(!ok || h->nsegs == 0) {
        mp_msg(MSGT_NETWORK, MSGL_ERR, "hls: no playable pieces in %s\n", stream->url);
        hls_close_http(h->cur);
        hls_free_segs(h);
        free(h->media_url);
        free(h);
        return STREAM_ERROR;
    }

    // a live channel starts a few pieces before its end (as the HLS rules
    // ask: closer to the end it would run out at once); a complete list
    // from the start
    int start = h->endlist ? 0 : h->nsegs - HLS_LIVE_START;
    if(start < 0) start = 0;
    h->next_seq = h->first_seq + start;
    mp_msg(MSGT_NETWORK, MSGL_INFO, "hls: %d pieces of %d s, %s, starting at %d\n",
           h->nsegs, h->target, h->endlist ? "complete" : "live", start);

    // Pluto TV: tracks, times and adverts made steady (ts_fix.h, user 01/12);
    // only for it, the other channels as they are
    if(strstr(stream->url, "pluto") || strstr(stream->url, "jmp2.uk/plu-")) {
        h->tsb = malloc(HLS_TS_BUF);
        h->fix = h->tsb ? ts_fix_new() : NULL;
        if(!h->fix) { free(h->tsb); h->tsb = NULL; }
        else {
            wii_large_keyframes_only = 1;
            mp_msg(MSGT_NETWORK, MSGL_INFO, "hls: Pluto TV: tracks, times and adverts made steady (ts_fix)\n");
        }
    }

    stream->priv = h;
    wii_hls_active = 1;
    stream->type = STREAMTYPE_STREAM;
    stream->flags &= ~MP_STREAM_SEEK;
    stream->seek = NULL;
    stream->end_pos = 0;
    stream->fill_buffer = hls_fill_buffer;
    stream->close = hls_close;
    *file_format = DEMUXER_TYPE_MPEG_TS;
    return STREAM_OK;
}

const stream_info_t stream_info_hls = {
    "HTTP Live Streaming",
    "hls",
    "WiiMC",
    "TV channels: .m3u8 lists of MPEG-TS pieces, read again while live",
    hls_open,
    {"http", "https", NULL},
    NULL,
    0
};
