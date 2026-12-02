/****************************************************************************
*   gx_supp.h - Generic GX Scaler 
*   softdev 2007
*   dhewg 2008
*   sepp256 2008 - Coded YUV->RGB conversion in TEV.
*
*   This program is free software; you can redistribute it and/or modify
*   it under the terms of the GNU General Public License as published by
*   the Free Software Foundation; either version 2 of the License, or
*   (at your option) any later version.
*
*   This program is distributed in the hope that it will be useful,
*   but WITHOUT ANY WARRANTY; without even the implied warranty of
*   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
*   GNU General Public License for more details.
*
*   You should have received a copy of the GNU General Public License along
*   with this program; if not, write to the Free Software Foundation, Inc.,
*   51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
*
* NGC GX Video Functions
*
* These are pretty standard functions to setup and use GX scaling.
****************************************************************************/
#ifndef _WII_GX_SUPP_H_
#define _WII_GX_SUPP_H_

#include <gccore.h>

#ifdef __cplusplus
extern "C" {
#endif

extern GXRModeObj *vmode;

void GX_InitVideo();
void GX_SetScreenPos(int xshift, int yshift, float xzoom, float yzoom);
// WiiMC+ (24/11, the Format button of the video bar): how the picture fits
// the screen, for the video playing (back to whole at every new video):
// 0 whole (bands where needed), 1 fill (no bands, the edges cut),
// 2 stretch (the whole screen, the picture widened or made taller)
void GX_SetFit(int mode);
int GX_GetFit();
int GX_FitUseful(int mode);
void GX_PictureBox(int *left, int *top, int *right, int *bottom);
// the subtitles over the video (vo_gekko.c): pieces of one RGBA8 picture as
// big as the screen, each drawn at its own height (the lines at the top and
// at the bottom follow each their own edge of the video, docs/SUBTITLES.md)
typedef struct { u8 *data; int w, h, y; } GXSubsPart;
int GX_SubsParts(GXSubsPart parts[2]);
void GX_FileStarts(const char *file); // a new file: the Format back to Original // the Format changes the picture of this video
void DrawMPlayer();
void GX_StartYUV(u16 width, u16 height, u16 haspect, u16 vaspect);
void GX_RenderTexture();
void GX_AllocTextureMemory();
void GX_FillTextureYUV(u8 *buffer[3], int stride[3]);
void GX_ConfigTextureYUV(u16 width, u16 height, u16 chroma_width, u16 chroma_height);
void vo_draw_alpha_gekko(int x0, int y0, int w, int h, unsigned char *src, unsigned char *srca, int stride);

#ifdef __cplusplus
}
#endif

#endif
