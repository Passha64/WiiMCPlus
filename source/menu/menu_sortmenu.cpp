/****************************************************************************
 * WiiMC
 *
 * menu_sortmenu.cpp
 * The "Sort" icon of the file list and the menu it opens (fix203, user's
 * choice: an icon instead of the "Sort: Name" text, and a direction)
 *
 * The menu opens under the icon: "Sort by" with the orders of the area
 * (Music: Track, Name, Date; Videos: Name, Date, Type) and the direction
 * (Ascending / Descending). The current choices have a check. Up/down and A,
 * or the pointer; B closes it. Like the dialog windows it disables the rest
 * of the screen while it is open (the list, "+", "-", B and 1/2 do nothing).
 * Choosing Date turns the direction to descending (the newest first, as
 * Date always showed them); choosing Name, Track or Type to ascending.
 ***************************************************************************/

#include <gccore.h>
#include <stdio.h>
#include <unistd.h>
#include <wiiuse/wpad.h>

#include "libwiigui/gui.h"
#include "menu.h"
#include "menu_internal.h"
#include "settings.h"
#include "input.h"       // remoteHeld
#include "utils/gettext.h"
#include "filelist.h"

#define SORTMENU_W   256  // multiple of 4 (GuiImage colour blocks)
#define ROW_H        30
#define ITEMS        5    // three orders, then the two directions

static const char *sortNames[SORT_MODES] = { "Name", "Date", "Type", "Track" };

static int *ModeOf(int menu)  { return menu == MENU_BROWSE_MUSIC ? &WiiSettings.musicSortMode : &WiiSettings.sortMode; }
static int *DescOf(int menu)  { return menu == MENU_BROWSE_MUSIC ? &WiiSettings.musicSortDescending : &WiiSettings.sortDescending; }

// the orders of the area, in menu order
static void ModesOf(int menu, int *m)
{
	if(menu == MENU_BROWSE_MUSIC) { m[0] = SORT_TRACK; m[1] = SORT_NAME; m[2] = SORT_DATE; }
	else                          { m[0] = SORT_NAME;  m[1] = SORT_DATE; m[2] = SORT_TYPE; }
}

// the icon (direction) and its tooltip ("Sort: Name") for the area
void UpdateSortButton(int menu, GuiImage *img, GuiImage *imgOver, GuiTooltip *tip,
	GuiImageData *asc, GuiImageData *ascOver, GuiImageData *desc, GuiImageData *descOver)
{
	bool d = (*DescOf(menu) == 1);
	img->SetImage(d ? desc : asc);
	imgOver->SetImage(d ? descOver : ascOver);
	char t[64];
	snprintf(t, sizeof(t), "%s: %s", gettext("Sort"), gettext(sortNames[*ModeOf(menu)]));
	tip->SetText(t);
}

// pad keys, by edge: up, down, A, B (Wii Remote, Classic, GameCube)
enum { KEY_NONE, KEY_UP, KEY_DOWN, KEY_A, KEY_B };
static int SortMenuKey(u32 *prev)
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
	if(down & 1) return KEY_UP;
	if(down & 2) return KEY_DOWN;
	if(down & 4) return KEY_A;
	if(down & 8) return KEY_B;
	return KEY_NONE;
}

