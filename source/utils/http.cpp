/****************************************************************************
 * WiiMC
 * Tantric 2009-2012
 *
 * http.cpp
 *
 * HTTP operations
 * Written by dhewg/bushing, modified by Tantric
 ***************************************************************************/

#include <malloc.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <ogcsys.h>
#include <network.h>
#include <ogc/lwp_watchdog.h>
#include <sys/types.h>
#include <sys/errno.h>
#include <fcntl.h>
#include <ctype.h>


#include "menu.h"
#include "http.h"
#include "devices/netmanager.h" // NetWaitIfStarting, NetNotice (docs/NETWORK.md)
#include "tls.h"
#include "wiimc.h"

//#define http_malloc malloc
//#define http_free free
//#define http_memalign memalign

#include "mem2_manager.h"
#define http_malloc(x) mem2_malloc(x, MEM2_OTHER)
#define http_free(x) mem2_free(x, MEM2_OTHER)
#define http_memalign(x,y) mem2_memalign(x,y, MEM2_OTHER)

#define MAX_SIZE (1024*1024*15)
extern "C" void LoadingStatusConnecting(const char *host);
extern "C" void LoadingStatusConnected(void);

extern "C" {
#include "mplayer/stream/url.h"
}
bool IsPlaylistExt(char *ext); // browser/filetypes.cpp

#define TCP_CONNECT_TIMEOUT 	13  // 13 secs to make a connection
#define TCP_SEND_SIZE 			(32 * 1024)
#define TCP_RECV_SIZE 			(32 * 1024)
#define TCP_BLOCK_RECV_TIMEOUT 	15000 // 15 secs to receive
#define TCP_BLOCK_SEND_TIMEOUT 	15000 // 15 secs to send
#define TCP_BLOCK_SIZE 			2048
#define HTTP_TIMEOUT 			35000 // 35 secs to get an http response
#define IOS_O_NONBLOCK			0x04

static int _httoi(const char *value)
{
	struct CHexMap
	{
		char chr;
		int value;
	};
	const int HexMapL = 16;
	CHexMap HexMap[HexMapL] =
	{
		{'0', 0}, {'1', 1},
		{'2', 2}, {'3', 3},
		{'4', 4}, {'5', 5},
		{'6', 6}, {'7', 7},
		{'8', 8}, {'9', 9},
		{'A', 10}, {'B', 11},
		{'C', 12}, {'D', 13},
		{'E', 14}, {'F', 15}
	};

	char *s = (char *)value;
	int result = 0;
	if (*s == '0' && toupper(*(s + 1)) == 'X') s += 2;
	bool firsttime = true;
	while (*s != '\0')
	{
		bool found = false;
		for (int i = 0; i < HexMapL; i++)
		{
			if (toupper(*s) == HexMap[i].chr)
			{
				if (!firsttime) result <<= 4;
				result |= HexMap[i].value;
				found = true;
				break;
			}
		}
		if (!found) break;
		s++;
		firsttime = false;
	}

	return result;
}

static s32 tcp_socket(void)
{
	s32 s, res;

	s = net_socket(PF_INET, SOCK_STREAM, IPPROTO_IP);
	if (s < 0)
		return s;

	// Switch off Nagle with TCP_NODELAY
	u32 nodelay = 1;
	net_setsockopt(s,IPPROTO_TCP,TCP_NODELAY,&nodelay,sizeof(nodelay));

	res = net_fcntl(s, F_GETFL, 0);
	if (res < 0)
	{
		net_close(s);
		return res;
	}

	res = net_fcntl(s, F_SETFL, res | IOS_O_NONBLOCK);
	if (res < 0)
	{
		net_close(s);
		return res;
	}

	return s;
}

// set when leaving a menu / the app: makes a download in progress (cover art)
// give up at once instead of keeping the exit waiting for a slow server
volatile bool http_cancel = false;

