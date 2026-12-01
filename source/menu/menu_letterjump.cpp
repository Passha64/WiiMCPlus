/****************************************************************************
 * WiiMC+ new look: "Go to..." (the page pill of the lists)
 *
 * The pill "2/5" in the line of the path opens the window of the drafts
 * (sub-Lettere; the user, 19-20/11): "Go to..." with "32 items - page 1 of 5",
 * the letters # A ... Z (7 a row) and a row of pages: Start, the pages
 * around the one shown, End.
 * - A letter puts the first entry that starts with it at the top of the list
 *   and chooses it. Letters no entry starts with are dim and cannot be
 *   chosen; "#" is everything that does not start with a letter (numbers,
 *   signs, accented letters).
 * - A page shows that page, its first entry chosen.
 * The pointer clicks; the arrows move on the grid and A takes; B closes.
 * See docs/LOOK.md.
 ***************************************************************************/

#include <gccore.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <wiiuse/wpad.h>

#include "libwiigui/gui.h"
#include "menu.h"
#include "menu_internal.h"
#include "filebrowser.h"
#include "fileop.h"      // GetExt, IsPlaylistExt: a list in its own order
#include "input.h"
#include "utils/gettext.h"
#include "look/look.h"
#include "menu_letterjump.h"

#define LJ_COLS    7
#define LJ_KEYS    27   // # and A-Z
#define LJ_PAGES   5    // Start, three pages, End
#define LJ_CELLS   (LJ_KEYS + LJ_PAGES)
// the drafts (sub-Lettere): 520 wide (60-580) from y 110, padding 14; the
// title (21) and "32 items · page 1 of 5" (16), the letters 7 to a row, 40
// high, 6 apart; under them the pages, 33 high, 8 apart
#define LJ_KEY_W   65
#define LJ_KEY_H   40
#define LJ_GAP     6
#define LJ_PAGE_H  33
#define LJ_PAGE_W  92
#define LJ_W       520
#define LJ_TOP     50   // the first row of letters
#define LJ_PAGE_Y  (LJ_TOP + 4 * (LJ_KEY_H + LJ_GAP) - LJ_GAP + 10)
#define LJ_H       (LJ_PAGE_Y + LJ_PAGE_H + 14)

// "#" only when some names start with something else than a letter (the
// drafts have none): without it the letters start from A, one cell earlier
static int ljShift = 0;
// the letters shown: not in a list in the order of its file (.m3u, .pls),
// where they lead nowhere (user 25/11): only the pages there
static bool ljLetters = true;

// 0 for "#", 1-26 for A-Z
int LetterIndex(const char *name)
{
	if(!name)
		return 0;
	while(*name == ' ')
		name++;
	int c = toupper((unsigned char)*name);
	return (c >= 'A' && c <= 'Z') ? c - 'A' + 1 : 0;
}

// the cell above / below / beside (letters 0-26 in rows of 7, then the pages)
static int Move(int f, int dx, int dy)
{
	if(f < LJ_KEYS)
	{
		// in the cells shown ("#" maybe not): slot = letter - ljShift
		int keys = LJ_KEYS - ljShift, sl = f - ljShift;
		int r = sl / LJ_COLS, c = sl % LJ_COLS;
		if(dx) { int n = sl + dx; return (n >= 0 && n < keys && n / LJ_COLS == r) ? n + ljShift : f; }
		int n = sl + dy * LJ_COLS;
		if(n < 0) return f;
		if(n >= keys) return LJ_KEYS + c * LJ_PAGES / LJ_COLS; // down to the pages
		return n + ljShift;
	}
	int p = f - LJ_KEYS;
	if(dx) { int n = p + dx; return (n >= 0 && n < LJ_PAGES) ? LJ_KEYS + n : f; }
	if(dy < 0 && ljLetters)
	{
		int c = (p * LJ_COLS + LJ_COLS / 2) / LJ_PAGES; // the column above it
		int n = 3 * LJ_COLS + c;
		return (n < LJ_KEYS - ljShift ? n : n - LJ_COLS) + ljShift;
	}
	return f;
}

