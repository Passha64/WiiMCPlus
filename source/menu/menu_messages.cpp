/****************************************************************************
 * WiiMC+
 * menu_messages.cpp - the catalogue of the messages to the user
 *
 * Before, every error or warning window was written where it happened, with
 * its own title and words: the same cause ("Error loading playlist!", the
 * network not connected, a folder that can't be opened) was written again
 * in several files. Now each cause is one line of the table below and the
 * code only names it. The log gets "message: <name>" before the window
 * (which writes its title and text too, docs/WAITS.md).
 * docs/ERRORS.md
 ***************************************************************************/
#include <stdio.h>
#include <wchar.h>

#include "menu.h"
#include "messages.h"
#include "utils/gettext.h"

typedef struct {
	MessageCause cause;
	const char *name;   // for the log
	const char *title;  // of the window
	const char *text;   // English, translated by gettext (lang/)
	const char *sep;    // between the text and a detail
} MessageInfo;

static const MessageInfo catalogue[MSG_COUNT] = {
	{ MSG_NONE,               "none",                 "Error", "", " " },

	{ MSG_SD_NOT_FOUND,       "SD card not found",    "Error", "SD card not found!", " " },
	{ MSG_USB_NOT_FOUND,      "USB drive not found",  "Error", "USB drive not found!", " " },
	{ MSG_NO_STORAGE,         "no SD or USB device",  "Error", "Could not find a valid SD or USB device - one is required for normal operation.", " " },
	{ MSG_APP_DEVICE_GONE,    "app device removed",   "WiiMC+", "The device with the WiiMC+ folder was removed. Settings and resume points will not be saved until it is put back.", " " },
	{ MSG_USB_NOT_ANSWERING,  "USB drive not answering", "USB", "The USB drive does not answer. It may not get enough power from the Wii: try a powered USB hub, or unplug other USB devices.", " " },
	{ MSG_DVD_NO_ACCESS,      "no DVD access",        "Error", "WiiMC does not have DVD access.", " " },
	{ MSG_DVD_NOT_SUPPORTED,  "DVD not supported",    "Error", "DVD playback is not supported on this Wii.", " " },
	{ MSG_DVD_NO_DISC,        "no disc",              "Error", "No disc inserted!", " " },
	{ MSG_DVD_UNSUPPORTED,    "unsupported DVD",      "Error", "Unsupported DVD.", " " },
	{ MSG_DVD_FORMAT,         "DVD format",           "Error", "Unrecognized DVD format!", " " },

	{ MSG_NET_NOT_CONNECTED,  "network not connected", "Error", "The Wii could not connect to the network. Check the connection in the Wii Settings (and, if you use a USB network adapter, that it is plugged in).", " " },
	{ MSG_SERVER_NO_ANSWER,   "server did not answer", "Error", "The server did not answer. It may be offline or overloaded. Try again later.", " " },
	{ MSG_DLNA_NO_SERVER,     "no DLNA server",       "DLNA / UPnP", "No DLNA media server found on the network. Check that the server is turned on (for example the DLNA service of the router) and that it shares a folder.", " " },
	{ MSG_SHARE_FAILED,       "share connection failed", "Error", "Failed to connect to network share.", " " },
	{ MSG_FTP_FAILED,         "FTP connection failed", "Error", "Failed to connect to FTP site.", " " },
	{ MSG_SHARE_SETTINGS,     "share settings",       "Error", "Invalid network share settings", " - " },
	{ MSG_FTP_SETTINGS,       "FTP settings",         "Error", "Invalid FTP site settings", " - " },

	{ MSG_FOLDER_OPEN,        "folder could not be opened", "Error", "Error opening", " " },
	{ MSG_FOLDER_CREATE,      "folder could not be created", "Error", "Could not create folder", " " },
	{ MSG_FOLDER_NAME_LONG,   "folder name too long", "Error", "Directory name is too long!", " " },
	{ MSG_FOLDER_TOO_MANY,    "folder too big",       "Warning", "This directory contains more entries than the maximum allowed. Not all entries will be visible.", " " },
	{ MSG_FILE_OPEN,          "file could not be opened", "Error", "Error opening file!", " " },
	{ MSG_FILE_LOAD,          "file could not be loaded", "Error", "Error loading file!", " " },
	{ MSG_FILE_CREATE,        "file could not be created", "Error", "Error creating file!", " " },
	{ MSG_FILE_SAVE,          "file could not be saved", "Error", "Error saving file!", " " },
	{ MSG_SETTINGS_SAVE,      "settings not saved",   "Error", "Could not save settings to", " " },

	{ MSG_LIST_LOAD,          "list could not be loaded", "Error", "Error loading playlist!", " " },
	{ MSG_LIST_NO_ENTRIES,    "list without supported entries", "Error", "Playlist does not contain any supported entries!", " " },
	{ MSG_LIST_OUT_OF_MEMORY, "list too big for the memory", "Error", "Out of memory: too many files!", " " },
	{ MSG_LIST_TOO_MANY,      "list too big",         "Warning", "This playlist contains more entries than the maximum allowed. Not all entries will be visible.", " " },
	{ MSG_ONLINE_FILE_INVALID, "online media file invalid", "Error", "Online media file is invalid.", " " },
	{ MSG_YOUTUBE_LOAD,       "YouTube file not loaded", "Error", "Error loading YouTube file!", " " },
	{ MSG_SEARCH_NONE,        "search found nothing", "No Results Found", "Your search did not match any media files.", " " },
	{ MSG_PLAYLIST_EMPTY,     "playlist empty",       "Playlist is Empty", "Hover over items and push the + button to add them to your playlist.", " " },

	{ MSG_SUBTITLE_DELAY,     "subtitle delay invalid", "Error", "Invalid subtitle delay.", " " },
	{ MSG_PORT_BLANK,         "port blank",           "Error", "Port cannot be blank!", " " },
	{ MSG_PORT_NOT_NUMBER,    "port not a number",    "Error", "Port is not a number!", " " },
	{ MSG_PORT_RANGE,         "port out of range",    "Error", "Port is outside the allowed range (4-49151)!", " " },

	{ MSG_FONT_OPEN,          "font file could not be opened", "Error", "Error opening font file!", " " },
	{ MSG_FONT_MISSING,       "font file missing",    "Error", "Could not change language. The font file jp.ttf is missing from the WiiMC folder!", " " },
	{ MSG_FONT_CORRUPT,       "font file corrupted",  "Error", "Could not change language. The font file is corrupted!", " " },
	{ MSG_FONT_NO_MEMORY,     "no memory for the font", "Error", "Could not change language. Not enough memory!", " " },

	{ MSG_IOS_UNSUPPORTED,    "IOS unsupported",      "Error", "The current IOS is unsupported. Functionality and/or stability may be adversely affected.", " " },
	{ MSG_MPLAYER_NO_PATH,    "no working path",      "Unable to Initialize MPlayer", "Unable to find a valid working path", " " },
	{ MSG_MPLAYER_CHDIR,      "working path not reachable", "Unable to Initialize MPlayer", "Unable to change path to", " " },

	{ MSG_WAIT_NETWORK,       "the network is starting", "Please Wait", "Starting the network...", " " },
	{ MSG_WAIT_NETWORK_INIT,  "the network is starting for a source", "Please Wait", "Initializing network...", " " },
	{ MSG_WAIT_NET_FOLDER,    "a network folder is read", "Please Wait", "Loading...", " " },
};

