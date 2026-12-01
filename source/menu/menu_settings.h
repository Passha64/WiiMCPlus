/****************************************************************************
 * WiiMC
 *
 * menu_settings.h
 * The settings screens, made from a table (fix200)
 *
 * Each setting is written once, in menu_settings_items.cpp: its name, whether
 * it is advanced, when it is shown, what A does on it and the text of its
 * value. A section is a list of settings; MenuSettingsSection() draws any
 * section. Advanced settings are shown only with "Advanced Settings: Yes"
 * (WiiSettings.advancedSettings, on the first settings screen); hidden ones
 * keep their value.
 ***************************************************************************/

#ifndef _MENU_SETTINGS_H_
#define _MENU_SETTINGS_H_

class GuiOptionBrowser;
// where a settings list was, kept per screen (key: its MENU_ number), so
// coming back to it shows the same lines (menu_settings.cpp)
void SettingsPlaceSave(int key, GuiOptionBrowser *list);
void SettingsPlaceRestore(int key, GuiOptionBrowser *list);

struct SettingItem
{
	const char *name;                  // English: the option list translates it
	bool advanced;                     // no longer used: every setting is shown (user 27/11)
	bool (*shown)();                   // NULL: always (else e.g. only with a 4:3 TV)
	void (*change)();                  // A on the setting
	void (*value)(char *out, int len); // the text on its right
	const char *help;                  // the line of help under the list (the drafts; NULL: none yet)
};

struct SettingSection
{
	int menu;                          // MENU_SETTINGS_...
	const char *name;                  // English, also the screen's title
	bool advanced;                     // no longer used (user 27/11)
	const SettingItem *items;
	int count;
	void (*leave)();                   // NULL, or what to do when the screen closes
	const u8 *icon;                    // its tile on the first screen (the drafts, 34 px)
	const char *hint;                  // its short name on the tile of the first screen (English; 4 columns, user 27/11)
};

// menu_settings_items.cpp: the sections in the order of the first screen
// (Network is a screen of its own, menu_settings_network.cpp)
extern const SettingSection settingSections[];
extern const int settingSectionCount;
const SettingSection *FindSettingSection(int menu);

// menu_settings.cpp
void MenuSettings();                // the first screen: the sections, Advanced Settings
void MenuSettingsSection(int menu); // any section of the table

// menu_settings_windows.cpp: the windows some settings open
void ScreenZoomWindow();
bool Force576pShown();
void ScreenPositionWindow();
void LanguageWindow(char *lang);    // WiiSettings.audioLanguage or subtitleLanguage
int GetCodepageIndex();

#endif
