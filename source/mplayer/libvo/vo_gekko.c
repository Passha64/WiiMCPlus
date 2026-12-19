/*
   vo_gekko.c - MPlayer video driver for Wii

   Copyright (C) 2008 dhewg
   Copyright (C) 2008 sepp256 - YUV frame rendering functions

   This library is free software; you can redistribute it and/or
   modify it under the terms of the GNU Lesser General Public
   License as published by the Free Software Foundation; either
   version 2 of the License, or (at your option) any later version.

   This library is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
   Lesser General Public License for more details.

   You should have received a copy of the GNU Lesser General Public
   License along with this library; if not, write to the
   Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
   Boston, MA 02110-1301 USA.
*/

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <malloc.h>

#include "config.h"
#include "mp_msg.h"
#include "subopt-helper.h"
#include "help_mp.h"
#include "video_out.h"
#include "video_out_internal.h"
#include "aspect.h"
#include "mp_fifo.h"
#include "sub/sub.h"
#include "sub/spudec.h"
#include "osdep/keycodes.h"
#include "osdep/gx_supp.h"
#include "fastmemcpy.h"
#include "csputils.h"
#include "../../utils/mem2_manager.h"
#ifdef CONFIG_ASS
#include "sub/eosd.h"
#endif

#include <gccore.h>
#include <ogc/lwp_watchdog.h>

void ShutdownGui();
void SetMPlayerSettings();

extern int mplayerwidth;
extern int mplayerheight;

static const vo_info_t info = {
	"gekko video output",
	"gekko",
	"Team Twiizers",
	""
};

const LIBVO_EXTERN (gekko)

static u16 pitch[3];
static u16 image_width = 0, image_height = 0;
static u16 chroma_width, chroma_height;

u32 gx_width, gx_height;

/* Slow videos (user 02/12: a YouTube song with only its album cover, a
   video at a few frames a second): the screen, and with it the pointer and
   the bar, is drawn only when a frame is shown, so the pointer moved by
   jumps. A frame whose wait is longer than SLOW_WAIT (its time minus the one
   before, by the file's timestamps: wii_frame_wait, mplayer.c) waits in a
   copy (MPlayer decodes it before the wait) and goes into the textures when
   its time comes (flip_page); in the wait the screen is drawn again every
   SLOW_REDRAW_US (wii_slow_video_wait, called by the wait between frames in
   mplayer.c). Normal videos are not touched: no copy, no extra drawing (a
   late frame of a 25 fps video is not "slow": the timestamps say 40 ms).
   docs/PLAYBACK.md */
#define SLOW_WAIT      0.05  // s: frames further apart (under 20 a second)
#define SLOW_REDRAW_US 33000 // about 30 drawings a second in the wait
double wii_frame_wait; // mplayer.c: the wait before the frame being drawn now
static int slow_mode, slow_pending;
static u64 slow_last_draw;
static u8 *slow_buf, *slow_planes[3];
static int slow_buf_size, slow_stride[3];

static void slow_reset(void)
{
	slow_mode = slow_pending = 0;
	free(slow_buf);
	slow_buf = NULL;
	slow_buf_size = 0;
}

// a decoded frame: into the textures now, or (slow video) kept for its time
static void fill_frame(uint8_t *image[], int stride[])
{
	int ys = (image_width + 7) & ~7, cs = (chroma_width + 7) & ~7, size, p, y;
	int slow = wii_frame_wait > SLOW_WAIT;
	if(slow != slow_mode) // into the log once, not at every frame
	{
		slow_mode = slow;
		if(slow)
			printf("vo: slow video (%.0f ms between frames): the screen drawn in the waits\n", wii_frame_wait * 1000);
		else
			printf("vo: frames closer again: normal drawing\n");
	}
	if(!slow_mode)
	{
		GX_FillTextureYUV(image, stride);
		return;
	}
	size = ys * image_height + 2 * cs * chroma_height;
	if(size > slow_buf_size)
	{
		free(slow_buf);
		slow_buf = memalign(32, size);
		slow_buf_size = slow_buf ? size : 0;
	}
	if(!slow_buf) // no memory for the copy: as before (shown at once)
	{
		GX_FillTextureYUV(image, stride);
		return;
	}
	slow_planes[0] = slow_buf;
	slow_planes[1] = slow_buf + ys * image_height;
	slow_planes[2] = slow_planes[1] + cs * chroma_height;
	slow_stride[0] = ys;
	slow_stride[1] = slow_stride[2] = cs;
	for(p = 0; p < 3; p++)
	{
		int w = p ? chroma_width : image_width, h = p ? chroma_height : image_height;
		for(y = 0; y < h; y++)
			memcpy(slow_planes[p] + y * slow_stride[p], image[p] + y * stride[p], w);
	}
	slow_pending = 1;
}

// in the wait for the next frame of a slow video: the screen drawn again
void wii_slow_video_wait(void)
{
	if(!slow_pending || !image_width || diff_usec(slow_last_draw, gettime()) < SLOW_REDRAW_US)
		return;
	GX_RenderTexture();
	slow_last_draw = gettime();
}

// a disc's menu on a still picture (user 08/12: the pointer moved by jumps
// there, as in the slow videos): MPlayer turns 25-30 times a second but shows
// the still picture again only now and then; the screen is drawn again when
// nothing was drawn for SLOW_REDRAW_US (mplayer.c, wii_guard)
void wii_vo_redraw_idle(void)
{
	if(!image_width || diff_usec(slow_last_draw, gettime()) < SLOW_REDRAW_US)
		return;
	GX_RenderTexture();
	slow_last_draw = gettime();
}

