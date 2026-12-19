/****************************************************************************
 * WiiMC+
 *
 * netretry.cpp
 * A connection lost while a file plays (a web video, a DLNA video, a radio):
 * what is missing - the Wii's own network, the internet, or only that server
 * - and how long to wait for it. One rule for every player that reconnects:
 * the players ask, they decide nothing themselves (docs/NETWORK.md, "Lost
 * while playing"):
 *
 *  - the Wii's network or the internet missing (they were there): wait, the
 *    file stays where it is and goes on by itself when they come back; no
 *    try is spent meanwhile. After 10 minutes: stopped, with a message.
 *  - the internet there, the server not: tries spaced out for 1 minute,
 *    then stopped with "The server did not answer".
 *  - a server in the home network (DLNA, a PC): only the Wii's network
 *    counts, there is no internet to look at.
 *
 * Interface in netmanager.h (C and C++, any thread).
 ***************************************************************************/

#include <network.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <ogc/lwp_watchdog.h>
#include <ogc/lwp.h>

#include "devices/netmanager.h"
#include "testmode.h"
#include "threads.h" // WatchAdd

#define NETWORK_WAIT_MAX_MS       (10 * 60 * 1000) // network or internet missing: wait this long
#define SERVER_WAIT_MAX_MS        (60 * 1000)      // internet there, the server silent: try this long
#define INTERNET_CHECK_TIMEOUT_MS 1000             // one reference server gets at most 1 s to answer
#define INTERNET_CHECK_VALID_MS   3000             // an answer is reused for 3 s (several players may ask)
#define STOP_CHECK_EVERY_MS       100              // while waiting, look this often whether the player stops
#define TRY_ANSWER_TIMEOUT_MS     8000             // a new connection gets at most 8 s to answer
#define IOS_O_NONBLOCK            0x04             // the flag of IOS sockets (as in tcp.c, http.cpp)

/****************************************************************************
 * Home or internet
 ***************************************************************************/

// reads text like "192.168.1.10" into its 4 numbers;
// false if the text is not an IPv4 address
static bool ParseIPv4(const char *text, unsigned char resultIp[4])
{
	unsigned part[4];
	char extra;
	if(!text || sscanf(text, "%u.%u.%u.%u%c", &part[0], &part[1], &part[2], &part[3], &extra) != 4)
		return false;
	for(int i = 0; i < 4; i++)
	{
		if(part[i] > 255)
			return false;
		resultIp[i] = (unsigned char)part[i];
	}
	return true;
}

// a server in the home network: a private address (10/8, 172.16/12,
// 192.168/16, 169.254/16, 127/8), 192.0.2.x (documentation: never on the
// internet; the test servers of tools/test live there), or a name with no
// dot or ending in .local / .lan / .home. A name with dots: the internet
// (names are not looked up here: the network may be the thing missing)
extern "C" bool NetIsHomeHost(const char *host)
{
	unsigned char ip[4];
	if(!host || !host[0])
		return false;
	if(ParseIPv4(host, ip))
	{
		if(TestModeInternetRef(NULL, 0) && ip[0] == 192 && ip[1] == 0 && ip[2] == 2)
			return false; // test build ("internet-prova"): the test servers play the internet
		return ip[0] == 10 || ip[0] == 127 || (ip[0] == 172 && (ip[1] & 0xF0) == 16) ||
			(ip[0] == 192 && ip[1] == 168) || (ip[0] == 169 && ip[1] == 254) ||
			(ip[0] == 192 && ip[1] == 0 && ip[2] == 2);
	}
	const char *lastDot = strrchr(host, '.');
	if(!lastDot)
		return true;
	return strcasecmp(lastDot, ".local") == 0 || strcasecmp(lastDot, ".lan") == 0 || strcasecmp(lastDot, ".home") == 0;
}

/****************************************************************************
 * Is the internet there? A connection to a public reference (Cloudflare and
 * Google DNS, port 53), at most 1 s each. Any answer counts, a refusal too:
 * the way out of the house works. Asked only when something failed, never
 * on a timer; the Wii's network is never started again for it (that would
 * stop the USB drive, docs/NETWORK.md)
 ***************************************************************************/

