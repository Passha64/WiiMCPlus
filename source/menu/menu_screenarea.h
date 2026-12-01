/****************************************************************************
 * WiiMC+
 *
 * menu_screenarea.h
 * The visible area of the screen (docs/SCREEN-AREA.md): where the menu is
 * drawn inside the picture the Wii sends, so that a TV that hides the edges
 * (overscan) or a well adjusted CRT that shows almost all of it can both use
 * the whole visible part. Saved in the settings (guiAreaLeft/Top/Width/
 * Height, in 640x480 units; 0, 0, 640, 480 = the whole picture, as before).
 ***************************************************************************/

#ifndef _MENU_SCREENAREA_H_
#define _MENU_SCREENAREA_H_

#include <ogc/gu.h>

// the projection of the menu for the area (video.cpp, ResetVideo_Menu)
void ScreenAreaOrtho(Mtx44 p);
// GUI thread, before drawing: the projection again if the area changed
void ScreenAreaApplyIfChanged();
// the calibration screen (Settings > Screen > Visible Area)
void ScreenAreaWindow();
// Calibrate the TV, the step of the edges: 1 Next, 0 Back (menu_calibrate.cpp)
int ScreenAreaEdgesPage(int step, int steps, void (*tool)(bool bars));
void ScreenAreaValue(char *out, int len);
// Settings > Screen > Interface Zoom: the menu a little bigger than the area
// (100-120%), so less of its margins is seen; videos keep the area
void ScreenAreaZoomChange();
void ScreenAreaZoomValue(char *out, int len);
// the part of the menu's coordinates (0..screenwidth x 0..screenheight) that
// is on the TV: all of it, or less with the Interface Zoom (its edges go past
// the visible area). For what must touch the visible edges (the logo of the
// video screensaver, user 25/11)
void ScreenAreaSeen(float *left, float *top, float *right, float *bottom);
// where a screensaver may draw (user 26/11: the same edges for all of them):
// the part seen (ScreenAreaSeen), and SCREENSAVER_EDGE less on every side if
// the visible area was never calibrated (how much the TV cuts is unknown)
#define SCREENSAVER_EDGE 24
void ScreenAreaSaverEdges(float *left, float *top, float *right, float *bottom);
// true if the visible area was calibrated (not the whole picture)
bool ScreenAreaCalibrated();
// the picture of a video: centred on the visible area and as big as it,
// then Settings > Screen > Screen Zoom / Screen Position on top (MPlayer:
// GX_SetScreenPos). The one place that sets them
void ScreenAreaVideo();
// a bar on the bottom edge (Back): drawn twice as tall, downwards, so it
// goes on past the visible area and no strip of the screen shows under it
// when the area is a few points short (with a TV that hides the edges it is
// never seen). Only the picture: the button keeps its size
class GuiImage;
void ScreenAreaBleedBottom(GuiImage *img);

// a picture of the whole screen as the TV got it (the still of a paused
// video: a copy of what MPlayer drew, already inside the area): drawn on the
// whole picture, not again inside the area and the zoom of the menu (it
// moved and shrank when a video was paused). Defined in menu_screenarea.cpp
#include "libwiigui/gui.h"
class GuiImageWholePicture : public GuiImage
{
	public:
		void Draw();
};

#endif
