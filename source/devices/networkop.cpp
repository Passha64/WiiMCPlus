/****************************************************************************
 * WiiMC
 * Tantric 2009-2012
 *
 * networkop.cpp
 * Network and SMB support routines
 ****************************************************************************/

#include <network.h>
#include <unistd.h>
#include <ogc/lwp_watchdog.h>
#include <smb.h>
#include <mxml.h>

#include "wiimc.h"
#include "fileop.h"
#include "filebrowser.h"
#include "menu.h"
#include "player_state.h" // PlayerState: does something use the network
#include "messages.h" // MessageShow, MessageAskRetry (docs/ERRORS.md)
#include "networkop.h"
#include "player_events.h" // CheckMplayerNetwork()
#include "settings.h"
#include "devices/ftp_devoptab.h"
#include "devices/smb2_devoptab.h"
#include "devices/dlna.h"
#include "testmode.h"
#include "devices/netcancel.h"
#include "devices/netmanager.h"
#include "threads.h"
#include "player_internal.h" // controlledbygui, CONTROL_STOP
#include "utils/http.h"
#include "utils/gettext.h"
#include "libwiigui/gui.h"


void ShowAction (const char *msg, UpdateCallback c);

static int netHalt = 0;
static bool networkInit = false;
static bool networkShareInit[MAX_SHARES] = { false, false, false, false, false };
static bool networkShareSmb2[MAX_SHARES] = { false, false, false, false, false }; // mounted with libsmb2 (SMB2/3), not SMB1
static bool ftpInit[MAX_SHARES] = { false, false, false, false, false };
char wiiIP[16] = { 0 };

/****************************************************************************
 * InitializeNetwork
 * Initializes the Wii/GameCube network interface
 ***************************************************************************/

static lwp_t networkthread = LWP_THREAD_NULL;
static u8 netstack[32768] ATTRIBUTE_ALIGN (32);

// the start-up thread waits before starting the network while this is set
// (the start policy of the manager, below: NetStart)
static volatile bool netHeld = false;
static void NetThreadWaitsForUSB();
// the last search found no network (cable out, no WiFi): the manager does
// not start it again by itself until the user opens a network source
// (the user, 18/11: "if it knows there is no network, it does not try again")
static volatile bool netKnownDown = false;
#define NET_SEARCH_S 45   // one search for the network at most (netcb)
#define USB_NET_WAIT_S 50 // the USB drive waits for a search (NET_SEARCH_S and a little more)

static NetStartedCallback startedCallbacks[4];
static int startedCallbackCount = 0;

extern "C" void NetOnStarted(NetStartedCallback cb)
{
	if(startedCallbackCount < 4)
		startedCallbacks[startedCallbackCount++] = cb;
}

static void NetTellStarted()
{
	for(int i = 0; i < startedCallbackCount; i++)
		startedCallbacks[i]();
}

static void * netcb (void *arg)
{
	s32 res=-1;
	int retry;
	int wait;
	static bool prevInit = false;

	while(netHalt != 2)
	{
		while(netHeld && netHalt != 2)
			usleep(50 * 1000);
		NetThreadWaitsForUSB(); // a save on the USB drive finishes first

		// one search: at most NET_SEARCH_S in all (the USB drive cannot be used
		// meanwhile). Another try only after a quick failure; a try that
		// waited long and failed means no cable or no WiFi: the search ends
		// (before: 5 tries of up to 100 s each, minutes without the USB
		// drive; the user, 18/11)
		retry = 5;
		u64 searchStart = gettime();

		while (retry > 0 && netHalt != 2 && diff_sec(searchStart, gettime()) < NET_SEARCH_S)
		{
			net_deinit();
			
			if(prevInit)
			{
				prevInit=false; // only call net_wc24cleanup once
				net_wc24cleanup(); // kill wc24
				usleep(10000);
			}

			u64 tryStart = gettime();
			res = net_init_async(NULL, NULL);

			if(res != 0)
			{
				printf("net: try %d: start refused (%d)\n", 6 - retry, res);
				sleep(1);
				retry--;
				continue;
			}

			res = net_get_status();

			while (res == -EBUSY && netHalt != 2 && diff_sec(searchStart, gettime()) < NET_SEARCH_S)
			{
				usleep(200000);
				res = net_get_status();
			}

			u32 tryMs = diff_usec(tryStart, gettime()) / 1000;
			if (res == 0)
			{
				// who waits for the network to start (the input: the 3DS controller)
				NetTellStarted();
				
				struct in_addr hostip;
				hostip.s_addr = net_gethostip();
				
				if (hostip.s_addr)
				{
					strcpy(wiiIP, inet_ntoa(hostip));
					networkInit = true;
					netKnownDown = false;
					prevInit = true;
					break;
				}
			}
			printf("net: try %d: no network after %u ms (status %d)\n", 6 - retry, (unsigned)tryMs, res);
			if(tryMs >= 10000)
				break; // waited long: no cable / no WiFi, more tries do not help

			retry--;
			usleep(2000);
		}

		if(!networkInit && res == -EBUSY && netHalt != 2)
		{
			// the search is over but the Wii is still at it: stopped (as before
			// every try), so that the USB drive can be used again
			printf("net: search over after %d s, the try going is stopped\n", NET_SEARCH_S);
			net_deinit();
		}
		if(netHalt != 2 && !networkInit && !netKnownDown)
		{
			netKnownDown = true;
			printf("net: no network found: not started again by itself until a network source is opened\n");
		}
		if(netHalt != 2)
		{
			LWP_SuspendThread(networkthread);
			usleep(100);
		}
	}
	
	return NULL;
}