static s32 tcp_connect(char *host, const u16 port)
{
	struct hostent *hp;
	struct sockaddr_in sa;
	struct in_addr val;
	s32 s, res;
	u64 t1;

	// no IP yet: while the network is starting, wait for it (10 s, as for a
	// name that is not found); not started: nothing can connect. Before, an
	// address written as numbers tried at once and failed, and a cover or a
	// logo asked right after the start never came (user 24/11)
	if(NetHostIP() == 0 && !NetWaitIfStarting(10))
		return -1;

	s = tcp_socket();
	if (s < 0)
		return s;

	memset(&sa, 0, sizeof(struct sockaddr_in));
	sa.sin_family= PF_INET;
	sa.sin_len = sizeof(struct sockaddr_in);
	sa.sin_port= htons(port);

	if(strlen(host) < 16 && inet_aton(host, &val))
	{
		sa.sin_addr.s_addr = val.s_addr;
	}
	else
	{
		hp = net_gethostbyname (host);
		// no IP: not the address, the network. The manager starts it again
		// and this waits for it (10 s, http_cancel stops it), then once more
		// (docs/NETWORK.md; before: "server not found" until the next try)
		if ((!hp || !(hp->h_addrtype == PF_INET)) && NetHostIP() == 0 && NetWaitIfStarting(10)) // never started for a request
			hp = net_gethostbyname (host);
		if (!hp || !(hp->h_addrtype == PF_INET))
		{
			NetNotice();
			net_close(s); // the socket was leaked, and errno (>0) looked like a valid socket
			return -1;
		}

		memcpy((char *) &sa.sin_addr, hp->h_addr_list[0], hp->h_length);
	}

	t1=ticks_to_secs(gettime());
	do 
	{
		res = net_connect(s,(struct sockaddr*) &sa, sizeof (sa));
		if(ticks_to_secs(gettime())-t1 > TCP_CONNECT_TIMEOUT || http_cancel) break; 
		usleep(500);
	} while(res != -EISCONN);

	if(res != -EISCONN)
	{		
		net_close(s);
		return -1;
	}

	return s;
}

static int http_cancelled(void)
{
	return http_cancel;
}

// tcp_connect, then for https a secure connection on the socket (fix224).
// After it the socket is read, written and closed with wii_sock_*
static s32 web_connect(char *host, const u16 port, bool secure)
{
	s32 s = tcp_connect(host, port);
	if(s < 0 || !secure)
		return s;
	if(tls_connect(s, host, http_cancelled) != TLS_OK)
	{
		net_close(s); // tls_connect leaves no trace of it on failure
		return -1;
	}
	return s;
}

static int tcp_readln(const s32 s, char *buf, const u16 max_length)
{
	s32 res = -1;
	s32 ret;
	u64 start_time = gettime();
	u16 c = 0;

	while (c < max_length)
	{
		if (ticks_to_millisecs(diff_ticks(start_time, gettime())) > HTTP_TIMEOUT || http_cancel)
			break;

		ret = wii_sock_recv(s, &buf[c], 1, 0);

		if (ret == -EAGAIN)
		{
			usleep(20 * 1000);
			continue;
		}

		if (ret <= 0)
			break;

		if (c > 0 && buf[c - 1] == '\r' && buf[c] == '\n')
		{
			res = 0;
			buf[c-1] = 0;
			break;
		}
		c++;
		start_time = gettime();
		usleep(100);
	}
	return res;
}

static u32 tcp_read(const s32 s, u8 *buffer, const u32 length)
{
	char *p;
	u32 left, block, received, step=0;
	u64 t;
	s32 res;

	p = (char *)buffer;
	left = length;
	received = 0;

	t = gettime();
	while (left)
	{
		if (ticks_to_millisecs(diff_ticks(t, gettime()))
				> TCP_BLOCK_RECV_TIMEOUT || http_cancel)
		{
			break;
		}

		block = left;
		if (block > TCP_RECV_SIZE)
			block = TCP_RECV_SIZE;

		res = wii_sock_recv(s, p, block, 0);

		if (res == -EAGAIN)
		{
			usleep(20 * 1000);
			continue;
		}

		if(res<=0) break; 

		received += res;
		left -= res;
		p += res;
		usleep(1000);

		if ((received / TCP_BLOCK_SIZE) > step)
		{
			t = gettime ();
			step++;
		}
	}
	return received;
}

static u32 tcp_write(const s32 s, const u8 *buffer, const u32 length)
{
	const u8 *p;
	u32 left, block, sent, step=0;
	s64 t;
	s32 res;

	p = buffer;
	left = length;
	sent = 0;

	t = gettime();
	while (left)
	{
		if (ticks_to_millisecs(diff_ticks(t, gettime()))
				> TCP_BLOCK_SEND_TIMEOUT || http_cancel)
		{
			break;
		}

		block = left;
		if (block > TCP_SEND_SIZE)
			block = TCP_SEND_SIZE;

		res = wii_sock_send(s, p, block, 0);

		if ((res == 0) || (res == -56) || (res == -EAGAIN)) // -EAGAIN: https, not ready yet
		{
			usleep(20 * 1000);
			continue;
		}

		if (res < 0)
			break;

		sent += res;
		left -= res;
		p += res;
		usleep(100);

		if ((sent / TCP_BLOCK_SIZE) > step)
		{
			t = gettime ();
			step++;
		}
	}

	return left == 0;
}

