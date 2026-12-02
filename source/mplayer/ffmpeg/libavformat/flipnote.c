/*
 * Flipnote demuxers for the FFmpeg of WiiMC+: Flipnote Studio (.ppm, DSi) and
 * Flipnote Studio 3D (.kwz, 3DS). The frames are decoded here with quatric's
 * decoders (flipnote_ppm_dec.c, flipnote_kwz_dec.c, MIT) and given as raw
 * pictures (BGR24), the sound (all tracks already mixed) as 16-bit PCM.
 * The frames depend on the ones before: a seek goes back to the first and
 * decodes up to the one asked. Repeating at the end is the player's
 * (docs/NINTENDO-FORMATS.md).
 * Each frame is given more times, so that at least FLIPNOTE_MIN_FPS come in a
 * second: the player draws the screen (and the pointer, the bar) only when a
 * frame comes, and a Flipnote can go at 12 frames a second or one every 5 s
 * (user 02/12: the pointer was slow).
 * Repeat (setting Flipnote = Loop, ff_flipnote_loop): done here, the
 * stream never ends and goes from the last frame to the first with no stop
 * (MPlayer's own repeat stopped ~0.4 s at each turn, user 02/12). The times
 * keep growing; the player shows them within the turn (ff_flipnote_loop_length,
 * mplayer.c).
 *
 * This file is part of FFmpeg (LGPL 2.1 or later).
 */

#include <math.h>
#include "libavutil/intreadwrite.h"
#include "avformat.h"
#include "internal.h"
#include "flipnote_src.h"

#define FLIPNOTE_MAX_SIZE (16 << 20)
#define FLIPNOTE_MIN_FPS  24

int    ff_flipnote_loop = 0;          // set by the player before a file opens
double ff_flipnote_loop_length = 0;   // > 0: the open note repeats, seconds of one turn

typedef struct FlipnoteContext {
    RgbSource src;
    int       opened;
    int       frame;        // the next frame given (each frame of the note given `repeat` times)
    int       repeat;
    uint8_t  *picture;      // the last frame of the note decoded (BGR), and which one
    int64_t   picture_frame;  // the frame counted from the start of the first turn
    int       loop;
    int64_t   turn_samples;   // the sound of one turn
    int64_t   audio_pos;    // samples given
    int64_t   audio_end;    // samples up to the end of the frame just given
    int       video_index, audio_index;
    void    (*rewind)(RgbSource *s);
} FlipnoteContext;

static int ppm_probe(AVProbeData *p)
{
    return p->buf_size >= 4 && AV_RL32(p->buf) == MKTAG('P', 'A', 'R', 'A') ? AVPROBE_SCORE_MAX : 0;
}

static int kwz_probe(AVProbeData *p)
{
    return p->buf_size >= 4 && AV_RL24(p->buf) == (('K') | ('F' << 8) | ('H' << 16)) ? AVPROBE_SCORE_MAX : 0;
}