static int draw_slice(uint8_t *image[], int stride[], int w, int h, int x, int y)
{
	fill_frame(image, stride);
	return 0;
}

#ifdef CONFIG_ASS
static void subs_spu(void);
#endif

static void draw_osd(void)
{
#ifdef CONFIG_ASS
	subs_spu(); // a DVD subtitle: over the video, not into the frame
#endif
	vo_draw_text(image_width, image_height, vo_draw_alpha_gekko);
}

static uint32_t draw_image(mp_image_t *mpi)
{
	if (mpi->flags & MP_IMGFLAG_PLANAR)
		fill_frame(mpi->planes, mpi->stride);

	return VO_TRUE;
}

static void flip_page(void)
{
	if(slow_pending) // its time has come
	{
		GX_FillTextureYUV(slow_planes, slow_stride);
		slow_pending = 0;
	}
	GX_RenderTexture();
	slow_last_draw = gettime();
}

static int draw_frame(uint8_t *src[])
{
	return VO_ERROR;
}

#ifdef CONFIG_ASS
/* Subtitles drawn over the video at the size of the screen (fix494,
   docs/SUBTITLES.md): libass draws its letters for a frame as big as the
   screen (640 or 854 x 480), they go into one RGBA8 picture that the menu
   code draws over the video (DrawMPlayerGui, video.cpp). Before, the "ass"
   filter wrote them into every decoded frame: the decoder could not write
   straight into the textures any more and kept copies of its 1280x720
   frames, a 720p video with subtitles ran out of memory in 3 s. */
static u8 *subs_tex = NULL;        // RGBA8 (4x4 tiles), subs_w x subs_h
static int subs_w = 0, subs_h = 0;
static int subs_x0, subs_y0, subs_x1, subs_y1; // what is drawn in it (x1 == 0: nothing)
// the rows of the lines in the top half and in the bottom half (y1 == 0:
// none): each group moves with its own edge of the video (GX_SubsParts)
static int subs_top_y0, subs_top_y1, subs_bot_y0, subs_bot_y1;

static void subs_free(void)
{
	if (subs_tex)
		free(subs_tex);
	subs_tex = NULL;
	subs_w = subs_h = 0;
	subs_x1 = 0;
	subs_top_y1 = subs_bot_y1 = 0;
}

// the picture as big as the screen; NULL without memory (no subtitles then)
static int subs_alloc(int w, int h)
{
	w = (w + 3) & ~3;
	h = (h + 3) & ~3;
	if (subs_tex && subs_w == w && subs_h == h)
		return 1;
	subs_free();
	subs_tex = memalign(32, w * h * 4);
	if (!subs_tex) {
		printf("subs: no memory for the picture of the subtitles (%dx%d)\n", w, h);
		return 0;
	}
	memset(subs_tex, 0, w * h * 4);
	subs_w = w;
	subs_h = h;
	subs_x1 = 0;
	subs_top_y1 = subs_bot_y1 = 0;
	printf("subs: drawn over the video, picture %dx%d (%d KB)\n", w, h, w * h * 4 / 1024);
	return 1;
}

// address of the alpha/red pair of a pixel in the RGBA8 picture (the green/blue pair is 32 bytes after)
static inline u8 *subs_px(int x, int y)
{
	return subs_tex + (((y >> 2) * (subs_w >> 2) + (x >> 2)) << 6) + ((((y & 3) << 2) + (x & 3)) << 1);
}

static void subs_clear(void)
{
	int x, y;
	if (!subs_tex || subs_x1 == 0)
		return;
	for (y = subs_y0; y < subs_y1; y++)
		for (x = subs_x0; x < subs_x1; x++) {
			u8 *p = subs_px(x, y);
			p[0] = p[1] = p[32] = p[33] = 0;
		}
	subs_x1 = 0;
	subs_top_y1 = subs_bot_y1 = 0;
}

// one letter (or outline, or shadow) of libass: an alpha mask and a colour,
// laid over what is there ("over", colours not premultiplied)
static void subs_blend(struct mp_eosd_image *img)
{
	int r = img->color >> 24, g = (img->color >> 16) & 0xff, b = (img->color >> 8) & 0xff;
	int opacity = 255 - (img->color & 0xff);
	int x0 = img->dst_x, y0 = img->dst_y, x, y;
	int x1 = x0 + img->w, y1 = y0 + img->h;
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 > subs_w) x1 = subs_w;
	if (y1 > subs_h) y1 = subs_h;
	if (x0 >= x1 || y0 >= y1 || opacity == 0)
		return;
	for (y = y0; y < y1; y++) {
		const u8 *m = img->bitmap + (y - img->dst_y) * img->stride + (x0 - img->dst_x);
		for (x = x0; x < x1; x++, m++) {
			int a = (*m * opacity + 127) / 255, da, oa;
			u8 *p;
			if (a == 0)
				continue;
			p = subs_px(x, y);
			da = p[0];
			oa = a + da * (255 - a) / 255;
			if (oa == 0)
				continue;
			p[1]  = (r * a + p[1]  * da * (255 - a) / 255) / oa;
			p[32] = (g * a + p[32] * da * (255 - a) / 255) / oa;
			p[33] = (b * a + p[33] * da * (255 - a) / 255) / oa;
			p[0]  = oa;
		}
	}
	if ((y0 + y1) / 2 < subs_h / 2) { // the group of the line: where its middle is
		if (subs_top_y1 == 0 || y0 < subs_top_y0) subs_top_y0 = y0;
		if (y1 > subs_top_y1) subs_top_y1 = y1;
	} else {
		if (subs_bot_y1 == 0 || y0 < subs_bot_y0) subs_bot_y0 = y0;
		if (y1 > subs_bot_y1) subs_bot_y1 = y1;
	}
	if (subs_x1 == 0) {
		subs_x0 = x0; subs_y0 = y0; subs_x1 = x1; subs_y1 = y1;
	} else {
		if (x0 < subs_x0) subs_x0 = x0;
		if (y0 < subs_y0) subs_y0 = y0;
		if (x1 > subs_x1) subs_x1 = x1;
		if (y1 > subs_y1) subs_y1 = y1;
	}
}