/****************************************************************************
 * StartNetworkThread
 *
 * Signals the network thread to resume, or creates a new thread
 ***************************************************************************/
static mutex_t netThreadLock = LWP_MUTEX_NULL; // Start/Stop from the menu and from the watch
static void StartNetWatch();

static void NetThreadLock()
{
	if(netThreadLock == LWP_MUTEX_NULL)
		LWP_MutexInit(&netThreadLock, true);
	LWP_MutexLock(netThreadLock);
}

static void StartNetworkThread()
{
	NetThreadLock();
	netHalt = 0;

	if(networkthread == LWP_THREAD_NULL)
		ThreadStart(&networkthread, "netcb", netcb, NULL, netstack, 32768, 40);
	else
		LWP_ResumeThread(networkthread);
	LWP_MutexUnlock(netThreadLock);
	StartNetWatch();
}

/****************************************************************************
 * StopNetworkThread
 *
 * Signals the network thread to stop
 ***************************************************************************/
static void __attribute__((unused)) StopNetworkThread() // (InitializeNetwork no longer stops and restarts it)
{
	NetThreadLock();
	if(networkthread == LWP_THREAD_NULL || !LWP_ThreadIsSuspended(networkthread))
	{
		LWP_MutexUnlock(netThreadLock);
		return;
	}

	netHalt = 2;

	LWP_ResumeThread(networkthread);

	// wait for thread to finish
	ThreadJoin(&networkthread);
	LWP_MutexUnlock(netThreadLock);
}

/****************************************************************************
 * The network manager (docs/NETWORK.md): one state, a watch every 2 s, the
 * waits and the reports of every user
 ***************************************************************************/
static volatile NetStateKind netState = NET_OFF;
static volatile unsigned netUpCount = 0; // NetUpCount: each time the network comes up
static u64 netStateSince = 0;
static volatile bool netWatchRun = false;

const char *NetStateName(NetStateKind st)
{
	switch(st)
	{
		case NET_OFF:      return "off";
		case NET_STARTING: return "starting";
		case NET_UP:       return "up";
		case NET_LOST:     return "lost";
	}
	return "?";
}

NetStateKind NetState(void) { return netState; }

unsigned NetHostIP(void)
{
	if(TestModeNetGone()) // test build: "rete-giu <s>"
		return 0;
	return net_gethostip();
}

static void NetSetState(NetStateKind st, const char *why)
{
	if(st == netState)
		return;
	u64 now = gettime();
	unsigned ms = netStateSince ? (unsigned)diff_msec(netStateSince, now) : 0;
	printf("net: %s -> %s after %u.%u s%s%s\n", NetStateName(netState), NetStateName(st),
		ms / 1000, (ms % 1000) / 100, why ? ": " : "", why ? why : "");
	netState = st;
	netStateSince = now;
	if(st == NET_UP)
		netUpCount++;
}

extern "C" unsigned NetUpCount(void)
{
	return netUpCount;
}

/****************************************************************************
 * Starting the network (docs/NETWORK.md, "Who starts the network", 18/11)
 *
 * While the Wii starts its network, the USB drive cannot be read or written
 * (every access "I/O error": about 4 s with the USB network adapter, about
 * 40 s with no network). So the network is started only here, by NetStart,
 * and only for these reasons:
 *  - WiiMC+'s start is over and Start Network is "At Start" (NetStartupOver);
 *  - the user opens a network source (InitializeNetwork);
 *  - a connection needs it: SMB, FTP, DLNA, a stream that is playing
 *    (NetEnsureUp);
 *  - it was lost or nothing answers while something uses it: a network file
 *    open in the player or a network folder in the list; at most
 *    NET_AUTO_TRIES starts in a row (NetMarkLost, the watch, stuck);
 * never for an optional request (covers, pictures: NetWaitIfStarting). Each
 * start says why in the log ("net: start (...)").
 ***************************************************************************/
