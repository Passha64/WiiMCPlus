/*
 * Mobiclip decoders for the FFmpeg of WiiMC+: the video of the Wii .mo files
 * and their two sound codecs (IMA ADPCM "mobiclip" and FastAudio). The work
 * is done by quatric's standalone decoders (mobi_dec.c, mo_audio.c, MIT, from
 * FFmpeg's mobiclip.c and fastaudio.c); this file only connects them.
 * The Wii files store their colours as YCgCo: they are turned here into the
 * BT.601 YCbCr the rest of the player expects. docs/NINTENDO-FORMATS.md
 *
 * This file is part of FFmpeg (LGPL 2.1 or later).
 */

#include "avcodec.h"
#include "mobi_dec.h"
#include "mo_audio.h"

#if CONFIG_MOBICLIP_DECODER
typedef struct MobiclipContext {
    MobiDecoder *dec;
    AVFrame      frame;
} MobiclipContext;

static av_cold int mobiclip_init(AVCodecContext *avctx)
{
    MobiclipContext *s = avctx->priv_data;
    if (avctx->width <= 0 || avctx->height <= 0 || (avctx->width & 15) || (avctx->height & 15))
        return AVERROR_INVALIDDATA;
    s->dec = mobi_open(avctx->width, avctx->height);
    if (!s->dec)
        return AVERROR(ENOMEM);
    avctx->pix_fmt = PIX_FMT_YUV420P;
    avcodec_get_frame_defaults(&s->frame);
    return 0;
}