static int subs_draw(struct mp_eosd_image_list *images)
{
	struct mp_eosd_image *img;
	if (!images->changed)
		return VO_TRUE;
	img = eosd_image_first(images);
	if (!img) {
		subs_clear(); // nothing on screen any more: the picture stays for the next line
		return VO_TRUE;
	}
	if (!subs_alloc(mplayerwidth, mplayerheight))
		return VO_TRUE;
	subs_clear();
	for (; img; img = eosd_image_next(images))
		subs_blend(img);
	DCFlushRange(subs_tex, subs_w * subs_h * 4);
	return VO_TRUE;
}

// the frame libass draws for: the whole screen, the borders around the video
static int subs_res(struct mp_eosd_settings *res)
{
	res->w = mplayerwidth;
	res->h = mplayerheight;
	res->srcw = image_width;
	res->srch = image_height;
	// the picture as the video was opened: the letters keep their size and
	// shape whatever the Format (GX_SubsPicture moves them, user 01/12)
	res->ml = res->mr = (mplayerwidth > (int)gx_width) ? (mplayerwidth - gx_width) / 2 : 0;
	res->mt = res->mb = (mplayerheight > (int)gx_height) ? (mplayerheight - gx_height) / 2 : 0;
	return VO_TRUE;
}

/* DVD subtitles (pictures, spudec) in the same picture as the letters of
   libass (user 05/12): MPlayer scaled them and blended them into every
   frame, 4-5 ms of the 40 of a frame, 7-10% of the frames dropped with them
   on, and they moved with the Format instead of keeping their place. Here
   the picture is made only when the subtitle changes; the frame of the DVD
   (720x576) is laid where the video is drawn as it was opened, like the
   lines of libass (subs_res), and GX_SubsParts moves it as those */
