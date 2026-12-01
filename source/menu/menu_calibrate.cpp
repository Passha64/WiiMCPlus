/****************************************************************************
 * WiiMC+ menu_calibrate.cpp
 * "Calibrate the TV" (user 27-28/11, the drafts 1-Home ... 7-Fatto, 10-13):
 * a few questions in place of the old items of Screen (Deflicker, VI width,
 * Enhanced Resolution, Double Strike, Interlacing, Visible Area, Zoom and
 * Position of the videos) and of Audio Delay in Videos.
 *
 * It starts from what the Wii already knows (4:3 or 16:9, 50/60 Hz, 480p,
 * sound) and asks the rest: the kind of TV, the videos watched most (only
 * with the component cable and 480p: the 576p), where the sound comes
 * from, the edges (menu_screenarea.cpp, ScreenAreaEdgesPage). At the end
 * what it set, in words.
 *
 * Every step is a whole page as the drafts: the bar of the areas at the
 * top, the path "Settings > Calibrate the TV > TV", the dots of the steps,
 * the choices with their round mark, Back and Next at the bottom. The
 * Wii's setup when it was done is kept (calWii): if it changes (another
 * TV), the strip at the top of Settings asks to do it again.
 *
 * Here too: the 576p (the panel of its three choices, the test of 10 s on
 * the whole screen, the message when the TV does not accept it).
 ***************************************************************************/

#include <gccore.h>
#include <ogcsys.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <vector>
#include <malloc.h>
#include <math.h>
#include <wiiuse/wpad.h>
#include <ogc/lwp_watchdog.h>

#include "libwiigui/gui.h"
#include "look/look.h"
#include "menu.h"
#include "menu_internal.h"
#include "menu_settings.h"
#include "menu_screenarea.h"
#include "menu_calibrate.h"
#include "filelist.h"
#include "settings.h"
#include "wiimc.h"
#include "video.h"
#include "input.h"
#include "player.h"
#include "utils/gettext.h"

extern int screenwidth, screenheight;

// what the Wii says now, in one number (0 is "never done")
int CalibrationWiiNow()
{
	int aspect = CONF_GetAspectRatio() == CONF_ASPECT_16_9 ? 1 : 0;
	int prog = CONF_GetProgressiveScan() > 0 ? 1 : 0;
	int rgb60 = CONF_GetEuRGB60() > 0 ? 1 : 0;
	int mode = CONF_GetVideo();
	if(mode < 0 || mode > 3) mode = 0;
	return 1 + aspect + 2 * prog + 4 * rgb60 + 8 * mode;
}

int CalibrationState()
{
	if(WiiSettings.calWii == 0)
		return CAL_NEVER;
	return WiiSettings.calWii == CalibrationWiiNow() ? CAL_DONE : CAL_CHANGED;
}

// the line of the strip at the top of Settings (the drafts 1-Home, 1b)
void CalibrationLine(char *out, int len)
{
	int s = CalibrationState();
	bool wide = CONF_GetAspectRatio() == CONF_ASPECT_16_9;
	if(s == CAL_NEVER)
		snprintf(out, len, "%s", gettext("To do: TV, sound and edges of the screen"));
	else if(s == CAL_CHANGED)
	{
		bool prog = CONF_GetProgressiveScan() > 0;
		snprintf(out, len, gettext("The Wii is now at %s and %s: did you change TV?"),
			wide ? "16:9" : "4:3", prog ? "480p" : "480i");
	}
	else
		snprintf(out, len, "%s \xc2\xb7 %s %s \xc2\xb7 %s", gettext("Calibrated"),
			WiiSettings.calTv == 2 ? gettext("Flat TV") : gettext("Tube TV"), wide ? "16:9" : "4:3",
			WiiSettings.calAudio == 2 ? gettext("sound from the sound system") : gettext("sound from the TV"));
}

/****************************************************************************
 * a page: everything it shows is kept here and freed with it
 ***************************************************************************/
#define CAL_X   LOOK_MARGIN                 // the content: from 36 ...
#define CAL_W   (screenwidth - 2 * LOOK_MARGIN) // ... to the other margin: 568 in 4:3, wider in
                                            // 16:9 (it was 640 fixed: box at 2/3 of a 16:9
                                            // screen, values out of it; user 28/11, LCD)
#define CAL_TOP 112                         // under the path (the drafts)
#define BTN_W   180
#define BTN_H   44
#define BTN_Y   (480 - 18 - BTN_H)

static void LetGo()
{
	// the A or B that answered is still down: let go first
	for(int i = 0; i < 5000 && !guiShutdown; i++)
	{
		WPADData *wp = userInput[0].wpad;
		bool held = (wp && (wp->btns_h & (WPAD_BUTTON_A | WPAD_BUTTON_B | WPAD_CLASSIC_BUTTON_A | WPAD_CLASSIC_BUTTON_B))) ||
			(userInput[0].pad.btns_h & (PAD_BUTTON_A | PAD_BUTTON_B));
		if(!held)
			break;
		usleep(200);
	}
}

struct Keys { bool a, b, up, down, left, right, pointing; };
static Keys ReadKeys()
{
	Keys k;
	WPADData *wp = userInput[0].wpad;
	u32 d = wp ? wp->btns_d : 0;
	u16 gd = userInput[0].pad.btns_d;
	k.pointing = wp && wp->ir.valid;
	k.a = (d & (WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A)) || (gd & PAD_BUTTON_A);
	k.b = (d & (WPAD_BUTTON_B | WPAD_CLASSIC_BUTTON_B)) || (gd & PAD_BUTTON_B);
	k.up = (d & (WPAD_BUTTON_UP | WPAD_CLASSIC_BUTTON_UP)) || (gd & PAD_BUTTON_UP);
	k.down = (d & (WPAD_BUTTON_DOWN | WPAD_CLASSIC_BUTTON_DOWN)) || (gd & PAD_BUTTON_DOWN);
	k.left = (d & (WPAD_BUTTON_LEFT | WPAD_CLASSIC_BUTTON_LEFT)) || (gd & PAD_BUTTON_LEFT);
	k.right = (d & (WPAD_BUTTON_RIGHT | WPAD_CLASSIC_BUTTON_RIGHT)) || (gd & PAD_BUTTON_RIGHT);
	return k;
}