/****************************************************************************
 * http_request
 * Retrieves the specified URL, and stores it in the specified file or buffer
 ***************************************************************************/
static u32 http_request(char *url, FILE *hfile, char *buffer, u32 maxsize, bool silent, int total_redirects, char *lang = NULL)
{
	u32 res = 0;
	char *http_host=NULL;
	char *http_path=NULL;
	u16 http_port;
	URL_t *tmpurl;

	u32 http_status = 404;
	u32 sizeread = 0, content_length = 0;

	int linecount;

	if(maxsize > MAX_SIZE)
		return 0;

	if (url == NULL || (hfile == NULL && buffer == NULL))
		return 0;

	tmpurl = url_new(url);

	if (tmpurl == NULL)
		return 0;

	if(strlen(tmpurl->hostname) >= 1024 || strlen(tmpurl->file) >= 1024)
	{
		url_free(tmpurl);
		return 0;
	}
	http_host = (char*) malloc(1024);
	http_path = (char*) malloc(1024);

	strcpy(http_host, tmpurl->hostname);
	strcpy(http_path, tmpurl->file);
	http_port = tmpurl->port;
	bool secure = strcasecmp(tmpurl->protocol, "https") == 0;

	if(http_port == 0)
		http_port = secure ? 443 : 80;

	url_free(tmpurl);

	LoadingStatusConnecting(http_host); // the "Please wait" window says it (fix206)
	int s = web_connect(http_host, http_port, secure);

	if (s < 0)
	{
		free(http_path);
		free(http_host);
		return 0;
	}
	LoadingStatusConnected(); // "Waiting for the server" (fix210)
	char *request = NULL;

	// host and path can be up to 1023 chars each: 1024 bytes could overflow
	request = (char*) malloc(3072);
	snprintf(request, 3072,
		"GET %s HTTP/1.1\r\n"
		"Host: %s\r\n"
		"User-Agent: %s/%s (IOS%d)\r\n"
		"Cache-Control: no-cache\r\n\r\n",
		http_path, http_host, UA_NAME, UA_VERSION, IOS_GetVersion());

	res = tcp_write(s, (u8 *) request, strlen(request));

	free(request);
	free(http_path);
	free(http_host);

	if(res == 0) // can't send request to server
	{
		wii_sock_close(s);
		return 0;
	}

	char *line = NULL;
	char *redirect = NULL;
	char encoding[128] = { 0 };
	bool chunked = false;
	redirect = (char*) malloc(1056);
	line = (char*) malloc(1055);
	if(!redirect || !line)
	{
		free(redirect);
		free(line);
		wii_sock_close(s);
		return 0;
	}
	redirect[0] = 0; // was uninitialised: a garbage "redirect" could be followed
	for (linecount = 0; linecount < 32; linecount++)
	{
		memset(line,0,1055);
		if (tcp_readln(s, line, 1054) != 0)
		{
			http_status = 404;
			break;
		}
		if (strlen(line) < 1)
			break;

		sscanf(line, "HTTP/1.%*u %u", &http_status);
		// header names in any case: Cloudflare (RiiTube) sends them in small
		// letters, "content-length": the length was not read and the answer
		// was waited for until the time ran out (user 02/12, 0 bytes of subtitles)
		if(strncasecmp(line, "Content-Length:", 15) == 0)
			sscanf(line + 15, " %u", &content_length);
		// bounded: a long header from the server overflowed these buffers
		else if(strncasecmp(line, "Location:", 9) == 0)
			sscanf(line + 9, " %1055s", redirect);
		else if(strncasecmp(line, "Transfer-Encoding:", 18) == 0)
			sscanf(line + 18, " %127s", encoding);
		if(lang && strncasecmp(line, "Content-Language:", 17) == 0)
			sscanf(line + 17, " %15[A-Za-z-]", lang); // the subtitles' language (fix560)
	}

	if (http_status != 200)
	{
		free(line);
		wii_sock_close(s);

		// 303, 307, 308 too: sites moving to https answer with them (fix224)
		if((http_status == 301 || http_status == 302 || http_status == 303 || http_status == 307 || http_status == 308) &&
			redirect[0] != 0 && total_redirects < 5)  //only 5 redirects allowed
		{
			u32 ret = http_request(redirect, hfile, buffer, maxsize, silent, total_redirects+1, lang);
			free(redirect);
			return ret; 
		}
		free(redirect); // was leaked on every failed request
		return 0;
	}
	free(redirect);

	// length unknown - just read as much as we can
	if(content_length == 0)
	{
		content_length = maxsize;
	}
	else if (content_length > maxsize)
	{
		free(line);
		wii_sock_close(s);
		return 0;
	}

	chunked = !(strcasecmp("chunked",encoding));
	if (buffer != NULL)
	{
		if(!silent)
			ShowAction("Downloading...");

		if(chunked)
		{
			u32 ret;
			do
			{
				if (tcp_readln(s, line, 1054) != 0) // read chunk size
				{
					http_status = 404;
					free(line);
					wii_sock_close(s);
					return sizeread;
				}

				content_length = _httoi(line);

				if(content_length > 0)
				{
					if(sizeread+content_length > maxsize) 
						break;

					ret = tcp_read(s, (u8 *)buffer+sizeread, content_length);
					if(ret<=0) break;
					sizeread += ret;
				}
				if (tcp_readln(s, line, 1054) != 0)  // read \r\n (chunk boundary)
				{
					http_status = 404;
					free(line);
					wii_sock_close(s);
					return sizeread;
				}
			} while(content_length > 0);
			content_length = sizeread;
		}
		else 
		{
			free(line);
			sizeread = tcp_read(s, (u8 *)buffer, content_length);
		}
		if(!silent)
			CancelAction();
	}
	else
	{
		// read into file
		u32 bufSize = (1024 * 32);
		u32 bytesLeft = content_length;
		u32 readSize;
		free(line);

		if(!silent)
			ShowProgress("Downloading...", 0, content_length);
		u8 * fbuffer = (u8 *) http_malloc(bufSize);
		if(fbuffer)
		{
			while (bytesLeft > 0)
			{
				if (bytesLeft < bufSize)
					readSize = bytesLeft;
				else
					readSize = bufSize;

				res = tcp_read(s, fbuffer, readSize);
				if (!res)
					break;

				sizeread += res;
				bytesLeft -= res;

				res = fwrite(fbuffer, 1, res, hfile);
				if (!res)
					break;

				if(!silent)
					ShowProgress("Downloading...", (content_length - bytesLeft), content_length);
			}
			http_free(fbuffer);
		}
		if(!silent)
			CancelAction();
	}

	wii_sock_close(s);

	if (content_length < maxsize && sizeread != content_length)
	{
		return 0;
	}

	return sizeread;
}