// one line or group of lines of a DVD subtitle into the picture over the video
// kk: its size (the settings', smaller if wider than the screen), T: its top
// on the screen (spu_layout: each group grows around its own middle)
static void spu_part(const unsigned char *img, const unsigned char *aimg, int stride,
                     int x, int y, int w, int h, int fw, int fh, float kk, float T)
{
	int X, Y;
	// only the part with something drawn (user 08/12: the disc gives the
	// whole width, 720, for a line in the middle: made bigger, it went off
	// the right edge and was pushed to the left edge, the words off centre)
	{
		int cx0 = w, cx1 = -1, cy0 = h, cy1 = -1, i, j;
		for (j = 0; j < h; j++)
			for (i = 0; i < w; i++)
				if (aimg[j * stride + i]) {
					if (i < cx0) cx0 = i;
					if (i > cx1) cx1 = i;
					if (j < cy0) cy0 = j;
					if (j > cy1) cy1 = j;
				}
		if (cx1 < 0)
			return; // nothing to see
		img += cy0 * stride + cx0;
		aimg += cy0 * stride + cx0;
		x += cx0; y += cy0;
		w = cx1 - cx0 + 1; h = cy1 - cy0 + 1;
	}
	int vw = gx_width > 0 ? (int)gx_width : mplayerwidth;
	int vh = gx_height > 0 ? (int)gx_height : mplayerheight;
	int ox = (mplayerwidth - vw) / 2, oy = (mplayerheight - vh) / 2;
	// where the disc puts it on the video (the frame stretched as the video:
	// a 16:9 disc draws its letters narrow for that), then the size of the
	// settings around its middle, from its edge of the screen (bottom or top)
	float sx = (float)vw / fw * kk, sy = (float)vh / fh * kk;
	// made bigger around its own place: a line in the middle grows on both
	// sides, one near an edge grows away from it (user 08/12: a credit at
	// the bottom right lost its last letter off the screen)
	float L0 = ox + (float)x * vw / fw, W0 = (float)w * vw / fw;
	float f = ((float)x + w / 2.0f) / fw; // where its middle is, 0 left .. 1 right
	if (f < 0) f = 0;
	if (f > 1) f = 1;
	float L = L0 + (W0 - w * sx) * f;
	// inside the screen when it fits; wider than the screen: still centred
	// never further out than the disc put it, nor than 16 points from the
	// edge of the screen (a TV cuts its edges)
	if (w * sx <= mplayerwidth) {
		float right = L0 + W0 > mplayerwidth - 16 ? L0 + W0 : mplayerwidth - 16;
		float left = L0 < 16 ? L0 : 16;
		if (L + w * sx > right) L = right - w * sx;
		if (L < left) L = left;
		if (L + w * sx > mplayerwidth) L = mplayerwidth - w * sx;
		if (L < 0) L = 0;
	}
	if (T + h * sy > mplayerheight) T = mplayerheight - h * sy;
	if (T < 0) T = 0;
	int X0 = (int)floorf(L), X1 = (int)(L + w * sx + 0.999f);
	int Y0 = (int)T, Y1 = (int)(T + h * sy + 0.999f);
	if (X0 < 0) X0 = 0;
	if (X1 > subs_w) X1 = subs_w;
	if (Y1 > subs_h) Y1 = subs_h;
	if (X0 >= X1 || Y0 >= Y1)
		return;
	// smooth enlargement (user 08/12: pixel by pixel the letters came out
	// jagged): each point mixes the four pixels of the disc around it, with
	// the gray still multiplied by the opacity (as spudec keeps it), so the
	// clear pixels around a letter don't darken its edge
#define SPU_A(i) (aimg[i] ? 256 - aimg[i] : 0)
	for (Y = Y0; Y < Y1; Y++) {
		float fy = (Y + 0.5f - T) / sy - 0.5f;
		int y0i = (int)floorf(fy), y1i;
		float wy = fy - y0i;
		if (y0i < 0) { y0i = 0; wy = 0; }
		if (y0i >= h - 1) { y0i = h - 1; wy = 0; }
		y1i = y0i + 1 < h ? y0i + 1 : y0i;
		int r0 = y0i * stride, r1 = y1i * stride;
		for (X = X0; X < X1; X++) {
			float fx = (X + 0.5f - L) / sx - 0.5f;
			int x0i = (int)floorf(fx), x1i;
			float wx = fx - x0i;
			if (x0i < 0) { x0i = 0; wx = 0; }
			if (x0i >= w - 1) { x0i = w - 1; wx = 0; }
			x1i = x0i + 1 < w ? x0i + 1 : x0i;
			float w00 = (1 - wx) * (1 - wy), w01 = wx * (1 - wy), w10 = (1 - wx) * wy, w11 = wx * wy;
			float a = SPU_A(r0 + x0i) * w00 + SPU_A(r0 + x1i) * w01 + SPU_A(r1 + x0i) * w10 + SPU_A(r1 + x1i) * w11;
			if (a < 1)
				continue; // clear
			float g = img[r0 + x0i] * w00 + img[r0 + x1i] * w01 + img[r1 + x0i] * w10 + img[r1 + x1i] * w11;
			int v = (int)(g * 255 / a + 0.5f); // the gray was multiplied by the opacity
			int ia = (int)(a + 0.5f);
			u8 *p;
			if (v > 255) v = 255;
			if (ia > 255) ia = 255;
			p = subs_px(X, Y);
			p[0] = ia;
			p[1] = p[32] = p[33] = v;
		}
	}
#undef SPU_A
	if (subs_x1 == 0) {
		subs_x0 = X0; subs_y0 = Y0; subs_x1 = X1; subs_y1 = Y1;
	} else {
		if (X0 < subs_x0) subs_x0 = X0;
		if (Y0 < subs_y0) subs_y0 = Y0;
		if (X1 > subs_x1) subs_x1 = X1;
		if (Y1 > subs_y1) subs_y1 = Y1;
	}
	if ((Y0 + Y1) / 2 < subs_h / 2) {
		if (subs_top_y1 == 0 || Y0 < subs_top_y0) subs_top_y0 = Y0;
		if (Y1 > subs_top_y1) subs_top_y1 = Y1;
	} else {
		if (subs_bot_y1 == 0 || Y0 < subs_bot_y0) subs_bot_y0 = Y0;
		if (Y1 > subs_bot_y1) subs_bot_y1 = Y1;
	}
}

static int spu_shown; // a DVD subtitle is in the picture
void wii_menu_spu_highlight(uint32_t palette, int sx, int sy, int ex, int ey, const unsigned int *clut, unsigned int clut_serial);
int wii_menu_spu_update(void);
void wii_menu_spu_off(void);

/* A disc's menu (user 08/12): its buttons are a picture the disc lays over
   the video, and each disc lights the chosen button its own way (a writing
   in another colour, a line, an arrow, an outline around a crooked button)
   with the colours it gives for that button. Before, a box was drawn around
   the button: on a button that is not straight one could not tell which was
   chosen. Here the whole picture in the disc's colours, the chosen button
   with its "chosen" (or, for a moment, "pressed") colours, laid on the video
   where it is drawn now. menu_lit: the chosen button shows something of its
   own (else mplayer.c draws the box, as before) */
static int menu_shown;               // the menu's picture is in the layer
static int menu_y0, menu_y1;         // the rows where it shows something (multiples of 4)
static uint32_t menu_hlpal;          // the chosen button's colours (0: none)
static int menu_sx, menu_sy, menu_ex, menu_ey;
static unsigned int menu_clut[16], menu_clut_serial;
static int menu_have_clut, menu_dirty = 1;

void wii_menu_spu_highlight(uint32_t palette, int sx, int sy, int ex, int ey,
                            const unsigned int *clut, unsigned int clut_serial)
{
	if (palette != menu_hlpal || sx != menu_sx || sy != menu_sy || ex != menu_ex || ey != menu_ey) {
		menu_hlpal = palette;
		menu_sx = sx; menu_sy = sy; menu_ex = ex; menu_ey = ey;
		menu_dirty = 1;
	}
	if (clut && (!menu_have_clut || clut_serial != menu_clut_serial)) {
		memcpy(menu_clut, clut, sizeof(menu_clut));
		menu_clut_serial = clut_serial;
		menu_have_clut = 1;
		menu_dirty = 1;
	}
}