typedef enum { NET_WHY_STARTUP, NET_WHY_USER, NET_WHY_CONNECTION, NET_WHY_IN_USE, NET_WHY_PLAYBACK } NetWhy;

static const char *NetWhyName(NetWhy w)
{
	switch(w)
	{
		case NET_WHY_STARTUP:    return "WiiMC+'s start is over";
		case NET_WHY_USER:       return "a network source was opened";
		case NET_WHY_CONNECTION: return "a connection needs it";
		case NET_WHY_IN_USE:     return "lost while in use";
		case NET_WHY_PLAYBACK:   return "a file waits for it to go on";
	}
	return "?";
}

#define NET_AUTO_TRIES 6 // in use: automatic starts in a row without success (about a minute)
static volatile bool startupOver = false; // WiiMC+'s start is over
static int autoTries = 0;

static bool IsNetPath(const char *p)
{
	return p && (strncmp(p, "smb", 3) == 0 || strncmp(p, "ftp", 3) == 0 || strncmp(p, "dlna", 4) == 0 ||
		strncmp(p, "http", 4) == 0 || strncmp(p, "mms", 3) == 0 || strncmp(p, "rtsp", 4) == 0);
}

// something uses the network: a network file open in the player (playing,
// paused, opening) or a network folder in the list
static bool NetInUse()
{
	PlayerStateKind st = PlayerState();
	if(st != PS_IDLE && st != PS_STOPPING && IsNetPath(loadedFile))
		return true;
	return IsNetPath(browser.dir);
}

// the only way the network starts. False: not now (the reason in the log)
static bool NetStart(NetWhy why, const char *detail)
{
	if(why == NET_WHY_USER)
	{
		netKnownDown = false; // the user asks: one more search
		autoTries = 0;
	}
	else
	{
		bool inUse = NetInUse();
		if(!startupOver && why == NET_WHY_IN_USE)
			return false; // during WiiMC+'s start nothing is in use yet
		if(why == NET_WHY_IN_USE && !inUse)
		{
			printf("net: not started again (%s): nothing uses it; when a network source is opened\n",
				detail ? detail : NetWhyName(why));
			return false;
		}
		// no network was found before: only while something uses the network
		// (a video, a radio: the cable may come back), and only so many times;
		// otherwise when the user opens a network source. The memory must not
		// stop a video that waits for the cable (the user, 18/11)
		if(netKnownDown && !inUse)
		{
			printf("net: not started (%s): no network was found before; when a network source is opened\n",
				detail ? detail : NetWhyName(why));
			return false;
		}
		// a file waiting to go on: no count here, its wait has its own
		// limit (10 minutes, netretry.cpp); a cable put back at minute 7
		// must still bring the video back (the user, 18/11)
		if((why == NET_WHY_IN_USE || netKnownDown) && why != NET_WHY_PLAYBACK)
		{
			if(autoTries >= NET_AUTO_TRIES)
			{
				printf("net: not started again: %d tries in a row failed; when a network source is opened\n", autoTries);
				return false;
			}
			autoTries++;
		}
	}
	printf("net: start (%s%s%s)\n", NetWhyName(why), detail ? ": " : "", detail ? detail : "");
	netHeld = false;
	StartNetworkThread();
	if(netState == NET_OFF || netState == NET_LOST)
		NetSetState(NET_STARTING, NULL);
	return true;
}

// WiiMC+'s start: the start-up thread is made now (it sets the network's
// memory aside) but waits; the start reads its files from the USB drive too
void NetStartupBegin()
{
	netHeld = true;
	StartNetworkThread();
}

// "menu running": now, or (Start Network: When Needed) when a network source
// is opened
void NetStartupOver()
{
	startupOver = true;
	if(networkInit || !netHeld)
		return; // already started by a source opened during the start
	if(WiiSettings.networkStart == 0)
		NetStart(NET_WHY_STARTUP, NULL);
	else
		printf("net: not started (Start Network: when needed)\n");
}

// held for WiiMC+'s start, and it will go when the start is over
bool NetComingSoon()
{
	return netHeld && !startupOver && WiiSettings.networkStart == 0;
}

// the IP is gone: started again now if something uses the network
static void NetMarkLost(const char *why)
{
	networkInit = false;
	NetSetState(NET_LOST, why);
	NetStart(NET_WHY_IN_USE, why);
}

