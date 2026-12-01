/****************************************************************************
 * WiiMC+
 *
 * settings_table.h
 * The settings manager (docs/SETTINGS.md): every saved setting is one line
 * of a table (settings_table.cpp) with its key in settings.xml, its section,
 * its description, its default and what values it may have. The defaults,
 * the check of a loaded file, the writing and the reading of settings.xml
 * all go through the table: a new setting is one line there (plus its menu
 * item and its line in settings.default.xml), not seven places.
 * What a table line can't say (a check that depends on another setting, a
 * conversion of an old file) is in SettingsSpecial*() in settings_table.cpp.
 ***************************************************************************/

#ifndef _SETTINGS_TABLE_H_
#define _SETTINGS_TABLE_H_

enum SettingType  { SET_INT, SET_FLOAT, SET_TEXT };
enum SettingCheck { CHECK_NONE, CHECK_RANGE, CHECK_LIST, CHECK_FIXED };

#define SET_PATH        0x1 // a folder: tidied (CleanupPath) when checked
#define SET_NEW_IF_LOST 0x2 // missing in the file: 0 (a version marker: an older file is converted once)

struct SettingDef
{
	const char *key;      // name in settings.xml
	const char *section;  // XML section ("Global", "Videos"...)
	const char *desc;     // description in settings.xml
	SettingType type;
	void *ptr;            // the field of WiiSettings
	int size;             // SET_TEXT: size of the field
	float def;            // default (SET_TEXT: defText)
	const char *defText;
	SettingCheck check;
	float min, max;       // CHECK_RANGE
	const int *list;      // CHECK_LIST
	int listCount;
	float bad;            // the value of a setting out of range (often the default)
	int flags;
};

struct SettingSectionDef { const char *name, *desc; };

extern const SettingDef settingTable[];
extern const int settingTableCount;
extern const SettingSectionDef settingXmlSections[]; // in the order of the file
extern const int settingXmlSectionCount;

void SettingsTableDefaults(); // every default (memset first)
void SettingsTableCheck();    // values out of range back to a good one
void SettingsTableBeforeLoad(); // SET_NEW_IF_LOST fields to 0
void SettingsTableAfterLoad();  // conversions of older files (once)
const SettingDef *SettingFind(const char *key);
// the menu: the next value of a setting (a list: the next one, a range of
// whole numbers: +1), back to the first after the last
void SettingNext(const char *key);

#endif