// the disc's colour (0x00YYCrCb, video levels) as the video's
static void menu_rgb(unsigned int c, u8 *rgb)
{
	float Y = 1.164f * ((int)((c >> 16) & 0xff) - 16);
	int cr = (int)((c >> 8) & 0xff) - 128, cb = (int)(c & 0xff) - 128;
	float v[3] = { Y + 1.596f * cr, Y - 0.392f * cb - 0.813f * cr, Y + 2.017f * cb };
	int i;
	for (i = 0; i < 3; i++)
		rgb[i] = v[i] < 0 ? 0 : (v[i] > 255 ? 255 : (u8)(v[i] + 0.5f));
}

static void menu_clear(void)
{
	if (menu_shown) {
		subs_clear();
		menu_shown = 0;
	}
}

// 1: the chosen button shows in the disc's picture, 0: it does not (the box),
// -1: no picture of the disc now (between two menus, or none yet)
int wii_menu_spu_update(void)
{
	static unsigned int last_serial;
	static int last_box[4], last_lit, last_log = -1;
	int x, y, w, h, l, t, r, b, X, Y, i;
	unsigned char *pix, pal[4], alpha[4];
	unsigned int serial;
	const char *why = NULL;
	if (!vo_spudec || !spudec_wii_menu_picture(vo_spudec, &x, &y, &w, &h, &pix, pal, alpha, &serial))
		why = "no picture of the disc now";
	else if (!menu_have_clut)
		why = "no colours of the disc";
	else if (!image_width || !image_height)
		why = "no video";
	if (why) {
		menu_clear();
		last_lit = -1;
		goto log;
	}
	GX_PictureBox(&l, &t, &r, &b);
	{
		// the video's place on the screen (MPlayer's units, the whole
		// picture) in the units of the layer (the menu's: its visible area
		// and zoom), so the buttons lie on the video's writings
		extern void ScreenAreaPictureToMenu(float fx, float fy, float *mx, float *my);
		float ml, mt, mr, mb;
		ScreenAreaPictureToMenu((float)l / mplayerwidth, (float)t / mplayerheight, &ml, &mt);
		ScreenAreaPictureToMenu((float)r / mplayerwidth, (float)b / mplayerheight, &mr, &mb);
		l = (int)floorf(ml + 0.5f); t = (int)floorf(mt + 0.5f);
		r = (int)floorf(mr + 0.5f); b = (int)floorf(mb + 0.5f);
	}
	if (r - l < 16 || b - t < 16) {
		why = "no place on the screen";
		menu_clear();
		last_lit = 0;
		goto log;
	}
	if (menu_shown && !menu_dirty && serial == last_serial && subs_tex &&
	    l == last_box[0] && t == last_box[1] && r == last_box[2] && b == last_box[3])
		return last_lit; // the same as drawn
	if (!subs_alloc(mplayerwidth, mplayerheight)) {
		why = "no memory";
		menu_shown = 0;
		last_lit = 0;
		goto log;
	}
	subs_clear();
	{
		// the colours of the four kinds of pixel: [0] as they are, [1] in the chosen button
		u8 rgb[2][4][3], a[2][4];
		static short colx[1024]; // the pixel of the disc for each point of the row
		float sx = (float)(r - l) / image_width, sy = (float)(b - t) / image_height;
		int X0 = (int)floorf(l + x * sx), X1 = (int)ceilf(l + (x + w) * sx);
		int Y0 = (int)floorf(t + y * sy), Y1 = (int)ceilf(t + (y + h) * sy);
		int lit = 0, ymin = subs_h, ymax = -1;
		for (i = 0; i < 4; i++) {
			int hc = (menu_hlpal >> (28 - 4 * i)) & 0xf, ha = (menu_hlpal >> (12 - 4 * i)) & 0xf;
			menu_rgb(menu_clut[pal[i] & 0xf], rgb[0][i]);
			a[0][i] = (alpha[i] & 0xf) * 17;
			menu_rgb(menu_clut[hc], rgb[1][i]);
			a[1][i] = menu_hlpal ? ha * 17 : a[0][i];
			if (!menu_hlpal)
				memcpy(rgb[1][i], rgb[0][i], 3);
		}
		if (X0 < 0) X0 = 0;
		if (Y0 < 0) Y0 = 0;
		if (X1 > subs_w) X1 = subs_w;
		if (Y1 > subs_h) Y1 = subs_h;
		if (X1 - X0 > 1024) X1 = X0 + 1024;
		for (X = X0; X < X1; X++) {
			int fx = (int)((X + 0.5f - l) / sx);
			colx[X - X0] = fx < x || fx >= x + w ? -1 : fx;
		}
		for (Y = Y0; Y < Y1; Y++) {
			int fy = (int)((Y + 0.5f - t) / sy);
			if (fy < y || fy >= y + h)
				continue;
			const unsigned char *row = pix + (fy - y) * w;
			int iny = menu_hlpal && fy >= menu_sy && fy <= menu_ey;
			for (X = X0; X < X1; X++) {
				int fx = colx[X - X0], k, in;
				u8 *p;
				if (fx < 0)
					continue;
				k = row[fx - x] & 3;
				in = iny && fx >= menu_sx && fx <= menu_ex;
				if (!a[in][k])
					continue;
				lit |= in;
				if (Y < ymin) ymin = Y;
				if (Y > ymax) ymax = Y;
				p = subs_px(X, Y);
				p[0] = a[in][k];
				p[1] = rgb[in][k][0];
				p[32] = rgb[in][k][1];
				p[33] = rgb[in][k][2];
			}
		}
		subs_x0 = X0; subs_y0 = Y0; subs_x1 = X1 > X0 ? X1 : 0; subs_y1 = Y1;
		// drawn over the video: only these rows. The disc's picture is
		// often as big as the frame and nearly all clear: the whole
		// 640x480 layer drawn at every frame made a moving menu drop frames
		menu_y0 = ymax < 0 ? 0 : (ymin & ~3);
		menu_y1 = ymax < 0 ? 0 : (((ymax + 1) + 3) & ~3);
		if (menu_y1 > subs_h) menu_y1 = subs_h;
		{
			static int logged_y0 = -1, logged_y1 = -1;
			if (menu_y0 != logged_y0 || menu_y1 != logged_y1) {
				printf("dvdnav: menu: its buttons' picture drawn in rows %d-%d of %d\n", menu_y0, menu_y1, subs_h);
				logged_y0 = menu_y0; logged_y1 = menu_y1;
			}
		}
		subs_top_y1 = subs_bot_y1 = 0;
		DCFlushRange(subs_tex, subs_w * subs_h * 4);
		menu_shown = 1;
		menu_dirty = 0;
		last_serial = serial;
		last_box[0] = l; last_box[1] = t; last_box[2] = r; last_box[3] = b;
		last_lit = lit;
		if (!lit)
			why = menu_hlpal ? "its colours show nothing there" : "the disc gives it no colours";
	}
log:
	// once for each change: why the disc's own picture does not light the
	// chosen button (the box may be drawn instead)
	if (last_log != last_lit) {
		if (last_lit <= 0)
			printf("dvdnav: menu: the chosen button not lit by the disc (%s)\n", why ? why : "?");
		last_log = last_lit;
	}
	return last_lit;
}

