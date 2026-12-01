/****************************************************************************
 * WiiMC
 *
 * mylists.cpp
 * "My Lists" in Online Media (fix205, user's request: radios and TV
 * channels without editing onlinemedia.xml)
 *
 * The playlist files (.m3u, .pls, ...) of a folder are shown as a folder of
 * Online Media, "My Lists". The user puts there the files a radio or TV site
 * gives ("listen with an external player", lists of TV channels), from the PC: the
 * folder can be on the SD card, on USB or on a share of the PC.
 * Folder: Settings - Online Media and Radio - Lists Folder; empty means
 * <the folder of WiiMC>/lists, made the first time.
 *
 * The links are added to the list of Online Media (browserOnlineMedia, the
 * one of onlinemedia.xml) every time Online Media shows its first level, so
 * a file added from the PC appears without restarting. Opening one is the
 * usual opening of a playlist (ParsePlaylistFile): its entries, with their
 * names, open in the music player or in the video player.
 ***************************************************************************/

#include <gccore.h>
#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>

#include "mylists.h"
#include "userlists.h"
#include <strings.h>
#include "wiimc.h"
#include "settings.h"
#include "filebrowser.h"
#include "fileop.h"
#include "utils/gettext.h"
#include "utils/mem2_manager.h"
#include "utils/safedir.h" // SafeMkdir: mkdir crashes on a device not mounted
#include "appfiles.h" // AppFilePath: the files in the app folder

// the Online Media folder of the links: its name shown, translated, then "/"
// (the form of the folders of onlinemedia.xml). Kept to take the links away
// again, also after a change of language
static char shownFolder[128] = "";

void MyListsFolder(char *out, int len)
{
	if(WiiSettings.listsFolder[0])
		snprintf(out, len, "%s", WiiSettings.listsFolder);
	else if(AppFolderKnown())
		AppFilePath(APPFILE_LISTS, out, len);
	else
		out[0] = 0;

	// no "/" at the end ("sd1:/lists/" -> "sd1:/lists"), but "sd1:/" stays
	int n = strlen(out);
	while(n > 1 && out[n-1] == '/' && out[n-2] != ':')
		out[--n] = 0;
}

// a link of the folder: its file name without the extension as name; the
// favourites (userlists.h) translated, with their star; a list without its
// kind written gets it here, once, from its text (UserListKind: user 25/11)
static bool AddList(const char *folder, const char *dir, const char *name)
{
	BROWSERENTRY *e = AddEntryOnlineMedia();
	if(!e)
		return false;

	char path[MAXPATHLEN], display[256];
	int n = strlen(dir);
	snprintf(path, sizeof(path), "%s%s%s", dir, (n && dir[n-1] == '/') ? "" : "/", name);
	snprintf(display, sizeof(display), "%s", name);
	StripExt(display);
	// the favourites translated; every list with the icon of its kind (25/11,
	// bozza t1). A .m3u not of the user's lists (.pls) keeps the list icon
	char list[USERLIST_NAME_LEN];
	int kind = UserListFromPath(path, list, sizeof(list)) ? UserListKind(list) : USERLIST_UNKNOWN;
	bool fav = UserListIsFavourites(display);
	if(fav)
		snprintf(display, sizeof(display), "%s", UserListShownName(display));

	e->file = mem2_strdup(folder, MEM2_BROWSER);
	e->url = mem2_strdup(path, MEM2_BROWSER);
	e->display = mem2_strdup(display, MEM2_BROWSER);
	if(!e->file || !e->url || !e->display)
	{
		DeleteEntryOnlineMedia(e);
		return false;
	}
	e->type = TYPE_PLAYLIST;
	if(fav)
		e->icon = kind == USERLIST_TV ? ICON_STAR_TV : ICON_STAR;
	else if(kind == USERLIST_RADIO)
		e->icon = ICON_RADIO;
	else if(kind == USERLIST_TV)
		e->icon = ICON_TV;
	return true;
}

void RefreshMyLists()
{
	char dir[MAXPATHLEN];
	MyListsFolder(dir, sizeof(dir));
	int dirlen = strlen(dir);

	// the links of the last time go away
	BrowserLock();
	if(shownFolder[0])
	{
		BROWSERENTRY *e = browserOnlineMedia.first;
		while(e)
		{
			BROWSERENTRY *next = e->next;
			if(e->file && strcmp(e->file, shownFolder) == 0)
				DeleteEntryOnlineMedia(e);
			e = next;
		}
	}
	snprintf(shownFolder, sizeof(shownFolder), "%s/", gettext("My Lists"));
	BrowserUnlock();

	// the folder: the device mounted (a share of the PC), made if it is the
	// default one and it is not there yet. Read without the lock (a share
	// can be slow); the links are added one by one (AddEntry locks)
	if(dirlen == 0 || !ChangeInterface(dir, SILENT))
		return;
	DIR *d = opendir(dir);
	if(!d)
	{
		// the default folder is made once, and only if WiiMC's own folder
		// is there. Crash with fix210 (video of the screen, changing area
		// after a video): mkdir() of the C library does not check that the
		// device exists (FindDevice -1 used as an index); stat() does
		static bool tried = false;
		struct stat st;
		if(WiiSettings.listsFolder[0] == 0 && !tried && stat(appPath, &st) == 0)
		{
			tried = true;
			SafeMkdir(dir, 0777);
		}
		return;
	}

	// in the order of the folder: the list is sorted when it is shown, with
	// Favourites on top (ICON_STAR, FileSortCallback)
	struct dirent *ent;
	char ext[7];
	while((ent = readdir(d)) != NULL)
	{
		if(ent->d_name[0] == '.')
			continue;
		GetExt(ent->d_name, ext);
		if(!IsPlaylistExt(ext))
			continue;
		if(!AddList(shownFolder, dir, ent->d_name))
			break; // out of memory
	}
	closedir(d);
}