// a task of the watch (main/threads.cpp), every 2 s
static bool NetWatch()
{
	static u64 lastStart = 0;
	if(!netWatchRun)
		return false;

	unsigned ip = NetHostIP();
	if(netState == NET_UP && (ip == 0 || !networkInit))
	{
		NetMarkLost("the Wii has no IP any more");
		lastStart = gettime();
	}
	else if(netState != NET_UP && networkInit && ip != 0)
	{
		NetSetState(NET_UP, wiiIP);
		autoTries = 0;
	}
	else if((netState == NET_LOST || netState == NET_STARTING) && networkthread != LWP_THREAD_NULL &&
		LWP_ThreadIsSuspended(networkthread) && !networkInit &&
		(!lastStart || diff_sec(lastStart, gettime()) >= 10))
	{
		// the start-up thread gave up (cable still out): again, every 10 s,
		// while something uses the network (NetStart)
		lastStart = gettime();
		NetStart(NET_WHY_IN_USE, "the start before gave up");
	}
	return true;
}

static void StartNetWatch()
{
	if(netWatchRun)
		return;
	netWatchRun = true;
	WatchAdd("network", NetWatch, 2000);
}

static void StopNetWatch()
{
	netWatchRun = false; // the task ends at its next turn
}

bool NetEnsureUp(int maxSec)
{
	if(networkInit && NetHostIP() != 0)
	{
		if(netState != NET_UP)
			NetSetState(NET_UP, wiiIP);
		return true;
	}
	if(netState == NET_UP)
	{
		networkInit = false;
		NetSetState(NET_LOST, "noticed by a connection");
	}
	if(netHeld || (networkthread != LWP_THREAD_NULL && LWP_ThreadIsSuspended(networkthread)))
		NetStart(NET_WHY_CONNECTION, NULL);
	printf("net: waiting up to %d s for the network\n", maxSec);
	u64 start = gettime();
	while(diff_sec(start, gettime()) < (u32)maxSec)
	{
		if(NetCancel_Now() || http_cancel || controlledbygui == CONTROL_STOP)
		{
			printf("net: wait given up\n");
			return false;
		}
		if(networkInit && NetHostIP() != 0)
		{
			NetSetState(NET_UP, wiiIP);
			return true;
		}
		usleep(100 * 1000);
	}
	printf("net: still %s after %d s\n", NetStateName(netState), maxSec);
	return false;
}

bool NetPathNeedsNetwork(const char *path)
{
	return IsNetPath(path);
}

// a network folder reopened by itself (the area's last folder): only if the
// network is up, or comes up from the start that is going (the window says
// so); never started for it
bool NetReadyForReopen()
{
	if(networkInit && NetHostIP() != 0)
		return true;
	if(!NetworkStarting())
		return false;
	MessageWaitBegin(MSG_WAIT_NETWORK);
	bool up = NetWaitIfStarting(USB_NET_WAIT_S);
	MessageWaitEnd(MSG_WAIT_NETWORK);
	return up;
}

extern "C" bool NetWiiUp(void)
{
	return networkInit && NetHostIP() != 0;
}

extern "C" void NetPlaybackWaits(void)
{
	static u64 lastStart = 0;
	if(NetWiiUp())
		return;
	NetNotice(); // up without an IP: lost now
	if(NetworkStarting())
		return; // a search is going: its answer first
	if(lastStart && diff_sec(lastStart, gettime()) < 10)
		return;
	lastStart = gettime();
	NetStart(NET_WHY_PLAYBACK, NULL);
}

bool NetWaitIfStarting(int maxSec)
{
	if(networkInit && NetHostIP() != 0)
		return true;
	if(!NetworkStarting())
		return false; // optional: the network is not started for it
	u64 start = gettime();
	while(NetworkStarting() && diff_sec(start, gettime()) < (u32)maxSec && !http_cancel)
		usleep(100 * 1000);
	return networkInit && NetHostIP() != 0;
}

void NetNotice(void)
{
	if(netState != NET_OFF && NetHostIP() == 0 && netState == NET_UP)
		NetMarkLost("noticed by a failed read or name");
}

extern "C"{
void CheckMplayerNetwork() //to use in cache2.c in mplayer
{
	NetNotice(); // the manager (docs/NETWORK.md)
}
}

/****************************************************************************
 * Stuck network (fix315)
 * Once the user's Wii (Ethernet) still had its IP but nothing reached the
 * router any more: SMB "Timeout expired", FTP not connected, DLNA no answer;
 * the router worked for the PC, and switching the Wii off and on brought it
 * back. The devices report each connection (NetConnectResult): when
 * NET_STUCK_FAILS in a row get no answer at all while the Wii has an IP,
 * NetRestartIfStuck() starts the Wii's network again (what switching it off
 * did) and waits for it; at most once a minute, so a server really switched
 * off does not restart it again and again. A refused connection is an
 * answer: it does not count.
 ***************************************************************************/
#define NET_STUCK_FAILS 3
static volatile int netNoAnswer = 0;
static u64 netForcedAt = 0;

extern "C" void NetConnectResult(int result)
{
	NetReport(result);
}

void NetReport(int result)
{
	if(result > 0)
		netNoAnswer = 0;
	else if(result < 0)
		netNoAnswer++;
}