// out of a menu: its picture goes away
void wii_menu_spu_off(void)
{
	menu_clear();
	menu_dirty = 1;
}

/* Where the groups of lines of a DVD subtitle go and how big (user 08/12,
 * "Si alza il vento": a subtitle with lines in both halves of the picture,
 * made bigger, had its lines run into each other in the middle; before, the
 * lines of each half grew from one common edge and the gaps grew with them).
 * Now each group grows around its own middle, but never towards the group
 * above it: there the gap grows as the lines and the group moves down. Near an
 * edge of the screen a group moves in (never further out than the disc put
 * it, nor than 16 points from the edge: a TV cuts its edges). No room at the
 * bottom: the whole subtitle is made less big, down to the disc's own size. */
static void spu_layout(const unsigned char *aimg, int stride, int w, int y, int fw, int fh, float k,
                       int nb, const int *b0, const int *b1, float *kk, float *T)
{
	int vw = gx_width > 0 ? (int)gx_width : mplayerwidth;
	int vh = gx_height > 0 ? (int)gx_height : mplayerheight;
	int oy = (mplayerheight - vh) / 2;
	float Sv = (float)vh / fh;
	int wb[16], b, i, j;
	for (b = 0; b < nb; b++) { // the width with something drawn
		int c0 = w, c1 = -1;
		for (j = b0[b]; j < b1[b]; j++)
			for (i = 0; i < w; i++)
				if (aimg[j * stride + i]) {
					if (i < c0) c0 = i;
					if (i > c1) c1 = i;
				}
		wb[b] = c1 >= c0 ? c1 - c0 + 1 : 0;
	}
	float kt = k;
	for (;;) {
		int ok = 1;
		for (b = 0; b < nb; b++) {
			// wider than the screen (16 points kept on each side): smaller
			// until it fits (user 08/12: two signs at the two sides, cut)
			float wide = wb[b] * ((float)vw / fw) * kt;
			kk[b] = wide > mplayerwidth - 32 && wide > 0 ? kt * (mplayerwidth - 32) / wide : kt;
			float o = oy + (y + b0[b]) * Sv, H = (b1[b] - b0[b]) * Sv, N = H * kk[b];
			float lo = o < 16 ? o : 16, hi = o + H > mplayerheight - 16 ? o + H : mplayerheight - 16;
			T[b] = o + (H - N) / 2;
			if (T[b] + N > hi) T[b] = hi - N;
			if (T[b] < lo) T[b] = lo;
			// a line under another does not go up towards it: the gap grows
			// as the lines do, as on the disc (user 08/12: "Kaze tachinu"
			// rose under "Si alza il vento"; then, the disc's gap with bigger
			// letters, still too close); moved down instead, if there is room
			if (b > 0) {
				float above = T[b - 1] + (b1[b - 1] - b0[b - 1]) * Sv * kk[b - 1];
				float gap = (b0[b] - b1[b - 1]) * Sv * kt;
				if (T[b] < above + gap)
					T[b] = above + gap;
				if (T[b] + N > hi)
					ok = 0;
			}
		}
		if (ok || kt <= 1.0f)
			break;
		kt -= 0.05f;
		if (kt < 1.0f)
			kt = 1.0f;
	}
	if (kt < k)
		printf("subs: DVD subtitle with %d groups of lines made %.2f big, not %.2f: its lines would touch\n", nb, kt, k);
}