// the window; returns a letter (0-26), LJ_PAGE_BASE + a page, or -1 (B)
static int JumpWindow(const bool has[LJ_KEYS], int start, int count, int page, int pages, bool letters)
{
	ljLetters = letters;
	// only the pages: their row where the letters began, the window lower
	int pageY = letters ? LJ_PAGE_Y : LJ_TOP;
	int winH = letters ? LJ_H : LJ_TOP + LJ_PAGE_H + 14;
	static const char *names[LJ_KEYS] = { "#", "A", "B", "C", "D", "E", "F", "G", "H", "I",
		"J", "K", "L", "M", "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z" };

	// the pages offered: Start, up to three around the one shown, End
	int pageOf[LJ_PAGES];
	char pageName[LJ_PAGES][24];
	{
		int first = page - 1;
		if(first > pages - 4) first = pages - 4;
		if(first < 1) first = 1;
		pageOf[0] = 0;
		snprintf(pageName[0], 24, "%s", gettext("Start"));
		for(int i = 1; i <= 3; i++)
		{
			pageOf[i] = first + i - 1;
			snprintf(pageName[i], 24, "%s %d", gettext("Pg."), pageOf[i] + 1); // the drafts: "Pag. 2"
		}
		pageOf[4] = pages - 1;
		snprintf(pageName[4], 24, "%s", gettext("End"));
	}

	ljShift = has[0] ? 0 : 1;
	GuiWindow win(LJ_W, winH);
	win.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	win.SetPosition(0, 110);
	LookBox box(LJ_W, winH, look.popup, 14);
	box.SetRing(look.popupLine, 3);
	box.SetAlpha(245);
	win.Append(&box);
	GuiText title("Go to...", 21, look.text);
	title.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	title.SetPosition(14, 12);
	win.Append(&title);
	char info[64];
	snprintf(info, sizeof(info), "%d %s \xc2\xb7 %s %d %s %d", count, gettext("items"),
		gettext("page"), page + 1, gettext("of"), pages);
	GuiText infoTxt(info, LOOK_TEXT2, look.text2);
	infoTxt.SetAlignment(ALIGN_RIGHT, ALIGN_TOP);
	infoTxt.SetPosition(-14, 16);
	win.Append(&infoTxt);

	GuiText *txt[LJ_CELLS];
	LookBox *img[LJ_CELLS], *imgOver[LJ_CELLS];
	GuiButton *btn[LJ_CELLS];
	bool on[LJ_CELLS];
	for(int i = 0; i < LJ_CELLS; i++)
	{
		bool letter = i < LJ_KEYS;
		int w = letter ? LJ_KEY_W : LJ_PAGE_W, h = letter ? LJ_KEY_H : LJ_PAGE_H;
		on[i] = letter ? (letters && has[i]) : (pages > 1 && pageOf[i - LJ_KEYS] >= 0 && pageOf[i - LJ_KEYS] < pages &&
			(i - LJ_KEYS == 0 || i - LJ_KEYS == 4 || (pageOf[i - LJ_KEYS] > 0 && pageOf[i - LJ_KEYS] < pages - 1)));
		// the drafts: a letter with no names only written, 30% (white on the window)
		GXColor dim = { (u8)((look.popup.r * 7 + look.text.r * 3) / 10), (u8)((look.popup.g * 7 + look.text.g * 3) / 10),
			(u8)((look.popup.b * 7 + look.text.b * 3) / 10), 255 };
		txt[i] = new GuiText(letter ? names[i] : pageName[i - LJ_KEYS], letter ? 20 : 17,
			on[i] ? look.text : dim);
		// the drafts: the letters that lead somewhere on a box, the others only written
		img[i] = new LookBox(w, h, on[i] ? look.row : look.popup, 8);
		if(!on[i])
			img[i]->SetVisible(false); // the drafts: no box (only its ring when the arrows are on it)
		imgOver[i] = new LookBox(w, h, look.keyOn, 8);
		imgOver[i]->SetRing(look.ring, 3);
		btn[i] = new GuiButton(w, h);
		if(letter)
		{
			int sl = i - ljShift; // "#" not shown: A in the first cell
			btn[i]->SetPosition(14 + (sl % LJ_COLS) * (LJ_KEY_W + LJ_GAP), LJ_TOP + (sl / LJ_COLS) * (LJ_KEY_H + LJ_GAP));
			if(sl < 0 || !letters)
				btn[i]->SetVisible(false);
		}
		else
			btn[i]->SetPosition(14 + (i - LJ_KEYS) * (LJ_PAGE_W + 8), pageY);
		btn[i]->SetLabel(txt[i]);
		btn[i]->SetImage(img[i]);
		btn[i]->SetImageOver(imgOver[i]);
		btn[i]->SetTrigger(trigA);
		btn[i]->SetSelectable(false);
		if(!on[i])
			btn[i]->SetState(STATE_DISABLED);
		else if(letter && i == start)
		{
			// the letter of the entry chosen now: lit (the drafts)
			img[i]->SetFill(look.keyOn);
			img[i]->SetRing(look.ring, 3);
		}
		win.Append(btn[i]);
	}

	int focus = (start >= 0 && start < LJ_KEYS) ? start : 0;
	if(focus < ljShift)
		focus = ljShift; // "#" not shown: A
	if(!letters)
		focus = LJ_KEYS; // the arrows start on "Start"
	bool padUsed = false;

	bool isDisabled = mainWindow->Find(disabled);
	SuspendGui();
	mainWindow->SetState(STATE_DISABLED);
	if(!isDisabled)
		mainWindow->Append(disabled);
	mainWindow->Append(&win);
	ResumeGui();
	printf("gui: go to (%s %s, page %d of %d)\n", letters ? "letter" : "pages only:", letters ? names[focus] : "a list in its own order", page + 1, pages);

	// the A that opened the window must be let go first
	while(userInput[0].wpad && (remoteHeld & (WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A)) && !guiShutdown)
		usleep(THREAD_SLEEP);

	int choice = -2;
	while(choice == -2 && !guiShutdown)
	{
		usleep(THREAD_SLEEP);
		SIM_FRAME(); // the simulator draws the screen here (nothing on the Wii)
		WPADData *wp = userInput[0].wpad;
		u32 d = wp ? wp->btns_d : 0;
		u16 gd = userInput[0].pad.btns_d;

		int dx = 0, dy = 0;
		if(d & (WPAD_BUTTON_LEFT | WPAD_CLASSIC_BUTTON_LEFT) || gd & PAD_BUTTON_LEFT) dx = -1;
		else if(d & (WPAD_BUTTON_RIGHT | WPAD_CLASSIC_BUTTON_RIGHT) || gd & PAD_BUTTON_RIGHT) dx = 1;
		else if(d & (WPAD_BUTTON_UP | WPAD_CLASSIC_BUTTON_UP) || gd & PAD_BUTTON_UP) dy = -1;
		else if(d & (WPAD_BUTTON_DOWN | WPAD_CLASSIC_BUTTON_DOWN) || gd & PAD_BUTTON_DOWN) dy = 1;
		if(dx || dy)
		{
			focus = Move(focus, dx, dy);
			SuspendGui();
			if(!padUsed && start >= 0 && start < LJ_KEYS && on[start])
			{
				// the arrows take over: the letter of now goes back to a thin ring
				img[start]->SetFill(look.row);
				img[start]->SetRing(look.ring, 2);
			}
			padUsed = true;
			for(int i = 0; i < LJ_CELLS; i++)
			{
				if(on[i])
					btn[i]->SetState(i == focus ? STATE_SELECTED : STATE_DEFAULT);
				else
				{
					img[i]->SetRing(look.ring, i == focus ? 2 : 0); // a dim cell: only a thin ring
					img[i]->SetVisible(i == focus);
				}
			}
			ResumeGui();
		}

		for(int i = 0; i < LJ_CELLS; i++)
		{
			if(btn[i]->GetState() == STATE_CLICKED)
			{
				btn[i]->ResetState();
				choice = i;
			}
		}
		if(choice == -2 && (d & (WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A) || gd & PAD_BUTTON_A))
		{
			// A with the pointer on a cell: its click decides (above, maybe a
			// turn later); elsewhere the cell chosen with the arrows
			bool onCell = false;
			if(wp && wp->ir.valid)
				for(int i = 0; i < LJ_CELLS; i++)
					onCell = onCell || btn[i]->IsInside((int)wp->ir.x, (int)wp->ir.y);
			if(!onCell && padUsed && on[focus])
				choice = focus;
		}
		if(d & (WPAD_BUTTON_B | WPAD_CLASSIC_BUTTON_B) || gd & PAD_BUTTON_B ||
			userInput[0].cpad.data.down == CTR_BUTTON_B)
			choice = -1;
	}

	// the A (or B) that closed it must be let go before the list takes the
	// keys again: the list acts when A goes up and opened the row under the
	// pointer (bench, vai-alla-lettera)
	for(int waited = 0; waited < 1500 && userInput[0].wpad && !guiShutdown &&
		(remoteHeld & (WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A | WPAD_BUTTON_B | WPAD_CLASSIC_BUTTON_B)); waited += 10)
		usleep(10000);
	usleep(50000); // and one more turn of the input, so the release is seen while the list is off

	SuspendGui();
	mainWindow->Remove(&win);
	if(!isDisabled)
		mainWindow->Remove(disabled);
	mainWindow->SetState(STATE_DEFAULT);
	ResumeGui();
	for(int i = 0; i < LJ_CELLS; i++)
	{
		delete btn[i];
		delete txt[i];
		delete img[i];
		delete imgOver[i];
	}
	if(choice >= LJ_KEYS)
	{
		printf("gui: go to: page %d\n", pageOf[choice - LJ_KEYS] + 1);
		return LJ_PAGE_BASE + pageOf[choice - LJ_KEYS];
	}
	printf("gui: go to letter: %s\n", choice >= 0 ? names[choice] : "closed");
	return choice < 0 ? -1 : choice;
}

