/****************************************************************************
 * WiiMC+
 *
 * menu_screenarea.cpp
 * See menu_screenarea.h and docs/SCREEN-AREA.md.
 ***************************************************************************/

#include <gccore.h>
#include <stdio.h>
#include <unistd.h>
#include <ogc/conf.h>
#include <ogc/lwp_watchdog.h>

#include "libwiigui/gui.h"
#include "menu.h"
#include "look/look.h" // new look (docs/LOOK.md)
#include "menu_internal.h"
#include "menu_screenarea.h"
#include "menu_calibrate.h" // CalibrationTestPicture
#include "keys.h"
#include "settings.h"
#include "settings_table.h"
#include "utils/gettext.h"
#include "wiimc.h"

extern int screenwidth, screenheight; // video.cpp

static volatile bool areaChanged = false;
static volatile bool calibrating = false; // the frame shows the area itself, without the zoom

// the area in the menu's own units (screenwidth x screenheight)
static void Area(float *l, float *t, float *w, float *h)
{
	float sx = screenwidth / 640.0f, sy = screenheight / 480.0f;
	*l = WiiSettings.guiAreaLeft * sx;
	*t = WiiSettings.guiAreaTop * sy;
	*w = WiiSettings.guiAreaWidth * sx;
	*h = WiiSettings.guiAreaHeight * sy;
	// the zoom of the menu: bigger around the middle of the area, the edges
	// of the menu go a little past it (videos: ScreenAreaVideo, no zoom)
	float z = WiiSettings.guiZoom / 100.0f;
	if(z > 1.0f && !calibrating)
	{
		*l -= *w * (z - 1) / 2;
		*t -= *h * (z - 1) / 2;
		*w *= z;
		*h *= z;
	}
}

// the menu is drawn in 0..screenwidth x 0..screenheight; the picture shows
// it from left..left+width: the edges of the picture are where the menu's
// coordinates go beyond its own size
void ScreenAreaOrtho(Mtx44 p)
{
	float l, t, w, h;
	Area(&l, &t, &w, &h);
	float W = screenwidth, H = screenheight;
	float left = -l * W / w, right = (W - l) * W / w;
	float top = -t * H / h, bottom = (H - t) * H / h;
	guOrtho(p, top, bottom, left, right, 0, 300);
}

// a point of the whole picture (0..1 of its width and height) in the menu's
// own units, as the menu's drawing places it (ScreenAreaOrtho): the
// subtitles' layer is drawn that way (vo_gekko.c, a disc's menu laid on the
// video, user 08/12: its writings were smaller and off the video's)
extern "C" void ScreenAreaPictureToMenu(float fx, float fy, float *mx, float *my)
{
	float l, t, w, h;
	Area(&l, &t, &w, &h);
	float W = screenwidth, H = screenheight;
	*mx = (fx * W - l) * W / w;
	*my = (fy * H - t) * H / h;
}

void ScreenAreaApplyIfChanged()
{
	if(!areaChanged)
		return;
	areaChanged = false;
	Mtx44 p;
	ScreenAreaOrtho(p);
	GX_LoadProjectionMtx(p, GX_ORTHOGRAPHIC);
}

extern "C" void GX_SetScreenPos(int xshift, int yshift, float xzoom, float yzoom); // mplayer/osdep/gx_supp.c
extern "C" int mplayerwidth, mplayerheight; // gx_supp.c

void ScreenAreaVideo()
{
	// the visible area in MPlayer's units: its middle and its size against
	// the whole picture (y: MPlayer's positive shift goes down)
	float sx = mplayerwidth / 640.0f, sy = mplayerheight / 480.0f;
	int dx = (int)((WiiSettings.guiAreaLeft + WiiSettings.guiAreaWidth / 2.0f - 320) * sx);
	int dy = (int)((WiiSettings.guiAreaTop + WiiSettings.guiAreaHeight / 2.0f - 240) * sy);
	float zx = WiiSettings.guiAreaWidth / 640.0f, zy = WiiSettings.guiAreaHeight / 480.0f;

	float zoomH = WiiSettings.videoZoomHor;
	if(CONF_GetAspectRatio() == CONF_ASPECT_4_3 && WiiSettings.videoFull)
		zoomH *= 1.335f; // a 16:9 video filling a 4:3 TV
	GX_SetScreenPos(WiiSettings.videoXshift + dx, WiiSettings.videoYshift + dy,
		zoomH * zx, WiiSettings.videoZoomVert * zy);
}

