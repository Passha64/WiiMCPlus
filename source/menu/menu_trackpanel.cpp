/****************************************************************************
 * WiiMC+ the panel "Audio and subtitles" over a video: see menu_trackpanel.h
 *
 * Measures from the draft bv-2 (640x480): 580 wide like the bar, its bottom
 * 20 points over the bar's top (288); the title (icon 26 + 21 px), the two
 * column labels (17 px), rows of 40 (text 19, a tick on the chosen one, the
 * cursor with the ring of the theme), a hint at the bottom (15 px)
 ***************************************************************************/

#include <stdio.h>
#include <string.h>
#include <ogc/lwp_watchdog.h>

#include "menu_trackpanel.h"
#include "filelist.h"
#include "video.h"   // screenwidth
#include "utils/gettext.h"
#include "pointer.h"   // PointerKeyNav, PointerHoverPaused

TrackPanel *trackPanel = NULL;

#define TP_W      580
#define TP_BOTTOM 288          // the bar's top (308) - 20
#define TP_PAD    14
#define TP_COL_W  266
#define TP_COL_X0 TP_PAD
#define TP_COL_X1 (TP_W - TP_PAD - TP_COL_W)
#define TP_ROW_H  40
#define TP_ROW_Y  76           // the first row, under the title and the labels
#define TP_LABEL_Y 50

static int ColX(int c) { return c == 0 ? TP_COL_X0 : TP_COL_X1; }

TrackPanel::TrackPanel() :
	GuiWindow(TP_W, 200),
	open(false), aHeld(false), col(0), row(0), readAt(0),
	panel(TP_W, 200, look.strip, 14),
	cursor(TP_COL_W, TP_ROW_H - 4, look.sel, 10),
	divider(3, 100, look.track, 1),
	titleData(look_tp_tracks_png),
	tickData(look_icon_check_png),
	titleIcon(&titleData),
	title("Audio and subtitles", 21, look.text),
	hint(NULL, 15, look.text2)
{
	panel.SetAlpha(242);
	Append(&panel);
	cursor.SetRing(look.ring, 3);
	cursor.SetVisible(false);
	Append(&cursor);
	divider.SetPosition(TP_W / 2 - 1, TP_LABEL_Y);
	Append(&divider);
	titleIcon.SetTint(look.text);
	titleIcon.SetPosition(TP_PAD, 10);
	Append(&titleIcon);
	title.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	title.SetPosition(TP_PAD + 36, 12);
	Append(&title);
	hint.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	hint.SetText("A: choose \xc2\xb7 B: close");
	Append(&hint);

	cols[0].kind = PLAYER_TRACK_AUDIO;
	cols[1].kind = PLAYER_TRACK_SUBS;
	for(int c = 0; c < 2; c++)
	{
		Column &k = cols[c];
		k.items = k.chosen = k.top = 0;
		k.label = new GuiText(NULL, 17, look.text2); // Read: the name and how many
		k.label->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
		k.label->SetPosition(ColX(c) + 10, TP_LABEL_Y);
		Append(k.label);
		for(int i = 0; i < TP_ROWS; i++)
		{
			k.tick[i] = new GuiImage(&tickData);
			k.tick[i]->SetTint(look.accent);
			k.tick[i]->SetScale(0.7f); // 32 -> 22, as the draft
			k.tick[i]->SetPosition(ColX(c) + 8, TP_ROW_Y + i * TP_ROW_H + 5);
			k.tick[i]->SetVisible(false);
			Append(k.tick[i]);
			k.text[i] = new GuiText(NULL, 19, look.text);
			k.text[i]->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
			k.text[i]->SetPosition(ColX(c) + 40, TP_ROW_Y + i * TP_ROW_H + 7);
			k.text[i]->SetMaxWidth(TP_COL_W - 48);
			k.text[i]->SetEllipsis(true);
			Append(k.text[i]);
		}
	}
	SetVisible(false);
}