int LetterJumpAsk(int rows)
{
	bool has[LJ_KEYS] = { false };
	int start = 0, count = 0, page = 0, pages = 1;
	char name[256];

	BrowserLock();
	for(BROWSERENTRY *e = browser.first; e; e = e->next)
	{
		if(e->file && strcmp(e->file, "..") == 0)
			continue; // the folder above (its display may be empty)
		GetDisplay(e, name, sizeof(name));
		if(strcmp(name, "..") == 0 || !name[0])
			continue;
		has[LetterIndex(name)] = true;
		count++;
	}
	if(browser.selIndex && !(browser.selIndex->file && strcmp(browser.selIndex->file, "..") == 0))
	{
		GetDisplay(browser.selIndex, name, sizeof(name));
		start = LetterIndex(name);
	}
	if(rows > 0)
	{
		pages = (browser.numEntries + rows - 1) / rows;
		page = (browser.pageIndex + rows - 1) / rows; // as the pill counts
	}
	BrowserUnlock();
	if(pages < 1) pages = 1;
	if(page >= pages) page = pages - 1;

	// a list in the order of its file (.m3u, .pls: My Lists, a list on a
	// card or a share): no letters (user 25/11)
	char ext[7] = "";
	BrowserLock();
	GetExt(browser.dir, ext);
	BrowserUnlock();
	bool letters = !IsPlaylistExt(ext);
	return JumpWindow(has, start, count, page, pages, letters);
}

