/****************************************************************************
 * WiiMC+ a panel of choices over the screen: see menu_choicepanel.h
 *
 * Measures from the drafts r2 / r4 (640x480): 328 wide, 12 inside; the
 * title (icon 24, text 20) or the small line (14) and the title (19); rows
 * of 40 one under the other every 44 (box 24, icon 22, text 19), the cursor
 * of the theme with its ring; a line of 2 before a parted row; the hint (14)
 ***************************************************************************/

#include <gccore.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <wiiuse/wpad.h>

#include "libwiigui/gui.h"
#include "menu.h"
#include "menu_internal.h"
#include "menu_choicepanel.h"
#include "input.h"       // remoteHeld
#include "keys.h"
#include "pointer.h"   // PointerKeyNav, PointerHoverPaused
#include "look/look.h"
#include "filelist.h"

#define CP_W       328
#define CP_PAD     12
#define CP_ROW_H   40
#define CP_STEP    44
#define CP_PART    10   // the room of the line before a parted row
#define CP_BOX     24

struct ChoiceGui
{
	int w; // the panel's width (ChoicePanel::panelW)
	GuiWindow *win;
	LookBox *panel, *cursor;
	GuiImageData *titleData;
	GuiImage *titleIcon;
	GuiText *kicker, *title, *hint;
	GuiImageData *iconData[CHOICE_ROWS_MAX], *tickData;
	GuiImage *icon[CHOICE_ROWS_MAX], *tick[CHOICE_ROWS_MAX];
	LookBox *box[CHOICE_ROWS_MAX], *line[CHOICE_ROWS_MAX];
	LookBox *swatch[CHOICE_ROWS_MAX][4];
	GuiText *text[CHOICE_ROWS_MAX];
	int rowY[CHOICE_ROWS_MAX]; // the top of each row in the panel (scrolled: in the list of rows)
	int cur;
	// scrolling (user 26/11: the themes do not fit): the rows are in rowsWin,
	// moved up by `scroll`; only the rows wholly inside the view are shown
	GuiWindow *rowsWin;
	int viewTop, viewH, scroll, rowH, total;
	LookBox *track, *thumb;
};

// the rows inside the view shown, the cursor's row brought into it, the bar
static void Scrolled(ChoiceGui *g, int count, bool lines[])
{
	int r0 = g->rowY[g->cur] - g->viewTop;
	if(r0 < g->scroll)
		g->scroll = r0;
	if(r0 + g->rowH > g->scroll + g->viewH)
		g->scroll = r0 + g->rowH - g->viewH;
	int maxScroll = g->total - g->viewH;
	if(g->scroll > maxScroll) g->scroll = maxScroll;
	if(g->scroll < 0) g->scroll = 0;
	g->rowsWin->SetPosition(0, -g->scroll);
	for(int i = 0; i < count; i++)
	{
		int y = g->rowY[i] - g->scroll;
		bool in = y >= g->viewTop && y + g->rowH <= g->viewTop + g->viewH;
		g->text[i]->SetVisible(in);
		if(g->box[i]) g->box[i]->SetVisible(in);
		if(g->tick[i] && !in) g->tick[i]->SetVisible(false);
		if(g->icon[i]) g->icon[i]->SetVisible(in);
		for(int k = 0; k < 4; k++)
			if(g->swatch[i][k]) g->swatch[i][k]->SetVisible(in);
		if(g->line[i])
			g->line[i]->SetVisible(lines[i] && y - 8 >= g->viewTop);
	}
	if(g->thumb)
	{
		int th = g->viewH * g->viewH / g->total;
		if(th < 16) th = 16;
		g->thumb->SetSize(4, th);
		g->thumb->SetPosition(g->w - 9, g->viewTop + (g->viewH - th) * g->scroll / (maxScroll > 0 ? maxScroll : 1));
	}
}

static volatile int panelsOpen = 0;

bool ChoicePanelIsOpen()
{
	return panelsOpen > 0;
}

ChoicePanel::ChoicePanel(const char *t) :
	title(t), kicker(NULL), hint(NULL), titleIcon(NULL), count(0), cursorRow(0), compact(false), panelW(CP_W), gui(NULL)
{
}

ChoicePanel::~ChoicePanel()
{
}

void ChoicePanel::SetTitleIcon(const u8 *png) { titleIcon = png; }
void ChoicePanel::SetKicker(const char *k) { kicker = k; }
void ChoicePanel::SetHint(const char *h) { hint = h; }

void ChoicePanel::SetSwatches(int row, const GXColor *colours, int n)
{
	if(row < 0 || row >= count)
		return;
	if(n > 4) n = 4;
	for(int i = 0; i < n; i++)
		rows[row].swatch[i] = colours[i]; // copies: fixed colours, not roles of the theme on the screen
	rows[row].swatches = n;
}

