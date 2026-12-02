/*
 * ts_fix.h - WiiMC+: the MPEG-TS of Pluto TV made steady for MPlayer
 *
 * Pluto TV stitches adverts into its channels (user 01/12, pieces looked
 * at): at every change of clip the numbers of the tracks change (video on
 * 0x100 or 0x102, the table of the tracks on 0x100 or elsewhere), the times
 * start again from 1 s, and the adverts are 1024x576 or 854x480 also in the
 * smallest quality (the programme 426x240). MPlayer keeps the tracks and
 * the times of the start: a picture that stopped, or behind the sound.
 *
 * ts_fix rewrites the packets before MPlayer reads them:
 *  - always the same numbers: tables on 0x1000, video 0x100, sound 0x101;
 *  - one timeline: when the times jump, they go on from where they were;
 *  - a video larger than 640x480: only its key frames are decoded
 *    (wii_large_keyframes_only, vd_ffmpeg.c; the Wii cannot decode it in
 *    time: the picture fell behind the sound). Its frames are not taken
 *    away: without correct-pts the picture would run ahead of the sound.
 */
#ifndef WIIMC_TS_FIX_H
#define WIIMC_TS_FIX_H

#include <stdint.h>

typedef struct ts_fix ts_fix_t;

ts_fix_t *ts_fix_new(void);
void ts_fix_free(ts_fix_t *f);

// rewrites the whole packets of buf (n bytes, a multiple of 188, each
// starting with 0x47) in place, dropping those of other tracks; returns
// the bytes left
int ts_fix_packets(ts_fix_t *f, uint8_t *buf, int n);

#endif