class CalPage
{
	public:
		GuiWindow win;
		std::vector<GuiElement *> own;
		std::vector<GuiImageData *> data;
		bool shown, isDisabled;

		// whole: also over the bar of the areas (the edges, the 576p test)
		CalPage(bool whole, bool dim = false) : win(screenwidth, screenheight), shown(false), isDisabled(false)
		{
			if(dim)
			{
				LookBox *v = new LookBox(screenwidth + 2 * LOOK_BG_OVER, screenheight + 2 * LOOK_BG_OVER, (GXColor){0, 0, 0, 140}, 0);
				v->SetPosition(-LOOK_BG_OVER, -LOOK_BG_OVER);
				Add(v);
				return;
			}
			int top = whole ? -LOOK_BG_OVER : LOOK_TOPBAR + 3;
			LookBox *bg = new LookBox(screenwidth + 2 * LOOK_BG_OVER, screenheight + LOOK_BG_OVER - top, look.bg, 0);
			bg->SetPosition(-LOOK_BG_OVER, top);
			Add(bg);
		}
		~CalPage()
		{
			Hide();
			for(size_t i = 0; i < own.size(); i++) delete own[i];
			for(size_t i = 0; i < data.size(); i++) delete data[i];
		}
		GuiElement *Add(GuiElement *e) { own.push_back(e); win.Append(e); return e; }

		GuiText *Text(const char *t, int size, GXColor c, int x, int y, int maxw = 0, bool wrap = false)
		{
			GuiText *g = new GuiText(t, size, c);
			g->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
			g->SetPosition(x, y);
			if(wrap && maxw) g->SetWrap(true, maxw);
			else if(maxw) g->SetMaxWidth(maxw);
			Add(g);
			return g;
		}
		GuiText *Centre(const char *t, int size, GXColor c, int y, int maxw = CAL_W)
		{
			GuiText *g = new GuiText(t, size, c);
			g->SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
			g->SetPosition(0, y);
			g->SetWrap(true, maxw);
			Add(g);
			return g;
		}
		LookBox *Box(int x, int y, int w, int h, GXColor fill, int r, GXColor ring = (GXColor){0, 0, 0, 0}, int ringW = 0)
		{
			LookBox *b = new LookBox(w, h, fill, r);
			if(ringW) b->SetRing(ring, ringW);
			b->SetPosition(x, y);
			Add(b);
			return b;
		}
		// "Settings > Calibrate the TV > TV" in the line under the bar
		void Path(const char *mid, const char *last)
		{
			char first[160];
			if(mid)
				snprintf(first, sizeof(first), "%s \xe2\x80\xba %s \xe2\x80\xba ", gettext("Settings"), mid);
			else
				snprintf(first, sizeof(first), "%s \xe2\x80\xba ", gettext("Settings"));
			GuiText *a = new GuiText(first, LOOK_PATH, look.text2);
			a->SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
			a->SetPosition(LOOK_MARGIN, LOOK_NAV_Y + 20 - screenheight / 2);
			Add(a);
			GuiText *b = new GuiText(last, LOOK_PATH, look.text);
			b->SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
			b->SetPosition(LOOK_MARGIN + a->GetTextWidth(), LOOK_NAV_Y + 20 - screenheight / 2);
			Add(b);
		}
		// the dots of the steps and "1 of 3" (centre: in the middle of the screen)
		void Steps(int n, int total, int x, int y, bool centre = false)
		{
			char t[32];
			snprintf(t, sizeof(t), gettext("%d of %d"), n, total);
			GuiText *g = new GuiText(t, 15, look.text2);
			int w = 0;
			for(int i = 1; i <= total; i++) w += (i == n ? 26 : 8) + 6;
			w += 6 + g->GetTextWidth();
			if(centre) x = screenwidth / 2 - w / 2;
			for(int i = 1; i <= total; i++)
			{
				int dw = i == n ? 26 : 8;
				Box(x, y, dw, 8, i <= n ? look.barLine : look.track, 4);
				x += dw + 6;
			}
			g->SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
			g->SetPosition(x + 6, y + 4 - screenheight / 2);
			Add(g);
		}
		// a button of the drafts: 180 x 44, the second one (main) lit
		GuiButton *Button(const char *label, int x, int y, bool main, int w = BTN_W)
		{
			GuiText *t = new GuiText(label, 18, look.text);
			t->SetMaxWidth(w - 16);
			LookBox *img = new LookBox(w, BTN_H, main ? look.sel : look.row, BTN_H / 2);
			img->SetRing(main ? look.ring : look.track, main ? 3 : 2);
			LookBox *over = new LookBox(w, BTN_H, main ? look.sel : look.row, BTN_H / 2);
			over->SetRing(look.text, 3);
			GuiButton *b = new GuiButton(w, BTN_H);
			b->SetPosition(x, y);
			b->SetLabel(t);
			b->SetImage(img);
			b->SetImageOver(over);
			b->SetTrigger(trigA);
			b->SetSelectable(false);
			b->SetEffectGrow();
			own.push_back(t); own.push_back(img); own.push_back(over);
			Add(b);
			return b;
		}
		// a small pill ("Colour bars", "-", "+")
		GuiButton *Pill(const char *label, int x, int y, int w = 0)
		{
			GuiText *t = new GuiText(label, 16, look.text);
			if(!w) w = t->GetTextWidth() + 28;
			LookBox *img = new LookBox(w, 30, look.strip, 15);
			img->SetRing(look.track, 2);
			LookBox *over = new LookBox(w, 30, look.sel, 15);
			over->SetRing(look.ring, 2);
			GuiButton *b = new GuiButton(w, 30);
			b->SetPosition(x, y);
			b->SetLabel(t);
			b->SetImage(img);
			b->SetImageOver(over);
			b->SetTrigger(trigA);
			b->SetSelectable(false);
			own.push_back(t); own.push_back(img); own.push_back(over);
			Add(b);
			return b;
		}
		GuiImage *Icon(const u8 *png, int x, int y, GXColor tint)
		{
			GuiImageData *d = new GuiImageData(png);
			data.push_back(d);
			GuiImage *i = new GuiImage(d);
			i->SetPosition(x, y);
			i->SetTint(tint);
			Add(i);
			return i;
		}