// a download that also gives the answer's Content-Language ("" if none): the
// subtitles of a list say which language the server chose (fix560). lang: 16 chars
u32 http_request_language(char *url, char *buffer, u32 maxsize, char *lang)
{
	lang[0] = 0;
	return http_request(url, NULL, buffer, maxsize, true, 0, lang);
}

u32 http_request(char *url, FILE *hfile, char *buffer, u32 maxsize, bool silent)
{
	return http_request(url, hfile, buffer, maxsize, silent, 0);
}

/****************************************************************************
 * http_is_media (fix207)
 *
 * Asks the server what an address without a known extension is, reading
 * only the answer's headers. A radio address like http://host/5186_128 was
 * first downloaded as a possible playlist: 512 KB of an endless stream
 * (half a minute for a 128 kbit/s radio), then read again by MPlayer's
 * playlist parser, before being played. Now an answer that is clearly
 * sound or video (a Shoutcast "ICY 200", icy-* headers, Content-Type audio/
 * or video/ that is not a playlist type) is played at once.
 * Returns true only when sure; on any doubt false (the old way).
 ***************************************************************************/
static bool IsPlaylistType(const char *t)
{
	static const char *lists[] = { "audio/x-mpegurl", "audio/mpegurl",
		"application/x-mpegurl", "application/vnd.apple.mpegurl",
		"audio/x-scpls", "audio/scpls", "audio/x-pls", "video/x-ms-asf",
		"video/x-ms-wax", "audio/x-ms-wax", "video/x-ms-wvx", "video/x-ms-wmx",
		NULL };
	for(int i = 0; lists[i]; i++)
		if(strncasecmp(t, lists[i], strlen(lists[i])) == 0)
			return true;
	return false;
}