int ChoicePanel::Add(const char *text, const u8 *icon, int box, bool accent, bool lineBefore)
{
	if(count >= CHOICE_ROWS_MAX)
		return -1;
	Row &r = rows[count];
	snprintf(r.text, sizeof(r.text), "%s", text ? text : "");
	r.icon = icon;
	r.box = box;
	r.accent = accent;
	r.danger = false;
	r.lineBefore = lineBefore && count > 0;
	r.swatches = 0;
	return count++;
}

// the red of the drafts (t4): the colour of "LIVE" in the players
static const GXColor DANGER = (GXColor){0xff, 0x8a, 0x9c, 0xff};

void ChoicePanel::SetDanger(int row)
{
	if(row >= 0 && row < count)
		rows[row].danger = true;
}

void ChoicePanel::SetText(int row, const char *text)
{
	if(row < 0 || row >= count)
		return;
	snprintf(rows[row].text, sizeof(rows[row].text), "%s", text ? text : "");
	Refresh();
}

void ChoicePanel::SetBox(int row, bool on)
{
	if(row < 0 || row >= count || rows[row].box == CHOICE_NO_BOX)
		return;
	rows[row].box = on ? CHOICE_BOX_ON : CHOICE_BOX_OFF;
	Refresh();
}

bool ChoicePanel::GetBox(int row)
{
	return row >= 0 && row < count && rows[row].box == CHOICE_BOX_ON;
}

void ChoicePanel::SetCursor(int row)
{
	if(row < 0 || row >= count)
		return;
	cursorRow = row;
	if(gui)
		((ChoiceGui *)gui)->cur = row;
	Refresh();
}

// the rows on the screen as they are now (texts, boxes, the cursor)
void ChoicePanel::Refresh()
{
	ChoiceGui *g = (ChoiceGui *)gui;
	if(!g)
		return;
	SuspendGui();
	for(int i = 0; i < count; i++)
	{
		Row &r = rows[i];
		g->text[i]->SetText(r.text);
		if(r.box != CHOICE_NO_BOX)
		{
			bool on = r.box == CHOICE_BOX_ON;
			g->box[i]->SetFill(on ? look.accent : look.strip); // off: the panel's colour inside its ring (a theme colour made clear by its alpha comes back full: roles)
			g->box[i]->SetRing(look.text2, on ? 0 : 2.5f);
			g->tick[i]->SetVisible(on);
		}
	}
	bool lines[CHOICE_ROWS_MAX];
	for(int i = 0; i < count; i++)
		lines[i] = rows[i].lineBefore;
	g->cursor->SetPosition(CP_PAD, g->rowY[g->cur]);
	Scrolled(g, count, lines);
	ResumeGui();
}

// pad keys, by edge (up and down also repeat): Wii Remote, Classic, GameCube
enum { CK_NONE, CK_UP, CK_DOWN, CK_A, CK_B };
static int ChoiceKey(u32 *prev, KeyRepeat *rep)
{
	u32 h = (userInput[0].wpad ? remoteHeld : 0);
	u16 gc = userInput[0].pad.btns_h;
	u32 now = 0;
	if(h & (WPAD_BUTTON_UP | WPAD_CLASSIC_BUTTON_UP) || gc & PAD_BUTTON_UP)       now |= 1;
	if(h & (WPAD_BUTTON_DOWN | WPAD_CLASSIC_BUTTON_DOWN) || gc & PAD_BUTTON_DOWN) now |= 2;
	if(h & (WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A) || gc & PAD_BUTTON_A)          now |= 4;
	if(h & (WPAD_BUTTON_B | WPAD_CLASSIC_BUTTON_B) || gc & PAD_BUTTON_B)          now |= 8;
	u32 down = now & ~*prev;
	*prev = now;
	if(down & 4) return CK_A;
	if(down & 8) return CK_B;
	int arrow = (now & 1) ? CK_UP : (now & 2) ? CK_DOWN : 0;
	if(KeyRepeatUpdate(rep, arrow))
		return arrow;
	return CK_NONE;
}

