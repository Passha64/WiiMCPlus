/* From quatric/wii-mobiclip-player (MIT, (c) 2015-2016 Florian Nouwt, (c) 2017
 * Adib Surani, (c) 2026 quatric), built into the FFmpeg of WiiMC+:
 * docs/NINTENDO-FORMATS.md. */
/*
 * Generic packed-RGB24 video source used by the non-Mobiclip players
 * (KWZ / PPM Flipnotes, THP). Each format module fills one of these and the
 * shared play_rgb() loop in main.c drives it: frames are requested strictly in
 * order (Flipnote inter-frame diffing needs sequential decode), audio is a
 * single pre-decoded interleaved int16 master streamed against the video clock.
 */
#ifndef FLIPNOTE_SRC_H
#define FLIPNOTE_SRC_H

#include <stdint.h>

typedef struct RgbSource {
    int    w, h;              /* frame size in pixels */
    int    frame_count;
    double fps;               /* frames per second (may be fractional) */
    int    loops;             /* 1 => restart at the end (PPM/KWZ Flipnotes) */
    int    independent_frames;/* decoder may jump directly to any frame */

    int16_t *audio;           /* interleaved master PCM, NULL if silent */
    long     audio_samples;   /* per-channel sample count */
    int      sample_rate;
    int      channels;        /* 1 or 2 */
    int      sound_failed;    /* WiiMC+: the file has sound but there was no memory for it */

    /* Decode frame `idx` (called in ascending order) into `rgb` (w*h*3 bytes).
     * Returns 0 on success, <0 on error. */
    int  (*get_frame)(struct RgbSource *s, int idx, uint8_t *rgb);
    void (*close)(struct RgbSource *s);

    void *priv;               /* module-private state */
} RgbSource;

/* Openers: return 0 on success and fill *out. */
/* WiiMC+: the whole file already in memory (malloc'd, the source keeps it
 * and frees it, also on failure), and back to the first frame for a seek */
int kwz_open_mem(RgbSource *out, uint8_t *buf, long size);
int ppm_open_mem(RgbSource *out, uint8_t *buf, long size);
void kwz_rewind(RgbSource *s);
void ppm_rewind(RgbSource *s);
/* the buffer for *_open_mem (FFmpeg's own files can't call malloc) */
void *flipnote_malloc(long size);
void flipnote_free(void *p);

#endif
