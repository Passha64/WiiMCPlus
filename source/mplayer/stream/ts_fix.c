/*
 * ts_fix.c - WiiMC+: the MPEG-TS of Pluto TV made steady for MPlayer
 * (what and why: ts_fix.h). Used by stream_hls.c for Pluto TV only.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "mp_msg.h"
#include "libmpdemux/mpeg_hdr.h"
#include "ts_fix.h"

#define TS_SIZE   188
#define OUT_PMT   0x1000
#define OUT_VIDEO 0x0100
#define OUT_AUDIO 0x0101
#define TIME_MASK 0x1FFFFFFFFLL     // 33 bits, 90 kHz

struct ts_fix {
    int pmt_in, vid_in, aud_in;     // the numbers in the stream now (-1 unknown)
    int64_t offset;                 // added to every time (90 kHz)
    int64_t last_raw;               // the last time read, as it came
    int64_t last_out;               // the latest time given
    int have_last;
    int w, h, big;                  // the video now; big: only key frames
    unsigned char cc[3];            // continuity counters: table, video, sound
};

ts_fix_t *ts_fix_new(void)
{
    ts_fix_t *f = calloc(1, sizeof(ts_fix_t));
    if (f)
        f->pmt_in = f->vid_in = f->aud_in = -1;
    return f;
}

void ts_fix_free(ts_fix_t *f)
{
    free(f);
}

// MPEG-2 CRC32 of the tables
static uint32_t crc32_mpeg(const uint8_t *d, int n)
{
    uint32_t c = 0xFFFFFFFF;
    while (n--) {
        c ^= (uint32_t)*d++ << 24;
        for (int i = 0; i < 8; i++)
            c = (c & 0x80000000) ? (c << 1) ^ 0x04C11DB7 : c << 1;
    }
    return c;
}

static void put_crc(uint8_t *sec, int len_before_crc)
{
    uint32_t c = crc32_mpeg(sec, len_before_crc);
    sec[len_before_crc]     = c >> 24;
    sec[len_before_crc + 1] = c >> 16;
    sec[len_before_crc + 2] = c >> 8;
    sec[len_before_crc + 3] = c;
}

// a time of the stream (PTS, DTS or PCR base) on the one timeline. detect:
// a jump back, or ahead by more than 10 s, starts from the latest time given
static int64_t map_time(ts_fix_t *f, int64_t raw, int detect)
{
    if (detect) {
        if (f->have_last) {
            int64_t d = raw - f->last_raw;
            if (d < -90000 || d > 10 * 90000) {
                int64_t was = f->offset;
                f->offset = f->last_out + 3000 - raw; // one frame after
                mp_msg(MSGT_NETWORK, MSGL_INFO, "ts_fix: the times jumped (%.2f -> %.2f s): they go on from %.2f s (offset %+.2f -> %+.2f s)\n",
                       f->last_raw / 90000.0, raw / 90000.0, (f->last_out + 3000) / 90000.0, was / 90000.0, f->offset / 90000.0);
            }
        }
        f->last_raw = raw;
        f->have_last = 1;
    }
    int64_t out = raw + f->offset;
    if (out < 0)
        out = 0;
    if (detect && out > f->last_out)
        f->last_out = out;
    return out & TIME_MASK;
}

static int64_t get_ts(const uint8_t *p)
{
    return ((int64_t)(p[0] & 0x0E) << 29) | (p[1] << 22) | ((p[2] & 0xFE) << 14) | (p[3] << 7) | (p[4] >> 1);
}

static void set_ts(uint8_t *p, int64_t t)
{
    p[0] = (p[0] & 0xF0) | ((t >> 29) & 0x0E) | 1;
    p[1] = t >> 22;
    p[2] = ((t >> 14) & 0xFE) | 1;
    p[3] = t >> 7;
    p[4] = ((t << 1) & 0xFE) | 1;
}

static void fix_pat(ts_fix_t *f, uint8_t *pl, int n)
{
    if (n < 1) return;
    uint8_t *s = pl + 1 + pl[0];             // after the pointer field
    if (s + 8 > pl + n || s[0] != 0x00) return;
    int len = ((s[1] & 0x0F) << 8) | s[2];
    if (len < 9 || s + 3 + len > pl + n) return;
    for (uint8_t *e = s + 8; e + 4 <= s + 3 + len - 4; e += 4) {
        int prog = (e[0] << 8) | e[1];
        if (prog == 0) continue;
        int pid = ((e[2] & 0x1F) << 8) | e[3];
        if (pid != f->pmt_in)
            mp_msg(MSGT_NETWORK, MSGL_INFO, "ts_fix: the table of the tracks on 0x%x (was 0x%x)\n", pid, f->pmt_in);
        f->pmt_in = pid;
        e[2] = (e[2] & 0xE0) | (OUT_PMT >> 8);
        e[3] = OUT_PMT & 0xFF;
        break;                               // one programme
    }
    put_crc(s, 3 + len - 4);
}

static int is_video_type(int t) { return t == 0x1b || t == 0x02 || t == 0x10 || t == 0x01; }
static int is_audio_type(int t) { return t == 0x0f || t == 0x03 || t == 0x04 || t == 0x11 || t == 0x81; }

static void fix_pmt(ts_fix_t *f, uint8_t *pl, int n)
{
    if (n < 1) return;
    uint8_t *s = pl + 1 + pl[0];
    if (s + 12 > pl + n || s[0] != 0x02) return;
    int len = ((s[1] & 0x0F) << 8) | s[2];
    if (len < 13 || s + 3 + len > pl + n) return;
    int pcr = ((s[8] & 0x1F) << 8) | s[9];
    int pil = ((s[10] & 0x0F) << 8) | s[11];
    int vid = -1, aud = -1;
    uint8_t *end = s + 3 + len - 4;
    for (uint8_t *e = s + 12 + pil; e + 5 <= end; ) {
        int type = e[0];
        int pid = ((e[1] & 0x1F) << 8) | e[2];
        int eil = ((e[3] & 0x0F) << 8) | e[4];
        int out = -1;
        if (vid < 0 && is_video_type(type)) { vid = pid; out = OUT_VIDEO; }
        else if (aud < 0 && is_audio_type(type)) { aud = pid; out = OUT_AUDIO; }
        else out = 0x1F00 | (type & 0xFF); // another track: unused, its packets dropped
        e[1] = (e[1] & 0xE0) | (out >> 8);
        e[2] = out & 0xFF;
        e += 5 + eil;
    }
    if (vid != f->vid_in || aud != f->aud_in)
        mp_msg(MSGT_NETWORK, MSGL_INFO, "ts_fix: tracks video 0x%x, sound 0x%x (were 0x%x, 0x%x): given as 0x%x, 0x%x\n",
               vid, aud, f->vid_in, f->aud_in, OUT_VIDEO, OUT_AUDIO);
    f->vid_in = vid;
    f->aud_in = aud;
    int pcr_out = pcr == vid ? OUT_VIDEO : pcr == aud ? OUT_AUDIO : OUT_VIDEO;
    s[8] = (s[8] & 0xE0) | (pcr_out >> 8);
    s[9] = pcr_out & 0xFF;
    put_crc(s, 3 + len - 4);
}

// the PES header at the start of a payload: its times on the one timeline.
// Returns the offset of its data in the payload (0: not a PES)
static int fix_pes(ts_fix_t *f, uint8_t *pl, int n)
{
    if (n < 9 || pl[0] || pl[1] || pl[2] != 1)
        return 0;
    int flags = pl[7], hl = pl[8];
    if (9 + hl > n)
        return 0;
    if ((flags & 0x80) && hl >= 5) {
        int64_t pts = get_ts(pl + 9);
        set_ts(pl + 9, map_time(f, pts, 1));
        if ((flags & 0x40) && hl >= 10) {
            int64_t dts = get_ts(pl + 14);
            int64_t o = dts + f->offset;   // the offset of its PTS (also when it just changed)
            set_ts(pl + 14, (o < 0 ? 0 : o) & TIME_MASK);
        }
    }
    return 9 + hl;
}

// the start of a video frame: key frame (IDR or with its SPS) and the size
static int video_frame_start(ts_fix_t *f, const uint8_t *es, int n)
{
    int key = 0;
    for (int i = 0; i + 4 < n; i++) {
        if (es[i] || es[i + 1] || es[i + 2] != 1)
            continue;
        int nal = es[i + 3] & 0x1F;
        if (nal == 5)
            key = 1;
        else if (nal == 7) {
            key = 1;
            mp_mpeg_header_t hdr;
            memset(&hdr, 0, sizeof(hdr));
            h264_parse_sps(&hdr, es + i + 4, n - i - 4);
            int w = hdr.display_picture_width, h = hdr.display_picture_height;
            if (w > 0 && h > 0 && (w != f->w || h != f->h)) {
                f->w = w;
                f->h = h;
                f->big = w * h > 640 * 480;
                mp_msg(MSGT_NETWORK, MSGL_INFO, "ts_fix: video %dx%d: %s\n", w, h,
                       f->big ? "too large for the Wii, only its key frames decoded" : "all its frames");
            }
        }
    }
    return key;
}

static int fix_packet(ts_fix_t *f, uint8_t *p)
{
    int pid = ((p[1] & 0x1F) << 8) | p[2];
    int pusi = p[1] & 0x40;
    int afc = (p[3] >> 4) & 3;
    int out, slot;

    if (pid == 0) { out = 0; slot = -1; }
    else if (pid == f->pmt_in) { out = OUT_PMT; slot = 0; }
    else if (pid == f->vid_in && pid >= 0) { out = OUT_VIDEO; slot = 1; }
    else if (pid == f->aud_in && pid >= 0) { out = OUT_AUDIO; slot = 2; }
    else return 0; // another track, padding, or before the table: dropped

    int pos = 4;
    if (afc & 2) {
        int al = p[4];
        if (al > 0 && (p[5] & 0x10) && al >= 7) {   // PCR
            int64_t base = ((int64_t)p[6] << 25) | (p[7] << 17) | (p[8] << 9) | (p[9] << 1) | (p[10] >> 7);
            base = map_time(f, base, 1);
            p[6] = base >> 25;
            p[7] = base >> 17;
            p[8] = base >> 9;
            p[9] = base >> 1;
            p[10] = (p[10] & 0x7F) | ((base & 1) << 7);
        }
        pos = 5 + al;
    }
    uint8_t *pl = p + pos;
    int n = TS_SIZE - pos;
    if (n < 0) n = 0;

    if (out == 0 && pusi && (afc & 1))
        fix_pat(f, pl, n);
    else if (out == OUT_PMT && pusi && (afc & 1))
        fix_pmt(f, pl, n);
    else if ((out == OUT_VIDEO || out == OUT_AUDIO) && pusi && (afc & 1)) {
        int d = fix_pes(f, pl, n);
        if (out == OUT_VIDEO && d)
            video_frame_start(f, pl + d, n - d); // the size, for the log
    }

    p[1] = (p[1] & 0xE0) | (out >> 8);
    p[2] = out & 0xFF;
    if (slot >= 0) {
        // continuity on the numbers given: tracks joined and packets dropped
        if (afc & 1)
            f->cc[slot] = (f->cc[slot] + 1) & 0x0F;
        p[3] = (p[3] & 0xF0) | f->cc[slot];
    }
    return 1;
}

int ts_fix_packets(ts_fix_t *f, uint8_t *buf, int n)
{
    int w = 0;
    for (int r = 0; r + TS_SIZE <= n; r += TS_SIZE) {
        if (buf[r] != 0x47)
            continue;
        if (fix_packet(f, buf + r)) {
            if (w != r)
                memmove(buf + w, buf + r, TS_SIZE);
            w += TS_SIZE;
        }
    }
    return w;
}