bool LetterJumpApply(int k, int rows)
{
	if(k < 0)
		return false;
	bool moved = false;
	char name[256];
	BrowserLock();
	if(k >= LJ_PAGE_BASE)
	{
		// a page: from its first entry, that entry chosen
		int top = (k - LJ_PAGE_BASE) * rows;
		if(top + rows > browser.numEntries)
			top = browser.numEntries - rows;
		if(top < 0)
			top = 0;
		for(BROWSERENTRY *e = browser.first; e; e = e->next)
		{
			if(e->pos != top)
				continue;
			browser.pageIndex = top;
			browser.selIndex = e;
			moved = true;
			printf("browser: go to page %d: list from %d\n", k - LJ_PAGE_BASE + 1, top);
			break;
		}
		BrowserUnlock();
		return moved;
	}
	for(BROWSERENTRY *e = browser.first; e; e = e->next)
	{
		if(e->file && strcmp(e->file, "..") == 0)
			continue;
		GetDisplay(e, name, sizeof(name));
		if(strcmp(name, "..") == 0 || !name[0] || LetterIndex(name) != k)
			continue;
		int top = e->pos;
		if(top + rows > browser.numEntries)
			top = browser.numEntries - rows;
		if(top < 0)
			top = 0;
		browser.pageIndex = top;
		browser.selIndex = e;
		moved = true;
		printf("browser: go to letter: entry %d \"%s\", list from %d\n", e->pos, name, top);
		break;
	}
	BrowserUnlock();
	return moved;
}