// the first bytes of an answer that says nothing of itself ("application/
// octet-stream", no type): a container of sound or video. RiiTube sends its
// videos so (yt-dlp's output as it comes): taken for a possible list, each
// video was asked for three more times before playing, ~20 s each
static bool LooksLikeMedia(const u8 *b, int n)
{
	if(n >= 8 && (!memcmp(b + 4, "ftyp", 4) || !memcmp(b + 4, "moov", 4) || !memcmp(b + 4, "mdat", 4) ||
	              !memcmp(b + 4, "free", 4) || !memcmp(b + 4, "skip", 4) || !memcmp(b + 4, "wide", 4)))
		return true; // MP4, MOV, fragmented MP4
	if(n >= 4 && b[0] == 0x1a && b[1] == 0x45 && b[2] == 0xdf && b[3] == 0xa3)
		return true; // Matroska, WebM
	if(n >= 3 && (!memcmp(b, "FLV", 3) || !memcmp(b, "ID3", 3)))
		return true;
	if(n >= 4 && (!memcmp(b, "RIFF", 4) || !memcmp(b, "OggS", 4) || !memcmp(b, "fLaC", 4)))
		return true;
	if(n >= 4 && b[0] == 0x30 && b[1] == 0x26 && b[2] == 0xb2 && b[3] == 0x75)
		return true; // ASF (the binary file; its text redirectors start otherwise)
	if(n >= 4 && b[0] == 0 && b[1] == 0 && b[2] == 1 && (b[3] == 0xba || b[3] == 0xb3))
		return true; // MPEG program stream
	if(n >= 2 && b[0] == 0xff && (b[1] & 0xe0) == 0xe0)
		return true; // MP3 or AAC (ADTS) frames
	if(n >= 189 && b[0] == 0x47 && b[188] == 0x47)
		return true; // MPEG-TS (RiiTube's Dailymotion: HLS pieces joined by yt-dlp)
	return false;
}

static bool http_is_media(char *url, int redirects)
{
	if(!url || (strncmp(url, "http://", 7) != 0 && strncmp(url, "https://", 8) != 0) || redirects > 5)
		return false;

	URL_t *u = url_new(url);
	if(!u)
		return false;
	if(strlen(u->hostname) >= 256 || strlen(u->file) >= 1024)
	{
		url_free(u);
		return false;
	}
	char host[256], path[1024];
	strcpy(host, u->hostname);
	strcpy(path, u->file);
	bool secure = strcasecmp(u->protocol, "https") == 0;
	u16 port = u->port ? u->port : (secure ? 443 : 80);
	url_free(u);

	LoadingStatusConnecting(host);
	int s = web_connect(host, port, secure);
	if(s < 0)
		return false;
	LoadingStatusConnected();

	char request[1536];
	snprintf(request, sizeof(request),
		"GET %s HTTP/1.0\r\n"
		"Host: %s\r\n"
		"User-Agent: %s/%s (IOS%d)\r\n"
		"Icy-MetaData: 0\r\n\r\n",
		path, host, UA_NAME, UA_VERSION, IOS_GetVersion());
	if(tcp_write(s, (u8 *)request, strlen(request)) == 0)
	{
		wii_sock_close(s);
		return false;
	}

	char line[1056], type[128] = "", location[1056] = "";
	u32 status = 0;
	bool icy = false;
	for(int n = 0; n < 40; n++)
	{
		if(tcp_readln(s, line, sizeof(line)-1) != 0 || line[0] == 0)
			break;
		if(n == 0)
		{
			if(strncmp(line, "ICY ", 4) == 0) // Shoutcast: always a stream
			{
				icy = true;
				status = 200;
			}
			else
				sscanf(line, "HTTP/1.%*u %u", &status);
			continue;
		}
		if(strncasecmp(line, "icy-", 4) == 0)
			icy = true;
		else if(strncasecmp(line, "Content-Type:", 13) == 0)
			sscanf(line + 13, " %127[^; ]", type);
		else if(strncasecmp(line, "Location:", 9) == 0)
			sscanf(line + 9, " %1055s", location);
	}
	// a generic type: the first bytes of the body tell (they come with the
	// answer, the wait for it is already paid)
	bool sniffed = false;
	if(status == 200 && !icy && (type[0] == 0 || strcasecmp(type, "application/octet-stream") == 0 ||
	   strcasecmp(type, "binary/octet-stream") == 0))
	{
		u8 head[192]; // two MPEG-TS packets begin within it
		u32 n = tcp_read(s, head, sizeof(head));
		sniffed = LooksLikeMedia(head, (int)n);
	}
	wii_sock_close(s); // nothing more of the body is read

	if((status == 301 || status == 302 || status == 303 || status == 307 || status == 308) && location[0])
		return http_is_media(location, redirects + 1);
	if(status != 200)
	{
		// said: a search of RiiTube's TV gave "nothing found" in a second
		// with no line in the log (user's log 28/11)
		printf("http: %s answered %u: not a stream, not a list\n", url, (unsigned)status);
		return false;
	}

	bool media = icy || sniffed ||
		((strncasecmp(type, "audio/", 6) == 0 || strncasecmp(type, "video/", 6) == 0) && !IsPlaylistType(type));
	printf("http: %s is %s (type '%s'%s%s)\n", url, media ? "a stream" : "maybe a playlist", type, icy ? ", icy" : "",
		sniffed ? ", its first bytes" : "");
	return media;
}