static int flipnote_read_header(AVFormatContext *s, int kwz)
{
    FlipnoteContext *f = s->priv_data;
    int64_t size = avio_size(s->pb);
    uint8_t *buf;
    AVStream *st;
    AVRational tb;

    if (size <= 0 || size > FLIPNOTE_MAX_SIZE)
        return AVERROR_INVALIDDATA;
    buf = flipnote_malloc(size); // the decoder keeps it and frees it
    if (!buf)
        return AVERROR(ENOMEM);
    if (avio_read(s->pb, buf, size) != size) {
        flipnote_free(buf);
        return AVERROR(EIO);
    }
    if ((kwz ? kwz_open_mem(&f->src, buf, size) : ppm_open_mem(&f->src, buf, size)) < 0 ||
        f->src.frame_count <= 0 || f->src.fps <= 0)
        return AVERROR_INVALIDDATA;
    f->opened = 1;
    f->rewind = kwz ? kwz_rewind : ppm_rewind;

    st = avformat_new_stream(s, NULL);
    if (!st)
        return AVERROR(ENOMEM);
    st->codec->codec_type = AVMEDIA_TYPE_VIDEO;
    st->codec->codec_id   = CODEC_ID_RAWVIDEO;
    st->codec->pix_fmt    = PIX_FMT_BGR24; // MPlayer takes raw 24-bit pictures as BGR (demux_lavf.c)
    st->codec->width      = f->src.w;
    st->codec->height     = f->src.h;
    st->codec->bits_per_coded_sample = 24;
    f->repeat = (int)ceil(FLIPNOTE_MIN_FPS / f->src.fps - 0.001);
    if (f->repeat < 1)
        f->repeat = 1;
    f->picture = av_malloc(f->src.w * f->src.h * 3);
    if (!f->picture)
        return AVERROR(ENOMEM);
    f->picture_frame = -1;
    f->loop = ff_flipnote_loop;
    f->turn_samples = (int64_t)(f->src.frame_count * f->src.sample_rate / f->src.fps + 0.5);
    ff_flipnote_loop_length = f->loop ? f->src.frame_count / f->src.fps : 0;
    tb = av_d2q(1.0 / (f->src.fps * f->repeat), 100000);
    avpriv_set_pts_info(st, 64, tb.num, tb.den);
    st->nb_frames = st->duration = (int64_t)f->src.frame_count * f->repeat;
    f->video_index = st->index;

    f->audio_index = -1;
    if (f->src.sound_failed)
        av_log(s, AV_LOG_WARNING, "Flipnote: no memory for the sound, played without it\n");
    if (f->src.audio && f->src.audio_samples > 0 && f->src.sample_rate > 0) {
        st = avformat_new_stream(s, NULL);
        if (!st)
            return AVERROR(ENOMEM);
        st->codec->codec_type  = AVMEDIA_TYPE_AUDIO;
        st->codec->codec_id    = AV_NE(CODEC_ID_PCM_S16BE, CODEC_ID_PCM_S16LE); // the decoder's own order
        st->codec->channels    = f->src.channels;
        st->codec->sample_rate = f->src.sample_rate;
        st->codec->bits_per_coded_sample = 16;
        avpriv_set_pts_info(st, 64, 1, f->src.sample_rate);
        f->audio_index = st->index;
    }
    return 0;
}

static int ppm_read_header(AVFormatContext *s) { return flipnote_read_header(s, 0); }
static int kwz_read_header(AVFormatContext *s) { return flipnote_read_header(s, 1); }

// the sound up to half a second after the end of the frame given before it
// (only as long as the animation): ahead of the pictures, so the player does
// not queue many pictures (230 KB each) to find the sound
static int64_t flipnote_audio_end(FlipnoteContext *f, int frames)
{
    int64_t n = (int64_t)((double)frames * f->src.sample_rate / (f->src.fps * f->repeat) + 0.5) + f->src.sample_rate / 2;
    return f->loop ? n : FFMIN(n, f->src.audio_samples);
}

static int flipnote_read_packet(AVFormatContext *s, AVPacket *pkt)
{
    FlipnoteContext *f = s->priv_data;
    int ret;

    if (f->audio_index >= 0 && f->audio_pos < f->audio_end) {
        int n = f->audio_end - f->audio_pos, bytes = n * f->src.channels * 2, done = 0;
        if ((ret = av_new_packet(pkt, bytes)) < 0)
            return ret;
        while (done < n) { // a repeat: from the start of the sound again
            int64_t at = f->loop ? (f->audio_pos + done) % f->turn_samples : f->audio_pos + done;
            int part = n - done;
            if (f->loop && at + part > f->turn_samples)
                part = f->turn_samples - at;
            if (at >= f->src.audio_samples) // the turn a little longer than the sound
                memset(pkt->data + done * f->src.channels * 2, 0, part * f->src.channels * 2);
            else {
                part = FFMIN(part, f->src.audio_samples - at);
                memcpy(pkt->data + done * f->src.channels * 2, f->src.audio + at * f->src.channels,
                       part * f->src.channels * 2);
            }
            done += part;
        }
        pkt->stream_index = f->audio_index;
        pkt->pts = f->audio_pos;
        f->audio_pos = f->audio_end;
        return 0;
    }
    if (!f->loop && f->frame >= f->src.frame_count * f->repeat)
        return AVERROR_EOF;
    if (f->picture_frame != f->frame / f->repeat) {
        int64_t abs = f->frame / f->repeat;
        int i, size = f->src.w * f->src.h * 3, frame = abs % f->src.frame_count;
        f->picture_frame = -1;
        if (frame == 0 && abs > 0) // a new turn: the layers start empty again
            f->rewind(&f->src);
        if (f->src.get_frame(&f->src, frame, f->picture) < 0)
            return AVERROR_INVALIDDATA;
        for (i = 0; i < size; i += 3) { // RGB to BGR
            uint8_t t = f->picture[i];
            f->picture[i] = f->picture[i + 2];
            f->picture[i + 2] = t;
        }
        f->picture_frame = abs;
    }
    if ((ret = av_new_packet(pkt, f->src.w * f->src.h * 3)) < 0)
        return ret;
    memcpy(pkt->data, f->picture, pkt->size);
    pkt->stream_index = f->video_index;
    pkt->pts = f->frame;
    pkt->flags |= AV_PKT_FLAG_KEY; // each packet is a whole picture
    f->frame++;
    if (f->audio_index >= 0)
        f->audio_end = flipnote_audio_end(f, f->frame);
    return 0;
}