void GuiImageWholePicture::Draw()
{
	Mtx44 p;
	guOrtho(p, 0, screenheight, 0, screenwidth, 0, 300); // the whole picture
	GX_LoadProjectionMtx(p, GX_ORTHOGRAPHIC);
	GuiImage::Draw();
	ScreenAreaOrtho(p); // back to the area (and the zoom) for the rest
	GX_LoadProjectionMtx(p, GX_ORTHOGRAPHIC);
}

void ScreenAreaBleedBottom(GuiImage *img)
{
	img->SetScaleY(2.0f); // grows from its top edge (GuiImage scales from the top left corner)
}

void ScreenAreaZoomChange()
{
	SettingNext("guiZoom");
	areaChanged = true; // the settings screen shows it at once
}

void ScreenAreaZoomValue(char *out, int len)
{
	snprintf(out, len, "%d%%", WiiSettings.guiZoom);
}

bool ScreenAreaCalibrated()
{
	return !(WiiSettings.guiAreaLeft == 0 && WiiSettings.guiAreaTop == 0 &&
	   WiiSettings.guiAreaWidth == 640 && WiiSettings.guiAreaHeight == 480);
}

void ScreenAreaSeen(float *left, float *top, float *right, float *bottom)
{
	// the menu fills the area at 100%; zoomed by z around the middle of the
	// area, only the middle 1/z of its coordinates is still inside it
	float z = WiiSettings.guiZoom > 100 ? WiiSettings.guiZoom / 100.0f : 1.0f;
	float W = screenwidth, H = screenheight;
	*left = W / 2 - W / (2 * z);
	*right = W / 2 + W / (2 * z);
	*top = H / 2 - H / (2 * z);
	*bottom = H / 2 + H / (2 * z);
}

void ScreenAreaSaverEdges(float *left, float *top, float *right, float *bottom)
{
	ScreenAreaSeen(left, top, right, bottom);
	float edge = ScreenAreaCalibrated() ? 0 : SCREENSAVER_EDGE;
	*left += edge;
	*top += edge;
	*right -= edge;
	*bottom -= edge;
}

void ScreenAreaValue(char *out, int len)
{
	if(!ScreenAreaCalibrated())
		snprintf(out, len, "%s", gettext("Whole picture"));
	else
		snprintf(out, len, "%d x %d", WiiSettings.guiAreaWidth, WiiSettings.guiAreaHeight);
}

/****************************************************************************
 * The calibration: a frame on the edges of the area, corner marks and a
 * cross in the middle. Arrows move it (or, after A, change its size); held,
 * they go on. "Reset", "Done"; B leaves without changes
 ***************************************************************************/
#define AREA_STEP 2

enum { DIR_UP = 1, DIR_DOWN = 2, DIR_LEFT = 4, DIR_RIGHT = 8 };

static u32 HeldDirs()
{
	u32 d = 0, w = userInput[0].wpad ? userInput[0].wpad->btns_h : 0;
	u16 p = userInput[0].pad.btns_h;
	if((w & (WPAD_BUTTON_UP | WPAD_CLASSIC_BUTTON_UP)) || (p & PAD_BUTTON_UP)) d |= DIR_UP;
	if((w & (WPAD_BUTTON_DOWN | WPAD_CLASSIC_BUTTON_DOWN)) || (p & PAD_BUTTON_DOWN)) d |= DIR_DOWN;
	if((w & (WPAD_BUTTON_LEFT | WPAD_CLASSIC_BUTTON_LEFT)) || (p & PAD_BUTTON_LEFT)) d |= DIR_LEFT;
	if((w & (WPAD_BUTTON_RIGHT | WPAD_CLASSIC_BUTTON_RIGHT)) || (p & PAD_BUTTON_RIGHT)) d |= DIR_RIGHT;
	return d;
}

// held now (the loop runs faster than the remotes are read: the press is
// found by the loop itself, from "not held" to "held")
static bool Held(u32 wmask, u16 pmask)
{
	u32 w = userInput[0].wpad ? userInput[0].wpad->btns_h : 0;
	return (w & wmask) || (userInput[0].pad.btns_h & pmask);
}

