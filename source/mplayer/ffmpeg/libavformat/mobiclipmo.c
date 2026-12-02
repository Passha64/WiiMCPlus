/*
 * Mobiclip .mo (Wii, "MOC5") demuxer for the FFmpeg of WiiMC+.
 * The container is read as in quatric's wii-mobiclip-player (mo_demux.c, MIT,
 * itself from FFmpeg's modec.c), on AVIOContext; the keyframe index ('KI')
 * gives the seek points, as in mobipeg's modec.c. docs/NINTENDO-FORMATS.md
 *
 * This file is part of FFmpeg (LGPL 2.1 or later).
 */

#include "libavutil/intreadwrite.h"
#include "libavcodec/bytestream.h"
#include "avformat.h"
#include "internal.h"

#define MARK(a, b) ((a) | ((b) << 8))
#define FMT_LENGTH           MARK('T', 'L')
#define FMT_VIDEO            MARK('V', '2')
#define FMT_FASTAUDIO        MARK('A', '2')
#define FMT_FASTAUDIO_STEREO MARK('A', '3')
#define FMT_PCM              MARK('A', 'P')
#define FMT_ADPCM            MARK('A', '8')
#define FMT_ADPCM_STEREO     MARK('A', '9')
#define FMT_VORBIS           MARK('A', 'V')
#define FMT_KEYINDEX         MARK('K', 'I')
#define FMT_HEADER_DONE      MARK('H', 'E')

#define MAX_VORBIS_PACKETS 64

typedef struct MoContext {
    uint32_t fps_fixed;      // frames per second * 256
    int      frame_count;
    int      frame;          // the next video frame
    int      audio_block;    // bytes of one block of the audio (0: not a block codec)
    int      audio_block_samples;
    int      vorbis;
    int      audio_index;    // -1: no audio stream
    int64_t  audio_pos;      // samples given so far (pts of the next audio packet)
    // the audio of the chunk just read, given after its video
    uint8_t *abuf;
    int      abuf_size, abuf_len, abuf_pos;
    int      vorbis_left;    // Vorbis packets still in abuf (a size table before each)
    int64_t  vorbis_pts;     // pts of the first one (the frame of the chunk), then none
} MoContext;

static int mo_probe(AVProbeData *p)
{
    if (p->buf_size < 12 || AV_RL32(p->buf) != MKTAG('M', 'O', 'C', '5'))
        return 0;
    return AV_RL16(p->buf + 8) == FMT_LENGTH ? AVPROBE_SCORE_MAX : AVPROBE_SCORE_MAX / 2;
}

static AVStream *mo_audio_stream(AVFormatContext *s, enum CodecID id, int channels, int rate)
{
    MoContext *mo = s->priv_data;
    AVStream *st = avformat_new_stream(s, NULL);
    if (!st)
        return NULL;
    st->codec->codec_type  = AVMEDIA_TYPE_AUDIO;
    st->codec->codec_id    = id;
    st->codec->channels    = channels;
    st->codec->sample_rate = rate;
    avpriv_set_pts_info(st, 64, 1, rate);
    mo->audio_index = st->index;
    return st;
}

// the three Vorbis headers as the extradata of FFmpeg's Vorbis decoder (Xiph lacing)
static int mo_vorbis_extradata(AVCodecContext *c, uint8_t *h[3], int hs[3])
{
    int size = 1 + hs[0] / 255 + 1 + hs[1] / 255 + 1 + hs[0] + hs[1] + hs[2], i;
    uint8_t *p = av_mallocz(size + FF_INPUT_BUFFER_PADDING_SIZE);
    if (!p)
        return AVERROR(ENOMEM);
    c->extradata = p;
    c->extradata_size = size;
    *p++ = 2;
    for (i = 0; i < 2; i++) {
        int n = hs[i];
        while (n >= 255) { *p++ = 255; n -= 255; }
        *p++ = n;
    }
    for (i = 0; i < 3; i++) {
        memcpy(p, h[i], hs[i]);
        p += hs[i];
    }
    return 0;
}

