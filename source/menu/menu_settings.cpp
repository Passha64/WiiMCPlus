/****************************************************************************
 * WiiMC
 *
 * menu_settings.cpp
 * The first settings screen (the sections) and the screen of a section
 * (fix200: made from the table of menu_settings_items.cpp, with a normal and
 * an advanced mode). Network has its own screens (menu_settings_network.cpp).
 ***************************************************************************/

#include <gccore.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "libwiigui/gui.h"
#include "menu.h"
#include "look/look.h" // new look (docs/LOOK.md)
#include "menu_internal.h"
#include "menu_settings.h"
#include "wiimc.h"
#include "settings.h"
#include "utils/gettext.h"
#include "menu_screenarea.h"
#include "menu_settings_grid.h"
#include "menu_calibrate.h" // the strip over the tiles
#include "filelist.h"

// the title at the top and "Go back" at the bottom (B too), as every
// settings screen had them
struct SettingsFrame
{
	GuiText titleTxt;
	GuiText lastTxt;     // the drafts: "Settings › Video", the section in the text colour
	LookBackBar backBtn; // drawn, new look (docs/LOOK.md)
	// the drafts (tema-ImpVideo): a line of help on the setting chosen, over
	// the back bar; the page ("1 / 2 â¾") on the right of the path
	LookBox helpBox;
	LookBox helpStripe; // lookNoteStyle 2
	GuiText helpTxt;
	GuiText pageTxt;
	GuiImageData pageArrowData;
	GuiImage pageArrow;
	char helpShown[256], pageShown[16];
	GuiWindow w;

	SettingsFrame(const char *title, const char *section = NULL) :
		titleTxt(title, LOOK_PATH, section ? look.text2 : look.text),
		lastTxt(section, LOOK_PATH, look.text),
		backBtn("Go back"),
		helpBox(screenwidth - 2 * LOOK_MARGIN, 38, look.strip, 10),
		helpStripe(4, 38 - 16, look.accent, 2),
		helpTxt(NULL, 17, look.text),
		pageTxt(NULL, 17, look.text2),
		pageArrowData(look_icon_dropdown_png),
		pageArrow(&pageArrowData),
		w(screenwidth, screenheight)
	{
		helpShown[0] = pageShown[0] = 0;
		// a ring: on the dark themes the strip was as dark as the background
		// and the help did not look inside a box (user 28/11, CRT)
		helpBox.SetFill(look.bar);
		helpBox.SetRing(look.track, 2);
		if(lookNoteStyle)
		{
			helpBox.SetFill(look.strip); // as the card of the player
			helpBox.SetRing(look.strip, 0);
			helpBox.SetAlpha(lookNoteAlpha);
			helpBox.SetFlat(true);
		}
		titleTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
		titleTxt.SetPosition(LOOK_MARGIN, LOOK_NAV_Y + 20 - screenheight / 2); // in the line under the bar of the areas, as the paths
		lastTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
		lastTxt.SetPosition(LOOK_MARGIN + titleTxt.GetTextWidth(), LOOK_NAV_Y + 20 - screenheight / 2);
		backBtn.SetTrigger(trigA);
		backBtn.SetTrigger(trigB);
		helpBox.SetPosition(LOOK_MARGIN, screenheight - LOOK_BACKBAR_H - 8 - 38);
		helpBox.SetVisible(false);
		helpStripe.SetPosition(LOOK_MARGIN + 8, screenheight - LOOK_BACKBAR_H - 8 - 38 + 8);
		helpStripe.SetVisible(false);
		helpTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
		helpTxt.SetPosition(LOOK_MARGIN + (lookNoteStyle == 2 ? 22 : 14), screenheight - LOOK_BACKBAR_H - 8 - 19 - screenheight / 2);
		helpTxt.SetMaxWidth(screenwidth - 2 * LOOK_MARGIN - 28);
		pageTxt.SetAlignment(ALIGN_RIGHT, ALIGN_MIDDLE);
		pageTxt.SetPosition(-(LOOK_MARGIN + 18), LOOK_NAV_Y + 20 - screenheight / 2);
		pageArrow.SetTint(look.text2);
		pageArrow.SetPosition(screenwidth - LOOK_MARGIN - 16, LOOK_NAV_Y + 20 - 8);
		pageArrow.SetVisible(false);
		w.Append(&helpBox);
		w.Append(&helpStripe);
		w.Append(&helpTxt);
		w.Append(&pageTxt);
		w.Append(&pageArrow);
		w.Append(&backBtn);
	}