int ChoicePanel::Run(int right, int top, ChoiceFn fn, void *data)
{
	if(count == 0)
		return -1;
	ChoiceGui g;
	memset(&g, 0, sizeof(g));

	// the header: an icon and the title, or the small line and the title
	int y = CP_PAD;
	g.titleData = titleIcon ? new GuiImageData(titleIcon) : NULL;
	if(kicker)
	{
		g.kicker = new GuiText(kicker, 14, look.text2);
		g.kicker->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
		g.kicker->SetPosition(CP_PAD + 6, y + 2);
		y += 22;
	}
	g.title = new GuiText(title, kicker ? 19 : 20, look.text);
	g.title->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	g.title->SetMaxWidth(panelW - 2 * CP_PAD - 40);
	g.title->SetEllipsis(true);
	if(g.titleData)
	{
		g.titleIcon = new GuiImage(g.titleData);
		g.titleIcon->SetTint(look.accent);
		g.titleIcon->SetPosition(CP_PAD + 4, y);
		g.title->SetPosition(CP_PAD + 38, y + 1);
	}
	else
		g.title->SetPosition(CP_PAD + 6, y + 1);
	y += kicker ? 34 : 38;

	// the rows
	const int rowH = compact ? 32 : CP_ROW_H, step = compact ? 34 : CP_STEP;
	g.viewTop = y;
	g.rowH = rowH;
	g.tickData = new GuiImageData(look_ch_tick_png);
	for(int i = 0; i < count; i++)
	{
		Row &r = rows[i];
		if(r.lineBefore)
		{
			g.line[i] = new LookBox(panelW - 2 * CP_PAD - 16, 2, look.track, 1);
			g.line[i]->SetPosition(CP_PAD + 8, y + 1);
			y += CP_PART;
		}
		g.rowY[i] = y;
		int x = CP_PAD + 12;
		if(r.box != CHOICE_NO_BOX)
		{
			g.box[i] = new LookBox(CP_BOX, CP_BOX, look.accent, 6);
			g.box[i]->SetPosition(x, y + (rowH - CP_BOX) / 2);
			g.tick[i] = new GuiImage(g.tickData);
			g.tick[i]->SetTint(look.bg);
			g.tick[i]->SetPosition(x + 2, y + (rowH - 20) / 2);
			x += CP_BOX + 12;
		}
		if(r.icon)
		{
			g.iconData[i] = new GuiImageData(r.icon);
			g.icon[i] = new GuiImage(g.iconData[i]);
			g.icon[i]->SetTint(r.danger ? DANGER : r.accent || r.icon == look_ch_star_png ? look.accent : look.text);
			g.icon[i]->SetPosition(x, y + (rowH - 24) / 2);
			x += 24 + 12;
		}
		for(int k = 0; k < r.swatches; k++)
		{
			g.swatch[i][k] = new LookBox(11, 18, r.swatch[k], 3);
			g.swatch[i][k]->SetRing((GXColor){0x80, 0x80, 0x80, 0xff}, 1);
			g.swatch[i][k]->SetPosition(x + k * 14, y + (rowH - 18) / 2);
		}
		if(r.swatches)
			x += r.swatches * 14 + 10;
		g.text[i] = new GuiText(r.text, 19, r.danger ? DANGER : r.accent ? look.accent : look.text);
		g.text[i]->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
		g.text[i]->SetPosition(x, y + (rowH - 22) / 2);
		g.text[i]->SetMaxWidth(panelW - CP_PAD - 14 - x); // room for the scroll bar
		g.text[i]->SetEllipsis(true);
		y += step;
	}
	// the view: every row if they fit on the screen, else as many as fit
	// (the panel inside the part seen even with the zoom: LOOK_SAFE_*), scrolled
	g.total = y - g.viewTop;
	int maxView = LOOK_SAFE_BOTTOM - LOOK_SAFE_TOP - g.viewTop - 30;
	g.viewH = g.total;
	if(g.viewH > maxView)
	{
		int fit = (maxView + (step - rowH)) / step; // whole rows
		g.viewH = fit * step - (step - rowH);
		g.track = new LookBox(4, g.viewH, look.track, 2);
		g.track->SetPosition(panelW - 9, g.viewTop);
		g.thumb = new LookBox(4, 16, look.text2, 2);
	}
	y = g.viewTop + g.viewH + (g.viewH < g.total ? 4 : 0); // scrolled: a little room under the last row's ring
	g.hint = new GuiText(hint ? hint : "A: choose \xc2\xb7 B: close", 14, look.text2);
	g.hint->SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	g.hint->SetPosition(0, y + 2);
	int h = (y + 26 + 3) & ~3;

	g.w = panelW;
	g.win = new GuiWindow(panelW, h);
	int x0 = right - panelW;
	if(x0 + panelW > LOOK_SAFE_RIGHT) x0 = LOOK_SAFE_RIGHT - panelW;
	if(x0 < LOOK_SAFE_LEFT) x0 = LOOK_SAFE_LEFT;
	if(top < LOOK_SAFE_TOP) top = LOOK_SAFE_TOP;
	if(top + h > LOOK_SAFE_BOTTOM) top = LOOK_SAFE_BOTTOM - h;
	if(top < LOOK_SAFE_TOP) top = LOOK_SAFE_TOP;
	g.win->SetPosition(x0, top);
	g.panel = new LookBox(panelW, h, look.strip, 14);
	g.panel->SetRing(look.popupLine, 3);
	g.cursor = new LookBox(panelW - 2 * CP_PAD, rowH, look.sel, 10);
	g.cursor->SetRing(look.ring, 3);
	g.rowsWin = new GuiWindow(panelW, h);
	g.win->Append(g.panel);
	g.win->Append(g.rowsWin);
	g.rowsWin->Append(g.cursor);
	if(g.kicker) g.win->Append(g.kicker);
	if(g.titleIcon) g.win->Append(g.titleIcon);
	g.win->Append(g.title);
	for(int i = 0; i < count; i++)
	{
		if(g.line[i]) g.rowsWin->Append(g.line[i]);
		if(g.box[i]) { g.rowsWin->Append(g.box[i]); g.rowsWin->Append(g.tick[i]); }
		if(g.icon[i]) g.rowsWin->Append(g.icon[i]);
		for(int k = 0; k < 4; k++)
			if(g.swatch[i][k]) g.rowsWin->Append(g.swatch[i][k]);
		g.rowsWin->Append(g.text[i]);
	}
	if(g.track) { g.win->Append(g.track); g.win->Append(g.thumb); }
	g.win->Append(g.hint);
	gui = &g;
	g.cur = cursorRow < count ? cursorRow : 0;
	Refresh();

	int before = mainWindow->GetState(); // the video's window is disabled itself
	SuspendGui();
	mainWindow->SetState(STATE_DISABLED); // the rest of the screen, as the dialogs
	mainWindow->Append(g.win);            // after: it stays enabled
	ResumeGui();
	panelsOpen++;

	u32 prev = 0xFFFFFFFF; // the A that opened the panel is still down: not a press
	KeyRepeat rep = KEY_REPEAT(350, 90);
	int chosen = -1;
	bool closed = false;
	while(!closed && !guiShutdown)
	{
		usleep(THREAD_SLEEP);
		SIM_FRAME();
		int key = ChoiceKey(&prev, &rep);

		// the pointer on a row: the cursor goes there
		// after an arrow the resting pointer waits until the remote really
		// moves, as in the lists (pointer.cpp, fix321)
		int pointed = -1;
		WPADData *wp = userInput[0].wpad;
		if(wp && (key == CK_UP || key == CK_DOWN))
			PointerKeyNav(wp);
		bool pointing = wp && wp->ir.valid && !PointerHoverPaused(wp);
		if(pointing)
		{
			int px = (int)wp->ir.x - g.win->GetLeft(), py = (int)wp->ir.y - g.win->GetTop();
			for(int i = 0; i < count; i++)
				if(px >= CP_PAD && px < panelW - CP_PAD && py >= g.rowY[i] - g.scroll && py < g.rowY[i] - g.scroll + rowH &&
				   g.rowY[i] - g.scroll >= g.viewTop && g.rowY[i] - g.scroll + rowH <= g.viewTop + g.viewH)
					pointed = i;
			if(pointed >= 0 && pointed != g.cur)
			{
				g.cur = pointed;
				Refresh();
			}
		}

		if(key == CK_UP || key == CK_DOWN)
		{
			int c = g.cur + (key == CK_DOWN ? 1 : -1);
			if(c >= 0 && c < count)
			{
				g.cur = c;
				Refresh();
			}
		}
		else if(key == CK_B)
		{
			closed = true;
			chosen = -1;
		}
		else if(key == CK_A)
		{
			bool onPanel = pointing && g.win->IsInside((int)wp->ir.x, (int)wp->ir.y);
			if(onPanel && pointed < 0)
				continue; // on the panel but not on a row (the title, the hint)
			chosen = g.cur;
			if(!fn || !fn(this, chosen, data))
				closed = true;
			else
			{
				SuspendGui(); // the function may have opened a window: the rest stays off
				mainWindow->SetState(STATE_DISABLED);
				(void)before;
				g.win->SetState(STATE_DEFAULT);
				ResumeGui();
			}
		}
	}

	panelsOpen--;
	SuspendGui();
	mainWindow->Remove(g.win);
	printf("panel: closed (%s), row %d\n", mainWindow->Find(g.win) ? "still shown!" : "gone", chosen);
	mainWindow->SetState(before == STATE_DISABLED ? STATE_DISABLED : STATE_DEFAULT);
	ResumeGui();
	gui = NULL;
	cursorRow = g.cur;
	for(int i = 0; i < count; i++)
	{
		delete g.line[i];
		delete g.box[i];
		delete g.tick[i];
		delete g.icon[i];
		delete g.iconData[i];
		for(int k = 0; k < 4; k++)
			delete g.swatch[i][k];
		delete g.text[i];
	}
	delete g.tickData;
	delete g.titleIcon;
	delete g.titleData;
	delete g.kicker;
	delete g.title;
	delete g.hint;
	delete g.cursor;
	delete g.track;
	delete g.thumb;
	delete g.rowsWin;
	delete g.panel;
	delete g.win;
	return guiShutdown ? -1 : chosen;
}
