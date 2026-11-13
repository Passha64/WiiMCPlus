/****************************************************************************
 * WiiMC
 *
 * menu_themes.cpp
 *
 * Themes (fix245): the look of the menu, chosen in Settings - General -
 * Theme (or, as before, with "theme=..." among the arguments in meta.xml).
 *
 * A theme is only a set of pictures, listed in the table below: background,
 * divider under the top bar, buttons at the bottom, small arrow, and the
 * WiiMC+ logo (small in the top bar, large in the screensaver). The "+" of
 * the logo is gold on cold backgrounds and blue on warm ones (user's choice).
 *
 * Custom themes (planned): the same ThemePictures filled from the files of a
 * folder on the SD; ApplyTheme() and the rest stay as they are. Every picture
 * of a theme must have the size of the default one (the GuiImageData are
 * reused, see ApplyTheme).
 ***************************************************************************/

#include <gccore.h>
#include <stdlib.h>
#include <string.h>

#include "libwiigui/gui.h"
#include "menu.h"
#include "menu_internal.h"
#include "settings.h"
#include "filelist.h"

extern char curTheme[];  // "theme=..." in meta.xml (wiimc.cpp)
extern bool isDynamic;   // "theme=dynamic": another theme now and then

typedef struct
{
	const char *id;         // in meta.xml (theme=blue)
	const char *name;       // in Settings, translated when shown
	const u8 *bg;           // background (jpg)
	const u32 *bgSize;
	const u8 *navDivider;   // line under the top bar
	const u8 *btnBottom;    // buttons at the bottom of the screen
	const u8 *btnBottomOver;
	const u8 *arrowSmall;   // arrow on the right of "Go back"
	const u8 *logo;         // 180x32, top bar
	const u8 *logoLarge;    // 404x72, screensaver
} ThemePictures;

static const ThemePictures themes[THEME_COUNT] = {
	{ "default", "Default", bg_jpg, &bg_jpg_size, nav_divider_png, button_bottom_png,
	  button_bottom_over_png, arrow_right_small_png, logo_gold_png, logo_large_gold_png },
	{ "blue", "Blue", bg_blue_jpg, &bg_blue_jpg_size, nav_divider_blue_png, button_bottom_blue_png,
	  button_bottom_over_blue_png, arrow_right_small_blue_png, logo_gold_png, logo_large_gold_png },
	{ "green", "Green", bg_green_jpg, &bg_green_jpg_size, nav_divider_green_png, button_bottom_green_png,
	  button_bottom_over_green_png, arrow_right_small_green_png, logo_blue_png, logo_large_blue_png },
	{ "red", "Red", bg_red_jpg, &bg_red_jpg_size, nav_divider_red_png, button_bottom_red_png,
	  button_bottom_over_red_png, arrow_right_small_red_png, logo_blue_png, logo_large_blue_png },
	{ "orange", "Orange", bg_orange_jpg, &bg_orange_jpg_size, nav_divider_orange_png, button_bottom_orange_png,
	  button_bottom_over_orange_png, arrow_right_small_orange_png, logo_blue_png, logo_large_blue_png },
	{ "grey", "Grey", bg_grey_jpg, &bg_grey_jpg_size, nav_divider_grey_png, button_bottom_grey_png,
	  button_bottom_over_grey_png, arrow_right_small_grey_png, logo_blue_png, logo_large_blue_png },
};

static int shownTheme = THEME_DEFAULT; // the theme on the screen
static int appliedSetting = -1;        // WiiSettings.theme when it was put on the screen

// another theme than the one on the screen, by chance
static int RandomTheme()
{
	int t = rand() % (THEME_COUNT - 1);
	return (t >= shownTheme) ? t + 1 : t;
}

// the theme of meta.xml ("theme=blue"), -1 if none or unknown
static int ThemeFromArgument()
{
	if(curTheme[0] == 0)
		return -1;
	if(strcmp(curTheme, "random") == 0 || isDynamic)
		return THEME_RANDOM;
	if(strcmp(curTheme, "gray") == 0) // old name of the default background
		return THEME_DEFAULT;
	for(int i = 0; i < THEME_COUNT; i++)
		if(strcmp(curTheme, themes[i].id) == 0)
			return i;
	return -1;
}

// the theme to show: the setting; meta.xml only while the setting is Default
static int WantedTheme()
{
	int t = WiiSettings.theme;
	if(t == THEME_DEFAULT)
	{
		int arg = ThemeFromArgument();
		if(arg >= 0)
			t = arg;
	}
	if(t == THEME_RANDOM)
		return RandomTheme();
	if(t < 0 || t >= THEME_COUNT)
		return THEME_DEFAULT;
	return t;
}

/****************************************************************************
 * ApplyTheme
 *
 * Puts the wanted theme on the screen (main thread: SetupGui, after the
 * settings are loaded, leaving Settings - General; with theme=dynamic also
 * on some screen changes). The pictures are decoded into the existing
 * GuiImageData, so every theme has the same sizes.
 ***************************************************************************/
void ApplyTheme()
{
	int t = WantedTheme();
	const ThemePictures *th = &themes[t];

	SuspendGui();
	if(bg) bg->SetImage(th->bg, *th->bgSize);
	if(navDivider) navDivider->SetImage(th->navDivider, 0);
	if(btnBottom) btnBottom->SetImage(th->btnBottom, 0);
	if(btnBottomOver) btnBottomOver->SetImage(th->btnBottomOver, 0);
	if(arrowRightSmall) arrowRightSmall->SetImage(th->arrowSmall, 0);
	if(logo) logo->SetImage(th->logo, 0);
	shownTheme = t;
	appliedSetting = WiiSettings.theme;
	ResumeGui();
}

// leaving Settings - General: only if the setting changed (with Random the
// theme would change at every visit otherwise)
void ApplyThemeIfChanged()
{
	if(WiiSettings.theme != appliedSetting)
		ApplyTheme();
}

// the large logo of the theme on the screen (screensaver)
const u8 *ThemeLogoLarge()
{
	return themes[shownTheme].logoLarge;
}

// the small logo of the theme on the screen (SetupGui creates the button)
const u8 *ThemeLogo()
{
	return themes[shownTheme].logo;
}

// the name of a theme for Settings (THEME_RANDOM: "Random")
const char *ThemeName(int t)
{
	if(t >= 0 && t < THEME_COUNT)
		return themes[t].name;
	return "Random";
}