		void Show()
		{
			CancelAction();
			isDisabled = mainWindow->Find(disabled);
			SuspendGui();
			mainWindow->SetState(STATE_DISABLED);
			mainWindow->Append(&win);
			win.SetState(STATE_DEFAULT);
			ResumeGui();
			shown = true;
		}
		void Hide()
		{
			if(!shown)
				return;
			shown = false;
			SuspendGui();
			mainWindow->Remove(&win);
			mainWindow->SetState(STATE_DEFAULT);
			ResumeGui();
		}
};

/****************************************************************************
 * the choices: a card with a round mark, the name, a line under it
 ***************************************************************************/
struct CalChoice { const char *title, *desc; };

struct Choices
{
	int n, sel;
	GuiButton *btn[4];
	LookBox *bg[4], *over[4], *dot[4];

	void Make(CalPage *p, const CalChoice *ch, int count, int cur, int x, int y, int w, int h, bool sideBySide)
	{
		n = count; sel = cur;
		for(int i = 0; i < n; i++)
		{
			int bx = sideBySide ? x + i * (w + 8) : x, by = sideBySide ? y : y + i * (h + 8);
			bg[i] = new LookBox(w, h, look.row, 10);
			over[i] = new LookBox(w, h, look.row, 10);
			over[i]->SetRing(look.ring, 3);
			GuiText *t = new GuiText(gettext(ch[i].title), 19, look.text);
			t->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
			t->SetPosition(48, h / 2 - 22);
			t->SetMaxWidth(w - 60);
			GuiText *d = new GuiText(gettext(ch[i].desc), 16, look.text2);
			d->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
			d->SetPosition(48, h / 2 + 2);
			d->SetMaxWidth(w - 60);
			btn[i] = new GuiButton(w, h);
			btn[i]->SetPosition(bx, by);
			btn[i]->SetImage(bg[i]);
			btn[i]->SetImageOver(over[i]);
			btn[i]->SetLabel(t, 0);
			btn[i]->SetLabel(d, 1);
			btn[i]->SetTrigger(trigA);
			btn[i]->SetSelectable(false);
			p->own.push_back(bg[i]); p->own.push_back(over[i]); p->own.push_back(t); p->own.push_back(d);
			p->Add(btn[i]);
			dot[i] = p->Box(bx + 15, by + h / 2 - 10, 20, 20, look.row, 10, look.text, 3);
		}
		Paint();
	}
	void Paint()
	{
		for(int i = 0; i < n; i++)
		{
			bool on = i == sel;
			bg[i]->SetFill(on ? look.sel : look.row);
			bg[i]->SetRing(on ? look.ring : look.row, 3);
			over[i]->SetFill(on ? look.sel : look.row);
			dot[i]->SetFill(on ? look.text : (on ? look.sel : look.row));
		}
	}
	// a click, or the arrows (back: up / left, on: down / right)
	bool Update(const Keys &k, bool sideBySide)
	{
		int was = sel;
		for(int i = 0; i < n; i++)
			if(btn[i]->GetState() == STATE_CLICKED)
			{
				btn[i]->ResetState();
				sel = i;
			}
		if((sideBySide ? k.left : k.up) && sel > 0) sel--;
		if((sideBySide ? k.right : k.down) && sel < n - 1) sel++;
		if(sel != was) Paint();
		return sel != was;
	}
	void Hover() // the card pointed at keeps its colour (only the ring lights)
	{
		for(int i = 0; i < n; i++)
			if(btn[i]->GetState() == STATE_SELECTED)
				over[i]->SetFill(i == sel ? look.sel : look.row);
	}
};

enum { GO_BACK = 0, GO_NEXT = 1 };

// Back and Next at the bottom; A with the arrows (no pointer) is Next, B Back
static bool bLeaves = false; // B is "leave" (the end: B is not Redo)
static int Wait(CalPage *p, GuiButton *back, GuiButton *next, Choices *c = NULL, bool sideBySide = false,
	bool (*extra)(void *, const Keys &) = NULL, void *data = NULL)
{
	p->Show();
	int ret = -1;
	while(ret < 0)
	{
		usleep(THREAD_SLEEP);
		SIM_FRAME();
		if(guiShutdown || ExitRequested) { ret = GO_BACK; break; }
		Keys k = ReadKeys();
		if(c) { c->Update(k, sideBySide); c->Hover(); }
		if(extra && extra(data, k)) continue;
		if(next && next->GetState() == STATE_CLICKED) ret = GO_NEXT;
		else if(back && back->GetState() == STATE_CLICKED) ret = GO_BACK;
		else if(k.b) ret = bLeaves ? GO_NEXT : GO_BACK;
		else if(k.a && !k.pointing) ret = GO_NEXT;
	}
	p->Hide();
	LetGo();
	return ret;
}

/****************************************************************************
 * the pictures to set brightness and colours on the TV: colour bars and a
 * test card. The whole screen, until A or B
 ***************************************************************************/