static bool ServerAnswers(const unsigned char ip[4], int port)
{
	s32 sock = net_socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
	if(sock < 0)
		return false;
	net_fcntl(sock, F_SETFL, net_fcntl(sock, F_GETFL, 0) | IOS_O_NONBLOCK);

	struct sockaddr_in addr;
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_len = sizeof(addr);
	addr.sin_port = htons(port);
	memcpy(&addr.sin_addr, ip, 4);

	bool answered = false;
	u64 start = gettime();
	while(diff_msec(start, gettime()) < INTERNET_CHECK_TIMEOUT_MS)
	{
		s32 result = net_connect(sock, (struct sockaddr *)&addr, sizeof(addr));
		if(result == -EISCONN || result == 0 || result == -ECONNREFUSED)
		{
			answered = true;
			break;
		}
		if(result != -EINPROGRESS && result != -EALREADY && result != -EAGAIN)
			break; // no route, network down: no need to wait
		usleep(20 * 1000);
	}
	net_close(sock);
	return answered;
}

static bool InternetAnswers()
{
	static u64 lastCheckTime = 0;
	static bool lastCheckResult = false;
	u64 now = gettime();
	if(lastCheckTime && diff_msec(lastCheckTime, now) < INTERNET_CHECK_VALID_MS)
		return lastCheckResult;

	if(TestModeInternetGone()) // test build: "internet-giu <s>"
		lastCheckResult = false;
	else
	{
		char testRef[32];
		unsigned char ip[4];
		if(TestModeInternetRef(testRef, sizeof(testRef)) && ParseIPv4(testRef, ip))
			lastCheckResult = ServerAnswers(ip, 8080); // test build: the test servers' machine
		else
		{
			static const unsigned char cloudflare[4] = { 1, 1, 1, 1 };
			static const unsigned char google[4] = { 8, 8, 8, 8 };
			lastCheckResult = ServerAnswers(cloudflare, 53) || ServerAnswers(google, 53);
		}
	}
	lastCheckTime = gettime();
	printf("net: internet %s (looked in %u ms)\n", lastCheckResult ? "answers" : "does not answer",
		(unsigned)diff_msec(now, lastCheckTime));
	return lastCheckResult;
}

extern "C" NetPathState NetCheckPath(const char *host)
{
	if(!NetWiiUp())
		return NET_PATH_WII_DOWN;
	if(NetIsHomeHost(host))
		return NET_PATH_OK; // in the house: the Wii's network is enough
	return InternetAnswers() ? NET_PATH_OK : NET_PATH_INTERNET_DOWN;
}

/****************************************************************************
 * The wait of a player that lost its connection
 ***************************************************************************/

// what the screen should say now (one file plays at a time)
static volatile NetWaitKind waitOnScreen = NET_WAIT_NONE;

extern "C" NetWaitKind NetRetryShowing(void)
{
	return waitOnScreen;
}

static const char *DescribePath(NetPathState path)
{
	switch(path)
	{
		case NET_PATH_WII_DOWN:      return "the Wii's network is down";
		case NET_PATH_INTERNET_DOWN: return "the internet does not answer";
		default:                     return "the way is there";
	}
}

// waits ms, in small steps so that it ends at once when the player stops
// (B, Home, the file closed). False: the player stopped
static bool SleepUnlessStopped(unsigned ms, bool (*playerIsStopping)(void))
{
	for(unsigned waited = 0; waited < ms; waited += STOP_CHECK_EVERY_MS)
	{
		if(playerIsStopping())
			return false;
		usleep(STOP_CHECK_EVERY_MS * 1000);
	}
	return !playerIsStopping();
}

extern "C" void NetRetryBegin(NetRetry *retry, const char *host)
{
	memset(retry, 0, sizeof(*retry));
	snprintf(retry->host, sizeof(retry->host), "%s", host ? host : "");
}

extern "C" void NetRetryEnd(NetRetry *retry)
{
	if(retry->networkMissingSince)
		printf("net: playback: the wait ended after %u s\n", (unsigned)(diff_msec(retry->networkMissingSince, gettime()) / 1000));
	waitOnScreen = NET_WAIT_NONE;
}