	bool BackClicked() { return backBtn.GetState() == STATE_CLICKED; }

	// the help of the setting chosen (NULL: the line is not shown)
	void SetHelp(const char *h)
	{
		if(!h) h = "";
		if(strcmp(h, helpShown) == 0)
			return;
		snprintf(helpShown, sizeof(helpShown), "%s", h);
		// a long help (other languages): a little smaller, down to 14; still
		// too long, it scrolls (user 01/12: "...un po' più m" cut)
		int maxW = screenwidth - 2 * LOOK_MARGIN - 28;
		helpTxt.SetScroll(SCROLL_NONE);
		helpTxt.SetFontSize(17);
		helpTxt.SetText(h[0] ? h : NULL);
		for(int sz = 16; sz >= 14 && helpTxt.GetTextWidth() > maxW; sz--)
			helpTxt.SetFontSize(sz);
		if(helpTxt.GetTextWidth() > maxW)
			helpTxt.SetScroll(SCROLL_HORIZONTAL);
		helpBox.SetVisible(h[0] != 0);
		helpStripe.SetVisible(h[0] != 0 && lookNoteStyle == 2);
	}

	// "1 / 2": shown with more than one page
	void SetPage(GuiOptionBrowser *list, int length)
	{
		int offset, chosen, size = list->GetPageSize();
		list->GetListPlace(&offset, &chosen);
		char p[16] = "";
		int pages = size > 0 ? (length + size - 1) / size : 1;
		if(pages > 1)
			snprintf(p, sizeof(p), "%d / %d", chosen / size + 1, pages);
		if(strcmp(p, pageShown) == 0)
			return;
		snprintf(pageShown, sizeof(pageShown), "%s", p);
		pageTxt.SetText(p[0] ? p : NULL);
		pageArrow.SetVisible(p[0] != 0);
	}
};

/****************************************************************************
 * Where each settings list was (first line shown, line chosen): back on a
 * screen (from a section, from a change, from a share) the list is where it
 * was, not at the top. Kept until WiiMC+ closes
 ***************************************************************************/
#define PLACES 32
static struct { int key, offset, chosen; } places[PLACES];
static int placeCount = 0;

void SettingsPlaceSave(int key, GuiOptionBrowser *list)
{
	int i;
	for(i = 0; i < placeCount && places[i].key != key; i++);
	if(i == placeCount)
	{
		if(placeCount == PLACES)
			return;
		placeCount++;
	}
	places[i].key = key;
	list->GetListPlace(&places[i].offset, &places[i].chosen);
}

void SettingsPlaceRestore(int key, GuiOptionBrowser *list)
{
	for(int i = 0; i < placeCount; i++)
		if(places[i].key == key)
		{
			list->SetListPlace(places[i].offset, places[i].chosen);
			printf("settings: list %d back where it was (line %d, from %d)\n", key, places[i].chosen, places[i].offset);
			return;
		}
}

static void ShowScreen(SettingsFrame *f, GuiOptionBrowser *list)
{
	SuspendGui();
	mainWindow->Append(list);
	mainWindow->Append(&f->w);
	mainWindow->Append(&f->titleTxt);
	mainWindow->Append(&f->lastTxt);
	ResumeGui();
}

static void HideScreen(SettingsFrame *f, GuiOptionBrowser *list)
{
	SuspendGui();
	mainWindow->Remove(list);
	mainWindow->Remove(&f->w);
	mainWindow->Remove(&f->titleTxt);
	mainWindow->Remove(&f->lastTxt);
}

