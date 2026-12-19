/****************************************************************************
 * WiiMC+
 *
 * netmanager.h
 * The state of the Wii's own network, watched and brought back in one place
 * for every user (SMB, FTP, DLNA, web lists, covers, radios, TV channels,
 * web videos). See docs/NETWORK.md. Code in networkop.cpp (it owns the
 * start-up thread). Callable from C and C++, from any thread.
 ***************************************************************************/

#ifndef _NETMANAGER_H_
#define _NETMANAGER_H_

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
	NET_OFF = 0,  // never started
	NET_STARTING, // the start-up thread is working
	NET_UP,       // the Wii has an IP
	NET_LOST      // it had one and has none (cable out, WiFi gone, standby)
} NetStateKind;

NetStateKind NetState(void);
const char *NetStateName(NetStateKind s);

// the Wii's IP (0: none). The test build can hide it ("rete-giu <s>")
unsigned NetHostIP(void);

// ready now, or wait at most maxSec for the network to come back (started
// again if needed). Gives up at once on B (NetCancel), http_cancel and a stop
// asked to MPlayer. True when the network is up
bool NetEnsureUp(int maxSec);

// the Wii has its network now (an IP); no waiting, nothing started
bool NetWiiUp(void);

// how many times the network has come up so far: a download that failed
// without the network remembers it and tries again when it changes (the
// cover of the selected radio, its logo: user 24/11, right after the start
// they never came)
unsigned NetUpCount(void);

// "the network was started" (net_init answered, in the network thread): who
// needs it registers once at start-up (the input: the 3DS controller). At
// most 4; called in the order of registration
typedef void (*NetStartedCallback)(void);
void NetOnStarted(NetStartedCallback cb);

// a file playing waits for the Wii's network to go on (netretry.cpp): it is
// started again when the last search gave up, at most every 10 s, with no
// limit of tries (the wait has its own: 10 minutes)
void NetPlaybackWaits(void);

// an optional request (covers, pictures): the network is not started for it;
// only if it is starting now, wait for it (at most maxSec). True when up
bool NetWaitIfStarting(int maxSec);

// a connection answered (1), was refused (0: an answer too) or got nothing
// (-1): 3 "nothing" in a row with the network up = stuck (fix315)
void NetReport(int result);

// a name was not found or a read failed: if the IP is gone, the network is
// started again now (no waiting: any thread, covers too)
void NetNotice(void);

/****************************************************************************
 * A connection lost while a file plays (netretry.cpp, docs/NETWORK.md "Lost
 * while playing"): the players ask here what is missing and how long to
 * wait; they decide nothing themselves
 ***************************************************************************/

// a server in the home network (private address, 192.0.2.x, a name with no
// dot or .local/.lan/.home): only the Wii's network counts for it
bool NetIsHomeHost(const char *host);

typedef enum
{
	NET_PATH_OK = 0,        // the Wii's network is up and (for the internet) the internet answers
	NET_PATH_WII_DOWN,      // the Wii has no network (cable out, WiFi gone)
	NET_PATH_INTERNET_DOWN  // the Wii has its network, the internet does not answer
} NetPathState;

// what stands between the Wii and host now. For a host on the internet, one
// look of at most ~2 s (kept for 3 s): call it only when something failed
NetPathState NetCheckPath(const char *host);

typedef struct
{
	char host[128];
	unsigned long long networkMissingSince; // the network or the internet missing since (ticks), 0: not missing
	unsigned long long serverSilentSince;   // the server not answering since (ticks), 0: not yet
	int serverTries;                        // tries spent on the server
} NetRetry;

typedef enum
{
	NET_RETRY_AGAIN = 0,    // try to connect again now
	NET_RETRY_STOPPED,      // the player stops (B, Home, the file closed)
	NET_RETRY_NO_NETWORK,   // the network or the internet missing for 10 minutes
	NET_RETRY_NO_SERVER     // the server did not answer for 1 minute
} NetRetryResult;

typedef enum
{
	NET_WAIT_NONE = 0,
	NET_WAIT_NETWORK,       // "Connection lost: waiting for it to come back..."
	NET_WAIT_SERVER         // reconnecting to the server
} NetWaitKind;

// one lost connection: Begin, then NetRetryWait after every failed try
// (it sleeps as the rule says and returns what to do), End when connected
// again or given up. playerIsStopping: true when the player is closing
// (B, Home, the file ended)
void NetRetryBegin(NetRetry *retry, const char *host);
NetRetryResult NetRetryWait(NetRetry *retry, bool (*playerIsStopping)(void));
void NetRetryEnd(NetRetry *retry);

// one try of a player (http.c, network.c): the server's answer to a new
// connection is waited for at most 8 s, then its socket is closed and the
// read fails (the watch does it: the socket's own timeout is not kept)
void NetTryBegin(int fd);
void NetTryEnd(void);

// a read of the playing file from a share, made by the player's cache thread
// (stream.c): the devices (smb2_devoptab.c, ftp_devoptab.c) ask
// NetPlaybackRead() and then give up at once instead of waiting themselves
void NetPlaybackReadBegin(void);
void NetPlaybackReadEnd(void);
bool NetPlaybackRead(void);

// what the screen should say while a player waits (the GUI and the player's
// buffering loop ask)
NetWaitKind NetRetryShowing(void);

#ifdef __cplusplus
}
#endif

#endif
