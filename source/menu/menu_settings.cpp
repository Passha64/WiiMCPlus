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
#include "menu_internal.h"
#include "menu_settings.h"
#include "wiimc.h"
#include "settings.h"
#include "utils/gettext.h"

// the title at the top and "Go back" at the bottom (B too), as every
// settings screen had them
struct SettingsFrame
{
	GuiText titleTxt;
	GuiText backBtnTxt;
	GuiImage backBtnImg;
	GuiImage backBtnImgOver;
	GuiImage backBtnArrow;
	GuiButton backBtn;
	GuiWindow w;

	SettingsFrame(const char *title) :
		titleTxt(title, 28, (GXColor){255, 255, 255, 255}),
		backBtnTxt("Go back", 18, (GXColor){255, 255, 255, 255}),
		backBtnImg(btnBottom),
		backBtnImgOver(btnBottomOver),
		backBtnArrow(arrowRightSmall),
		backBtn(screenwidth, btnBottom->GetHeight()),
		w(screenwidth, screenheight)
	{
		titleTxt.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
		titleTxt.SetPosition(49, 100);
		backBtnTxt.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
		backBtnTxt.SetPosition(-6, 10);
		if(screenwidth > 640) {
			backBtnImg.SetScaleX(1.112f);
			backBtnImgOver.SetScaleX(1.112f);
		}
		backBtnArrow.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
		backBtnArrow.SetPosition(backBtnTxt.GetTextWidth()/2 + 6, 11);
		backBtn.SetAlignment(ALIGN_LEFT, ALIGN_BOTTOM);
		backBtn.SetPosition(0, 0);
		backBtn.SetLabel(&backBtnTxt);
		backBtn.SetImage(&backBtnImg);
		backBtn.SetImageOver(&backBtnImgOver);
		backBtn.SetIcon(&backBtnArrow);
		backBtn.SetTrigger(trigA);
		backBtn.SetTrigger(trigB);
		w.Append(&backBtn);
	}

	bool BackClicked() { return backBtn.GetState() == STATE_CLICKED; }
};

static void ShowScreen(SettingsFrame *f, GuiOptionBrowser *list)
{
	SuspendGui();
	mainWindow->Append(list);
	mainWindow->Append(&f->w);
	mainWindow->Append(&f->titleTxt);
	ResumeGui();
}

static void HideScreen(SettingsFrame *f, GuiOptionBrowser *list)
{
	SuspendGui();
	mainWindow->Remove(list);
	mainWindow->Remove(&f->w);
	mainWindow->Remove(&f->titleTxt);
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

// the lines of the first screen: the sections shown (DVD only in advanced
// mode), then the switch. menuOf: the section of each line, -1 the switch
static void BuildSectionList(OptionList *options, int *menuOf)
{
	int n = 0;
	for(int i = 0; i < settingSectionCount; i++)
	{
		if(settingSections[i].advanced && !WiiSettings.advancedSettings)
			continue;
		snprintf(options->name[n], sizeof(options->name[0]), "%s", settingSections[i].name);
		options->value[n][0] = 0;
		options->icon[n] = 0;
		menuOf[n++] = settingSections[i].menu;
	}
	snprintf(options->name[n], sizeof(options->name[0]), "Advanced Settings");
	snprintf(options->value[n], sizeof(options->value[0]), "%s", WiiSettings.advancedSettings ? "Yes" : "No");
	options->icon[n] = 0;
	menuOf[n++] = -1;
	options->length = n;
}

void MenuSettings()
{
	OptionList options;
	int menuOf[MAX_OPTIONS];

	// filled before the list is made: it finds its first line when it is
	// made (an empty list stayed empty, fix201)
	BuildSectionList(&options, menuOf);

	SettingsFrame frame("Settings");
	GuiOptionBrowser optionBrowser(screenwidth, 8, &options);
	optionBrowser.SetPosition(0, 150);
	optionBrowser.TriggerUpdate();
	ShowScreen(&frame, &optionBrowser);

	bool changed = false; // saved when leaving (SaveChangedSettings)

	while(menuCurrent == MENU_SETTINGS && !guiShutdown)
	{
		CheckFontLevel(); // names in Cyrillic (the language list), Japanese...: their font (fix279)
		usleep(THREAD_SLEEP);

		int ret = optionBrowser.GetClickedOption();
		if(ret >= 0 && ret < options.length)
		{
			if(menuOf[ret] < 0)
			{
				// the switch: the DVD section comes or goes (the first line
				// stays the same, so the list keeps working)
				WiiSettings.advancedSettings ^= 1;
				changed = true;
				SuspendGui();
				BuildSectionList(&options, menuOf);
				optionBrowser.TriggerUpdate();
				ResumeGui();
			}
			else
				ChangeMenuNoHistory(menuOf[ret]);
		}

		if(frame.BackClicked())
			ChangeMenu(menuPrevious);
	}
	HideScreen(&frame, &optionBrowser);
	if(changed)
		SaveChangedSettings();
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

	// the lines, filled before the list is made (see MenuSettings)
	int n = 0;
	for(int i = 0; i < sec->count && n < MAX_OPTIONS; i++)
	{
		const SettingItem *it = &sec->items[i];
		if((it->advanced && !WiiSettings.advancedSettings) || (it->shown && !it->shown()))
			continue;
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
	snprintf(title, sizeof(title), "%s - %s", gettext("Settings"), gettext(sec->name));
	SettingsFrame frame(title);
	GuiOptionBrowser optionBrowser(screenwidth, 7, &options);
	optionBrowser.SetPosition(0, 150);
	optionBrowser.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	optionBrowser.TriggerUpdate();

	bool fill = false;
	bool changed = false; // saved when leaving (SaveChangedSettings)
	ShowScreen(&frame, &optionBrowser);

	while(menuCurrent == menu && !guiShutdown)
	{
		CheckFontLevel(); // names in Cyrillic (the language list), Japanese...: their font (fix279)
		usleep(THREAD_SLEEP);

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

	if(sec->leave)
		sec->leave();
	HideScreen(&frame, &optionBrowser);
	if(changed)
		SaveChangedSettings();
}