// the tracks of a column from the player: the names, the one in use
void TrackPanel::Read(Column &c)
{
	PlayerTracks t;
	int n = Player_GetTracks(c.kind, &t);
	int first = 0;
	if(c.kind == PLAYER_TRACK_SUBS) // "None" first
	{
		snprintf(c.name[0], sizeof(c.name[0]), "%s", gettext("None"));
		first = 1;
	}
	for(int i = 0; i < n; i++)
		snprintf(c.name[first + i], sizeof(c.name[0]), "%s", t.name[i]);
	c.items = first + n;
	if(c.kind == PLAYER_TRACK_AUDIO && n == 0) // nothing known: say it
	{
		snprintf(c.name[0], sizeof(c.name[0]), "%s", gettext("Only one track"));
		c.items = 1;
	}
	c.chosen = first + t.cur; // subtitles off: "None" (row 0)
	if(c.chosen < 0) c.chosen = 0;
	// the label with how many there are: "LANGUAGE · 8" (user 24/11)
	char label[64];
	const char *what = gettext(c.kind == PLAYER_TRACK_AUDIO ? "LANGUAGE" : "SUBTITLES");
	if(n > 0)
		snprintf(label, sizeof(label), "%s \xc2\xb7 %d", what, n);
	else
		snprintf(label, sizeof(label), "%s", what);
	c.label->SetText(label);
	if(c.top > c.items - TP_ROWS) c.top = c.items - TP_ROWS; // fewer tracks now
	if(c.top < 0) c.top = 0;
	readAt = gettime();
}

// the rows of a column on the screen, from its first one shown
void TrackPanel::Show(Column &c)
{
	for(int i = 0; i < TP_ROWS; i++)
	{
		int r = c.top + i;
		bool there = r < c.items;
		c.text[i]->SetText(there ? c.name[r] : NULL);
		c.tick[i]->SetVisible(there && r == c.chosen);
	}
}

// the size of the panel follows the longest column (at most TP_ROWS rows)
void TrackPanel::Layout()
{
	int rows = cols[0].items > cols[1].items ? cols[0].items : cols[1].items;
	if(rows > TP_ROWS) rows = TP_ROWS;
	if(rows < 1) rows = 1;
	int h = TP_ROW_Y + rows * TP_ROW_H + 30;
	width = TP_W;
	height = h;
	panel.SetSize(TP_W, h);
	divider.SetSize(3, rows * TP_ROW_H + 24);
	hint.SetPosition(0, h - 26);
	SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	SetPosition((screenwidth - TP_W) / 2, TP_BOTTOM - h);
	for(int c = 0; c < 2; c++)
		Show(cols[c]);
	Column &k = cols[col];
	cursor.SetPosition(ColX(col), TP_ROW_Y + (row - k.top) * TP_ROW_H + 2);
	cursor.SetVisible(true);
}

// the cursor on row: the column scrolls so that a row stays in sight past
// it, when there is one (the last row shown is never the cursor's while
// more come after it; the same at the top). With no arrows: going on is
// scrolling (user 24/11)
void TrackPanel::KeepInSight(Column &k, int r)
{
	if(r <= k.top)
		k.top = r - 1;
	else if(r >= k.top + TP_ROWS - 1)
		k.top = r - TP_ROWS + 2;
	if(k.top > k.items - TP_ROWS) k.top = k.items - TP_ROWS;
	if(k.top < 0) k.top = 0;
}

void TrackPanel::Open()
{
	// made before the language of the menus was read: translated here
	title.ResetText();
	hint.ResetText();
	Read(cols[0]);
	Read(cols[1]);
	// the cursor on the language in use
	col = 0;
	row = cols[0].chosen;
	for(int c = 0; c < 2; c++)
	{
		cols[c].top = 0;
		KeepInSight(cols[c], cols[c].chosen);
	}
	// visible first: GuiWindow::SetVisible shows every element, also the
	// ticks of the rows not chosen and of the empty ones (user 24/11, a video:
	// many ticks for a second, until the tracks were read again); Layout
	// then hides what must not show
	SetVisible(true);
	Layout();
	aHeld = true;
	open = true;
	SetState(STATE_DEFAULT);
}

void TrackPanel::Close()
{
	open = false;
	SetVisible(false);
}