static int mo_read_header(AVFormatContext *s)
{
    MoContext *mo = s->priv_data;
    AVIOContext *pb = s->pb;
    AVStream *vst;
    int64_t header_end;
    int width = 0, height = 0, done = 0, i;
    int64_t *key_pos = NULL;
    int *key_frame = NULL, keys = 0;

    mo->audio_index = -1;
    avio_skip(pb, 4); // MOC5
    header_end = avio_rl32(pb) + 8LL;

    vst = avformat_new_stream(s, NULL);
    if (!vst)
        return AVERROR(ENOMEM);

    while (!done && avio_tell(pb) < header_end && !url_feof(pb)) {
        int marker = avio_rl16(pb);
        int len    = avio_rl16(pb) * 4;
        int64_t start = avio_tell(pb);
        if (start + len > header_end)
            break;
        switch (marker) {
        case FMT_LENGTH:
            mo->fps_fixed   = avio_rl32(pb);
            mo->frame_count = avio_rl32(pb);
            break;
        case FMT_VIDEO:
            width  = avio_rl32(pb);
            height = avio_rl32(pb);
            break;
        case FMT_FASTAUDIO:
        case FMT_FASTAUDIO_STEREO:
        case FMT_ADPCM:
        case FMT_ADPCM_STEREO:
        case FMT_PCM: {
            int rate = avio_rl32(pb), ch = avio_rl32(pb);
            if (mo->audio_index >= 0 || rate <= 0)
                break;
            if (marker == FMT_PCM) {
                if (!mo_audio_stream(s, CODEC_ID_PCM_S16LE, ch == 1 ? 1 : 2, rate))
                    return AVERROR(ENOMEM);
                mo->audio_block = (ch == 1 ? 1 : 2) * 2;
                mo->audio_block_samples = 1;
            } else if (marker == FMT_ADPCM || marker == FMT_ADPCM_STEREO) {
                ch = marker == FMT_ADPCM ? 1 : 2;
                if (!mo_audio_stream(s, CODEC_ID_ADPCM_IMA_MOBICLIP, ch, rate))
                    return AVERROR(ENOMEM);
                mo->audio_block = ch * 132;
                mo->audio_block_samples = 256;
            } else {
                ch = marker == FMT_FASTAUDIO ? 1 : 2;
                if (!mo_audio_stream(s, CODEC_ID_FASTAUDIO, ch, rate))
                    return AVERROR(ENOMEM);
                mo->audio_block = ch * 40;
                mo->audio_block_samples = 256;
            }
            break;
        }
        case FMT_VORBIS: {
            uint8_t *h[3] = { NULL };
            int hs[3], ok = mo->audio_index < 0;
            AVStream *ast;
            for (i = 0; ok && i < 3; i++) {
                hs[i] = avio_rl32(pb);
                if (hs[i] <= 0 || hs[i] > 65536 || !(h[i] = av_malloc(hs[i])) ||
                    avio_read(pb, h[i], hs[i]) != hs[i])
                    ok = 0;
            }
            if (ok && hs[0] >= 16 && h[0][0] == 1 && !memcmp(h[0] + 1, "vorbis", 6) &&
                (ast = mo_audio_stream(s, CODEC_ID_VORBIS, h[0][11], AV_RL32(h[0] + 12)))) {
                mo->vorbis = 1;
                ast->codec->codec_tag = MKTAG('M', 'o', 'V', 'o');
                if (mo_vorbis_extradata(ast->codec, h, hs) < 0)
                    ok = 0;
            }
            for (i = 0; i < 3; i++)
                av_free(h[i]);
            if (!ok && mo->audio_index >= 0 && mo->vorbis)
                return AVERROR(ENOMEM);
            break;
        }
        case FMT_KEYINDEX:
            if (keys || len < 8)
                break;
            key_pos   = av_malloc(len / 8 * sizeof(*key_pos));
            key_frame = av_malloc(len / 8 * sizeof(*key_frame));
            if (!key_pos || !key_frame)
                break;
            for (i = 0; i < len / 8; i++) {
                key_pos[keys]   = avio_rl32(pb);
                key_frame[keys] = avio_rl32(pb);
                keys++;
            }
            break;
        case FMT_HEADER_DONE:
            done = 1;
            break;
        default:
            break;
        }
        avio_seek(pb, start + len, SEEK_SET);
    }

    if (!done || width <= 0 || height <= 0 || (width & 15) || (height & 15) ||
        mo->fps_fixed == 0) {
        av_free(key_pos);
        av_free(key_frame);
        return AVERROR_INVALIDDATA;
    }

    vst->codec->codec_type = AVMEDIA_TYPE_VIDEO;
    vst->codec->codec_id   = CODEC_ID_MOBICLIP;
    vst->codec->width      = width;
    vst->codec->height     = height;
    avpriv_set_pts_info(vst, 64, 256, mo->fps_fixed);
    if (mo->frame_count > 0)
        vst->nb_frames = vst->duration = mo->frame_count;

    // the keyframes the file lists: where a seek can start
    av_add_index_entry(vst, avio_tell(pb), 0, 0, 0, AVINDEX_KEYFRAME);
    for (i = 0; i < keys; i++)
        if (key_frame[i] > 0 && key_pos[i] > avio_tell(pb))
            av_add_index_entry(vst, key_pos[i], key_frame[i], 0, 0, AVINDEX_KEYFRAME);
    av_free(key_pos);
    av_free(key_frame);
    return 0;
}