static inline uint8_t clip8(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

// YCgCo (Y, U = Co, V = Cg around 128: R = Y+U-V, G = Y+V, B = Y-U-V) to
// BT.601 limited range, two rows of luma for each row of chroma
static void mobiclip_ycgco(AVFrame *dst, const MoFrame *f)
{
    int x, y;
    for (y = 0; y < f->height / 2; y++) {
        const uint8_t *u = f->data[1] + y * f->linesize[1], *v = f->data[2] + y * f->linesize[2];
        const uint8_t *y0 = f->data[0] + 2 * y * f->linesize[0], *y1 = y0 + f->linesize[0];
        uint8_t *dy0 = dst->data[0] + 2 * y * dst->linesize[0], *dy1 = dy0 + dst->linesize[0];
        uint8_t *du = dst->data[1] + y * dst->linesize[1], *dv = dst->data[2] + y * dst->linesize[2];
        for (x = 0; x < f->width / 2; x++) {
            int co = u[x] - 128, cg = v[x] - 128;
            int c = 41 * co + 38 * cg + 128 + (16 << 8);
            dy0[2 * x]     = clip8((220 * y0[2 * x]     + c) >> 8);
            dy0[2 * x + 1] = clip8((220 * y0[2 * x + 1] + c) >> 8);
            dy1[2 * x]     = clip8((220 * y1[2 * x]     + c) >> 8);
            dy1[2 * x + 1] = clip8((220 * y1[2 * x + 1] + c) >> 8);
            du[x] = clip8(128 + ((-150 * co - 149 * cg + 128) >> 8));
            dv[x] = clip8(128 + (( 131 * co - 188 * cg + 128) >> 8));
        }
    }
}

static int mobiclip_decode(AVCodecContext *avctx, void *data, int *got_frame, AVPacket *avpkt)
{
    MobiclipContext *s = avctx->priv_data;
    MoFrame *f;
    int p, y, ret;

    if (avpkt->size <= 0)
        return avpkt->size;
    if (mobi_decode(s->dec, avpkt->data, avpkt->size, &f) < 0) {
        av_log(avctx, AV_LOG_ERROR, "bad Mobiclip frame\n");
        return AVERROR_INVALIDDATA;
    }
    if (s->frame.data[0])
        avctx->release_buffer(avctx, &s->frame);
    s->frame.reference = 0;
    if ((ret = avctx->get_buffer(avctx, &s->frame)) < 0) {
        av_log(avctx, AV_LOG_ERROR, "get_buffer() failed\n");
        return ret;
    }
    if (f->moflex) { // already YCbCr
        for (p = 0; p < 3; p++) {
            int h = p ? f->height / 2 : f->height, w = p ? f->width / 2 : f->width;
            for (y = 0; y < h; y++)
                memcpy(s->frame.data[p] + y * s->frame.linesize[p], f->data[p] + y * f->linesize[p], w);
        }
    } else
        mobiclip_ycgco(&s->frame, f);
    s->frame.key_frame = f->key_frame;
    s->frame.pict_type = f->key_frame ? AV_PICTURE_TYPE_I : AV_PICTURE_TYPE_P;
    *got_frame = 1;
    *(AVFrame *)data = s->frame;
    return avpkt->size;
}

static av_cold int mobiclip_close(AVCodecContext *avctx)
{
    MobiclipContext *s = avctx->priv_data;
    if (s->frame.data[0])
        avctx->release_buffer(avctx, &s->frame);
    mobi_close(s->dec);
    s->dec = NULL;
    return 0;
}

AVCodec ff_mobiclip_decoder = {
    .name           = "mobiclip",
    .type           = AVMEDIA_TYPE_VIDEO,
    .id             = CODEC_ID_MOBICLIP,
    .priv_data_size = sizeof(MobiclipContext),
    .init           = mobiclip_init,
    .close          = mobiclip_close,
    .decode         = mobiclip_decode,
    .capabilities   = CODEC_CAP_DR1,
    .long_name      = NULL_IF_CONFIG_SMALL("Mobiclip video"),
};
#endif

// ---------------------------------------------------------------------------
// sound

typedef struct MoAudioContext {
    MoAudio a;
    AVFrame frame;
    int     block, block_samples;
} MoAudioContext;

static av_cold int mo_audio_init_codec(AVCodecContext *avctx)
{
    MoAudioContext *s = avctx->priv_data;
    int ch = avctx->channels, fast = avctx->codec_id == CODEC_ID_FASTAUDIO;
    if (ch < 1 || ch > 2)
        return AVERROR_INVALIDDATA;
    mo_audio_init(&s->a, fast ? (ch == 2 ? MO_AUDIO_FASTAUDIO_STEREO : MO_AUDIO_FASTAUDIO)
                              : (ch == 2 ? MO_AUDIO_ADPCM_STEREO : MO_AUDIO_ADPCM), ch);
    s->block = ch * (fast ? 40 : 132);
    s->block_samples = 256;
    avctx->sample_fmt = AV_SAMPLE_FMT_S16;
    avcodec_get_frame_defaults(&s->frame);
    avctx->coded_frame = &s->frame;
    return 0;
}

static int mo_audio_decode_codec(AVCodecContext *avctx, void *data, int *got_frame, AVPacket *avpkt)
{
    MoAudioContext *s = avctx->priv_data;
    int blocks = avpkt->size / s->block, n, ret;

    if (blocks <= 0) {
        *got_frame = 0;
        return avpkt->size;
    }
    s->frame.nb_samples = blocks * s->block_samples;
    if ((ret = avctx->get_buffer(avctx, &s->frame)) < 0) {
        av_log(avctx, AV_LOG_ERROR, "get_buffer() failed\n");
        return ret;
    }
    n = mo_audio_decode(&s->a, avpkt->data, blocks * s->block, (int16_t *)s->frame.data[0], s->frame.nb_samples);
    if (n <= 0) {
        *got_frame = 0;
        return avpkt->size;
    }
    s->frame.nb_samples = n;
    *got_frame = 1;
    *(AVFrame *)data = s->frame;
    return avpkt->size;
}

#if CONFIG_ADPCM_IMA_MOBICLIP_DECODER
AVCodec ff_adpcm_ima_mobiclip_decoder = {
    .name           = "adpcm_ima_mobiclip",
    .type           = AVMEDIA_TYPE_AUDIO,
    .id             = CODEC_ID_ADPCM_IMA_MOBICLIP,
    .priv_data_size = sizeof(MoAudioContext),
    .init           = mo_audio_init_codec,
    .decode         = mo_audio_decode_codec,
    .capabilities   = CODEC_CAP_DR1,
    .long_name      = NULL_IF_CONFIG_SMALL("ADPCM IMA Mobiclip (Wii)"),
};
#endif

#if CONFIG_FASTAUDIO_DECODER
AVCodec ff_fastaudio_decoder = {
    .name           = "fastaudio",
    .type           = AVMEDIA_TYPE_AUDIO,
    .id             = CODEC_ID_FASTAUDIO,
    .priv_data_size = sizeof(MoAudioContext),
    .init           = mo_audio_init_codec,
    .decode         = mo_audio_decode_codec,
    .capabilities   = CODEC_CAP_DR1,
    .long_name      = NULL_IF_CONFIG_SMALL("Mobiclip FastAudio"),
};
#endif