static int flipnote_read_seek(AVFormatContext *s, int stream_index, int64_t ts, int flags, int kwz)
{
    FlipnoteContext *f = s->priv_data;
    int64_t frame;

    if (stream_index < 0)
        frame = (int64_t)(ts * f->src.fps * f->repeat / AV_TIME_BASE);
    else
        frame = av_rescale_q(ts, s->streams[stream_index]->time_base, s->streams[f->video_index]->time_base);
    if (f->loop) // a turn like the one asked (the times keep growing)
        frame = FFMAX(frame, 0);
    else
        frame = av_clip(frame, 0, f->src.frame_count * f->repeat - 1);
    frame -= frame % f->repeat; // the start of a frame of the note
    f->rewind(&f->src);
    f->frame = frame; // the next get_frame decodes the ones before it first
    f->picture_frame = -1;
    // the sound from the time of that frame (flipnote_audio_end less the half second)
    f->audio_pos = f->audio_end = f->audio_index >= 0 ?
        FFMAX(0, flipnote_audio_end(f, frame) - f->src.sample_rate / 2) : 0;
    return 0;
}

static int ppm_read_seek(AVFormatContext *s, int i, int64_t ts, int fl) { return flipnote_read_seek(s, i, ts, fl, 0); }
static int kwz_read_seek(AVFormatContext *s, int i, int64_t ts, int fl) { return flipnote_read_seek(s, i, ts, fl, 1); }

static int flipnote_read_close(AVFormatContext *s)
{
    FlipnoteContext *f = s->priv_data;
    if (f->opened && f->src.close)
        f->src.close(&f->src);
    f->opened = 0;
    ff_flipnote_loop_length = 0;
    av_freep(&f->picture);
    return 0;
}

#if CONFIG_FLIPNOTE_PPM_DEMUXER
AVInputFormat ff_flipnote_ppm_demuxer = {
    .name           = "flipnote_ppm",
    .long_name      = NULL_IF_CONFIG_SMALL("Flipnote Studio (DSi)"),
    .priv_data_size = sizeof(FlipnoteContext),
    .read_probe     = ppm_probe,
    .read_header    = ppm_read_header,
    .read_packet    = flipnote_read_packet,
    .read_seek      = ppm_read_seek,
    .read_close     = flipnote_read_close,
    .extensions     = "ppm",
};
#endif

#if CONFIG_FLIPNOTE_KWZ_DEMUXER
AVInputFormat ff_flipnote_kwz_demuxer = {
    .name           = "flipnote_kwz",
    .long_name      = NULL_IF_CONFIG_SMALL("Flipnote Studio 3D (3DS)"),
    .priv_data_size = sizeof(FlipnoteContext),
    .read_probe     = kwz_probe,
    .read_header    = kwz_read_header,
    .read_packet    = flipnote_read_packet,
    .read_seek      = kwz_read_seek,
    .read_close     = flipnote_read_close,
    .extensions     = "kwz",
};
#endif
