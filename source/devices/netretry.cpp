/****************************************************************************
 * WiiMC+
 *
 * netretry.cpp
 * A connection lost while a file plays (a web video, a DLNA video, a radio):
 * what is missing - the Wii's own network, the internet, or only that server
 * - and how long to wait for it. One rule for every player that reconnects;
 * the players ask, they decide nothing themselves. Decided with the user on
 * 18/11, see docs/NETWORK.md "Lost while playing":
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

#define WAIT_NETWORK_MS (10 * 60 * 1000) // network or internet missing (the user, 18/11)
#define WAIT_SERVER_MS  (60 * 1000)      // internet there, the server not (the user, 18/11)
#define PROBE_MS        1000             // one look at the internet: at most 1 s per reference
#define PROBE_KEEP_MS   3000             // a look is good for 3 s (several players asking)
#define STEP_MS         100              // waits look at the stop this often
#define TRY_ANSWER_MS   8000             // a try: the server's answer waited for at most 8 s
#define IOS_O_NONBLOCK  0x04             // the flag of IOS sockets (as in tcp.c, http.cpp)

/****************************************************************************
 * Home or internet
 ***************************************************************************/

static bool ParseIP(const char *host, unsigned char b[4])
{
	unsigned v[4];
	char end;
	if(!host || sscanf(host, "%u.%u.%u.%u%c", &v[0], &v[1], &v[2], &v[3], &end) != 4)
		return false;
	for(int i = 0; i < 4; i++)
	{
		if(v[i] > 255)
			return false;
		b[i] = (unsigned char)v[i];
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
	unsigned char b[4];
	if(!host || !host[0])
		return false;
	if(ParseIP(host, b))
	{
		if(TestModeInternetRef(NULL, 0) && b[0] == 192 && b[1] == 0 && b[2] == 2)
			return false; // test build ("internet-prova"): the test servers are the internet
		return b[0] == 10 || b[0] == 127 || (b[0] == 172 && (b[1] & 0xF0) == 16) ||
			(b[0] == 192 && b[1] == 168) || (b[0] == 169 && b[1] == 254) ||
			(b[0] == 192 && b[1] == 0 && b[2] == 2);
	}
	const char *dot = strrchr(host, '.');
	if(!dot)
		return true;
	return strcasecmp(dot, ".local") == 0 || strcasecmp(dot, ".lan") == 0 || strcasecmp(dot, ".home") == 0;
}

/****************************************************************************
 * One look at the internet: a connection to a public reference (Cloudflare
 * and Google DNS, port 53), at most 1 s each. Any answer counts, a refusal
 * too: the way out of the house works. Only when something failed, never
 * on a timer; the Wii's network is never started again for it (that would
 * stop the USB drive, docs/NETWORK.md)
 ***************************************************************************/

static bool ProbeOne(const unsigned char ip[4], int port)
{
	s32 s = net_socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
	if(s < 0)
		return false;
	net_fcntl(s, F_SETFL, net_fcntl(s, F_GETFL, 0) | IOS_O_NONBLOCK);

	struct sockaddr_in sa;
	memset(&sa, 0, sizeof(sa));
	sa.sin_family = AF_INET;
	sa.sin_len = sizeof(sa);
	sa.sin_port = htons(port);
	memcpy(&sa.sin_addr, ip, 4);

	bool answered = false;
	u64 t0 = gettime();
	while(diff_msec(t0, gettime()) < PROBE_MS)
	{
		s32 r = net_connect(s, (struct sockaddr *)&sa, sizeof(sa));
		if(r == -EISCONN || r == 0 || r == -ECONNREFUSED)
		{
			answered = true;
			break;
		}
		if(r != -EINPROGRESS && r != -EALREADY && r != -EAGAIN)
			break; // no route, network down: no need to wait
		usleep(20 * 1000);
	}
	net_close(s);
	return answered;
}

static bool InternetAnswers()
{
	static u64 lastLook = 0;
	static bool lastAnswer = false;
	u64 now = gettime();
	if(lastLook && diff_msec(lastLook, now) < PROBE_KEEP_MS)
		return lastAnswer;

	if(TestModeInternetGone()) // test build: "internet-giu <s>"
		lastAnswer = false;
	else
	{
		char ref[32];
		unsigned char ip[4];
		if(TestModeInternetRef(ref, sizeof(ref)) && ParseIP(ref, ip))
			lastAnswer = ProbeOne(ip, 8080); // test build: the test servers' machine
		else
		{
			static const unsigned char cloudflare[4] = { 1, 1, 1, 1 };
			static const unsigned char google[4] = { 8, 8, 8, 8 };
			lastAnswer = ProbeOne(cloudflare, 53) || ProbeOne(google, 53);
		}
	}
	lastLook = gettime();
	printf("net: internet %s (looked in %u ms)\n", lastAnswer ? "answers" : "does not answer",
		(unsigned)diff_msec(now, lastLook));
	return lastAnswer;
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

static volatile NetWaitKind showing = NET_WAIT_NONE; // one file plays at a time

extern "C" NetWaitKind NetRetryShowing(void)
{
	return showing;
}

static const char *PathName(NetPathState p)
{
	switch(p)
	{
		case NET_PATH_WII_DOWN:      return "the Wii's network is down";
		case NET_PATH_INTERNET_DOWN: return "the internet does not answer";
		default:                     return "the way is there";
	}
}

// waits ms in steps, giving up at once when the player stops
static bool Sleep(unsigned ms, bool (*stop)(void))
{
	for(unsigned t = 0; t < ms; t += STEP_MS)
	{
		if(stop && stop())
			return false;
		usleep(STEP_MS * 1000);
	}
	return !(stop && stop());
}

extern "C" void NetRetryBegin(NetRetry *r, const char *host)
{
	memset(r, 0, sizeof(*r));
	snprintf(r->host, sizeof(r->host), "%s", host ? host : "");
	r->home = NetIsHomeHost(r->host);
}

extern "C" void NetRetryEnd(NetRetry *r)
{
	if(r->netSince)
		printf("net: playback: the wait ended after %u s\n", (unsigned)(diff_msec(r->netSince, gettime()) / 1000));
	showing = NET_WAIT_NONE;
}

extern "C" NetRetryResult NetRetryWait(NetRetry *r, bool (*stop)(void))
{
	for(;;)
	{
		if(stop && stop())
			return NET_RETRY_STOPPED;

		NetPathState path = NetCheckPath(r->host);
		if(path != NET_PATH_OK)
		{
			// the network or the internet is missing: wait for it, no try spent
			if(!r->netSince)
			{
				r->netSince = gettime();
				r->serverSince = 0;
				printf("net: playback: connection to %s lost, %s: waiting for it (at most %d min)\n",
					r->host, PathName(path), WAIT_NETWORK_MS / 60000);
			}
			showing = NET_WAIT_NETWORK;
			unsigned limit = TestModeNetWaitSec() ? TestModeNetWaitSec() * 1000u : WAIT_NETWORK_MS; // test build: "attesa-rete"
			if(diff_msec(r->netSince, gettime()) >= limit)
			{
				printf("net: playback: %s for %u s, stopped\n", PathName(path), limit / 1000);
				return NET_RETRY_NO_NETWORK;
			}
			if(path == NET_PATH_WII_DOWN)
				NetPlaybackWaits(); // the manager starts the Wii's network again
			if(!Sleep(1000, stop))
				return NET_RETRY_STOPPED;
			continue;
		}

		if(r->netSince)
		{
			// back: try at once, and the server gets its full minute
			printf("net: playback: the connection is back after %u s, trying %s again\n",
				(unsigned)(diff_msec(r->netSince, gettime()) / 1000), r->host);
			r->netSince = 0;
			r->serverSince = 0;
			r->tries = 0;
			showing = NET_WAIT_SERVER;
			return NET_RETRY_AGAIN;
		}

		// the way is there: the server did not answer
		showing = NET_WAIT_SERVER;
		if(!r->serverSince)
			r->serverSince = gettime();
		unsigned since = (unsigned)diff_msec(r->serverSince, gettime());
		if(since >= WAIT_SERVER_MS)
		{
			printf("net: playback: %s did not answer for %u s, stopped\n", r->host, since / 1000);
			return NET_RETRY_NO_SERVER;
		}
		// the first try at once (a server that closed the connection, as after
		// a long pause, answers again), then spaced out: 1, 2, 3, every 5 s
		static const unsigned gaps[] = { 0, 1000, 2000, 3000, 5000 };
		unsigned gap = gaps[r->tries < 4 ? r->tries : 4];
		r->tries++;
		printf("net: playback: %s did not answer (%u s): try %d in %u s\n", r->host, since / 1000, r->tries, gap / 1000);
		if(!Sleep(gap, stop))
			return NET_RETRY_STOPPED;
		return NET_RETRY_AGAIN;
	}
}

/****************************************************************************
 * One try: the answer of the server is waited for at most 8 s. The socket's
 * receive timeout is not always kept on the Wii: a DLNA video reconnected
 * the very second the network came back, the server's answer never came
 * and the read waited for good (user's log 19/11: 40 s, then the supervisor
 * closed the video). The watch closes the socket: the read fails, the try
 * fails and the rule above goes on (the radio has had this since fix361)
 ***************************************************************************/

static volatile int tryFd = -1;
static volatile u64 tryStart = 0;
static bool tryWatchOn = false;

static bool TryWatch()
{
	int fd = tryFd;
	if(fd >= 0 && diff_msec(tryStart, gettime()) >= TRY_ANSWER_MS)
	{
		printf("net: playback: no answer to the new connection for %d s, closing it\n", TRY_ANSWER_MS / 1000);
		tryFd = -1;
		net_shutdown(fd, 2);
	}
	return true;
}

extern "C" void NetTryBegin(int fd)
{
	if(!tryWatchOn)
	{
		tryWatchOn = true;
		WatchAdd("network try", TryWatch, 500);
	}
	tryStart = gettime();
	tryFd = fd;
}

extern "C" void NetTryEnd(void)
{
	tryFd = -1;
}

/****************************************************************************
 * A read of the playing file from a share (SMB, FTP): the device tries once
 * and gives up at once, without its own waits (15 s for the network, up to 4
 * logins of 10 s): the rule above decides how long to wait and what for.
 * Before (user's log 19/11) the FTP device stayed ~30 s inside one read, the
 * player's cache ran dry, the file ended and closing it waited for the read
 ***************************************************************************/

static volatile lwp_t playbackReader = LWP_THREAD_NULL;

extern "C" void NetPlaybackReadBegin(void)
{
	playbackReader = LWP_GetSelf();
}

extern "C" void NetPlaybackReadEnd(void)
{
	playbackReader = LWP_THREAD_NULL;
}

extern "C" bool NetPlaybackRead(void)
{
	lwp_t t = playbackReader;
	return t != LWP_THREAD_NULL && t == LWP_GetSelf();
}
