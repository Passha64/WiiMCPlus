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
#include "osdep/keycodes.h"
#include "osdep/gx_supp.h"
#include "fastmemcpy.h"
#include "csputils.h"
#include "../../utils/mem2_manager.h"
#ifdef CONFIG_ASS
#include "sub/eosd.h"
#endif

#include <gccore.h>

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

static int draw_slice(uint8_t *image[], int stride[], int w, int h, int x, int y)
{
	GX_FillTextureYUV(image, stride);
	return 0;
}

static void draw_osd(void)
{
	vo_draw_text(image_width, image_height, vo_draw_alpha_gekko);
}

static uint32_t draw_image(mp_image_t *mpi)
{
	if (mpi->flags & MP_IMGFLAG_PLANAR)
		GX_FillTextureYUV(mpi->planes, mpi->stride);

	return VO_TRUE;
}

static void flip_page(void)
{
	GX_RenderTexture();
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

static void subs_free(void)
{
	if (subs_tex)
		free(subs_tex);
	subs_tex = NULL;
	subs_w = subs_h = 0;
	subs_x1 = 0;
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
	res->ml = res->mr = (mplayerwidth > (int)gx_width) ? (mplayerwidth - gx_width) / 2 : 0;
	res->mt = res->mb = (mplayerheight > (int)gx_height) ? (mplayerheight - gx_height) / 2 : 0;
	return VO_TRUE;
}
#endif

// for DrawMPlayerGui (video.cpp): the subtitles to draw over the video, NULL if none now
u8 *GX_SubsPicture(int *w, int *h)
{
#ifdef CONFIG_ASS
	if (!subs_tex || subs_x1 == 0)
		return NULL;
	*w = subs_w;
	*h = subs_h;
	return subs_tex;
#else
	return NULL;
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
#ifdef CONFIG_ASS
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
