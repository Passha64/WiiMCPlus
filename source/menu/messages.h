/****************************************************************************
 * WiiMC+
 * messages.h - the catalogue of the messages to the user (docs/ERRORS.md)
 *
 * Every error or warning window of WiiMC+ (except the playback errors,
 * main/errors.h, and the questions that ask for a choice) is one cause of
 * this list: a name for the log, a title and a text, the same wherever it
 * happens. The texts are the English ones of the translations (lang/).
 ***************************************************************************/
#ifndef _MESSAGES_H_
#define _MESSAGES_H_

enum MessageCause
{
	MSG_NONE = 0,

	// devices
	MSG_SD_NOT_FOUND,
	MSG_USB_NOT_FOUND,
	MSG_NO_STORAGE,          // no SD and no USB device at the start
	MSG_APP_DEVICE_GONE,     // the device with the WiiMC+ folder was removed
	MSG_USB_NOT_ANSWERING,   // USB drive present but it never answered (power)
	MSG_DVD_NO_ACCESS,
	MSG_DVD_NOT_SUPPORTED,
	MSG_DVD_NO_DISC,
	MSG_DVD_UNSUPPORTED,
	MSG_DVD_FORMAT,

	// network
	MSG_NET_NOT_CONNECTED,   // the Wii could not connect to the network
	MSG_SERVER_NO_ANSWER,
	MSG_DLNA_NO_SERVER,
	MSG_SHARE_FAILED,
	MSG_FTP_FAILED,
	MSG_SHARE_SETTINGS,      // detail: what is wrong
	MSG_FTP_SETTINGS,        // detail: what is wrong

	// files and folders
	MSG_FOLDER_OPEN,         // detail: the folder
	MSG_FOLDER_CREATE,       // detail: the folder
	MSG_FOLDER_NAME_LONG,
	MSG_FOLDER_TOO_MANY,     // more entries than the maximum (warning)
	MSG_FILE_OPEN,
	MSG_FILE_LOAD,
	MSG_FILE_CREATE,
	MSG_FILE_SAVE,
	MSG_SETTINGS_SAVE,       // detail: the file

	// lists
	MSG_LIST_LOAD,
	MSG_LIST_NO_ENTRIES,
	MSG_LIST_OUT_OF_MEMORY,
	MSG_LIST_TOO_MANY,       // more entries than the maximum (warning)
	MSG_ONLINE_FILE_INVALID,
	MSG_YOUTUBE_LOAD,
	MSG_SEARCH_NONE,
	MSG_PLAYLIST_EMPTY,

	// values typed in the settings
	MSG_SUBTITLE_DELAY,
	MSG_PORT_BLANK,
	MSG_PORT_NOT_NUMBER,
	MSG_PORT_RANGE,

	// fonts for other languages
	MSG_FONT_OPEN,
	MSG_FONT_MISSING,
	MSG_FONT_CORRUPT,
	MSG_FONT_NO_MEMORY,

	// the system
	MSG_IOS_UNSUPPORTED,
	MSG_MPLAYER_NO_PATH,
	MSG_MPLAYER_CHDIR,       // detail: the folder

	// waits (MessageWaitBegin: a text in the wait window, not a window with OK)
	MSG_WAIT_NETWORK,        // the network starts: the USB drive waits for it
	MSG_WAIT_NETWORK_INIT,   // the user opens a network source: the network starts (its own window, B)
	MSG_WAIT_NET_FOLDER,     // a network folder is read (a window up keeps its text; fix299)

	MSG_COUNT
};

// the window with OK. detail: added after the text (a folder, a file, what
// is wrong), NULL for none. title: in place of the cause's own (NULL: its own)
void MessageShow(MessageCause cause, const char *detail = NULL, const char *title = NULL);
// the window with Retry and Cancel: true for Retry
bool MessageAskRetry(MessageCause cause, const char *detail = NULL);
// the name of the cause, for the log
const char *MessageName(MessageCause cause);
// a wait: the wait window says the cause's text until MessageWaitEnd (over a
// window already up, e.g. "Saving...", which then says its own again)
void MessageWaitBegin(MessageCause cause);
// the end of that wait (cause: the same as MessageWaitBegin; the waits of
// different causes may run in different threads at the same time)
// a wait with its own window (opened here, closed by MessageWaitClose): the
// cause's text; B is the caller's (SetLoadingCancelable)
void MessageWaitShow(MessageCause cause);
void MessageWaitClose();
void MessageWaitEnd(MessageCause cause);

#endif