extern "C" bool NetRestartIfStuck(void)
{
	if(netNoAnswer < NET_STUCK_FAILS || net_gethostip() == 0)
		return false; // no IP: that is the lost network (WaitForNetwork)
	u64 now = gettime();
	if(netForcedAt && diff_sec(netForcedAt, now) < 60)
		return false;
	netForcedAt = now;
	printf("network: %d connections in a row got no answer with the network up: starting it again\n", netNoAnswer);
	netNoAnswer = 0;
	networkInit = false;
	NetSetState(NET_LOST, "stuck: nothing answers");
	NetStart(NET_WHY_CONNECTION, "stuck: nothing answers"); // the thread does net_deinit, then net_init
	while(diff_sec(now, gettime()) < 15)
	{
		if(NetCancel_Now())
			return false;
		if(networkInit && net_gethostip() != 0)
		{
			printf("network: back after %u ms\n", (unsigned)diff_msec(now, gettime()));
			NetSetState(NET_UP, wiiIP);
			return true;
		}
		usleep(100 * 1000);
	}
	printf("network: still down after 15 s\n");
	return false;
}

/****************************************************************************
 * WaitForNetwork (fix313)
 * For the SMB and FTP devices, in any thread (MPlayer's opening a file, the
 * browser reading a folder), no window: when a connection to the server
 * fails and the Wii has no IP, the network thread starts the network again
 * and this waits for it (at most maxSec, B stops it where NetCancel is on),
 * so that the connection can be tried once more. Before, the file failed
 * ("File not found") and only the next one worked.
 ***************************************************************************/
extern "C" int DLNAFolderMemoryOn(void) // dlna.c (fix322)
{
	return WiiSettings.dlnaFolderMemory;
}

extern "C" bool WaitForNetwork(int maxSec)
{
	return NetEnsureUp(maxSec); // the manager (docs/NETWORK.md)
}

/****************************************************************************
 * NetworkLost (fix301)
 *
 * The Wii's own connection went away (network cable out, WiFi lost): it has
 * no IP any more. networkInit stayed true, so nothing started the network
 * again and every request failed even after the cable was back. Now the
 * next InitializeNetwork() does ("Initializing network...", Cancel).
 ***************************************************************************/
bool NetworkReady()
{
	return networkInit && net_gethostip() != 0;
}

bool NetworkStarting()
{
	return !netHeld && networkthread != LWP_THREAD_NULL && !LWP_ThreadIsSuspended(networkthread);
}

/****************************************************************************
 * The network and the USB drive (docs/NETWORK.md): they do not run together.
 * NetUSBWait: before the USB drive is used, while the network is starting
 * (the device manager asks, ChangeInterface). NetThreadWaitsForUSB: before
 * the network starts, while the USB drive is being written (a save)
 ***************************************************************************/

void NetUSBWait(bool silent)
{
	if(!NetworkStarting())
		return;
	if(!silent)
		MessageWaitBegin(MSG_WAIT_NETWORK); // the window says why (also over "Saving...")
	u64 start = gettime();
	printf("net: starting, the USB drive cannot be used meanwhile: waiting (at most %d s)\n", USB_NET_WAIT_S);
	while(NetworkStarting() && diff_sec(start, gettime()) < USB_NET_WAIT_S)
		usleep(100 * 1000);
	printf("net: USB drive used after %u ms (network %s)\n", (unsigned)(diff_usec(start, gettime()) / 1000),
		NetworkStarting() ? "still starting" : "start over");
	if(!silent)
		MessageWaitEnd(MSG_WAIT_NETWORK);
}

static void NetThreadWaitsForUSB()
{
	if(!DeviceUSBBusy())
		return;
	u64 start = gettime();
	while(DeviceUSBBusy() && diff_sec(start, gettime()) < 10)
		usleep(50 * 1000);
	printf("net: start waited %u ms for the USB drive (a save)\n", (unsigned)(diff_usec(start, gettime()) / 1000));
}

bool NetworkLost()
{
	// started at least once and not up now (the watch may have noticed it
	// first: then networkInit is already false, it still counts as lost)
	if(netState == NET_OFF)
		return false;
	if(networkInit && NetHostIP() != 0 && !TestModeNoIP()) // test build: "rete-persa"
		return false;
	printf("network: the Wii has no IP any more, it will be started again\n");
	networkInit = false;
	if(netState == NET_UP)
		NetSetState(NET_LOST, "noticed by a source");
	return true;
}

static bool cancelNetworkInit = false;
#define NETWORK_INIT_MAX_S 30 // fix305

void SetLoadingCancelable(int phase); // menu_dialogs.cpp
bool LoadingCancelled();

// B in the "Please wait" window while the network starts (fix311: was a
// Cancel button, a window of its own; now the same window as the steps after)
void CancelNetworkInit()
{
	cancelNetworkInit = true;
}

