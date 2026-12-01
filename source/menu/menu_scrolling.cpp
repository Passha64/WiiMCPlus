/****************************************************************************
 * WiiMC+
 * menu_scrolling.cpp - the scroll settings in Settings > Screen
 *
 * Each item goes to the next value of its setting (settings_table.cpp) and
 * shows its name. The bar itself is libwiigui/gui_scrollbar.cpp, the held
 * arrows libwiigui/gui_trigger.cpp (docs/SCROLLBAR.md).
 ***************************************************************************/
#include <stdio.h>
#include "menu_scrolling.h"
#include "settings.h"
#include "settings_table.h"
#include "utils/gettext.h"

static void Name(char *out, int len, int v, const char *const *names, int n)
{
	snprintf(out, len, "%s", gettext(names[(v >= 0 && v < n) ? v : 0]));
}

static const char *const styles[] = { "Dots", "Dots, light", "Dots, soft", "Equaliser", "Glass",
	"Equaliser, with track", "Glass, with track" };
static const char *const clicks[] = { "Go to the spot", "Next page" };
static const char *const shows[]  = { "Always", "When scrolling", "When pointed" };
static const char *const repeats[] = { "Progressive", "Constant" };

// only the bars with their track (user 27/11): Equaliser and Glass
void ScrollStyleChange()  { WiiSettings.scrollStyle = WiiSettings.scrollStyle == 5 ? 6 : 5; }
void ScrollClickChange()  { SettingNext("scrollClick"); }
void ScrollShowChange()   { SettingNext("scrollShow"); }
void ScrollRepeatChange() { SettingNext("scrollRepeat"); }

void ScrollStyleValue(char *out, int len)  { snprintf(out, len, "%s", gettext(WiiSettings.scrollStyle == 6 ? "Glass" : "Equaliser")); }
void ScrollClickValue(char *out, int len)  { Name(out, len, WiiSettings.scrollClick, clicks, 2); }
void ScrollShowValue(char *out, int len)   { Name(out, len, WiiSettings.scrollShow, shows, 3); }
void ScrollRepeatValue(char *out, int len) { Name(out, len, WiiSettings.scrollRepeat, repeats, 2); }