void CalibrationTestPicture(bool bars)
{
	printf("calibration: %s\n", bars ? "colour bars" : "test card");
	CalPage p(true);
	LookBox *black = p.Box(-LOOK_BG_OVER, -LOOK_BG_OVER, screenwidth + 2 * LOOK_BG_OVER, screenheight + 2 * LOOK_BG_OVER, (GXColor){0, 0, 0, 255}, 0);
	(void)black;
	if(bars)
	{
		// 75% bars: white, yellow, cyan, green, magenta, red, blue; under them
		// the grey steps from black to white
		static const GXColor c[7] = { {191,191,191,255}, {191,191,0,255}, {0,191,191,255}, {0,191,0,255},
			{191,0,191,255}, {191,0,0,255}, {0,0,191,255} };
		int w = (screenwidth + 6) / 7, h = screenheight * 2 / 3;
		for(int i = 0; i < 7; i++)
			p.Box(i * w, 0, w, h, c[i], 0);
		int gw = (screenwidth + 7) / 8;
		for(int i = 0; i < 8; i++)
		{
			u8 v = (u8)(i * 255 / 7);
			p.Box(i * gw, h, gw, screenheight - h, (GXColor){v, v, v, 255}, 0);
		}
	}
	else
	{
		// a grid every 40 points, a circle in the middle, a white frame
		GXColor wh = {235, 235, 235, 255}, gr = {120, 120, 120, 255};
		for(int x = 40; x < screenwidth; x += 40)
			p.Box(x - 1, 0, 2, screenheight, gr, 0);
		for(int y = 40; y < screenheight; y += 40)
			p.Box(0, y - 1, screenwidth, 2, gr, 0);
		int r = screenheight * 2 / 5;
		p.Box(screenwidth / 2 - r, screenheight / 2 - r, 2 * r, 2 * r, (GXColor){0, 0, 0, 255}, r, wh, 4);
		p.Box(screenwidth / 2 - 30, screenheight / 2 - 2, 60, 4, wh, 0);
		p.Box(screenwidth / 2 - 2, screenheight / 2 - 30, 4, 60, wh, 0);
		p.Box(0, 0, screenwidth, screenheight, (GXColor){0, 0, 0, 0}, 0, wh, 4);
	}
	p.Box(screenwidth / 2 - 110, LOOK_SAFE_BOTTOM - 44, 220, 34, (GXColor){0, 0, 0, 200}, 17);
	p.Centre(gettext("A or B: back"), 17, (GXColor){255, 255, 255, 255}, LOOK_SAFE_BOTTOM - 38);
	p.Show();
	while(!guiShutdown && !ExitRequested)
	{
		usleep(THREAD_SLEEP);
		SIM_FRAME();
		Keys k = ReadKeys();
		if(k.a || k.b)
			break;
	}
	p.Hide();
	LetGo();
}

/****************************************************************************
 * the 576p (the drafts 11-Scelta576, 3c-Prova, 3d-NonAccetta)
 ***************************************************************************/
static void Video576Set(bool on)
{
	if(on == Video576pOn())
		return;
	SuspendGui();
	if(on) Set576p(); else Set576pOff();
	if(WiiSettings.viWidth == 1)
		SetVIscale();
	else
		SetVIscaleback();
	ResumeGui();
}

// the test: the whole screen, a countdown in a circle; nothing pressed: back
static bool Test576p()
{
	CalPage p(true);
	p.Centre(gettext("576p TEST \xc2\xb7 50 Hz"), 16, look.accent, 150);
	p.Centre(gettext("Can you see this screen well?"), 30, look.text, 178);
	p.Centre(gettext("If you press nothing, it goes back as before."), 17, look.text2, 226);
	p.Box(screenwidth / 2 - 46, 262, 92, 92, look.bg, 46, look.barLine, 6);
	GuiText *num = p.Centre("10", 36, look.text, 286);
	GuiButton *no = p.Button(gettext("No, go back"), CAL_X, BTN_Y, false);
	GuiButton *yes = p.Button(gettext("Yes, keep it"), screenwidth - CAL_X - BTN_W, BTN_Y, true);
	p.Show();
	u64 from = gettime();
	int shownLeft = 10, ret = -1;
	while(ret < 0)
	{
		usleep(THREAD_SLEEP);
		SIM_FRAME();
		if(guiShutdown || ExitRequested) { ret = 0; break; }
		int left = 10 - (int)(diff_msec(from, gettime()) / 1000);
		if(left <= 0) { printf("calibration: 576p test, no answer\n"); ret = 0; break; }
		if(left != shownLeft)
		{
			shownLeft = left;
			char t[8];
			snprintf(t, sizeof(t), "%d", left);
			num->SetText(t);
		}
		Keys k = ReadKeys();
		if(yes->GetState() == STATE_CLICKED) ret = 1;
		else if(no->GetState() == STATE_CLICKED || k.b) ret = 0;
	}
	p.Hide();
	LetGo();
	return ret == 1;
}

static void Not576p()
{
	CalPage p(false, true);
	int x = 70, w = 500, y = 110, h = 196;
	p.Box(x, y, w, h, look.popup, 16, look.popupLine, 3);
	p.Text(gettext("Your TV does not accept 576p"), 23, look.text, x + 20, y + 16, w - 40);
	p.Text(gettext("It stays at 60 Hz as before. European videos still play: only in slow movements, like pans, there may be a small jerk."),
		17, look.text2, x + 20, y + 52, w - 40, true);
	GuiButton *ok = p.Button(gettext("Next step"), x + w - 20 - BTN_W, y + h - 18 - BTN_H, true);
	Wait(&p, NULL, ok);
}

static void DoubleStrikeOffNow() { SetDoubleStrikeOff(); if(!WiiSettings.night) { if(WiiSettings.videoDf) SetDf(); else SetDfOff(); } }