// the Vorbis packets of a chunk, two kinds:
// - [0xFFFF][count] then (size, packet)...: one AVPacket each
// - [seq][sample offset] then packets with no sizes (Nintendo's, and
//   mobipeg's): one AVPacket with all of them; the decoder says how much of
//   it each one used (codec tag MoVo, vorbisdec.c) and the player gives the rest again
static int mo_vorbis_packet(AVFormatContext *s, AVPacket *pkt)
{
    MoContext *mo = s->priv_data;
    while (mo->vorbis_left > 0 && mo->abuf_pos + 4 <= mo->abuf_len) {
        int size = AV_RL32(mo->abuf + mo->abuf_pos);
        mo->abuf_pos += 4;
        mo->vorbis_left--;
        if (size <= 0 || mo->abuf_pos + size > mo->abuf_len)
            break;
        if (av_new_packet(pkt, size) < 0)
            return AVERROR(ENOMEM);
        memcpy(pkt->data, mo->abuf + mo->abuf_pos, size);
        mo->abuf_pos += size;
        pkt->stream_index = mo->audio_index;
        pkt->pts = mo->vorbis_pts;
        mo->vorbis_pts = AV_NOPTS_VALUE;
        return 0;
    }
    if (mo->vorbis_left < 0 && mo->abuf_len > mo->abuf_pos) { // the kind with no sizes
        int size = mo->abuf_len - mo->abuf_pos;
        if (av_new_packet(pkt, size) < 0)
            return AVERROR(ENOMEM);
        memcpy(pkt->data, mo->abuf + mo->abuf_pos, size);
        pkt->stream_index = mo->audio_index;
        pkt->pts = mo->vorbis_pts;
        mo->vorbis_left = 0;
        mo->abuf_len = 0;
        return 0;
    }
    mo->vorbis_left = 0;
    mo->abuf_len = 0;
    return 1;
}