bool InitializeNetwork(bool silent)
{
	if(networkInit)
		return true;

	cancelNetworkInit = false;
	MessageWaitShow(MSG_WAIT_NETWORK_INIT); // "Initializing network..." (the catalogue of messages)
	SetLoadingCancelable(4);

	// fix305: "Initializing network..." used to stay for ever when the Wii
	// cannot connect (WiFi set up wrong, network adapter unplugged): after
	// NETWORK_INIT_MAX_S it stops and says so. The network thread may go on
	// trying by itself; a later success is simply used
	u64 start = gettime();
	bool timedOut = false;

	// one search (the start-up thread tries a few times itself); before, a
	// search that gave up was started again and again until the 30 s
	autoTries = 0;
	NetStart(NET_WHY_USER, NULL);
	while(!networkInit && !LWP_ThreadIsSuspended(networkthread) && !cancelNetworkInit)
	{
		if(!silent && diff_sec(start, gettime()) >= NETWORK_INIT_MAX_S)
		{
			timedOut = true;
			break;
		}
		usleep(50 * 1000);
	}
	if(!networkInit && !cancelNetworkInit)
		timedOut = true; // gave up, or still nothing after the 30 s

	SetLoadingCancelable(0);
	MessageWaitClose();
	if(networkInit && NetHostIP() != 0)
		NetSetState(NET_UP, wiiIP);
	if(cancelNetworkInit && !networkInit)
		printf("network: start-up cancelled with B\n");

	if(timedOut && !networkInit)
	{
		printf("network: not up (the search gave up, or %d s), giving up\n", NETWORK_INIT_MAX_S);
		MessageShow(MSG_NET_NOT_CONNECTED);
	}

	return networkInit;
}

bool NetRecoverSource(int device, int num, bool userRetry)
{
	bool lost = NetworkLost();
	bool up = true;
	if(lost) // the Wii lost its network (fix301): "Initializing network...", Cancel
		up = InitializeNetwork(NOTSILENT);
	if(!lost && !userRetry)
		return false; // nothing of the network's to do: the source said no
	if(!up)
		return false;
	// the old connections died with the network: open them again
	if(device == DEVICE_SMB)
		ReconnectShare(num, NOTSILENT);
	else if(device == DEVICE_FTP && lost)
		ReconnectFTP(num, NOTSILENT); // (fix310)
	return true;
}

void CloseShare(int num)
{
	char devName[10];
	snprintf(devName, sizeof(devName), "smb%d", num);

	if(networkShareInit[num-1])
	{
		if(networkShareSmb2[num-1])
			smb2Close(devName);
		else
			smbClose(devName);
	}
	networkShareInit[num-1] = false;
	networkShareSmb2[num-1] = false;
}

/****************************************************************************
 * Mount SMB Share
 ****************************************************************************/

/****************************************************************************
 * ConnectNetSource
 * Every network source (SMB share, FTP site, DLNA) is opened through here.
 * The Wii may have lost its own network (back from standby, cable out)
 * without anything noticing: when the attempt fails and the Wii has no IP,
 * the network is started again and the source tried once more at once;
 * then, unless silent, the error with Retry, which also starts the network
 * again if it is still missing. Before fix310 only SMB did this (fix306):
 * an FTP site failed until a share had brought the network back.
 * action: the wait message (NULL: none); failMsg: the error (NULL: none).
 ***************************************************************************/
typedef bool (*NetAttempt)(int num, bool silent);

/****************************************************************************
 * RunAttempt (fix323): with the wait window, the attempt runs in a thread of
 * its own and B gives up at once. Before, B was only seen when the attempt
 * ended: the SMB library cannot be stopped halfway, and a slow share kept
 * the window up for 9 s more. The attempt given up goes on by itself: when it
 * connects, the next open is at once. Only one at a time: the next waits for
 * it (B gives up that wait too).
 ***************************************************************************/
static lwp_t attemptThread = LWP_THREAD_NULL;
static u8 attemptStack[64*1024] ATTRIBUTE_ALIGN(32);
static volatile bool attemptRunning = false;
static volatile bool attemptOk = false;
static NetAttempt attemptFn = NULL;
static int attemptNum = 0;
static bool attemptSilent = false;

static void *AttemptThread(void *arg)
{
	NetCancel_Begin(); // B stops the FTP and DLNA waits of this thread
	bool ok = !TestModeNetworkDown() && attemptFn(attemptNum, attemptSilent);
	NetCancel_End();
	attemptOk = ok;
	attemptRunning = false;
	return NULL;
}

