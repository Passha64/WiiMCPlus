/****************************************************************************
 * WiiMC+ "Non-stop music" (menu_nonstop.h)
 ***************************************************************************/

#include <gccore.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <wiiuse/wpad.h>

#include "libwiigui/gui.h"
#include "menu.h"
#include "menu_internal.h"
#include "menu_nonstop.h"
#include "menu_choicepanel.h"
#include "settings.h"
#include "input.h"      // userInput
#include "player.h"
#include "filebrowser.h"
#include "userlists.h"
#include "filelist.h"   // look_ch_radio_png, look_ch_star_png
#include "video.h"      // screenwidth
#include "utils/gettext.h"

static volatile bool queueOver = false;
static bool startPending = false; // Online Media opens the favourites and starts it

void NonStopQueueOver()
{
	if(!WiiSettings.nonStop || !WiiSettings.nonStopUrl[0])
		return;
	printf("non-stop: the queue is over, the radio next (%s)\n", WiiSettings.nonStopName);
	queueOver = true;
}

void NonStopPoll()
{
	if(!queueOver || Player_IsPlaying())
		return; // the last song is still being closed
	queueOver = false;
	if(!WiiSettings.nonStop || !WiiSettings.nonStopUrl[0])
		return; // switched off meanwhile
	// in the favourite radios: there, in Online Media (user 25/11: from the
	// Music area the radio played with no list around it)
	const char *fav = UserListFavouritesOf(USERLIST_RADIO);
	if(menuCurrent != MENU_BROWSE_ONLINEMEDIA && UserListHas(fav, WiiSettings.nonStopUrl))
	{
		UserListPath(fav, WiiSettings.onlinemediaFolder, sizeof(WiiSettings.onlinemediaFolder));
		startPending = true;
		printf("non-stop: %s starts from its list, %s\n", WiiSettings.nonStopName, WiiSettings.onlinemediaFolder);
		ChangeMenu(MENU_BROWSE_ONLINEMEDIA);
		return;
	}
	printf("non-stop: %s starts\n", WiiSettings.nonStopName);
	StartStation(WiiSettings.nonStopUrl, WiiSettings.nonStopName, true);
}

bool NonStopTakeStart(char *url, int ulen, char *name, int nlen)
{
	if(!startPending)
		return false;
	startPending = false;
	snprintf(url, ulen, "%s", WiiSettings.nonStopUrl);
	snprintf(name, nlen, "%s", WiiSettings.nonStopName);
	return url[0] != 0;
}

bool NonStopNext(char *name, int len)
{
	if(!WiiSettings.nonStop || !WiiSettings.nonStopUrl[0])
		return false;
	snprintf(name, len, "%s", WiiSettings.nonStopName[0] ? WiiSettings.nonStopName : WiiSettings.nonStopUrl);
	return true;
}

// the favourite radios, to choose from (the one chosen ticked)
#define NONSTOP_MAX (CHOICE_ROWS_MAX)
struct Choose
{
	UserListItem items[NONSTOP_MAX];
	int n;
	int chosen;
};

static bool OnRadio(ChoicePanel *, int row, void *data)
{
	Choose *c = (Choose *)data;
	if(row >= 0 && row < c->n)
		c->chosen = row;
	return false; // closes
}

void NonStopChooseRadio()
{
	Choose *c = new Choose;
	const char *fav = UserListFavouritesOf(USERLIST_RADIO);
	c->n = UserListEntries(fav, c->items, NONSTOP_MAX);
	c->chosen = -1;
	if(c->n == 0)
	{
		InfoPrompt("Non-stop music", "Your favourite radios are empty: save a radio with its star first.");
		delete c;
		return;
	}
	printf("non-stop: choosing the radio (%d favourites)\n", c->n);
	ChoicePanel p("Radio of non-stop music");
	p.SetTitleIcon(look_ch_star_png);
	p.SetHint("It starts when the queue is over");
	int cur = 0;
	for(int i = 0; i < c->n; i++)
	{
		bool on = strcmp(c->items[i].url, WiiSettings.nonStopUrl) == 0;
		p.Add(c->items[i].name, look_ch_radio_png, on ? CHOICE_BOX_ON : CHOICE_BOX_OFF);
		if(on) cur = i;
	}
	p.SetCursor(cur);
	p.Run(screenwidth - 40, 90, OnRadio, c);
	// the A that chose is still down: let go first, or the row of Settings
	// under the panel took it as a click and opened the panel again
	for(int i = 0; i < 5000 && !guiShutdown; i++) // at most a second
	{
		WPADData *wp = userInput[0].wpad;
		bool down = (wp && (wp->btns_h & (WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A))) ||
			(userInput[0].pad.btns_h & PAD_BUTTON_A);
		if(!down)
			break;
		usleep(THREAD_SLEEP);
	}
	if(c->chosen >= 0)
	{
		snprintf(WiiSettings.nonStopUrl, sizeof(WiiSettings.nonStopUrl), "%s", c->items[c->chosen].url);
		snprintf(WiiSettings.nonStopName, sizeof(WiiSettings.nonStopName), "%s", c->items[c->chosen].name);
		printf("non-stop: the radio is %s\n", WiiSettings.nonStopName);
	}
	delete c;
}

void NonStopSwitch()
{
	if(!WiiSettings.nonStop && !WiiSettings.nonStopUrl[0])
	{
		NonStopChooseRadio(); // on: first its radio
		if(!WiiSettings.nonStopUrl[0])
			return; // none chosen: stays off
	}
	WiiSettings.nonStop = !WiiSettings.nonStop;
	printf("non-stop: %s\n", WiiSettings.nonStop ? "on" : "off");
}
