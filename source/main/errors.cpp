/****************************************************************************
 * WiiMC+
 * errors.cpp - the catalogue of the playback errors (docs/ERRORS.md)
 *
 * One line per error: its number, a name for the log, the title of its
 * message window, and whether it stopped a file that was playing. The texts
 * of the messages depend on details (size of the video, HTTP status, a
 * channel or a file) and stay in menu_errors.cpp, which takes the rest from
 * here.
 ***************************************************************************/
#include "errors.h"

typedef struct {
	int error;
	const char *name;     // for the log
	const char *title;    // of the message window
	bool stoppedPlayback; // told by the lists as soon as they get the screen
} WiiErrorInfo;

static const WiiErrorInfo catalogue[WII_ERROR_COUNT] = {
	{ WII_ERROR_NONE,       "none",                       "Error",            false },
	{ WII_ERROR_RESOLUTION, "video too large",            "Video too heavy",  true  },
	{ WII_ERROR_TOO_SLOW,   "video too heavy to decode",  "Video too heavy",  true  },
	{ WII_ERROR_OPEN,       "file could not be opened",   "Error",            false },
	{ WII_ERROR_FORMAT,     "format not recognized",      "Error",            false },
	{ WII_ERROR_READ,       "connection dropped while opening", "Error",      false },
	{ WII_ERROR_NOCODEC,    "no supported audio or video","Error",            false },
	{ WII_ERROR_NET,        "network",                    "Error",            false },
	{ WII_ERROR_LOST,       "channel stopped sending",    "Error",            true  },
	{ WII_ERROR_NOMEM,      "out of memory",              "Video too heavy",  true  },
	{ WII_ERROR_STUCK,      "video not responding",       "Playback stopped", true  },
};

static const WiiErrorInfo *Find(int error)
{
	if(error < 0 || error >= WII_ERROR_COUNT)
		return 0;
	return &catalogue[error];
}

extern "C" const char *WiiErrorName(int error)
{
	const WiiErrorInfo *e = Find(error);
	return e ? e->name : "unknown";
}

extern "C" const char *WiiErrorTitle(int error)
{
	const WiiErrorInfo *e = Find(error);
	return e ? e->title : "Error";
}

extern "C" int WiiErrorStoppedPlayback(int error)
{
	const WiiErrorInfo *e = Find(error);
	return e ? e->stoppedPlayback : 0;
}