static bool RunAttempt(NetAttempt attempt, int num, bool silent, bool cancelable, bool *cancelled)
{
	*cancelled = false;
	if(!cancelable)
	{
		NetCancel_Begin();
		// test build: "rete-persa" makes this attempt fail as with no network
		bool ok = !TestModeNetworkDown() && attempt(num, silent);
		NetCancel_End();
		return ok;
	}

	// one given up with B may still be running
	if(attemptRunning)
		printf("network: waiting for the attempt given up before\n");
	while(attemptRunning)
	{
		if(LoadingCancelled())
		{
			*cancelled = true;
			return false;
		}
		usleep(20000);
	}
	if(attemptThread != LWP_THREAD_NULL)
	{
		ThreadJoin(&attemptThread);
		if(attemptFn == attempt && attemptNum == num && attemptOk)
			return true; // that one was this same source, and it connected
	}

	attemptFn = attempt;
	attemptNum = num;
	attemptSilent = silent;
	attemptOk = false;
	attemptRunning = true;
	if(ThreadStart(&attemptThread, "AttemptThread", AttemptThread, NULL, attemptStack, sizeof(attemptStack), 50) < 0)
	{
		attemptRunning = false;
		attemptThread = LWP_THREAD_NULL;
		NetCancel_Begin();
		bool ok = !TestModeNetworkDown() && attempt(num, silent);
		NetCancel_End();
		return ok;
	}
	while(attemptRunning)
	{
		if(LoadingCancelled())
		{
			printf("network: given up with B, the attempt goes on by itself\n");
			*cancelled = true;
			return false;
		}
		usleep(20000);
	}
	ThreadJoin(&attemptThread);
	return attemptOk;
}

static bool ConnectNetSource(NetAttempt attempt, int num, bool silent,
	const char *action, MessageCause failMsg)
{
	bool netRestarted = false;
	while(1)
	{
		if(!silent && action)
		{
			ShowAction(action);
			SetLoadingCancelable(3); // B: the FTP and DLNA waits give up (fix311)
		}
		bool cancelled = false;
		bool ok = RunAttempt(attempt, num, silent, !silent && action, &cancelled);
		if(!cancelled)
			cancelled = !silent && action && LoadingCancelled();
		if(!silent && action)
		{
			SetLoadingCancelable(0);
			CancelAction();
		}
		// B wins even when the server answered at last: the user gave up
		// (the connection is kept: the next open is at once)
		if(cancelled)
		{
			printf("network: connecting cancelled with B\n");
			return false;
		}
		if(ok)
			return true;

		if(!netRestarted && NetworkLost())
		{
			netRestarted = true;
			if(InitializeNetwork(silent))
				continue;
		}
		// the network up but nothing answers: start it again too (fix315)
		if(!netRestarted && NetRestartIfStuck())
		{
			netRestarted = true;
			continue;
		}

		if(silent || failMsg == MSG_NONE || !MessageAskRetry(failMsg))
			return false;

		if(NetworkLost()) // still none: InitializeNetwork() starts it again
			InitializeNetwork(silent);
	}
}

// SMB2/3 first (Windows 10/11, current Samba and NAS have SMB1 off), then
// the old SMB1 client for old servers
static bool SmbAttempt(int num, bool silent)
{
	char mountpoint[10];
	snprintf(mountpoint, sizeof(mountpoint), "smb%d", num);

	if(smb2InitDevice(mountpoint, WiiSettings.smbConf[num-1].user, WiiSettings.smbConf[num-1].pwd,
				WiiSettings.smbConf[num-1].share, WiiSettings.smbConf[num-1].ip))
	{
		networkShareInit[num-1] = true;
		networkShareSmb2[num-1] = true;
		return true;
	}

	char smb2err[256];
	snprintf(smb2err, sizeof(smb2err), "%s", smb2LastError());
	if(NetCancel_Now())
	{
		printf("SMB2 cancelled with B, no SMB1 try\n");
		return false;
	}
	printf("SMB2 failed (%s), trying SMB1\n", smb2err);

	if(smbInitDevice(mountpoint, WiiSettings.smbConf[num-1].user, WiiSettings.smbConf[num-1].pwd,
			WiiSettings.smbConf[num-1].share, WiiSettings.smbConf[num-1].ip))
	{
		networkShareInit[num-1] = true;
		return true;
	}

	if(!silent)
	{
		char msg[320];
		snprintf(msg, sizeof(msg), "Network share connection failed (SMB2: %s)", smb2err);
		SaveDebugLog(msg, mountpoint);
	}
	return false;
}