// Only the headers (HEAD): RiiTube answers them in 0.2 s, its GET only once
// the video is made (~20 s: measured 28/11). A binary of no kind of its own
// (octet-stream), no icy: a file to play, the slow GET is not needed. Any
// other answer, an error or a server that does not take HEAD: false, and
// the GET below decides as before (a radio answers audio/... here)
// 1: a binary of no kind of its own (a file to play), 2: text (a list: no
// radio answers text/...), 0: anything else, the GET decides
static int http_head_kind(char *url)
{
	if(!url || (strncmp(url, "http://", 7) != 0 && strncmp(url, "https://", 8) != 0))
		return 0;
	URL_t *u = url_new(url);
	if(!u)
		return 0;
	if(strlen(u->hostname) >= 256 || strlen(u->file) >= 1024)
	{
		url_free(u);
		return 0;
	}
	char host[256], path[1024];
	strcpy(host, u->hostname);
	strcpy(path, u->file);
	bool secure = strcasecmp(u->protocol, "https") == 0;
	u16 port = u->port ? u->port : (secure ? 443 : 80);
	url_free(u);

	LoadingStatusConnecting(host);
	int s = web_connect(host, port, secure);
	if(s < 0)
		return 0;
	LoadingStatusConnected();

	char request[1536];
	snprintf(request, sizeof(request),
		"HEAD %s HTTP/1.0\r\n"
		"Host: %s\r\n"
		"User-Agent: %s/%s (IOS%d)\r\n"
		"Icy-MetaData: 0\r\n\r\n",
		path, host, UA_NAME, UA_VERSION, IOS_GetVersion());
	if(tcp_write(s, (u8 *)request, strlen(request)) == 0)
	{
		wii_sock_close(s);
		return 0;
	}
	char line[1056], type[128] = "";
	u32 status = 0;
	bool icy = false;
	for(int n = 0; n < 40; n++)
	{
		if(tcp_readln(s, line, sizeof(line)-1) != 0 || line[0] == 0)
			break;
		if(n == 0)
		{
			if(strncmp(line, "ICY ", 4) == 0)
				icy = true;
			else
				sscanf(line, "HTTP/1.%*u %u", &status);
			continue;
		}
		if(strncasecmp(line, "icy-", 4) == 0)
			icy = true;
		else if(strncasecmp(line, "Content-Type:", 13) == 0)
			sscanf(line + 13, " %127[^; ]", type);
	}
	wii_sock_close(s);
	if(status != 200 || icy)
		return 0;
	if(strcasecmp(type, "application/octet-stream") == 0 || strcasecmp(type, "binary/octet-stream") == 0)
		return 1;
	if(strncasecmp(type, "text/", 5) == 0)
		return 2;
	return 0;
}

bool http_is_media(char *url)
{
	// an address with no extension of a list (RiiTube's videos:
	// .../video/wii/?q=<id>): first the headers alone
	char ext[8] = "";
	if(url)
	{
		const char *q = strchr(url, '?');
		const char *end = q ? q : url + strlen(url);
		const char *dot = NULL;
		for(const char *c = url; c < end; c++)
			if(*c == '.') dot = c;
			else if(*c == '/') dot = NULL;
		if(dot && end - dot - 1 < (int)sizeof(ext))
			snprintf(ext, end - dot, "%s", dot + 1);
	}
	if(!IsPlaylistExt(ext))
	{
		int kind = http_head_kind(url);
		if(kind == 1)
		{
			printf("http: %s is a stream (type 'application/octet-stream', its headers alone)\n", url);
			return true;
		}
		if(kind == 2)
		{
			// the list is downloaded next: no GET here too
			printf("http: %s is maybe a playlist (text, its headers alone)\n", url);
			return false;
		}
	}
	return http_is_media(url, 0);
}