bool SortMenu(int menu, GuiButton *anchor)
{
	int modes[3];
	ModesOf(menu, modes);
	int *mode = ModeOf(menu), *desc = DescOf(menu);

	// the box: title, three orders, a line, two directions
	int h = 32 + 3*ROW_H + 12 + 2*ROW_H + 8; // 202 -> 204
	h = (h + 3) & ~3;
	GuiWindow win(SORTMENU_W, h);
	int x = anchor->GetLeft() + anchor->GetWidth() - SORTMENU_W; // right edge under the icon
	if(x < 20) x = 20;
	win.SetPosition(x, 84);

	GuiImage edge(SORTMENU_W + 4, h + 4, (GXColor){120, 130, 160, 255});
	edge.SetPosition(-2, -2);
	GuiImage box(SORTMENU_W, h, (GXColor){20, 22, 30, 255});
	GuiImage line(SORTMENU_W - 24, 4, (GXColor){90, 100, 130, 255});
	line.SetPosition(12, 32 + 3*ROW_H + 4);
	GuiText title("Sort by", 16, (GXColor){180, 180, 180, 255});
	title.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	title.SetPosition(0, 8);
	win.Append(&edge);
	win.Append(&box);
	win.Append(&title);
	win.Append(&line);

	GuiImageData overData(bg_entry_over_png);
	GuiImageData checkData(icon_check_png);
	GuiText *txt[ITEMS];
	GuiImage *over[ITEMS];
	GuiImage *check[ITEMS];
	GuiButton *btn[ITEMS];
	for(int i = 0; i < ITEMS; i++)
	{
		const char *label = i < 3 ? sortNames[modes[i]] : (i == 3 ? "Ascending" : "Descending");
		bool on = i < 3 ? (*mode == modes[i]) : ((i == 4) == (*desc == 1));
		txt[i] = new GuiText(label, 18, (GXColor){255, 255, 255, 255});
		txt[i]->SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
		txt[i]->SetPosition(40, 0);
		over[i] = new GuiImage(&overData);
		over[i]->SetTile((SORTMENU_W - 16) / 16);
		check[i] = new GuiImage(&checkData);
		check[i]->SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
		check[i]->SetPosition(4, 0);
		check[i]->SetVisible(on);
		btn[i] = new GuiButton(SORTMENU_W - 16, ROW_H);
		btn[i]->SetPosition(8, i < 3 ? 32 + i*ROW_H : 32 + 3*ROW_H + 12 + (i - 3)*ROW_H);
		btn[i]->SetLabel(txt[i]);
		btn[i]->SetImageOver(over[i]);
		btn[i]->SetIcon(check[i]);
		btn[i]->SetTrigger(trigA);
		win.Append(btn[i]);
	}

	// the cursor starts on the order in use
	int cursor = 0;
	for(int i = 0; i < 3; i++)
		if(*mode == modes[i])
			cursor = i;
	btn[cursor]->SetState(STATE_SELECTED);

	SuspendGui();
	mainWindow->SetState(STATE_DISABLED); // the rest of the screen, as the dialogs
	mainWindow->Append(&win);             // after: it stays enabled
	ResumeGui();

	u32 prev = 0xFFFFFFFF; // the A that opened the menu is still down: not a press
	int choice = -1;
	bool closed = false;
	while(!closed && !guiShutdown)
	{
		usleep(THREAD_SLEEP);
		int key = SortMenuKey(&prev);
		WPADData *wp = userInput[0].wpad;
		bool pointerOnMenu = wp && wp->ir.valid && win.IsInside((int)wp->ir.x, (int)wp->ir.y);

		if(key == KEY_UP || key == KEY_DOWN)
		{
			cursor += (key == KEY_DOWN) ? 1 : -1;
			if(cursor < 0) cursor = 0;
			if(cursor >= ITEMS) cursor = ITEMS - 1;
			SuspendGui();
			for(int i = 0; i < ITEMS; i++)
				btn[i]->SetState(i == cursor ? STATE_SELECTED : STATE_DEFAULT);
			ResumeGui();
		}
		else if(key == KEY_A && !pointerOnMenu)
			choice = cursor; // with the pointer on the menu its click decides
		else if(key == KEY_B)
			closed = true;

		for(int i = 0; i < ITEMS; i++)
		{
			if(btn[i]->GetState() == STATE_CLICKED)
			{
				btn[i]->ResetState();
				choice = i;
			}
		}
		if(choice >= 0)
			closed = true;
	}

	bool changed = false;
	if(choice >= 0 && choice < 3 && *mode != modes[choice])
	{
		*mode = modes[choice];
		*desc = (*mode == SORT_DATE) ? 1 : 0; // Date: the newest first, as before
		changed = true;
	}
	else if(choice >= 3)
	{
		int d = (choice == 4) ? 1 : 0;
		changed = (*desc != d);
		*desc = d;
	}

	SuspendGui();
	mainWindow->Remove(&win);
	mainWindow->SetState(STATE_DEFAULT);
	ResumeGui();
	for(int i = 0; i < ITEMS; i++)
	{
		delete btn[i];
		delete txt[i];
		delete over[i];
		delete check[i];
	}
	return changed;
}