static bool FtpAttempt(int num, bool silent)
{
	char mountpoint[10];
	snprintf(mountpoint, sizeof(mountpoint), "ftp%d", num);
	// in the log, so that the tests can tell which site was opened
	printf("ftp: connecting to %s (%s:%d)\n", mountpoint, WiiSettings.ftpConf[num-1].ip, WiiSettings.ftpConf[num-1].port);
	// fix320: no username is an anonymous site, as every FTP program does
	// (the password, by custom, an e-mail-like word; servers do not check it)
	const char *user = WiiSettings.ftpConf[num-1].user;
	const char *pwd = WiiSettings.ftpConf[num-1].pwd;
	if(user[0] == 0)
	{
		user = "anonymous";
		if(pwd[0] == 0)
			pwd = "wiimc@";
	}
	ftpInit[num-1] = ftpInitDevice(mountpoint, user,
		pwd, WiiSettings.ftpConf[num-1].folder,
		WiiSettings.ftpConf[num-1].ip, WiiSettings.ftpConf[num-1].port, WiiSettings.ftpConf[num-1].passive);
	printf("ftp: %s %s\n", mountpoint, ftpInit[num-1] ? "connected" : "not connected");
	return ftpInit[num-1];
}

static bool DlnaAttempt(int num, bool silent)
{
	(void)num; (void)silent;
	return DLNAMount(); // its own messages
}

/****************************************************************************
 * ConnectDLNA
 * The network, then the DLNA server (ChangeInterface, DEVICE_DLNA)
 ***************************************************************************/
bool ConnectDLNA(bool silent)
{
	if(!InitializeNetwork(silent))
		return false;
	return ConnectNetSource(DlnaAttempt, 0, silent, NULL, MSG_NONE);
}

bool
ConnectShare (int num, bool silent)
{
	if(!InitializeNetwork(silent))
		return false;

	int chkS = (strlen(WiiSettings.smbConf[num-1].share) > 0) ? 0:1;
	int chkI = (strlen(WiiSettings.smbConf[num-1].ip) > 0) ? 0:1;

	if(networkShareInit[num-1])
		return true;

	// check that all parameters have been set
	if(chkS + chkI > 0)
	{
		if(!silent)
		{
			char msg[50];
			if(chkS + chkI > 1) // more than one thing is wrong
				snprintf(msg, sizeof(msg), "Check settings file.");
			else if(chkS)
				snprintf(msg, sizeof(msg), "Share name is blank.");
			else if(chkI)
				snprintf(msg, sizeof(msg), "Share IP is blank.");

			MessageShow(MSG_SHARE_SETTINGS, gettext(msg));
		}
		return false;
	}

	return ConnectNetSource(SmbAttempt, num, silent, "Connecting to network share...",
		MSG_SHARE_FAILED);
}

void ReconnectShare(int num, bool silent)
{
	CloseShare(num);
	ConnectShare(num, silent);
}

/****************************************************************************
 * CloseNetworkForExit
 * Drops the FTP connections (without the QUIT handshake, which can wait for a
 * slow server) and shuts the network down, so nothing is left pending in IOS
 * when the Wii resets/returns to the loader.
 ***************************************************************************/
void CloseNetworkForExit()
{
	char dev[16];

	http_cancel = true;

	for(int i = 1; i <= MAX_SHARES; i++)
	{
		snprintf(dev, sizeof(dev), "ftp%d:/", i);
		ftpCloseConnections(dev);
	}

	StopNetWatch(); // no "lost" while closing
	if(networkInit)
	{
		netHalt = 2;
		net_deinit();
		networkInit = false;
	}
}

void CloseFTP(int num)
{
	char devName[10];
	snprintf(devName, sizeof(devName), "ftp%d", num);

	if(ftpInit[num-1])
		ftpClose(devName);
	ftpInit[num-1] = false;
}

/****************************************************************************
 * Mount FTP site
 ****************************************************************************/

bool
ConnectFTP (int num, bool silent)
{
	if(!InitializeNetwork(silent))
		return false;

	// only the address is needed (fix320): no username is an anonymous
	// site, and an empty password is a password too
	int chkI = (strlen(WiiSettings.ftpConf[num-1].ip) > 0) ? 0:1;
	int chkU = 0;
	int chkP = 0;

	// check that all parameters have been set
	if(chkI + chkU + chkP > 0)
	{
		if(!silent)
		{
			char msg[50];
			if(chkI + chkU + chkP > 1) // more than one thing is wrong
				snprintf(msg, sizeof(msg), "Check settings file.");
			else if(chkI)
				snprintf(msg, sizeof(msg), "IP is blank.");
			else if(chkU)
				snprintf(msg, sizeof(msg), "Username is blank.");
			else if(chkP)
				snprintf(msg, sizeof(msg), "Password is blank.");

			MessageShow(MSG_FTP_SETTINGS, gettext(msg));
		}
		return false;
	}

	if(ftpInit[num-1])
		return true;

	return ConnectNetSource(FtpAttempt, num, silent, "Connecting to FTP site...",
		MSG_FTP_FAILED);
}

void ReconnectFTP(int num, bool silent)
{
	CloseFTP(num);
	ConnectFTP(num, silent);
}