static void subs_spu(void)
{
	unsigned char *img, *aimg;
	int x, y, w, h, stride, fw, fh, changed, X, Y;
	extern _Bool wiiInDVDMenu(void);
	// never into the frame (sub.c): a disc's menu draws its buttons here in
	// its own colours (wii_menu_spu_update, called by mplayer.c)
	vo_spu_own_layer = 1;
	if (wiiInDVDMenu()) {
		spu_shown = 0; // the film's subtitles drawn again after the menu
		return;
	}
	if (menu_shown) // out of the menu: its buttons go away
		menu_clear();
	if (!vo_spudec)
		return;
	if (!vo_spu_own_layer || !sub_visibility || // subtitles off: none
	    !spudec_wii_picture(vo_spudec, &changed, &x, &y, &w, &h, &stride, &img, &aimg, &fw, &fh) || w <= 0 || h <= 0) {
		if (spu_shown) {
			subs_clear();
			spu_shown = 0;
		}
		return;
	}
	// the size of the subtitles in the settings (user 08/12: the DVD's could
	// not be made bigger): Normal 1, Small 0.8, Large 1.25, Extra Large 1.5
	extern float mplayer_ass_font_scale; // 1.5 for Normal (playback.cpp)
	float k = mplayer_ass_font_scale > 0 ? mplayer_ass_font_scale / 1.5f : 1;
	static float spu_k;
	if (spu_shown && !changed && subs_x1 != 0 && k == spu_k) // the same, still in the picture
		return;
	spu_k = k;
	if (!subs_alloc(mplayerwidth, mplayerheight)) {
		static int told;
		if (!told++) printf("subs: no memory for the DVD subtitles\n");
		return;
	}
	subs_clear();
	if (fw <= 0 || fh <= 0) {
		fw = image_width;
		fh = image_height;
	}
	// each group of lines on its own (user 08/12: a line at the top moved
	// up when one at the bottom came: the disc sends both in one picture,
	// made bigger as one it grew from the bottom); groups are apart by 8 empty rows
	{
		int j, i, start = -1, empty = 0, nb = 0, b;
		int b0[16], b1[16];
		for (j = 0; j <= h; j++) {
			int used = 0;
			if (j < h)
				for (i = 0; i < w && !used; i++)
					used = aimg[j * stride + i] != 0;
			if (used) {
				if (start < 0)
					start = j;
				empty = 0;
			} else if (start >= 0 && (++empty >= 8 || j == h)) {
				int end = j - empty + 1; // last used row + 1
				if (nb < 16) {
					b0[nb] = start; b1[nb] = end; nb++;
				} else
					b1[nb - 1] = end; // more groups: one with the last
				start = -1;
				empty = 0;
			}
		}
		float kk[16], T[16];
		spu_layout(aimg, stride, w, y, fw, fh, k, nb, b0, b1, kk, T);
		for (b = 0; b < nb; b++)
			spu_part(img + b0[b] * stride, aimg + b0[b] * stride, stride, x, y + b0[b], w, b1[b] - b0[b],
			         fw, fh, kk[b], T[b]);
	}
	DCFlushRange(subs_tex, subs_w * subs_h * 4);
	spu_shown = 1;
}
#endif

// for DrawMPlayerGui (video.cpp): the subtitles to draw over the video
// The Format (GX_SetFit) can make the picture bigger than when the lines
// were drawn for it: they move with its edge, the lines at the bottom down
// and the ones at the top up, never closer than SUBS_EDGE points to the edge
// of the screen (a TV cuts its edges), and never drawn again bigger or
// stretched (user 01/12: they stayed up; "not too low, not stretched, not
// bigger"). The lines at the top and at the bottom move each with their own
// edge: with one move for the whole picture, the lines at the bottom jumped
// when a line at the top came (user 01/12, an anime with signs at the top)
#define SUBS_EDGE 24
#define SUBS_GAP 16 // rows between the two groups to cut the picture in two
#ifdef CONFIG_ASS
// how far down to draw the rows y0..y1 of the picture (bottom: the lines at the bottom)
static int subs_shift(int y0, int y1, int bottom)
{
	int l, t, r, b, dy = 0;
	GX_PictureBox(&l, &t, &r, &b);
	if (b - t < 16)
		return 0;
	int t0 = (mplayerheight - (int)gx_height) / 2, b0 = t0 + gx_height; // as drawn for
	if (t0 < 0) t0 = 0;
	if (b0 > mplayerheight) b0 = mplayerheight;
	if (bottom) {
		int to = b < mplayerheight - SUBS_EDGE ? b : mplayerheight - SUBS_EDGE;
		if (to > b0 || b < b0) // further down only if the picture now goes there
			dy = to - b0;
	} else {
		int to = t > SUBS_EDGE ? t : SUBS_EDGE;
		if (to < t0 || t > t0)
			dy = to - t0;
	}
	if (dy > 0 && y1 + dy > mplayerheight - SUBS_EDGE / 2) // a line drawn low already stays
		dy = 0;
	return dy;
}

static void subs_part(GXSubsPart *p, int y0, int y1, int dy)
{
	p->data = subs_tex + y0 * subs_w * 4; // y0 a multiple of 4: whole rows of tiles
	p->w = subs_w;
	p->h = y1 - y0;
	p->y = y0 + dy;
}
#endif