/****************************************************************************
 * SaveChangedSettings: settings.xml written when a settings screen with
 * changes is left (by Back or by an area at the top). Before, with saveExit
 * (1 by default, not in the menu) they were written only when WiiMC closed
 * and a crash lost them (fix223). HideScreen leaves the GUI suspended: it
 * runs again while saving, for the "Saving settings..." window
 ***************************************************************************/
static void SaveChangedSettings()
{
	ResumeGui();
	SaveSettings(NOTSILENT);
	SuspendGui();
}

/****************************************************************************
 * MenuSettings: the sections, and "Advanced Settings" at the bottom
 ***************************************************************************/

// the tiles of the first screen (the drafts, tema-Impostazioni): the
// sections shown (DVD only in advanced mode), then the switch. menuOf: the
// section of each tile, -1 the switch
static void BuildSectionGrid(SettingsGrid *grid, int *menuOf)
{
	// every section (user 27/11: no more "Advanced Settings", DVD included)
	int n = 0;
	grid->Clear();
	for(int i = 0; i < settingSectionCount; i++)
	{
		grid->Add(settingSections[i].icon, settingSections[i].name, settingSections[i].hint);
		menuOf[n++] = settingSections[i].menu;
	}
	grid->Place();
}

void MenuSettings()
{
	int menuOf[GRID_MAX];
	SettingsGrid grid;
	char calLine[200];
	// the strip "Calibrate the TV" over the tiles (the drafts 1-Home, 1b)
	CalibrationLine(calLine, sizeof(calLine));
	grid.SetHead(look_set_aspect_png, gettext("Calibrate the TV"), calLine, CalibrationState() == CAL_CHANGED,
		gettext(CalibrationState() == CAL_NEVER ? "Begin" : "Redo"));
	BuildSectionGrid(&grid, menuOf);

	SettingsFrame frame("Settings");
	// the arrows move the grid's cursor: the bar must not take the focus
	// (it showed lit, as chosen, with the pointer elsewhere)
	frame.backBtn.SetSelectable(false);
	SuspendGui();
	grid.AppendTo(mainWindow);
	mainWindow->Append(&frame.w);
	mainWindow->Append(&frame.titleTxt);
	mainWindow->Append(&frame.lastTxt);
	ResumeGui();

	bool changed = false; // saved when leaving (SaveChangedSettings)

	while(menuCurrent == MENU_SETTINGS && !guiShutdown)
	{
		CheckFontLevel(); // names in Cyrillic (the language list), Japanese...: their font (fix279)
		usleep(THREAD_SLEEP);
		SIM_FRAME(); // the simulator draws the screen here (nothing on the Wii)

		int ret = grid.Update();
		if(ret == GRID_HEAD)
		{
			CalibrateTV();
			changed = true;
			CalibrationLine(calLine, sizeof(calLine));
			// the texts of the strip change while it is drawn: the GUI stopped
			// first (the cursor froze after a calibration, log 28/11 06:06:
			// the GUI thread stuck in the strip's text)
			SuspendGui();
			grid.SetHead(look_set_aspect_png, gettext("Calibrate the TV"), calLine, CalibrationState() == CAL_CHANGED,
				gettext(CalibrationState() == CAL_NEVER ? "Begin" : "Redo"));
			grid.Place();
			ResumeGui();
		}
		else if(ret >= 0 && ret < grid.Count())
			ChangeMenuNoHistory(menuOf[ret]);

		if(frame.BackClicked())
			ChangeMenu(menuPrevious);
	}
	SuspendGui();
	grid.RemoveFrom(mainWindow);
	mainWindow->Remove(&frame.w);
	mainWindow->Remove(&frame.titleTxt);
	mainWindow->Remove(&frame.lastTxt);
	if(changed)
		SaveChangedSettings(); // the GUI stays suspended (as HideScreen)
}

/****************************************************************************
 * MenuSettingsSection: the settings of one section of the table. Advanced
 * ones only in advanced mode; a setting whose shown() says no is left out
 ***************************************************************************/
