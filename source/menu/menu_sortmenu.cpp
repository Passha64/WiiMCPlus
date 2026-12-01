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
#include "menu_choicepanel.h"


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

// new look (the drafts): what the Sort pill says, "A\xe2\x80\x93Z" / "Z\xe2\x80\x93A" for the
// name, else the name of the order (its direction is the icon)
void SortPillLabel(int menu, char *out, int len)
{
	int m = *ModeOf(menu);
	if(m == SORT_NAME)
		snprintf(out, len, "%s", *DescOf(menu) == 1 ? "Z\xe2\x80\x93A" : "A\xe2\x80\x93Z");
	else
		snprintf(out, len, "%s", gettext(sortNames[m]));
}

// 27/11: a panel of choices as the others (the old box had fixed dark
// colours and the theme's text: black on black in the light themes, user's
// photo of Wii red). Rows: the three orders, a line, the two directions;
// a box ticked on the ones in use. A choice closes it, as before.
bool SortMenu(int menu, GuiButton *anchor)
{
	int modes[3];
	ModesOf(menu, modes);
	int *mode = ModeOf(menu), *desc = DescOf(menu);

	ChoicePanel p("Sort by");
	p.SetHint("A: choose \xc2\xb7 B: close");
	int cursor = 0;
	for(int i = 0; i < 3; i++)
	{
		p.Add(sortNames[modes[i]], NULL, *mode == modes[i] ? CHOICE_BOX_ON : CHOICE_BOX_OFF);
		if(*mode == modes[i])
			cursor = i;
	}
	p.Add("Ascending", NULL, *desc == 1 ? CHOICE_BOX_OFF : CHOICE_BOX_ON, false, true);
	p.Add("Descending", NULL, *desc == 1 ? CHOICE_BOX_ON : CHOICE_BOX_OFF);
	p.SetCursor(cursor);
	int choice = p.Run(anchor->GetLeft() + anchor->GetWidth(), 84, NULL, NULL);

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
	printf("gui: sort by: %s %s%s\n", sortNames[*mode], *desc == 1 ? "descending" : "ascending",
		changed ? "" : " (unchanged)");
	return changed;
}
