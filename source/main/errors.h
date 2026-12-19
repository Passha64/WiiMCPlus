/****************************************************************************
 * WiiMC+
 * errors.h - the catalogue of the playback errors (docs/ERRORS.md)
 *
 * Why a file was refused, failed or stopped. MPlayer (mplayer.c,
 * stream_hls.c) and the playback supervisor (player.cpp) put one of these
 * in wii_error; the menu explains it (menu_errors.cpp). The numbers are
 * the ones used since WiiMC: they are written in the logs.
 * Plain C: included by MPlayer too.
 ***************************************************************************/
#ifndef _WIIMC_ERRORS_H_
#define _WIIMC_ERRORS_H_

#ifdef __cplusplus
extern "C" {
#endif

#define WII_ERROR_NONE       0
#define WII_ERROR_RESOLUTION 1  // video larger than the textures
#define WII_ERROR_TOO_SLOW   2  // stopped: decoding can't keep up with audio
#define WII_ERROR_OPEN       3  // file could not be opened (see wii_error_errno)
#define WII_ERROR_FORMAT     4  // container not recognized
#define WII_ERROR_READ       5  // read error while probing the file
#define WII_ERROR_NOCODEC    6  // neither audio nor video codec usable
#define WII_ERROR_NET        7  // network: see wii_net_error / wii_http_status
#define WII_ERROR_LOST       8  // a live channel stopped sending (stream_hls.c)
#define WII_ERROR_NOMEM      9  // out of memory while playing (fix296)
#define WII_ERROR_STUCK     10  // the supervisor stopped a video that did not respond (player.cpp)
#define WII_ERROR_COUNT     11

// the cause inside WII_ERROR_NET when there is no HTTP status (wii_net_error,
// stream/tcp.c, http.c)
#define WII_NET_NONE        0
#define WII_NET_NOT_FOUND   1  // the server's name was not found
#define WII_NET_NO_ANSWER   2  // the server did not answer
#define WII_NET_HTTPS       3  // the secure connection failed
#define WII_NET_CERTIFICATE 4  // the server's certificate was refused
#define WII_NET_LOST        5  // the network or the internet missing for 10 minutes while playing (netretry.cpp)
#define WII_NET_EMPTY       6  // the server answered again and again without sending anything (stream.c)

// a short name for the log ("video too large", ...)
const char *WiiErrorName(int error);
// the title of its message window (not translated yet: gettext() by the caller)
const char *WiiErrorTitle(int error);
// the error stopped a file that was playing (too heavy, channel lost, out of
// memory, not responding): the Videos and Online Media lists tell it as soon
// as they get the screen back. The other errors are told by the opening
// (LoadNewFile) or, for the network, by every list once nothing plays
int WiiErrorStoppedPlayback(int error);

#ifdef __cplusplus
}
#endif

#endif