static void Clamp()
{
	int &l = WiiSettings.guiAreaLeft, &t = WiiSettings.guiAreaTop;
	int &w = WiiSettings.guiAreaWidth, &h = WiiSettings.guiAreaHeight;
	if(w < 480) w = 480;
	if(w > 720) w = 720;
	if(h < 360) h = 360;
	if(h > 540) h = 540;
	if(l < -80) l = -80;
	if(l > 80) l = 80;
	if(t < -60) t = -60;
	if(t > 60) t = 60;
}

// Settings > Screen > Visible Area: the page of the calibration's edges,
// alone (user 01/12: the style of the calibration, not the old frame).
// Cancel or B: the edges as they were; Done keeps them
void ScreenAreaWindow()
{
	int old[4] = { WiiSettings.guiAreaLeft, WiiSettings.guiAreaTop, WiiSettings.guiAreaWidth, WiiSettings.guiAreaHeight };
	bool done = ScreenAreaEdgesPage(0, 0, CalibrationTestPicture) == 1;
	if(!done)
	{
		WiiSettings.guiAreaLeft = old[0];
		WiiSettings.guiAreaTop = old[1];
		WiiSettings.guiAreaWidth = old[2];
		WiiSettings.guiAreaHeight = old[3];
		areaChanged = true;
	}
	printf("screen area: Visible Area %s (%d, %d, %d x %d)\n", done ? "done" : "cancelled",
		WiiSettings.guiAreaLeft, WiiSettings.guiAreaTop, WiiSettings.guiAreaWidth, WiiSettings.guiAreaHeight);
}

/****************************************************************************
 * Calibrate the TV, the step of the edges (the draft 6-Bordi): the whole
 * screen, four corners where the menu ends; the cross makes them wider or
 * narrower, A moves them all together instead. "Colour bars" and "Test
 * card" open the pictures (tool(true / false)). 1 Next, 0 Back (both keep
 * the edges: they are seen while they change). steps 0: alone (Visible
 * Area), no dots of the steps, Cancel and Done
 ***************************************************************************/
