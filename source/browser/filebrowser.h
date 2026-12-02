/****************************************************************************
 * WiiMC
 * Tantric 2009-2012
 *
 * filebrowser.h
 *
 * Generic file routines - reading, writing, browsing
 ****************************************************************************/

#ifndef _FILEBROWSER_H_
#define _FILEBROWSER_H_

#include <unistd.h>
#include <gccore.h>
#include <sys/param.h>

#define MAXJOLIET			255

enum
{
	TYPE_FILE,
	TYPE_FOLDER,
	TYPE_PLAYLIST,
	TYPE_SEARCH
};

typedef struct _bentry
{
	u64 length; // file length
	time_t mtime; // last modification (0 = unknown), for sorting by date
	int track; // track number given by a DLNA server (0 = none): songs of an album in order
	char *title; // song title read from the tags (browser/songtitles.cpp), "" if it has none,
	             // NULL if not read yet. Set once: by the folder reading while it makes the
	             // entry (titles known already), or later by the title thread under
	             // BrowserLock; freed with the entry
	int type; // TYPE_FILE,	TYPE_FOLDER, TYPE_PLAYLIST, TYPE_SEARCH
	char *file; // full filename
	char *url; // address
	char *display; // name for browser display
	char *xml; // name for xml data
	char *image;
	char *year;
	char *desc;
	int icon; // icon to display
	int pos;
	bool media; // a list gave its duration (PLS LengthN, RiiTube): a sound or a video,
	            // played at once without asking the server whether it is a list
	int seconds; // the length the list gives (PLX duration=, M3U #EXTINF:, PLS LengthN),
	             // 0 = not told: used when the file does not tell its own (fix522)
	char *subtitle; // the address of its subtitles the list gives (PLX subtitle=,
	                // RiiTube; fix554), NULL if none
	_bentry *next;
	_bentry *prior;
} BROWSERENTRY;

typedef struct
{
	char dir[MAXPATHLEN]; // directory path
	int menu; // current menu area
	char lastdir[MAXPATHLEN]; // last browsed directory
	int numEntries; // number of entries in the browser
	BROWSERENTRY * selIndex; // currently selected index
	int pageIndex; // starting index of page display
	BROWSERENTRY *first;
	BROWSERENTRY *last;
} BROWSER;

enum
{
	ICON_NONE,
	ICON_FOLDER,
	ICON_FOLDER_CHECKED,
	ICON_FILE,
	ICON_FILE_CHECKED,
	ICON_CHECK,
	ICON_PLAY,
	ICON_SD,
	ICON_USB,
	ICON_DVD,
	ICON_SMB,
	ICON_FTP,
	ICON_VIDEO,     // a video file (new look: the drafts)
	ICON_STAR,      // Favourite radios in My Lists (24/11, bozza r3)
	ICON_STAR_TV,   // Favourite channels (25/11, bozza t1)
	ICON_RADIO,     // a list of radios in My Lists
	ICON_TV         // a list of TV channels
};

extern BROWSER browser;
extern BROWSER browserSubs;
extern BROWSER browserVideos;
extern BROWSER browserMusic;
extern BROWSER browserOnlineMedia;

void BrowserInit(BROWSER *info);

// The lists above are changed by the parse thread (AddEntry*, SortBrowser,
// DeleteEntry*), the main thread (Reset*) and walked by the GUI thread
// (GuiFileBrowser): hold this lock while walking a list or keeping one of
// its entries, and never while waiting for another thread. Recursive.
void BrowserLock();
bool BrowserLockHeldByMe(); // this thread holds it (gui_window.cpp)
void BrowserUnlock();
bool BrowserHasEntry(BROWSER *info, BROWSERENTRY *entry); // still in the list (not freed)
void ResetFiles();
void ResetVideos();
void ResetMusic();
void ResetOnlineMedia();
BROWSERENTRY* AddEntryFiles();
BROWSERENTRY* AddEntrySubs();
BROWSERENTRY* AddEntryVideos();
BROWSERENTRY* AddEntryMusic();
BROWSERENTRY* AddEntryOnlineMedia();
bool DeleteEntryFiles(BROWSERENTRY *entry);
bool DeleteEntrySubs(BROWSERENTRY *entry);
bool DeleteEntryVideos(BROWSERENTRY *entry);
bool DeleteEntryMusic(BROWSERENTRY *entry);
bool DeleteEntryOnlineMedia(BROWSERENTRY *entry);

int EntryDistance(BROWSERENTRY * p1,BROWSERENTRY * p2);
int EntryPosition(BROWSER *info, BROWSERENTRY * i);
BROWSERENTRY * PositionToEntry(BROWSER *info, int pos);
void SortBrowser(BROWSER *_browser, int ( * comparator ) ( const void *, const void * ) );
void BrowserHistoryStore(char *path);
const char * BrowserHistoryRetrieve();
void BrowserHistoryDiscard();
void BrowserHistoryClear();
// the row chosen in this folder and its place on the screen, kept for when
// the user comes back (B out of a video, ".." from a folder inside); the
// restore is done by FindDirectory/FindFile once the folder is read
void BrowserRememberView();
bool BrowserRestoreView(int pagesize, const char *chosen);
void BrowserPathLabel(char *out, int len);
void BrowserPathLabelOnline(char *out, int len); // Online Media: "Online Media > Radio > ..."
void PopulateVideoPlaylist();
int BrowserListSeconds(const char *file); // the length a web list gave for this file, 0 if none
bool BrowserListSubtitle(const char *file, char *out, int len); // its subtitles' address a web list gave (fix554)
char *GetParentDir();

// --- navigation (docs/NAVIGATION.md) ---
// the setting that keeps the folder of an area (Videos, Music, Online Media):
// read when the area opens, written when the user leaves it; NULL for others
char *AreaFolderSetting(int menu);
// the folder an area opens with: the one it was left in, but not a network
// folder when the network is not there (it is not started for it)
const char *AreaFolderToOpen(int menu);
// back to the list of sources (Sources button, B held): the source we were in
// is the one selected, the history is cleared and the list read again
void BrowserBackToSources(int menu);
int BrowserChangeFolder(bool updateDir = true, bool waitParse = false);
int BrowseDevice();
void GetDisplay(BROWSERENTRY *entry, char *buf, int buflen);

#endif
