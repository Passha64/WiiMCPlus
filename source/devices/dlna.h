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

// media servers found by the last search
int DLNAServerCount(void);

#ifdef __cplusplus
}
#endif

#endif
