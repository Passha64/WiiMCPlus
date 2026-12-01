/****************************************************************************
 * WiiMC
 * Tantric 2009-2012
 *
 * video.h
 * Video routines
 ***************************************************************************/

#ifndef _VIDEO_H_
#define _VIDEO_H_

#include <ogcsys.h>
#include "main/player_events.h" // video.h is also included by MPlayer, which has no path to main/ // DrawMPlayerGui()

#ifdef __cplusplus
extern "C" {
#endif

#define MAX_TEX_WIDTH 854
#define MAX_TEX_HEIGHT 480

#define MAX_WIDTH 1280
#define MAX_HEIGHT 1024

void InitVideo();
void InitVideo2();
void StopGX();
void ResetVideo_Menu();
void Menu_Render();
// false if the picture lies outside the Wii's memory or has a silly size (it would hang the GX)
bool DrawTexOk(const void *data, u16 width, u16 height);
void Menu_DrawImg(f32 xpos, f32 ypos, u16 width, u16 height, u8 data[], f32 degrees, f32 scaleX, f32 scaleY, u8 alphaF, u8 format);
void Menu_DrawImgColor(f32 xpos, f32 ypos, u16 width, u16 height, u8 data[], f32 degrees, f32 scaleX, f32 scaleY, GXColor color, u8 format);
void Menu_DrawRectangle(f32 x, f32 y, f32 width, f32 height, GXColor color, u8 filled);
void SetMplTiled();
void SetMplTiledOff();
void SetInterlaceOff();
bool Video576pOn();      // the picture is 576p now
void SetInterlace();

extern GXRModeObj *vmode;
extern int screenheight;
extern int screenwidth;
extern u8 * videoScreenshot;
extern u32 FrameTimer;
extern bool drawGui;

#ifdef __cplusplus
}
#endif

#endif