void MenuSettingsSection(int menu)
{
	const SettingSection *sec = FindSettingSection(menu);
	if(!sec || !sec->items)
	{
		ChangeMenuNoHistory(MENU_SETTINGS);
		return;
	}

	OptionList options;
	int itemOf[MAX_OPTIONS]; // the setting of each line
	const char *titleOf[MAX_OPTIONS]; // the section title over each line (SECTION)

	// the lines, filled before the list is made (see MenuSettings). Every
	// setting is shown (user 27/11: no more advanced settings); a SECTION
	// line of the table is the title of the next setting shown
	int n = 0;
	const char *secTitle = NULL;
	for(int i = 0; i < sec->count && n < MAX_OPTIONS; i++)
	{
		const SettingItem *it = &sec->items[i];
		if(!it->change)
		{
			secTitle = it->name;
			continue;
		}
		if(it->shown && !it->shown())
			continue;
		titleOf[n] = secTitle;
		secTitle = NULL;
		snprintf(options.name[n], sizeof(options.name[0]), "%s", it->name);
		options.value[n][0] = 0;
		options.icon[n] = 0;
		itemOf[n++] = i;
	}
	options.length = n;
	for(int i = 0; i < n; i++) // the values before the list is shown
		sec->items[itemOf[i]].value(options.value[i], sizeof(options.value[0]));

	// "Settings - General", made of translated pieces (fix174: a joined text
	// would not be found in the translations)
	char title[100];
	snprintf(title, sizeof(title), "%s \xe2\x80\xba ", gettext("Settings"));
	SettingsFrame frame(title, gettext(sec->name));
	GuiOptionBrowser optionBrowser(screenwidth, 8, &options);
	for(int i = 0; i < n; i++)
		optionBrowser.SetSectionTitle(i, titleOf[i]);
	// the rows end over the help line (SettingsFrame: 38 px, 8 over the bar)
	optionBrowser.SetListHeight(screenheight - LOOK_BACKBAR_H - 8 - 38 - 6 - LOOK_LIST_TOP);
	optionBrowser.SetPosition(0, LOOK_LIST_TOP);
	optionBrowser.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	optionBrowser.TriggerUpdate();
	SettingsPlaceRestore(menu, &optionBrowser);
#ifdef WIIMC_SIM
	// SIM_LIST=offset,chosen: the list scrolled (the drafts of the long pages)
	if(getenv("SIM_LIST")) { int o = 0, c = 0; sscanf(getenv("SIM_LIST"), "%d,%d", &o, &c); optionBrowser.SetListPlace(o, c); }
#endif

	bool fill = false;
	bool changed = false; // saved when leaving (SaveChangedSettings)
	ShowScreen(&frame, &optionBrowser);

	while(menuCurrent == menu && !guiShutdown)
	{
		CheckFontLevel(); // names in Cyrillic (the language list), Japanese...: their font (fix279)
		usleep(THREAD_SLEEP);
		SIM_FRAME(); // the simulator draws the screen here (nothing on the Wii)

		// the help of the line chosen, the page (the drafts)
		{
			int offset, chosen;
			optionBrowser.GetListPlace(&offset, &chosen);
			int sel = optionBrowser.GetSelectedOption();
			if(sel < 0) sel = chosen;
			frame.SetHelp(sel >= 0 && sel < n ? sec->items[itemOf[sel]].help : NULL);
			frame.SetPage(&optionBrowser, n);
		}

		int ret = optionBrowser.GetClickedOption();
		if(ret >= 0 && ret < n)
		{
			sec->items[itemOf[ret]].change();
			fill = true;
			changed = true;
		}

		if(fill)
		{
			// every value again: one setting can change another (576p and
			// Double Strike, Deflicker and Night Filter)
			fill = false;
			for(int i = 0; i < n; i++)
				sec->items[itemOf[i]].value(options.value[i], sizeof(options.value[0]));
			optionBrowser.TriggerUpdate();
		}

		if(frame.BackClicked())
			ChangeMenuNoHistory(MENU_SETTINGS);
	}

	SettingsPlaceSave(menu, &optionBrowser);
	if(sec->leave)
		sec->leave();
	HideScreen(&frame, &optionBrowser);
	if(changed)
		SaveChangedSettings();
}