static const MessageInfo *Find(MessageCause cause)
{
	if(cause <= MSG_NONE || cause >= MSG_COUNT || catalogue[cause].cause != cause)
		return NULL; // the table is in the order of the enum: checked here
	return &catalogue[cause];
}

const char *MessageName(MessageCause cause)
{
	const MessageInfo *m = Find(cause);
	return m ? m->name : "unknown";
}

// the window; btn2 NULL = only OK. Returns WindowPrompt's answer
static int Open(MessageCause cause, const char *detail, const char *title,
	const char *btn1, const char *btn2)
{
	const MessageInfo *m = Find(cause);
	if(!m)
	{
		printf("message: unknown cause %d\n", (int)cause);
		return 0;
	}
	printf("message: %s%s%s\n", m->name, detail ? ": " : "", detail ? detail : "");

	if(!title)
		title = m->title;
	if(!detail)
		return WindowPrompt(title, gettext(m->text), btn1, btn2);

	// with a detail (a path: wide characters, as before)
	wchar_t msg[512];
	swprintf(msg, 512, L"%s%s%s", gettext(m->text), m->sep, detail);
	return WindowPrompt(title, msg, btn1, btn2);
}

void MessageShow(MessageCause cause, const char *detail, const char *title)
{
	Open(cause, detail, title, "OK", NULL);
}

bool MessageAskRetry(MessageCause cause, const char *detail)
{
	return Open(cause, detail, NULL, "Retry", "Cancel") == 1;
}

// one window state per cause: the network starting (any thread that uses
// the USB drive) and a network folder read (the folder thread) may overlap
static WaitWindow waitWindows[MSG_COUNT];

void MessageWaitBegin(MessageCause cause)
{
	const MessageInfo *m = Find(cause);
	if(!m)
		return;
	if(cause != MSG_WAIT_NET_FOLDER) // every folder read: not in the log
		printf("message: wait: %s\n", m->name);
	// a folder read keeps the text of a window already up (fix299)
	WaitWindowPush(&waitWindows[cause], m->text, cause == MSG_WAIT_NET_FOLDER ? WAIT_KEEP : WAIT_SAY);
}

void MessageWaitEnd(MessageCause cause)
{
	if(cause > MSG_NONE && cause < MSG_COUNT)
		WaitWindowPop(&waitWindows[cause]);
}

void MessageWaitShow(MessageCause cause)
{
	const MessageInfo *m = Find(cause);
	if(!m)
		return;
	printf("message: wait window: %s\n", m->name);
	ShowAction(m->text);
}

void MessageWaitClose()
{
	CancelAction();
}