// the pieces of the picture to draw (0 if no subtitles now): one, or two
// when the lines at the top and at the bottom move apart
int GX_SubsParts(GXSubsPart parts[2])
{
#ifdef CONFIG_ASS
	if (!subs_tex || subs_x1 == 0)
		return 0;
	if (menu_shown) { // a disc's menu: where the video is, not moved
		if (menu_y1 <= menu_y0)
			return 0; // nothing shows
		subs_part(&parts[0], menu_y0, menu_y1, 0);
		return 1;
	}
	int top = subs_top_y1 != 0, bot = subs_bot_y1 != 0;
	int dyTop = top ? subs_shift(subs_top_y0, subs_top_y1, 0) : 0;
	int dyBot = bot ? subs_shift(subs_bot_y0, subs_bot_y1, 1) : 0;
	if (top && bot && dyTop != dyBot) {
		int cut = (subs_top_y1 + 3) & ~3;
		if (cut + SUBS_GAP <= subs_bot_y0) {
			subs_part(&parts[0], 0, cut, dyTop);
			subs_part(&parts[1], cut, subs_h, dyBot);
			return 2;
		}
		dyTop = dyBot = 0; // one block over the middle: it stays as drawn
	}
	subs_part(&parts[0], 0, subs_h, bot ? dyBot : dyTop);
	return 1;
#else
	return 0;
#endif
}

static int inline query_format(uint32_t format)
{
	if (mp_get_chroma_shift(format, NULL, NULL, NULL))	// Accept any planar YUV format.
		return VFCAP_CSP_SUPPORTED | VFCAP_CSP_SUPPORTED_BY_HW | VFCAP_OSD | VFCAP_HWSCALE_UP | VFCAP_HWSCALE_DOWN | VFCAP_ACCEPT_STRIDE | VOCAP_NOSLICES
#ifdef CONFIG_ASS
			| VFCAP_EOSD // the subtitles over the video, not in the frames (fix494)
#endif
			;
	else return VO_FALSE;
}

#define WIDTH_WIDE 854

void wiiSetFullScreen()
{
	mplayerwidth = WIDTH_WIDE;
}

void wiiSetScreenNorm()
{
	if (CONF_GetAspectRatio() != CONF_ASPECT_16_9)
		mplayerwidth = vmode->fbWidth;
}

void reinit_video()
{
	ShutdownGui(); // tell GUI to shut down, MPlayer is ready to take over
	SetMPlayerSettings(); // pass settings from WiiMC into MPlayer

	GX_StartYUV(image_width, image_height, gx_width / 2, gx_height / 2 ); 
	GX_ConfigTextureYUV(image_width, image_height, chroma_width, chroma_height);	
}

static int config(uint32_t width, uint32_t height, uint32_t d_width,
          uint32_t d_height, uint32_t flags, char *title,
          uint32_t format)
{
	image_width = width;
	image_height = height;
	
	float screen_aspect = (float)mplayerwidth / (float)mplayerheight;
	float image_aspect = (float)d_width / (float)d_height;

	if (image_aspect > screen_aspect)
	{
		gx_width = mplayerwidth;
		gx_height = (f32)d_height * ((f32)mplayerwidth / (f32)d_width);
	}
	else
	{
		gx_width = (f32)d_width * ((f32)mplayerheight / (f32)d_height);
		gx_height = mplayerheight;
	}
	
	vo_screenheight = image_height;
	vo_screenwidth = image_width;
	
	int xs, ys;
	mp_get_chroma_shift(format, &xs, &ys, NULL);
	chroma_width=image_width >> xs;
	chroma_height=image_height >> ys;
	reinit_video();
	return 0;
}

static void uninit(void)
{
	image_width = 0;
	image_height = 0;
	slow_reset();
#ifdef CONFIG_ASS
	menu_shown = 0; // the next file's subtitles move with the Format again
	menu_dirty = 1;
	subs_free();
#endif
}

static void check_events(void)
{
}

static int valid_csp(void *p)
{
	int *csp = p;
	return *csp > 0 && *csp < MP_CSP_XYZ;
}

extern int colorspace;
extern int levelconv;

static const opt_t subopts[] = {
	{"colorspace", OPT_ARG_INT,  &colorspace, valid_csp},
	{"levelconv",  OPT_ARG_BOOL, &levelconv,  NULL},
	{NULL}
};


static int preinit(const char *arg)
{
	colorspace = MP_CSP_DEFAULT;
	levelconv = 1;

	subopt_parse(arg, subopts);

	if (CONF_GetAspectRatio() == CONF_ASPECT_16_9)
		mplayerwidth = WIDTH_WIDE; // 480 * 16 / 9

	vo_screenheight = mplayerheight;
	vo_screenwidth = mplayerwidth;
	vo_fs=1;

	return 0;
}

static int control(uint32_t request, void *data)
{
	switch (request)
	{
		case VOCTRL_QUERY_FORMAT:
			return query_format(*((uint32_t *)data));
		case VOCTRL_UPDATE_SCREENINFO:
            vo_screenwidth = mplayerheight;
            vo_screenheight = mplayerwidth;
            aspect_save_screenres(vo_screenwidth, vo_screenheight);
            return VO_TRUE; 

		case VOCTRL_DRAW_IMAGE:
			return draw_image(data);            
		case VOCTRL_RESET: // a seek: the frame kept is not the one to show
			slow_pending = 0;
			return VO_TRUE;
#ifdef CONFIG_ASS
		case VOCTRL_GET_EOSD_RES:
			return subs_res(data);
		case VOCTRL_DRAW_EOSD:
			return subs_draw(data);
#endif
		default:
			return VO_NOTIMPL;
	}
}

#ifndef CONFIG_ASS
void wii_menu_spu_highlight(uint32_t palette, int sx, int sy, int ex, int ey,
                            const unsigned int *clut, unsigned int clut_serial) {}
int wii_menu_spu_update(void) { return 0; }
void wii_menu_spu_off(void) {}
#endif