bool Try576p()
{
	if(WiiSettings.doubleStrike == 1)
	{
		WiiSettings.doubleStrike = 0;
		ScreenChange(DoubleStrikeOffNow); // the deflicker is kept (user 01/12: memory)
	}
	bool was = Video576pOn();
	Video576Set(true);
	if(Test576p())
		return true;
	Video576Set(was);
	printf("calibration: 576p not confirmed\n");
	Not576p();
	return false;
}

// the panel of the three choices (inside the safe area: user 28/11)
static int Panel576p(int cur)
{
	static const CalChoice ch[] = {
		{ "Switched Off", "Everything as in the Wii's settings" },
		{ "During Videos Only", "The TV goes dark a moment at the start and the end" },
		{ "Always", "The menus too, without going dark" } };
	CalPage p(false, true);
	int x = LOOK_SAFE_LEFT, w = LOOK_SAFE_RIGHT - LOOK_SAFE_LEFT, y = 60, h = 362;
	p.Box(x, y, w, h, look.popup, 16, look.popupLine, 3);
	p.Text(gettext("European Videos at 576p"), 21, look.text, x + 16, y + 12, w - 32);
	p.Text(gettext("For the videos of the TV and of PAL DVDs"), 15, look.text2, x + 16, y + 40, w - 32);
	Choices c;
	c.Make(&p, ch, 3, cur, x + 12, y + 66, w - 24, 56, false);
	p.Box(x + 16, y + 266, 20, 20, look.barLine, 10);
	p.Text("i", 15, look.bg, x + 23, y + 266);
	p.Text(gettext("Black screen with a new TV? Press B. With Always, hold B at the start-up screen."),
		15, look.text2, x + 44, y + 264, w - 60, true);
	GuiButton *back = p.Button(gettext("Go back"), x + 16, y + h - 14 - BTN_H, false, 150);
	GuiButton *ok = p.Button(gettext("Choose"), x + w - 16 - 150, y + h - 14 - BTN_H, true, 150);
	int r = Wait(&p, back, ok, &c);
	return r == GO_NEXT ? c.sel : -1;
}

// Settings > Screen > European Videos at 576p
void Choose576p()
{
	int cur = WiiSettings.force576p == 1 ? 2 : WiiSettings.force576p == 2 ? 1 : 0;
	int l = Panel576p(cur);
	if(l < 0 || l == cur)
		return;
	if(l > 0 && !Try576p())
		return;
	WiiSettings.force576p = l == 2 ? 1 : l == 1 ? 2 : 0;
	// During Videos Only: the menu in the usual picture (a video is turned
	// to 576p when it starts)
	Video576Set(WiiSettings.force576p == 1 || (WiiSettings.force576p == 2 && Player_IsPlaying()));
	printf("calibration: 576p %d\n", WiiSettings.force576p);
}

/****************************************************************************
 * the steps
 ***************************************************************************/
// the Wii sends a progressive picture (480p, and 576p, which needs it):
// no interlacing, so no flicker for the Deflicker to take away; it would
// only soften the picture (user 01/12, after a CRT user on GBAtemp)
static bool CalibrationProgressive()
{
	return CONF_GetProgressiveScan() > 0 && VIDEO_HaveComponentCable();
}

/****************************************************************************
 * ScreenChange: the GX and VI calls of the picture run while the GUI thread
 * is stopped. Made from the settings thread while the menu was drawing, they
 * crossed its frame and froze the Wii (user 01/12: Deflicker, Double Strike;
 * the calibration that broke now and then). The 576p does the same
 * (Video576Set)
 ***************************************************************************/
void ScreenChange(void (*change)())
{
	SuspendGui();
	change();
	ResumeGui();
}

static void ApplyTvPicture()
{
	if(WiiSettings.doubleStrike == 1)
	{
		SetDoubleStrikeOff();
		WiiSettings.doubleStrike = 0;
	}
	if(!WiiSettings.night) // Darker Screen: its filter; the deflicker comes back when it is off
	{
		if(WiiSettings.videoDf) SetDf(); else SetDfOff();
	}
	if(WiiSettings.viWidth) SetVIscale(); else SetVIscaleback();
}

static void ApplyTv(int tv)
{
	// a CRT with an interlaced picture: thin lines without flicker; in 480p off
	// (with Darker Screen on as well: used when it is turned off)
	WiiSettings.videoDf = tv == 1 && !CalibrationProgressive() ? 1 : 0;
	WiiSettings.viWidth = tv == 2 ? 1 : 0;    // flat: the picture as wide as the signal
	ScreenChange(ApplyTvPicture);             // Double Strike off, deflicker, width
	WiiSettings.tiledRender = 2;               // Enhanced Resolution: Auto
	Player_SetTiledAuto();
	WiiSettings.interlaceHandle = 1;           // interlaced videos: the TV
}

static int delayMs = 0;

/****************************************************************************
 * the beep of the sync test (user 28/11: "we must put the beep"): a second
 * of sound played again and again by the audio DMA, 80 ms of 1 kHz then
 * silence. Only while nothing plays (the player owns the audio then). The
 * square flashes delayMs after the beep: with the delay of a sound system
 * the two come together when delayMs is that delay
 ***************************************************************************/
#define BEEP_RATE  48000
#define BEEP_BYTES (BEEP_RATE * 4)  // a second, 16 bit stereo (a multiple of 32)
static s16 *beepBuf = NULL;
static u64 beepFrom = 0;
static bool beepOn = false;
static u32 beepOldRate = 0;
extern "C" void reinit_audio(); // ao_gekko.c: the player's own DMA callback back

static void BeepAgain()
{
#ifndef WIIMC_SIM
	AUDIO_InitDMA((u32)beepBuf, BEEP_BYTES);
#endif
}

