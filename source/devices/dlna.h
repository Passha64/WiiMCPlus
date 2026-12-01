/****************************************************************************
 * dlna.h - DLNA / UPnP media servers as device "dlna:"
 *
 * dlna:/                      the media servers found on the network
 * dlna:/<server>/<folder>/... their folders and files (UPnP ContentDirectory)
 ***************************************************************************/
#ifndef _DLNA_H_
#define _DLNA_H_

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// registers the "dlna:" device (the network must be up); servers are
// searched when its root is opened
bool DLNAMount(void);

// http address of a file under dlna:/, for MPlayer. false if not a dlna file
bool DLNAGetUrl(const char *path, char *url, int len);

// track number of a song under dlna:/ as the server gives it
// (upnp:originalTrackNumber); 0 if none or not a dlna file
int DLNAGetTrack(const char *path);
// the subtitles the server gives with a video (fix501): http address and kind
bool DLNAGetSubUrl(const char *path, char *url, int len, char *ext, int extlen);

// media servers found by the last search
int DLNAServerCount(void);

// DLNA Folder Memory (fix322, setting dlnaFolderMemory): a folder already
// listed opens from memory, and a thread reads it again in the background
// (when it is opened, then every DLNA_RECHECK_MS while it is shown).
// DLNAKeepFresh: the menu shows this folder now (called often).
// DLNAListChanges: grows when a folder read in the background was different
// (the menu then lists it again, from memory)
void DLNAKeepFresh(const char *path);
int DLNAListChanges(void);

#ifdef __cplusplus
}
#endif

#endif