// a row chosen: the player changes the track (at once for the tick; the
// player does it in its thread a moment later)
void TrackPanel::Choose(int c, int r)
{
	Column &k = cols[c];
	if(r < 0 || r >= k.items)
		return;
	if(k.kind == PLAYER_TRACK_AUDIO)
		Player_SelectTrack(PLAYER_TRACK_AUDIO, r);
	else
		Player_SelectTrack(PLAYER_TRACK_SUBS, r - 1); // row 0 = "None" = -1
	k.chosen = r;
	readAt = gettime(); // read again in a while, not now (the old track)
	Show(k);
}

int TrackPanel::RowAt(int px, int py, int *c)
{
	int x = px - GetLeft(), y = py - GetTop();
	for(int k = 0; k < 2; k++)
	{
		if(x < ColX(k) || x >= ColX(k) + TP_COL_W)
			continue;
		int i = (y - TP_ROW_Y) / TP_ROW_H;
		if(y < TP_ROW_Y || i >= TP_ROWS || cols[k].top + i >= cols[k].items)
			return -1;
		*c = k;
		return cols[k].top + i;
	}
	return -1;
}

void TrackPanel::Update(GuiTrigger *t)
{
	if(!open || !t || !t->wpad)
		return;
	bool aDown = t->wpad->btns_d & (WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A) ||
		t->pad.btns_d & PAD_BUTTON_A || t->cpad.data.down & CTR_BUTTON_A;
	bool aNow = t->wpad->btns_h & (WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A) ||
		t->pad.btns_h & PAD_BUTTON_A;
	bool bDown = t->wpad->btns_d & (WPAD_BUTTON_B | WPAD_CLASSIC_BUTTON_B) ||
		t->pad.btns_d & PAD_BUTTON_B || t->cpad.data.down & CTR_BUTTON_B;

	// the pointer comes first, as in every menu: on a row it moves the
	// cursor there and A chooses that row; elsewhere on the screen (the bar)
	// A belongs to what it points at (the bar's own buttons, this panel's
	// button closes it). Not pointing at the screen: the keys
	// After an arrow the resting pointer counts no more until the remote
	// really moves, as in the lists (pointer.cpp, fix321; user 24/11: it
	// took the cursor back from the arrows); A then chooses the cursor's row
	int c = col, r = row;
	bool pointerElsewhere = false, pointed = false;
	if(t->Left() || t->Right() || t->Up() || t->Down())
		PointerKeyNav(t->wpad);
	if(t->wpad->ir.valid && !PointerHoverPaused(t->wpad))
	{
		int pc, pr = RowAt(t->wpad->ir.x, t->wpad->ir.y, &pc);
		if(pr >= 0) { c = pc; r = pr; pointed = true; }
		else pointerElsewhere = true;
	}
	if(t->Left() || t->Right())
	{
		c = 1 - col;
		r = cols[c].chosen; // the other column: on its track in use
	}
	else if(t->Up() && row > 0)
		r = row - 1;
	else if(t->Down() && row < cols[col].items - 1)
		r = row + 1;

	if(c != col || r != row)
	{
		col = c;
		row = r;
		// the keys: a row in sight past the cursor. The pointer chooses only
		// among the rows shown and never scrolls (user 24/11, choice A: the
		// row under it changed while A was being pressed)
		if(!pointed)
			KeepInSight(cols[col], row);
		Layout();
	}
	if(aDown && !aHeld && !pointerElsewhere)
		Choose(col, row);
	if(t->chan == 0)
		aHeld = aHeld && aNow; // once A is let go, the next A chooses
	if(bDown)
		Close();
}

void TrackPanel::Draw()
{
	if(!open)
		return;
	// the player may change a track by itself (a new file, Down / Up): read
	// again every second, not right after a choice (it is not done yet)
	if(diff_usec(readAt, gettime()) > 1000000)
	{
		Read(cols[0]);
		Read(cols[1]);
		Layout();
	}
	GuiWindow::Draw();
}

bool TrackPanelIsOpen()
{
	return trackPanel && trackPanel->IsOpen();
}

void TrackPanelClose()
{
	if(trackPanel)
		trackPanel->Close();
}