static int mo_read_packet(AVFormatContext *s, AVPacket *pkt)
{
    MoContext *mo = s->priv_data;
    AVIOContext *pb = s->pb;
    int64_t pos, chunk_end;
    uint32_t chunk_size, video_size;
    int audio_size, padding, read_size, ret;

    if (mo->abuf_len) { // the audio of the chunk read last
        if (mo->vorbis) {
            if (mo_vorbis_packet(s, pkt) == 0)
                return 0;
        } else {
            if ((ret = av_new_packet(pkt, mo->abuf_len)) < 0)
                return ret;
            memcpy(pkt->data, mo->abuf, mo->abuf_len);
            pkt->stream_index = mo->audio_index;
            pkt->pts = mo->audio_pos;
            mo->audio_pos += mo->abuf_len / mo->audio_block * mo->audio_block_samples;
            mo->abuf_len = 0;
            return 0;
        }
    }

    if (mo->frame_count > 0 && mo->frame >= mo->frame_count)
        return AVERROR_EOF;
    pos = avio_tell(pb);
    chunk_size = avio_rl32(pb);
    video_size = avio_rl32(pb);
    if (url_feof(pb) || chunk_size < video_size + 8)
        return AVERROR_EOF;
    audio_size = chunk_size - video_size - 8;

    if ((ret = av_get_packet(pb, pkt, video_size)) < 0)
        return ret;
    pkt->stream_index = 0;
    pkt->pts = mo->frame;
    pkt->pos = pos;
    if (mo->frame == 0)
        pkt->flags |= AV_PKT_FLAG_KEY;
    else {
        AVStream *st = s->streams[0];
        int i = av_index_search_timestamp(st, mo->frame, AVSEEK_FLAG_ANY);
        if (i >= 0 && st->index_entries[i].timestamp == mo->frame)
            pkt->flags |= AV_PKT_FLAG_KEY;
    }

    // then the audio, and the chunk ends on a multiple of 4 plus 1..4 bytes
    // (as FFmpeg's modec); a block codec takes the end of its last block from them
    chunk_end = avio_tell(pb) + audio_size;
    padding = 4 - (chunk_end % 4);
    read_size = audio_size;
    if (mo->audio_block > 1 && read_size % mo->audio_block) {
        int need = mo->audio_block - read_size % mo->audio_block;
        if (need <= padding)
            read_size += need;
    }
    if (mo->audio_index >= 0 && audio_size > 0) {
        if (read_size > mo->abuf_size) {
            uint8_t *b = av_realloc(mo->abuf, read_size);
            if (!b)
                return AVERROR(ENOMEM);
            mo->abuf = b;
            mo->abuf_size = read_size;
        }
        mo->abuf_len = avio_read(pb, mo->abuf, read_size);
        if (mo->abuf_len < 0)
            mo->abuf_len = 0;
        if (mo->audio_block)
            mo->abuf_len -= mo->abuf_len % mo->audio_block;
        mo->abuf_pos = 0;
        if (mo->vorbis) {
            if (mo->abuf_len >= 4 && AV_RL16(mo->abuf) == 0xFFFF) {
                mo->vorbis_left = FFMIN(AV_RL16(mo->abuf + 2), MAX_VORBIS_PACKETS);
                mo->abuf_pos = 4;
                mo->vorbis_pts = av_rescale(mo->frame * 256LL,
                    s->streams[mo->audio_index]->codec->sample_rate, mo->fps_fixed);
            } else if (mo->abuf_len > 7) {
                mo->vorbis_left = -1;
                mo->abuf_pos = 4;
                mo->vorbis_pts = av_rescale(mo->frame * 256LL,
                    s->streams[mo->audio_index]->codec->sample_rate, mo->fps_fixed) + AV_RL16(mo->abuf + 2);
            } else
                mo->abuf_len = 0; // an empty section
        }
    }
    avio_seek(pb, chunk_end + padding, SEEK_SET);
    mo->frame++;
    return 0;
}

static int mo_read_seek(AVFormatContext *s, int stream_index, int64_t ts, int flags)
{
    MoContext *mo = s->priv_data;
    AVStream *st = s->streams[0];
    int i;

    if (stream_index < 0)
        ts = av_rescale(ts, mo->fps_fixed, AV_TIME_BASE * 256LL);
    else if (stream_index != 0)
        ts = av_rescale_q(ts, s->streams[stream_index]->time_base, st->time_base);
    i = av_index_search_timestamp(st, ts, AVSEEK_FLAG_BACKWARD);
    if (i < 0)
        i = 0;
    if (avio_seek(s->pb, st->index_entries[i].pos, SEEK_SET) < 0)
        return -1;
    mo->frame = st->index_entries[i].timestamp;
    mo->abuf_len = 0;
    mo->vorbis_left = 0;
    if (mo->audio_index >= 0)
        mo->audio_pos = av_rescale(mo->frame * 256LL,
                                   s->streams[mo->audio_index]->codec->sample_rate, mo->fps_fixed);
    return 0;
}

static int mo_read_close(AVFormatContext *s)
{
    MoContext *mo = s->priv_data;
    av_freep(&mo->abuf);
    return 0;
}

AVInputFormat ff_mobiclip_mo_demuxer = {
    .name           = "mobiclip_mo",
    .long_name      = NULL_IF_CONFIG_SMALL("Mobiclip MO (Wii)"),
    .priv_data_size = sizeof(MoContext),
    .read_probe     = mo_probe,
    .read_header    = mo_read_header,
    .read_packet    = mo_read_packet,
    .read_seek      = mo_read_seek,
    .read_close     = mo_read_close,
    .extensions     = "mo",
};