int ScreenAreaEdgesPage(int step, int steps, void (*tool)(bool bars))
{
	int W = screenwidth, H = screenheight;
	GuiWindow w(W, H);
	LookBox bg(W + 2 * LOOK_BG_OVER, H + 2 * LOOK_BG_OVER, look.bg, 0);
	bg.SetPosition(-LOOK_BG_OVER, -LOOK_BG_OVER);
	w.Append(&bg);
	// the corners: 34 long, 6 thick, at the edges of the menu
	LookBox *cor[8];
	int cx[8] = { 0, 0, W - 34, W - 6, 0, 0, W - 34, W - 6 };
	int cy[8] = { 0, 0, 0, 0, H - 6, H - 34, H - 6, H - 34 };
	for(int i = 0; i < 8; i++)
	{
		cor[i] = new LookBox(i % 2 ? 6 : 34, i % 2 ? 34 : 6, look.barLine, 0);
		cor[i]->SetPosition(cx[i], cy[i]);
		w.Append(cor[i]);
	}
	// the dots of the steps, in the middle
	LookBox *dot[6];
	char stepTxt[32];
	snprintf(stepTxt, sizeof(stepTxt), gettext("%d of %d"), step, steps);
	GuiText stepLbl(stepTxt, 15, look.text2);
	stepLbl.SetVisible(steps > 0);
	int dw = 0;
	for(int i = 1; i <= steps; i++) dw += (i == step ? 26 : 8) + 6;
	int x = W / 2 - (dw + 6 + stepLbl.GetTextWidth()) / 2;
	for(int i = 1; i <= steps && i <= 6; i++)
	{
		int ww = i == step ? 26 : 8;
		dot[i - 1] = new LookBox(ww, 8, i <= step ? look.barLine : look.track, 4);
		dot[i - 1]->SetPosition(x, 112);
		w.Append(dot[i - 1]);
		x += ww + 6;
	}
	stepLbl.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	stepLbl.SetPosition(x + 6, 116 - H / 2);
	w.Append(&stepLbl);

	GuiText title(gettext("Can you see all four corners?"), 24, look.text);
	title.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	title.SetPosition(0, 130);
	GuiText help(NULL, 16, look.text2), help2(gettext("Stop when the corners touch the edge of the TV."), 16, look.text2);
	help.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	help.SetPosition(0, 164);
	help.SetMaxWidth(W - 80);
	help2.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	help2.SetPosition(0, 186);
	help2.SetMaxWidth(W - 80);
	w.Append(&title);
	w.Append(&help);
	w.Append(&help2);

	GuiText barsTxt(gettext("Colour bars"), 16, look.text), cardTxt(gettext("Test card"), 16, look.text);
	int bw = barsTxt.GetTextWidth() + 28, kw = cardTxt.GetTextWidth() + 28;
	LookBox barsImg(bw, 30, look.strip, 15), barsOver(bw, 30, look.sel, 15);
	LookBox cardImg(kw, 30, look.strip, 15), cardOver(kw, 30, look.sel, 15);
	barsImg.SetRing(look.track, 2); cardImg.SetRing(look.track, 2);
	barsOver.SetRing(look.ring, 2); cardOver.SetRing(look.ring, 2);
	GuiButton barsBtn(bw, 30), cardBtn(kw, 30);
	barsBtn.SetPosition(W / 2 - (bw + 10 + kw) / 2, 222);
	cardBtn.SetPosition(W / 2 - (bw + 10 + kw) / 2 + bw + 10, 222);
	barsBtn.SetLabel(&barsTxt); barsBtn.SetImage(&barsImg); barsBtn.SetImageOver(&barsOver);
	cardBtn.SetLabel(&cardTxt); cardBtn.SetImage(&cardImg); cardBtn.SetImageOver(&cardOver);
	barsBtn.SetTrigger(trigA); cardBtn.SetTrigger(trigA);
	barsBtn.SetSelectable(false); cardBtn.SetSelectable(false);
	GuiText toolsTxt(gettext("Tools to set brightness and colours of the TV"), 14, look.text2);
	toolsTxt.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	toolsTxt.SetPosition(0, 260);
	w.Append(&barsBtn);
	w.Append(&cardBtn);
	w.Append(&toolsTxt);

	// Back and Next (the other pages of the calibration: 180 x 44, 18 from the bottom)
	GuiText backTxt(gettext(steps ? "Go back" : "Cancel"), 18, look.text), nextTxt(gettext(steps ? "Next step" : "Done"), 18, look.text);
	LookBox backImg(180, 44, look.row, 22), backOver(180, 44, look.row, 22);
	LookBox nextImg(180, 44, look.sel, 22), nextOver(180, 44, look.sel, 22);
	backImg.SetRing(look.track, 2); backOver.SetRing(look.text, 3);
	nextImg.SetRing(look.ring, 3); nextOver.SetRing(look.text, 3);
	GuiButton backBtn(180, 44), nextBtn(180, 44);
	backBtn.SetPosition(LOOK_MARGIN, H - 18 - 44);
	nextBtn.SetPosition(W - LOOK_MARGIN - 180, H - 18 - 44);
	backBtn.SetLabel(&backTxt); backBtn.SetImage(&backImg); backBtn.SetImageOver(&backOver);
	nextBtn.SetLabel(&nextTxt); nextBtn.SetImage(&nextImg); nextBtn.SetImageOver(&nextOver);
	backBtn.SetTrigger(trigA); nextBtn.SetTrigger(trigA);
	backBtn.SetSelectable(false); nextBtn.SetSelectable(false);
	backBtn.SetEffectGrow(); nextBtn.SetEffectGrow();
	w.Append(&backBtn);
	w.Append(&nextBtn);

	calibrating = true;
	areaChanged = true;
	SuspendGui();
	u32 others = mainWindow->GetSize();
	bool *wasVisible = new bool[others ? others : 1];
	for(u32 i = 0; i < others; i++)
	{
		GuiElement *e = mainWindow->GetGuiElementAt(i);
		wasVisible[i] = e && e->IsVisible();
		if(e) e->GuiElement::SetVisible(false); // only its own flag: a window passed it to its parts, and back on it lit the hidden ones (the help strip, 28/11)
	}
	mainWindow->SetState(STATE_DISABLED);
	mainWindow->Append(&w);
	w.SetState(STATE_DEFAULT);
	ResumeGui();

	bool moveMode = false, refresh = true;
	bool aWas = true, bWas = true;
	u64 opened = gettime();
	KeyRepeat arrows = KEY_REPEAT_STRICT(400, 40);
	int ret = -1;
	printf("screen area: edges of the calibration (%d, %d, %d x %d)\n", WiiSettings.guiAreaLeft,
		WiiSettings.guiAreaTop, WiiSettings.guiAreaWidth, WiiSettings.guiAreaHeight);

	while(ret < 0 && !guiShutdown)
	{
		usleep(THREAD_SLEEP);
		SIM_FRAME();
		if(refresh)
		{
			refresh = false;
			help.SetText(moveMode ? gettext("With the cross you move them all together, with A you widen or narrow them again.")
				: gettext("With the cross widen or narrow, with A move them all together."));
		}
		if(nextBtn.GetState() == STATE_CLICKED) { ret = 1; break; }
		if(backBtn.GetState() == STATE_CLICKED) { ret = 0; break; }
		bool tl = barsBtn.GetState() == STATE_CLICKED, tc = cardBtn.GetState() == STATE_CLICKED;
		if(tl || tc)
		{
			barsBtn.ResetState();
			cardBtn.ResetState();
			w.SetVisible(false);
			if(tool) tool(tl);
			w.SetVisible(true);
			mainWindow->SetState(STATE_DISABLED);
			w.SetState(STATE_DEFAULT);
			aWas = bWas = true;
			continue;
		}
		bool aNow = Held(WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A, PAD_BUTTON_A);
		bool bNow = Held(WPAD_BUTTON_B | WPAD_CLASSIC_BUTTON_B, PAD_BUTTON_B);
		bool early = diff_msec(opened, gettime()) < 500;
		bool aPress = aNow && !aWas && !early, bPress = bNow && !bWas && !early;
		aWas = aNow;
		bWas = bNow;
		if(bPress) { ret = 0; break; }
		WPADData *wp = userInput[0].wpad;
		bool onButton = wp && wp->ir.valid &&
			(backBtn.IsInside(wp->ir.x, wp->ir.y) || nextBtn.IsInside(wp->ir.x, wp->ir.y) ||
			 barsBtn.IsInside(wp->ir.x, wp->ir.y) || cardBtn.IsInside(wp->ir.x, wp->ir.y));
		if(aPress && !onButton)
		{
			moveMode = !moveMode;
			refresh = true;
		}
		u32 dirs = HeldDirs();
		if(KeyRepeatUpdate(&arrows, (int)dirs))
		{
			int dx = (dirs & DIR_RIGHT ? AREA_STEP : 0) - (dirs & DIR_LEFT ? AREA_STEP : 0);
			int dy = (dirs & DIR_DOWN ? AREA_STEP : 0) - (dirs & DIR_UP ? AREA_STEP : 0);
			if(!moveMode)
			{
				WiiSettings.guiAreaWidth += dx * 2;
				WiiSettings.guiAreaLeft -= dx;
				WiiSettings.guiAreaHeight -= dy * 2; // up: taller
				WiiSettings.guiAreaTop += dy;
			}
			else
			{
				WiiSettings.guiAreaLeft += dx;
				WiiSettings.guiAreaTop += dy;
			}
			Clamp();
			areaChanged = true;
		}
	}
	if(ret < 0) ret = 0;
	calibrating = false;
	areaChanged = true;
	printf("screen area: edges %s (%d, %d, %d x %d)\n", ret ? "next" : "back",
		WiiSettings.guiAreaLeft, WiiSettings.guiAreaTop, WiiSettings.guiAreaWidth, WiiSettings.guiAreaHeight);

	SuspendGui();
	mainWindow->Remove(&w);
	for(u32 i = 0; i < others && i < mainWindow->GetSize(); i++)
	{
		GuiElement *e = mainWindow->GetGuiElementAt(i);
		if(e) e->GuiElement::SetVisible(wasVisible[i]);
	}
	delete[] wasVisible;
	mainWindow->SetState(STATE_DEFAULT);
	ResumeGui();
	for(int i = 0; i < 8; i++) delete cor[i];
	for(int i = 0; i < steps && i < 6; i++) delete dot[i];
	// the A or B that answered: let go first
	for(int i = 0; i < 5000 && !guiShutdown && (Held(WPAD_BUTTON_A | WPAD_BUTTON_B | WPAD_CLASSIC_BUTTON_A | WPAD_CLASSIC_BUTTON_B, PAD_BUTTON_A | PAD_BUTTON_B)); i++)
		usleep(200);
	return ret;
}