static void BeepStart()
{
	if(beepOn || Player_IsPlaying())
		return;
#ifndef WIIMC_SIM
	if(!beepBuf)
	{
		beepBuf = (s16 *)memalign(32, BEEP_BYTES);
		if(!beepBuf)
			return;
		int n = BEEP_RATE, on = BEEP_RATE * 80 / 1000;
		for(int i = 0; i < n; i++)
		{
			s16 v = 0;
			if(i < on)
			{
				// a sine of 1 kHz (48 samples a wave), softened at both ends
				float sn = sinf(i * (2 * 3.14159265f / 48));
				float env = i < 240 ? i / 240.0f : (on - i < 240 ? (on - i) / 240.0f : 1);
				v = (s16)(sn * env * 9000);
			}
			beepBuf[2 * i] = beepBuf[2 * i + 1] = v;
		}
		DCFlushRange(beepBuf, BEEP_BYTES);
	}
	AUDIO_StopDMA();
	beepOldRate = AUDIO_GetDSPSampleRate();
	AUDIO_SetDSPSampleRate(AI_SAMPLERATE_48KHZ);
	AUDIO_RegisterDMACallback(BeepAgain);
	BeepAgain();
	AUDIO_StartDMA();
#endif
	beepFrom = gettime();
	beepOn = true;
	printf("calibration: the beep of the sync test on\n");
}

static void BeepStop()
{
	if(!beepOn)
		return;
	beepOn = false;
#ifndef WIIMC_SIM
	AUDIO_StopDMA();
	AUDIO_RegisterDMACallback(NULL);
	AUDIO_SetDSPSampleRate(beepOldRate);
	reinit_audio(); // the player's callback (it starts the DMA itself when it plays)
#endif
	printf("calibration: the beep off\n");
}

// the sound: the two cards side by side, the sync test under them
struct AudioPage
{
	Choices *c;
	GuiElement *sync[8];
	int nsync;
	LookBox *square;
	GuiText *val;
	GuiButton *minus, *plus;
	u64 from;
	int shownDelay;
	bool shownSync;
	int valY;
};

static bool AudioExtra(void *d, const Keys &k)
{
	AudioPage *a = (AudioPage *)d;
	bool on = a->c->sel == 1;
	if(on != a->shownSync)
	{
		a->shownSync = on;
		for(int i = 0; i < a->nsync; i++)
			a->sync[i]->SetVisible(on);
		a->minus->SetState(on ? STATE_DEFAULT : STATE_DISABLED);
		a->plus->SetState(on ? STATE_DEFAULT : STATE_DISABLED);
	}
	if(on && a->minus->GetState() == STATE_CLICKED) { a->minus->ResetState(); delayMs -= 20; }
	if(on && a->plus->GetState() == STATE_CLICKED) { a->plus->ResetState(); delayMs += 20; }
	if(delayMs < 0) delayMs = 0;
	if(delayMs > 500) delayMs = 500;
	if(delayMs != a->shownDelay)
	{
		a->shownDelay = delayMs;
		char t[24];
		snprintf(t, sizeof(t), "+%d ms", delayMs);
		a->val->SetText(t);
		a->val->SetPosition(CAL_X + 112 + 48 + 12 + 55 - a->val->GetTextWidth() / 2, a->valY);
	}
	// the beep while the sound system is chosen; the square flashes delayMs
	// after it (without the beep: once a second)
	if(on) BeepStart(); else BeepStop();
	if(on)
	{
		u64 from = beepOn ? beepFrom : a->from;
		long t = (long)diff_msec(from, gettime()) - delayMs;
		a->square->SetFill(t >= 0 && t % 1000 < 120 ? look.barLine : look.track);
	}
	return false;
}

// the background of the pages under all of them while the calibration
// lasts: between one page and the next (one taken away, the other not yet
// shown) the settings behind showed for a frame (user 28/11)
struct CalCover
{
	LookBox box;
	CalCover() : box(screenwidth + 2 * LOOK_BG_OVER, screenheight + LOOK_BG_OVER - (LOOK_TOPBAR + 3), look.bg, 0)
	{
		box.SetPosition(-LOOK_BG_OVER, LOOK_TOPBAR + 3);
		SuspendGui();
		mainWindow->Append(&box);
		ResumeGui();
	}
	~CalCover()
	{
		SuspendGui();
		mainWindow->Remove(&box);
		ResumeGui();
	}
};