// called after every failed try: sleeps as the rule says, then tells the
// player what to do (try again, or give up and why)
extern "C" NetRetryResult NetRetryWait(NetRetry *retry, bool (*playerIsStopping)(void))
{
	for(;;)
	{
		if(playerIsStopping())
			return NET_RETRY_STOPPED;

		NetPathState path = NetCheckPath(retry->host);
		if(path != NET_PATH_OK)
		{
			// the network or the internet is missing: wait for it, no try spent
			if(!retry->networkMissingSince)
			{
				retry->networkMissingSince = gettime();
				retry->serverSilentSince = 0;
				printf("net: playback: connection to %s lost, %s: waiting for it (at most %d min)\n",
					retry->host, DescribePath(path), NETWORK_WAIT_MAX_MS / 60000);
			}
			waitOnScreen = NET_WAIT_NETWORK;
			unsigned maxWaitMs = TestModeNetWaitSec() ? TestModeNetWaitSec() * 1000u : NETWORK_WAIT_MAX_MS; // test build: "attesa-rete"
			if(diff_msec(retry->networkMissingSince, gettime()) >= maxWaitMs)
			{
				printf("net: playback: %s for %u s, stopped\n", DescribePath(path), maxWaitMs / 1000);
				return NET_RETRY_NO_NETWORK;
			}
			if(path == NET_PATH_WII_DOWN)
				NetPlaybackWaits(); // the manager starts the Wii's network again
			if(!SleepUnlessStopped(1000, playerIsStopping))
				return NET_RETRY_STOPPED;
			continue;
		}

		if(retry->networkMissingSince)
		{
			// the network is back: try at once, and the server gets its full minute
			printf("net: playback: the connection is back after %u s, trying %s again\n",
				(unsigned)(diff_msec(retry->networkMissingSince, gettime()) / 1000), retry->host);
			retry->networkMissingSince = 0;
			retry->serverSilentSince = 0;
			retry->serverTries = 0;
			waitOnScreen = NET_WAIT_SERVER;
			return NET_RETRY_AGAIN;
		}

		// the way is there: it is the server that does not answer
		waitOnScreen = NET_WAIT_SERVER;
		if(!retry->serverSilentSince)
			retry->serverSilentSince = gettime();
		unsigned silentMs = (unsigned)diff_msec(retry->serverSilentSince, gettime());
		if(silentMs >= SERVER_WAIT_MAX_MS)
		{
			printf("net: playback: %s did not answer for %u s, stopped\n", retry->host, silentMs / 1000);
			return NET_RETRY_NO_SERVER;
		}
		// the first try at once (a server that only closed an idle connection
		// answers again), then spaced out so as not to hammer a server in
		// trouble: 1, 2, 3, then every 5 s
		static const unsigned gapsMs[] = { 0, 1000, 2000, 3000, 5000 };
		unsigned gapMs = gapsMs[retry->serverTries < 4 ? retry->serverTries : 4];
		retry->serverTries++;
		printf("net: playback: %s did not answer (%u s): try %d in %u s\n", retry->host, silentMs / 1000, retry->serverTries, gapMs / 1000);
		if(!SleepUnlessStopped(gapMs, playerIsStopping))
			return NET_RETRY_STOPPED;
		return NET_RETRY_AGAIN;
	}
}

/****************************************************************************
 * One try: the server's answer to a new connection is waited for at most
 * 8 s. On the Wii the socket's receive timeout is not always kept: a try
 * could wait for an answer forever. A watch closes the socket instead: the
 * read fails, the try fails and NetRetryWait decides the next step
 ***************************************************************************/

static volatile int trySocket = -1;     // the connection being tried, -1: none
static volatile u64 tryStartTime = 0;
static bool tryWatchStarted = false;

static bool CloseSilentTry()
{
	int sock = trySocket;
	if(sock >= 0 && diff_msec(tryStartTime, gettime()) >= TRY_ANSWER_TIMEOUT_MS)
	{
		printf("net: playback: no answer to the new connection for %d s, closing it\n", TRY_ANSWER_TIMEOUT_MS / 1000);
		trySocket = -1;
		net_shutdown(sock, 2);
	}
	return true;
}

extern "C" void NetTryBegin(int fd)
{
	if(!tryWatchStarted)
	{
		tryWatchStarted = true;
		WatchAdd("network try", CloseSilentTry, 500);
	}
	tryStartTime = gettime();
	trySocket = fd;
}

extern "C" void NetTryEnd(void)
{
	trySocket = -1;
}

/****************************************************************************
 * A read of the playing file from a share (SMB, FTP): the device tries once
 * and gives up at once, without its own waits (15 s for the network, up to
 * 4 logins of 10 s), so that NetRetryWait alone decides how long to wait.
 * The device's own waits sat inside one read for ~30 s: the player's cache
 * ran dry and the file ended
 ***************************************************************************/

static volatile lwp_t playerReaderThread = LWP_THREAD_NULL; // the player's thread while it reads

extern "C" void NetPlaybackReadBegin(void)
{
	playerReaderThread = LWP_GetSelf();
}

extern "C" void NetPlaybackReadEnd(void)
{
	playerReaderThread = LWP_THREAD_NULL;
}

// true when the caller is the player reading its file
extern "C" bool NetPlaybackRead(void)
{
	lwp_t reader = playerReaderThread;
	return reader != LWP_THREAD_NULL && reader == LWP_GetSelf();
}