void CalibrateTV()
{
	CalCover cover;
	bool rgb60 = CONF_GetEuRGB60() > 0;
	int mode = CONF_GetVideo();
	int sound = CONF_GetSoundMode();
	bool prog = CONF_GetProgressiveScan() > 0 && VIDEO_HaveComponentCable();
	bool ask576 = prog && Force576pShown();
	int steps = ask576 ? 4 : 3;
	const char *cal = gettext("Calibrate the TV");

	static const CalChoice tvs[] = {
		{ "CRT TV", "Thicker text and less flicker of thin lines" },
		{ "Flat TV or projector", "LCD, plasma, OLED, projector: a sharper picture" } };
	static const CalChoice vids[] = {
		{ "From the internet or American", "30 or 60 frames: it stays at 60 Hz" },
		{ "European (TV, PAL DVDs)", "25 or 50 frames: 576p 50 Hz, without jerks. A test first." } };
	static const CalChoice auds[] = {
		{ "From the TV", "No delay to set" },
		{ "A sound system", "Soundbar, amplifier..." } };

	int tv = WiiSettings.calTv == 1 ? 0 : WiiSettings.calTv == 2 ? 1 : (CONF_GetProgressiveScan() > 0 ? 1 : 0);
	int vid = WiiSettings.force576p ? 1 : 0;
	int aud = WiiSettings.calAudio == 2 || WiiSettings.audioDelay > 0.001f ? 1 : 0;
	delayMs = (int)(WiiSettings.audioDelay * 1000 + 0.5f);
	if(delayMs < 0) delayMs = 0;
	if(aud && delayMs == 0) delayMs = 100;

	int page = 0;
#ifdef WIIMC_SIM
	// the simulator (cal-N): one page drawn, without the ones before
	if(getenv("SIM_CAL_PAGE"))
	{
		page = atoi(getenv("SIM_CAL_PAGE"));
		if(page == 2) ask576 = true, steps = 4;
		if(page == 6) { Test576p(); return; }
		if(page == 7) { Not576p(); return; }
		if(page == 8) { Panel576p(0); return; }
	}
#endif
	printf("calibration: start\n");
	while(page >= 0 && page <= 5 && !ExitRequested)
	{
		switch(page)
		{
		case 0: // what the Wii knows (the draft 2-Intro)
		{
			CalPage p(false);
			p.Path(NULL, cal);
			p.Text(gettext("Let's make WiiMC+ look right on your TV"), 24, look.text, CAL_X + 2, CAL_TOP - 4, CAL_W);
			p.Text(gettext("It takes a minute. These I already read from the Wii's settings:"), 16, look.text2, CAL_X + 2, CAL_TOP + 28, CAL_W);
			const char *lab[4] = { gettext("Screen"), gettext("Frequency"), gettext("480p output"), gettext("Sound") };
			char val[4][32];
			snprintf(val[0], 32, "%s", CONF_GetAspectRatio() == CONF_ASPECT_16_9 ? "16:9" : "4:3");
			snprintf(val[1], 32, "%s", (mode == CONF_VIDEO_PAL && !rgb60) ? "50 Hz (PAL)" : "60 Hz");
			snprintf(val[2], 32, "%s", CONF_GetProgressiveScan() > 0 ? gettext("on") : gettext("off"));
			snprintf(val[3], 32, "%s", sound == CONF_SOUND_MONO ? gettext("Mono") : sound == CONF_SOUND_SURROUND ? gettext("Surround") : gettext("Stereo"));
			int ty = CAL_TOP + 56;
			p.Box(CAL_X, ty, CAL_W, 4 * 36 + 8, look.bar, 12);
			for(int i = 0; i < 4; i++)
			{
				int ry = ty + 4 + i * 36;
				p.Text(lab[i], 17, look.text2, CAL_X + 16, ry + 8);
				GuiText *v = new GuiText(val[i], 17, look.text);
				v->SetAlignment(ALIGN_RIGHT, ALIGN_TOP);
				v->SetPosition(-(screenwidth - CAL_X - CAL_W) - 16, ry + 8);
				p.Add(v);
				if(i < 3) p.Box(CAL_X + 16, ry + 35, CAL_W - 32, 2, look.row, 0);
			}
			p.Text(gettext("I only ask you the rest: what TV it is, where the sound comes from and the edges of the screen."),
				16, look.text2, CAL_X + 2, ty + 4 * 36 + 20, CAL_W, true);
			GuiButton *b = p.Button(gettext("Later"), CAL_X, BTN_Y, false);
			GuiButton *n = p.Button(gettext("Begin"), screenwidth - CAL_X - BTN_W, BTN_Y, true);
			page = Wait(&p, b, n) == GO_NEXT ? 1 : -1;
			break;
		}
		case 1: // the TV (3-TV)
		{
			CalPage p(false);
			p.Path(cal, gettext("TV"));
			p.Steps(1, steps, CAL_X + 2, CAL_TOP + 4);
			p.Text(gettext("Which TV do you use?"), 24, look.text, CAL_X + 2, CAL_TOP + 20, CAL_W);
			Choices c;
			c.Make(&p, tvs, 2, tv, CAL_X, CAL_TOP + 58, CAL_W, 62, false);
			GuiButton *b = p.Button(gettext("Go back"), CAL_X, BTN_Y, false);
			GuiButton *n = p.Button(gettext("Next step"), screenwidth - CAL_X - BTN_W, BTN_Y, true);
			int r = Wait(&p, b, n, &c);
			tv = c.sel;
			page = r == GO_NEXT ? (ask576 ? 2 : 3) : 0;
			break;
		}
		case 2: // the videos (3b-Video): only with the component cable and 480p
		{
			CalPage p(false);
			p.Path(cal, gettext("Videos"));
			p.Steps(2, steps, CAL_X + 2, CAL_TOP + 4);
			p.Text(gettext("Which videos do you watch most?"), 24, look.text, CAL_X + 2, CAL_TOP + 20, CAL_W);
			p.Text(gettext("I ask because you have the component cable with 480p."), 16, look.text2, CAL_X + 2, CAL_TOP + 50, CAL_W);
			Choices c;
			c.Make(&p, vids, 2, vid, CAL_X, CAL_TOP + 78, CAL_W, 62, false);
			GuiButton *b = p.Button(gettext("Go back"), CAL_X, BTN_Y, false);
			GuiButton *n = p.Button(gettext("Next step"), screenwidth - CAL_X - BTN_W, BTN_Y, true);
			int r = Wait(&p, b, n, &c);
			vid = c.sel;
			if(r != GO_NEXT) { page = 1; break; }
			if(vid == 1 && !WiiSettings.force576p)
			{
				if(Try576p())
					WiiSettings.force576p = 2; // during videos only: the menu as before
				Video576Set(WiiSettings.force576p == 1);
			}
			else if(vid == 0 && WiiSettings.force576p)
			{
				WiiSettings.force576p = 0;
				Video576Set(false);
			}
			page = 3;
			break;
		}
		case 3: // the sound (5-Audio)
		{
			CalPage p(false);
			p.Path(cal, gettext("Sound"));
			p.Steps(ask576 ? 3 : 2, steps, CAL_X + 2, CAL_TOP + 4);
			p.Text(gettext("Where does the sound come from?"), 24, look.text, CAL_X + 2, CAL_TOP + 20, CAL_W);
			Choices c;
			c.Make(&p, auds, 2, aud, CAL_X, CAL_TOP + 58, (CAL_W - 8) / 2, 62, true);
			AudioPage a;
			a.c = &c;
			a.nsync = 0;
			int sy = CAL_TOP + 128, sh = 106;
			// a ring: on the dark themes the panel colour is the background's (CRT photo 28/11)
			a.sync[a.nsync++] = p.Box(CAL_X, sy, CAL_W, sh, look.bar, 12, look.track, 2);
			a.square = p.Box(CAL_X + 14, sy + 11, 84, 84, look.barLine, 12);
			a.sync[a.nsync++] = a.square;
			a.sync[a.nsync++] = p.Icon(look_area_music_png, CAL_X + 14 + 42 - 14, sy + 11 + 42 - 14, look.bg);
			a.sync[a.nsync++] = p.Text(gettext("Sync test"), 17, look.text, CAL_X + 112, sy + 10, CAL_W - 126);
			a.sync[a.nsync++] = p.Text(Player_IsPlaying() ? gettext("Stop the music to hear the beep.") : gettext("With - and + make the square flash with the beep."),
				14, look.text2, CAL_X + 112, sy + 34, CAL_W - 126);
			a.minus = p.Pill("\xe2\x88\x92", CAL_X + 112, sy + 62, 48);
			a.val = p.Text("", 19, look.text, CAL_X + 112 + 48 + 12, sy + 64, 110);
			a.plus = p.Pill("+", CAL_X + 112 + 48 + 12 + 110 + 12, sy + 62, 48);
			a.sync[a.nsync++] = a.minus;
			a.sync[a.nsync++] = a.val;
			a.sync[a.nsync++] = a.plus;
			a.valY = sy + 64;
			a.from = gettime();
			a.shownDelay = -1;
			a.shownSync = true;
			GuiButton *b = p.Button(gettext("Go back"), CAL_X, BTN_Y, false);
			GuiButton *n = p.Button(gettext("Next step"), screenwidth - CAL_X - BTN_W, BTN_Y, true);
			int r = Wait(&p, b, n, &c, true, AudioExtra, &a);
			BeepStop();
			aud = c.sel;
			page = r == GO_NEXT ? 4 : (ask576 ? 2 : 1);
			break;
		}
		case 4: // the edges (6-Bordi): menu_screenarea.cpp
		{
			int r = ScreenAreaEdgesPage(steps, steps, CalibrationTestPicture);
			page = r ? 5 : 3;
			break;
		}
		case 5: // the end (7-Fatto)
		{
			ApplyTv(tv == 0 ? 1 : 2);
			WiiSettings.calTv = tv == 0 ? 1 : 2;
			WiiSettings.calAudio = aud == 0 ? 1 : 2;
			WiiSettings.audioDelay = aud == 0 ? 0 : delayMs / 1000.0f;
			WiiSettings.calWii = CalibrationWiiNow();
			printf("calibration: done (TV %s, sound %s %d ms, 576p %d, deflicker %d)\n", tv == 0 ? "CRT" : "flat",
				aud == 0 ? "TV" : "system", aud == 0 ? 0 : delayMs, WiiSettings.force576p, WiiSettings.videoDf);

			char d[4][160];
			const char *t[4];
			bool crtProg = tv == 0 && CalibrationProgressive();
			t[0] = tv == 0 && !crtProg ? gettext("Thin lines without flicker") : gettext("A sharp picture");
			snprintf(d[0], 160, "%s", tv == 1 ? gettext("Flat TV: the picture as wide as the signal") :
				crtProg ? gettext("CRT TV in 480p: Deflicker off") : gettext("CRT TV: Deflicker on"));
			bool hz50 = mode == CONF_VIDEO_PAL && !rgb60;
			if(WiiSettings.force576p)
			{
				t[1] = gettext("European videos without jerks");
				snprintf(d[1], 160, "%s", gettext("576p 50 Hz during the videos"));
			}
			else
			{
				t[1] = hz50 ? gettext("A full picture at 50 Hz") : gettext("A full picture at 60 Hz");
				snprintf(d[1], 160, "%s", (ask576 && vid == 1) ? gettext("Your TV does not accept 576p") : gettext("From the Wii, no forced 576p"));
			}
			t[2] = gettext("Sound in sync");
			if(aud == 0)
				snprintf(d[2], 160, "%s", gettext("Sound from the TV: no delay"));
			else
				snprintf(d[2], 160, gettext("Sound system: delay +%d ms"), delayMs);
			t[3] = gettext("All inside the screen");
			snprintf(d[3], 160, gettext("Edges: %d px at the sides, %d over, %d under"),
				WiiSettings.guiAreaLeft, WiiSettings.guiAreaTop, 480 - WiiSettings.guiAreaTop - WiiSettings.guiAreaHeight);

			CalPage p(false);
			p.Path(NULL, cal);
			p.Text(gettext("Done! What I set"), 24, look.text, CAL_X + 2, CAL_TOP - 4, CAL_W);
			p.Box(CAL_X, CAL_TOP + 32, CAL_W, 4 * 52 + 12, look.bar, 12);
			for(int i = 0; i < 4; i++)
			{
				int ry = CAL_TOP + 38 + i * 52;
				p.Box(CAL_X + 16, ry + 8, 24, 24, look.barLine, 12);
				p.Icon(look_ch_tick_png, CAL_X + 16, ry + 8, look.bg);
				p.Text(t[i], 18, look.text, CAL_X + 52, ry + 4, CAL_W - 68);
				p.Text(d[i], 14, look.text2, CAL_X + 52, ry + 27, CAL_W - 68);
			}
			GuiButton *b = p.Button(gettext("Redo"), CAL_X, BTN_Y, false);
			GuiButton *n = p.Button(gettext("Finish"), screenwidth - CAL_X - BTN_W, BTN_Y, true);
			bLeaves = true;
			page = Wait(&p, b, n) == GO_BACK ? 1 : -1;
			bLeaves = false;
			break;
		}
		}
#ifdef WIIMC_SIM
		if(getenv("SIM_CAL_PAGE")) return;
#endif
	}
}
