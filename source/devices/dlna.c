/****************************************************************************
 * dlna.c - DLNA / UPnP media servers as device "dlna:"
 *
 * - SSDP: an M-SEARCH (multicast, broadcast and to the router) finds the
 *   media servers; their description gives the name and the control address
 *   of the ContentDirectory service
 * - ContentDirectory Browse (SOAP over http) lists a folder: containers
 *   become folders, items become files named "title.ext" (the extension from
 *   the file address or its mime type, so the browser can tell videos from
 *   music)
 * - for playback the file's http address is handed to MPlayer
 *   (DLNAGetUrl): it streams it like any web video, with Range requests for
 *   seeking. Reading through the device (subtitles, pictures) uses small
 *   Range requests too.
 *
 * Paths are names, the server works with object IDs: every listed folder is
 * kept in a tree (name -> ID) so a path can be found again.
 ***************************************************************************/
extern bool WaitForNetwork(int maxSec); // networkop.cpp (fix313)
extern void NetConnectResult(int result); // networkop.cpp (fix315)
extern bool NetRestartIfStuck(void);
extern int DLNAFolderMemoryOn(void); // networkop.cpp (fix322)
#include <gccore.h>
#include <ogc/machine/processor.h>
#include <network.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <time.h>
#include <unistd.h>
#include <limits.h>
#include <sys/iosupport.h>
#include <sys/stat.h>
#include <ogc/lwp_watchdog.h>
#include <mxml.h>

#include "dlna.h"
#include "testmode.h"
#include "netcancel.h" // B while a folder is being read (fix299)
#include "threads.h" // ThreadStart, ThreadJoin (docs/THREADS.md)
#include "../main/appfiles.h" // AppFilePath

#ifndef NAME_MAX
#define NAME_MAX 255
#endif

#define DLNA_PATH_MAX      1024
#define DLNA_URL_MAX       1024
#define DLNA_MAX_ENTRIES   3000         // per folder
#define DLNA_PAGE          100          // entries per Browse request
#define DLNA_MAX_RESPONSE  (4*1024*1024)
#define DLNA_RA_SIZE       (64*1024)    // read-ahead of a file read through the device
#define DLNA_SEARCH_MS     3000         // how long to wait for SSDP answers
#define DLNA_CONNECT_MS    4000
#define DLNA_IDLE_MS       8000         // no data from the server for this long: give up
#define DLNA_RECHECK_MS    120000       // Folder Memory: the folder shown is read again this often

typedef struct dlna_server
{
	char location[DLNA_URL_MAX];   // description address
	char control[DLNA_URL_MAX];    // ContentDirectory control address
	char service[128];             // ContentDirectory service type (version)
} dlna_server;

typedef struct dlna_node
{
	char *name;                    // unique in its folder; files with extension
	char *id;                      // object ID
	char *url;                     // files: http address
	char *sub_url;                 // videos: subtitles the server gives with it (http), or NULL
	char sub_ext[6];               // their kind: srt, vtt, ass, ssa, smi
	bool dir;
	bool listed;                   // children are known
	bool owns_srv;                 // server node: frees srv
	unsigned long long size;
	time_t mtime;
	int track;                     // files: track number (upnp:originalTrackNumber), 0 = none
	dlna_server *srv;
	struct dlna_node *children;
	struct dlna_node *next;
} dlna_node;

typedef struct
{
	char name[NAME_MAX + 1];
	bool dir;
	unsigned long long size;
	time_t mtime;
} dlna_entry;

typedef struct
{
	dlna_entry *entries;
	int count;
	int pos;
} dlna_dirstate;

typedef struct
{
	char url[DLNA_URL_MAX];
	off_t size;
	off_t pos;
	u8 *ra;
	off_t ra_pos;
	int ra_len;
	bool open;
} dlna_file;

static dlna_node root = { .name = (char *)"", .id = (char *)"", .dir = true };
static mutex_t dlna_lock = LWP_MUTEX_NULL;
static mutex_t browse_lock = LWP_MUTEX_NULL; // one Browse at a time: menu and background (fix322)
static bool mounted = false;
static devoptab_t dlna_devoptab;

/****************************************************************************
 * diagnostics: with the debug setting on, every listing the server sends is
 * written to dlna_log.txt in the app folder (what came, what was kept)
 ***************************************************************************/
extern int WiiDebugLevel(void);
extern int HeapCheck(const char *phase);
static FILE *dlog = NULL;

static void dlog_open(const char *what)
{
	char path[1100];
	struct stat st;
	if(WiiDebugLevel() < 1 || !AppFilePath(APPFILE_DLNA_LOG, path, sizeof(path)))
		return;
	dlog = fopen(path, (stat(path, &st) != 0 || st.st_size > 512*1024) ? "wb" : "ab");
	if(dlog)
		fprintf(dlog, "\r\n===== %s =====\r\n", what);
}

static void dlog_close(void)
{
	if(dlog)
		fclose(dlog);
	dlog = NULL;
}

#define DLOG(...) do { if(dlog) { fprintf(dlog, __VA_ARGS__); fprintf(dlog, "\r\n"); } } while(0)

static u32 now_ms(void)
{
	return ticks_to_millisecs(gettime());
}

/****************************************************************************
 * small helpers
 ***************************************************************************/

static char *str_dup(const char *s)
{
	char *d = (char *)malloc(strlen(s ? s : "") + 1);
	if(d) strcpy(d, s ? s : "");
	return d;
}

static void trim(char *s)
{
	char *p = s;
	int n;
	while(*p && isspace((unsigned char)*p)) p++;
	if(p != s) memmove(s, p, strlen(p) + 1);
	n = strlen(s);
	while(n > 0 && isspace((unsigned char)s[n-1])) s[--n] = 0;
}

static const char *skip_ws(const char *s)
{
	while(*s && isspace((unsigned char)*s)) s++;
	return s;
}

// local part of an XML name ("dc:title" -> "title")
static const char *local_name(const char *n)
{
	const char *c;
	if(!n) return "";
	c = strrchr(n, ':');
	return c ? c + 1 : n;
}

// text of an element (mxml opaque mode), "" if none
static const char *node_text(mxml_node_t *n)
{
	const char *t;
	if(!n) return "";
	t = mxmlGetOpaque(n);
	return t ? t : "";
}

// first child element (any depth below top) with this local name
static mxml_node_t *find_local(mxml_node_t *top, const char *name)
{
	mxml_node_t *n;
	for(n = mxmlWalkNext(top, top, MXML_DESCEND); n; n = mxmlWalkNext(n, top, MXML_DESCEND))
	{
		if(mxmlGetType(n) == MXML_ELEMENT && strcmp(local_name(mxmlGetElement(n)), name) == 0)
			return n;
	}
	return NULL;
}

// direct child element with this local name
static mxml_node_t *child_local(mxml_node_t *parent, const char *name)
{
	mxml_node_t *n;
	for(n = mxmlGetFirstChild(parent); n; n = mxmlGetNextSibling(n))
	{
		if(mxmlGetType(n) == MXML_ELEMENT && strcmp(local_name(mxmlGetElement(n)), name) == 0)
			return n;
	}
	return NULL;
}

// makes text safe for the XML parser, in place: a single invalid UTF-8
// byte or control character (a file name with a Latin-1 accent, a stray
// tag in a title) made mxml reject the whole answer, and the folder came up
// empty or incomplete. Bad bytes become '?', control characters a space.
static void xml_sanitize(char *s)
{
	unsigned char *p = (unsigned char *)s;
	while(*p)
	{
		int n = 0, i;
		if(*p < 0x80)
		{
			if(*p < 0x20 && *p != '\t' && *p != '\n' && *p != '\r')
				*p = ' ';
			p++;
			continue;
		}
		if((*p & 0xE0) == 0xC0) n = 1;
		else if((*p & 0xF0) == 0xE0) n = 2;
		else if((*p & 0xF8) == 0xF0) n = 3;
		for(i = 1; i <= n; i++)
			if((p[i] & 0xC0) != 0x80)
				break;
		if(n == 0 || i <= n || (n == 1 && *p < 0xC2))
		{
			*p++ = '?';
			continue;
		}
		p += n + 1;
	}
}

// numeric character references of control characters ("&#1;") are rejected
// by the parser too: blank them before parsing
static void xml_strip_ctrl_refs(char *s)
{
	char *p = s;
	while((p = strstr(p, "&#")) != NULL)
	{
		char *end;
		long v;
		bool hex = (p[2] == 'x' || p[2] == 'X');
		v = strtol(p + (hex ? 3 : 2), &end, hex ? 16 : 10);
		if(*end == ';' && end > p + 2 && (v == 0 || (v < 0x20 && v != 9 && v != 10 && v != 13) || v == 0xFFFE || v == 0xFFFF))
			memset(p, ' ', end - p + 1);
		p++;
	}
}

static void xml_escape(const char *in, char *out, int len)
{
	int o = 0;
	// the loop condition keeps at least 7 bytes free (the longest entity,
	// "&quot;", is 6 bytes plus the terminator), so snprintf never truncates
	// here and its return value is the number of bytes actually written
	for(; *in && o < len - 7; in++)
	{
		switch(*in)
		{
			case '&': o += snprintf(out + o, len - o, "&amp;"); break;
			case '<': o += snprintf(out + o, len - o, "&lt;"); break;
			case '>': o += snprintf(out + o, len - o, "&gt;"); break;
			case '"': o += snprintf(out + o, len - o, "&quot;"); break;
			default: out[o++] = *in;
		}
	}
	out[o] = 0;
}

/****************************************************************************
 * http
 ***************************************************************************/

static bool parse_url(const char *url, char *host, int hostlen, int *port, char *path, int pathlen)
{
	const char *p, *slash, *colon;
	int hl;

	if(strncasecmp(url, "http://", 7) != 0)
		return false;
	p = url + 7;
	slash = strchr(p, '/');
	if(!slash) slash = p + strlen(p);
	colon = memchr(p, ':', slash - p);
	hl = (colon ? colon : slash) - p;
	if(hl <= 0 || hl >= hostlen)
		return false;
	memcpy(host, p, hl);
	host[hl] = 0;
	*port = colon ? atoi(colon + 1) : 80;
	snprintf(path, pathlen, "%s", *slash ? slash : "/");
	return true;
}

// "http://host:port" part of an address
static void url_base(const char *url, char *out, int len)
{
	const char *p = strncasecmp(url, "http://", 7) == 0 ? url + 7 : url;
	const char *slash = strchr(p, '/');
	int n = slash ? (int)(slash - url) : (int)strlen(url);
	if(n >= len) n = len - 1;
	memcpy(out, url, n);
	out[n] = 0;
}

// address relative to the description (or URLBase)
static void url_resolve(const char *base, const char *rel, char *out, int len)
{
	char b[DLNA_URL_MAX];

	if(strncasecmp(rel, "http://", 7) == 0)
	{
		snprintf(out, len, "%s", rel);
		return;
	}
	if(rel[0] == '/')
	{
		url_base(base, b, sizeof(b));
		snprintf(out, len, "%s%s", b, rel);
		return;
	}
	snprintf(b, sizeof(b), "%s", base);
	{
		char *q = strchr(b + 7, '?');
		char *s;
		if(q) *q = 0;
		s = strrchr(b + 7, '/');
		if(s) s[1] = 0;
		else strcat(b, "/");
	}
	snprintf(out, len, "%s%s", b, rel);
}

static u32 resolve_host(const char *host)
{
	struct in_addr a;
	struct hostent *h;

	if(inet_aton(host, &a))
		return a.s_addr;
	h = net_gethostbyname(host);
	if(h && h->h_addr_list && h->h_addr_list[0])
		return *(u32 *)h->h_addr_list[0];
	return 0;
}

static s32 tcp_connect_once(const char *host, int port);

// a request to the server: when the connection fails because the Wii lost
// its network (it happens after seeking in a video over SMB), wait for the
// network to start again and try once more, as the SMB and FTP devices do
// (fix314: "the server did not answer" while the network was down)
static s32 tcp_connect(const char *host, int port)
{
	// test build: "rete-persa-dispositivo" / "rete-bloccata" make this
	// connection fail as with no network / with a stuck network
	s32 s;
	if(TestModeDeviceNetworkDown())
		s = -1;
	else if(TestModeDeviceStuck())
	{
		NetConnectResult(-1);
		s = -1;
	}
	else
		s = tcp_connect_once(host, port);
	if(s >= 0 || NetCancel_Now())
		return s;
	if(net_gethostip() == 0 || TestModeNoIP())
	{
		printf("dlna: connect failed, the Wii has no network: waiting for it\n");
		if(!WaitForNetwork(15))
			return -1;
	}
	else if(!NetRestartIfStuck()) // nothing answers any more: network again (fix315)
		return s;
	printf("dlna: connect failed, trying once more\n");
	return tcp_connect_once(host, port);
}

static s32 tcp_connect_once(const char *host, int port)
{
	struct sockaddr_in sa;
	s32 s, ret, flags;
	u32 ip = resolve_host(host), t0;

	if(!ip)
		return -1;

	s = net_socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
	if(s < 0)
		return -1;

	{
		u32 nodelay = 1;
		net_setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof(nodelay));
	}
	flags = net_fcntl(s, F_GETFL, 0);
	if(flags >= 0) net_fcntl(s, F_SETFL, flags | 4); // IOS non-blocking

	memset(&sa, 0, sizeof(sa));
	sa.sin_len = sizeof(sa);
	sa.sin_family = AF_INET;
	sa.sin_port = htons(port);
	sa.sin_addr.s_addr = ip;

	t0 = now_ms();
	do
	{
		ret = net_connect(s, (struct sockaddr *)&sa, sizeof(sa));
		if(ret == -EISCONN || ret == 0)
		{
			NetConnectResult(1);
			return s;
		}
		usleep(1000);
	} while(now_ms() - t0 < DLNA_CONNECT_MS && !NetCancel_Now() && (ret == -EINPROGRESS || ret == -EALREADY || ret == -EAGAIN));

	if(!NetCancel_Now())
		NetConnectResult(ret == -ECONNREFUSED ? 0 : -1); // fix315
	net_close(s);
	return -1;
}

static bool send_all(s32 s, const char *buf, int len)
{
	u32 t0 = now_ms();
	while(len > 0)
	{
		int n = len > 8192 ? 8192 : len;
		s32 r = net_send(s, buf, n, 0);
		if(r > 0)
		{
			buf += r;
			len -= r;
			t0 = now_ms();
			continue;
		}
		if(r == -EAGAIN && now_ms() - t0 < DLNA_IDLE_MS && !NetCancel_Now())
		{
			usleep(1000);
			continue;
		}
		return false;
	}
	return true;
}

// removes chunked transfer encoding in place, returns the new length
static int dechunk(char *b, int len)
{
	int in = 0, out = 0;
	while(in < len)
	{
		char *end;
		long n = strtol(b + in, &end, 16);
		char *crlf = strstr(b + in, "\r\n");
		if(!crlf || end == b + in)
			break;
		in = (crlf - b) + 2;
		if(n <= 0 || in + n > len)
			break;
		memmove(b + out, b + in, n);
		out += n;
		in += n + 2;
	}
	b[out] = 0;
	return out;
}

// one request (HTTP/1.0: the server closes the connection at the end).
// returns the body (malloc, zero terminated) or NULL; *status = http status
static char *http_do(const char *url, const char *method, const char *headers,
	const char *body, int bodylen, int maxlen, int *outlen, int *status)
{
	char host[256], path[DLNA_URL_MAX], *req, *buf = NULL;
	int port, len = 0, cap = 0, reqlen, reqcap;
	s32 s;
	u32 last;
	char *hend, *b;

	*status = 0;
	if(outlen) *outlen = 0;
	if(!parse_url(url, host, sizeof(host), &port, path, sizeof(path)))
		return NULL;

	reqcap = 2048 + (int)strlen(path) + (headers ? (int)strlen(headers) : 0);
	req = (char *)malloc(reqcap);
	if(!req)
		return NULL;
	reqlen = snprintf(req, reqcap,
		"%s %s HTTP/1.0\r\n"
		"Host: %s:%d\r\n"
		"User-Agent: WiiMC UPnP/1.0 DLNADOC/1.50\r\n"
		"Connection: close\r\n"
		"%s"
		"Content-Length: %d\r\n"
		"\r\n",
		method, path, host, port, headers ? headers : "", body ? bodylen : 0);
	// reqlen goes straight to send_all(): snprintf returns the length it would
	// have written, so clamp it to what actually fits in the buffer
	if(reqlen < 0 || reqlen >= reqcap)
		reqlen = reqcap - 1;

	s = tcp_connect(host, port);
	if(s < 0)
	{
		free(req);
		return NULL;
	}

	if(!send_all(s, req, reqlen) || (body && !send_all(s, body, bodylen)))
	{
		free(req);
		net_close(s);
		return NULL;
	}
	free(req);

	last = now_ms();
	while(1)
	{
		s32 r;
		if(cap - len < 16384 + 1)
		{
			int ncap = cap ? cap * 2 : 65536;
			char *nb;
			if(ncap > maxlen + 65536) ncap = maxlen + 65536;
			if(ncap - len < 2)
				break; // too big: keep what we have
			nb = (char *)realloc(buf, ncap);
			if(!nb)
				break;
			buf = nb;
			cap = ncap;
		}
		r = net_recv(s, buf + len, (cap - len - 1) > 16384 ? 16384 : (cap - len - 1), 0);
		if(r > 0)
		{
			len += r;
			last = now_ms();
			continue;
		}
		if(r == 0)
			break; // server closed: done
		if(r == -EAGAIN && now_ms() - last < DLNA_IDLE_MS && !NetCancel_Now())
		{
			usleep(2000);
			continue;
		}
		break;
	}
	net_close(s);

	if(!buf)
		return NULL;
	buf[len] = 0;

	if(sscanf(buf, "HTTP/%*d.%*d %d", status) != 1)
	{
		free(buf);
		return NULL;
	}
	hend = strstr(buf, "\r\n\r\n");
	if(!hend)
	{
		free(buf);
		return NULL;
	}
	*hend = 0;
	b = hend + 4;
	len -= (b - buf);

	{
		bool chunked = false;
		char *h;
		for(h = buf; *h; h++) *h = tolower((unsigned char)*h);
		chunked = strstr(buf, "transfer-encoding: chunked") != NULL;
		memmove(buf, b, len + 1);
		if(chunked)
			len = dechunk(buf, len);
	}
	if(outlen) *outlen = len;
	return buf;
}

/****************************************************************************
 * SSDP discovery and server description
 ***************************************************************************/

static int ssdp_search(char locs[][DLNA_URL_MAX], int max)
{
	static const char *targets[] = {
		"urn:schemas-upnp-org:device:MediaServer:1",
		"urn:schemas-upnp-org:service:ContentDirectory:1",
	};
	struct sockaddr_in dst, src;
	char msg[512], buf[2048];
	int count = 0, round, t, i, answers = 0;
	u32 dests[3], t0;
	s32 s, flags;
	u32 one = 1;
	u32 myip = net_gethostip();

	// protocol 0 (IPPROTO_IP), as every other socket of WiiMC+: Dolphin refuses
	// IPPROTO_UDP (-123) and the search was never sent there (fix307)
	s = net_socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
	if(s < 0)
	{
		printf("dlna: no UDP socket for the search (%d)\n", s);
		return 0;
	}

	// IOS wants the address 8 bytes long (sin_len 8, and 8 as its length):
	// libogc's net_bind and net_connect force it, net_sendto passes on the
	// length it is given, and sizeof(struct sockaddr_in) is 16 there: every
	// M-SEARCH failed with -22 (EINVAL) on the Wii, only the try of x.y.z.1
	// found the server. Dolphin does not check it (fix314, fix316)
	memset(&src, 0, sizeof(src));
	src.sin_len = sizeof(src);
	src.sin_family = AF_INET;
	src.sin_port = 0;
	src.sin_addr.s_addr = INADDR_ANY;
	net_bind(s, (struct sockaddr *)&src, sizeof(src));
	net_setsockopt(s, SOL_SOCKET, SO_BROADCAST, &one, sizeof(one));
	flags = net_fcntl(s, F_GETFL, 0);
	if(flags >= 0) net_fcntl(s, F_SETFL, flags | 4);

	dests[0] = inet_addr("239.255.255.250");          // the UPnP multicast group
	dests[1] = 0xFFFFFFFF;                             // broadcast
	dests[2] = (myip & htonl(0xFFFFFF00)) | htonl(1);  // the router (x.y.z.1), often the server

	t0 = now_ms();
	for(round = 0; round < 2; round++)
	{
		for(i = 0; i < 3; i++)
		{
			for(t = 0; t < 2; t++)
			{
				int n = snprintf(msg, sizeof(msg),
					"M-SEARCH * HTTP/1.1\r\n"
					"HOST: 239.255.255.250:1900\r\n"
					"MAN: \"ssdp:discover\"\r\n"
					"MX: 2\r\n"
					"ST: %s\r\n"
					"USER-AGENT: WiiMC UPnP/1.0 DLNADOC/1.50\r\n"
					"\r\n", targets[t]);
				if(n >= (int)sizeof(msg)) n = sizeof(msg) - 1;
				memset(&dst, 0, sizeof(dst));
				dst.sin_len = 8;
				dst.sin_family = AF_INET;
				dst.sin_port = htons(1900);
				dst.sin_addr.s_addr = dests[i];
				{
					s32 sr = net_sendto(s, msg, n, 0, (struct sockaddr *)&dst, 8);
					if(round == 0 && t == 0)
						printf("dlna: M-SEARCH to %s: %d\n", inet_ntoa(dst.sin_addr), sr);
				}
			}
		}

		// answers (unicast to our port)
		while(now_ms() - t0 < (u32)(round == 0 ? DLNA_SEARCH_MS / 3 : DLNA_SEARCH_MS) && !NetCancel_Now())
		{
			s32 r = net_recvfrom(s, buf, sizeof(buf) - 1, 0, NULL, NULL);
			char *loc;
			if(r <= 0)
			{
				usleep(10000);
				continue;
			}
			buf[r] = 0;
			answers++;
			for(loc = buf; *loc; loc++)
			{
				if(strncasecmp(loc, "\nLOCATION:", 10) == 0)
					break;
			}
			if(!*loc)
				continue;
			loc += 10;
			while(*loc == ' ' || *loc == '\t') loc++;
			{
				char l[DLNA_URL_MAX];
				int k = 0;
				while(loc[k] && loc[k] != '\r' && loc[k] != '\n' && k < DLNA_URL_MAX - 1)
				{
					l[k] = loc[k];
					k++;
				}
				l[k] = 0;
				for(i = 0; i < count; i++)
					if(strcmp(locs[i], l) == 0)
						break;
				if(i == count && count < max && strncasecmp(l, "http://", 7) == 0)
				{
					strcpy(locs[count++], l);
					printf("dlna: found %s\n", l);
				}
			}
		}
	}
	// nobody answered: multicast/broadcast may not get through (some WiFi
	// access points drop them). UPnP servers also answer an M-SEARCH sent
	// straight to them, so ask every address of our network (x.y.z.1-254)
	if(count == 0 && myip != 0 && !NetCancel_Now())
	{
		u32 net = myip & htonl(0xFFFFFF00);
		int h;
		printf("dlna: no answer, asking every address of the network\n");
		for(h = 1; h < 255; h++)
		{
			u32 ip = net | htonl(h);
			int n;
			if(ip == myip)
				continue;
			n = snprintf(msg, sizeof(msg),
				"M-SEARCH * HTTP/1.1\r\n"
				"HOST: %s:1900\r\n"
				"MAN: \"ssdp:discover\"\r\n"
				"MX: 1\r\n"
				"ST: %s\r\n"
				"USER-AGENT: WiiMC UPnP/1.0 DLNADOC/1.50\r\n"
				"\r\n", inet_ntoa(*(struct in_addr *)&ip), targets[0]);
			if(n >= (int)sizeof(msg)) n = sizeof(msg) - 1;
			memset(&dst, 0, sizeof(dst));
			dst.sin_len = 8; // as above (fix316)
			dst.sin_family = AF_INET;
			dst.sin_port = htons(1900);
			dst.sin_addr.s_addr = ip;
			net_sendto(s, msg, n, 0, (struct sockaddr *)&dst, 8);
			if((h & 15) == 0)
				usleep(5000); // don't flood the WiFi
		}
		t0 = now_ms();
		while(now_ms() - t0 < 2500 && !NetCancel_Now())
		{
			s32 r = net_recvfrom(s, buf, sizeof(buf) - 1, 0, NULL, NULL);
			char *loc;
			if(r <= 0)
			{
				usleep(10000);
				continue;
			}
			buf[r] = 0;
			answers++;
			for(loc = buf; *loc; loc++)
				if(strncasecmp(loc, "\nLOCATION:", 10) == 0)
					break;
			if(!*loc)
				continue;
			loc += 10;
			while(*loc == ' ' || *loc == '\t') loc++;
			{
				char l[DLNA_URL_MAX];
				int k = 0;
				while(loc[k] && loc[k] != '\r' && loc[k] != '\n' && k < DLNA_URL_MAX - 1)
				{
					l[k] = loc[k];
					k++;
				}
				l[k] = 0;
				for(i = 0; i < count; i++)
					if(strcmp(locs[i], l) == 0)
						break;
				if(i == count && count < max && strncasecmp(l, "http://", 7) == 0)
				{
					strcpy(locs[count++], l);
					printf("dlna: found %s\n", l);
				}
			}
		}
	}

	net_close(s);
	printf("dlna: %d answers, %d servers (my ip %s)\n", answers, count, inet_ntoa(*(struct in_addr *)&myip));
	return count;
}

static dlna_node *node_new(const char *name, const char *id, bool dir)
{
	dlna_node *n = (dlna_node *)calloc(1, sizeof(dlna_node));
	if(!n) return NULL;
	n->name = str_dup(name);
	n->id = str_dup(id);
	n->dir = dir;
	return n;
}

static void node_free_children(dlna_node *n);

static void node_free(dlna_node *n)
{
	if(!n) return;
	node_free_children(n);
	free(n->name);
	free(n->id);
	free(n->url);
	free(n->sub_url);
	if(n->owns_srv)
		free(n->srv);
	free(n);
}

static void node_free_children(dlna_node *n)
{
	dlna_node *c = n->children, *next;
	while(c)
	{
		next = c->next;
		node_free(c);
		c = next;
	}
	n->children = NULL;
	n->listed = false;
}

static dlna_node *child_named(dlna_node *parent, const char *name)
{
	dlna_node *c;
	for(c = parent->children; c; c = c->next)
		if(strcmp(c->name, name) == 0)
			return c;
	return NULL;
}

// a name that is valid in a path and unique in the folder
static void unique_name(dlna_node *parent, const char *title, const char *ext, char *out, int len)
{
	char base[NAME_MAX + 1];
	int i, n;

	snprintf(base, sizeof(base) - 8, "%s", title[0] ? title : "(no name)");
	for(i = 0; base[i]; i++)
		if(base[i] == '/' || base[i] == '\\' || base[i] == ':')
			base[i] = '-';
	trim(base);
	// the title may already end with the extension
	n = strlen(base);
	if(ext[0] && n > (int)strlen(ext) + 1 && base[n - strlen(ext) - 1] == '.' &&
		strcasecmp(base + n - strlen(ext), ext) == 0)
		base[n - strlen(ext) - 1] = 0;

	if(ext[0]) snprintf(out, len, "%s.%s", base, ext);
	else snprintf(out, len, "%s", base);

	for(i = 2; child_named(parent, out) && i < 1000; i++)
	{
		if(ext[0]) snprintf(out, len, "%s (%d).%s", base, i, ext);
		else snprintf(out, len, "%s (%d)", base, i);
	}
}

static void append_child(dlna_node *parent, dlna_node *c)
{
	dlna_node **p = &parent->children;
	while(*p) p = &(*p)->next;
	*p = c;
}

// reads a server's description: name and ContentDirectory control address
static dlna_node *load_server(const char *location)
{
	int status, len;
	char *xmltext = http_do(location, "GET", NULL, NULL, 0, 256*1024, &len, &status);
	mxml_node_t *xml, *n, *svc;
	dlna_server *srv;
	dlna_node *node;
	char base[DLNA_URL_MAX], name[NAME_MAX + 1];

	if(!xmltext || status != 200)
	{
		printf("dlna: no description from %s (%d)\n", location, status);
		free(xmltext);
		return NULL;
	}
	xml_sanitize(xmltext);
	xml_strip_ctrl_refs(xmltext);
	xml = mxmlLoadString(NULL, xmltext, MXML_OPAQUE_CALLBACK);
	free(xmltext);
	if(!xml)
		return NULL;

	srv = (dlna_server *)calloc(1, sizeof(dlna_server));
	if(!srv)
	{
		mxmlDelete(xml);
		return NULL;
	}
	snprintf(srv->location, sizeof(srv->location), "%s", location);

	snprintf(base, sizeof(base), "%s", location);
	n = find_local(xml, "URLBase");
	if(n && node_text(n)[0])
	{
		snprintf(base, sizeof(base), "%s", node_text(n));
		trim(base);
	}

	snprintf(name, sizeof(name), "%s", node_text(find_local(xml, "friendlyName")));
	trim(name);

	for(svc = find_local(xml, "service"); svc; svc = mxmlWalkNext(svc, xml, MXML_NO_DESCEND))
	{
		char type[128], ctl[DLNA_URL_MAX];
		if(mxmlGetType(svc) != MXML_ELEMENT || strcmp(local_name(mxmlGetElement(svc)), "service") != 0)
			continue;
		snprintf(type, sizeof(type), "%s", node_text(child_local(svc, "serviceType")));
		trim(type);
		if(!strstr(type, ":service:ContentDirectory:"))
			continue;
		snprintf(ctl, sizeof(ctl), "%s", node_text(child_local(svc, "controlURL")));
		trim(ctl);
		snprintf(srv->service, sizeof(srv->service), "%s", type);
		url_resolve(base, ctl, srv->control, sizeof(srv->control));
		break;
	}
	// services of embedded devices are deeper in the tree
	if(!srv->control[0])
	{
		mxml_node_t *t;
		for(t = find_local(xml, "serviceType"); t; t = mxmlWalkNext(t, xml, MXML_DESCEND))
		{
			if(mxmlGetType(t) != MXML_ELEMENT || strcmp(local_name(mxmlGetElement(t)), "serviceType") != 0)
				continue;
			if(strstr(node_text(t), ":service:ContentDirectory:"))
			{
				mxml_node_t *ctl = child_local(mxmlGetParent(t), "controlURL");
				char c[DLNA_URL_MAX];
				snprintf(srv->service, sizeof(srv->service), "%s", node_text(t));
				trim(srv->service);
				snprintf(c, sizeof(c), "%s", node_text(ctl));
				trim(c);
				url_resolve(base, c, srv->control, sizeof(srv->control));
				break;
			}
		}
	}
	mxmlDelete(xml);

	if(!srv->control[0])
	{
		printf("dlna: %s has no ContentDirectory\n", location);
		free(srv);
		return NULL;
	}

	{
		char uname[NAME_MAX + 1];
		unique_name(&root, name[0] ? name : "Media server", "", uname, sizeof(uname));
		node = node_new(uname, "0", true);
	}
	if(!node)
	{
		free(srv);
		return NULL;
	}
	node->srv = srv;
	node->owns_srv = true;
	printf("dlna: server \"%s\" control %s\n", node->name, srv->control);
	return node;
}

// finds the servers; the ones already known are kept (with what was listed)
static void discover(void)
{
	static char locs[16][DLNA_URL_MAX];
	int n = ssdp_search(locs, 16), i;

	for(i = 0; i < n && !NetCancel_Now(); i++)
	{
		dlna_node *c;
		for(c = root.children; c; c = c->next)
			if(c->srv && strcmp(c->srv->location, locs[i]) == 0)
				break;
		if(c)
			continue;
		c = load_server(locs[i]);
		if(c)
			append_child(&root, c);
	}

	// no answer (multicast blocked by the WiFi or the server only answers
	// on the LAN side): ask the router's own DLNA server (minidlna) directly
	if(!root.children && !NetCancel_Now())
	{
		u32 gw = (net_gethostip() & htonl(0xFFFFFF00)) | htonl(1);
		char loc[64];
		dlna_node *c;
		snprintf(loc, sizeof(loc), "http://%s:8200/rootDesc.xml", inet_ntoa(*(struct in_addr *)&gw));
		printf("dlna: trying %s\n", loc);
		c = load_server(loc);
		if(c)
			append_child(&root, c);
	}
	root.listed = true;
	HeapCheck("dlna discover");
}

int DLNAServerCount(void)
{
	int n = 0;
	dlna_node *c;
	for(c = root.children; c; c = c->next)
		n++;
	return n;
}

/****************************************************************************
 * ContentDirectory Browse
 ***************************************************************************/

static const char *mime_ext(const char *mime)
{
	static const struct { const char *mime, *ext; } map[] = {
		{ "video/mp4", "mp4" }, { "video/x-matroska", "mkv" }, { "video/x-mkv", "mkv" },
		{ "video/avi", "avi" }, { "video/x-msvideo", "avi" }, { "video/divx", "avi" },
		{ "video/mpeg", "mpg" }, { "video/mp2t", "ts" }, { "video/vnd.dlna.mpeg-tts", "ts" },
		{ "video/quicktime", "mov" }, { "video/x-ms-wmv", "wmv" }, { "video/x-ms-asf", "asf" },
		{ "video/x-flv", "flv" }, { "video/webm", "webm" }, { "video/3gpp", "3gp" },
		{ "video/ogg", "ogv" },
		{ "audio/mpeg", "mp3" }, { "audio/mp4", "m4a" }, { "audio/x-m4a", "m4a" },
		{ "audio/flac", "flac" }, { "audio/x-flac", "flac" }, { "audio/wav", "wav" },
		{ "audio/x-wav", "wav" }, { "audio/L16", "wav" }, { "audio/ogg", "ogg" },
		{ "audio/x-ms-wma", "wma" }, { "audio/aac", "aac" }, { "audio/x-aac", "aac" },
		{ "image/jpeg", "jpg" }, { "image/png", "png" }, { "image/gif", "gif" },
		{ "image/bmp", "bmp" },
		{ NULL, NULL }
	};
	int i;
	for(i = 0; map[i].mime; i++)
		if(strncasecmp(mime, map[i].mime, strlen(map[i].mime)) == 0)
			return map[i].ext;
	return "";
}

// subtitles given with a video (fix501): a <res> of a subtitle type
// (minidlna: "http-get:*:text/srt:*") or <sec:CaptionInfoEx sec:type="srt">
// (Samsung's way, used by many servers). The kind, or NULL if not subtitles
static const char *sub_kind(const char *type)
{
	static const struct { const char *t; const char *ext; } map[] = {
		{ "text/srt", "srt" }, { "application/x-subrip", "srt" }, { "text/x-subrip", "srt" },
		{ "text/vtt", "vtt" }, { "text/x-ssa", "ssa" }, { "text/ssa", "ssa" },
		{ "text/x-ass", "ass" }, { "text/ass", "ass" }, { "application/x-ass", "ass" },
		{ "smi/caption", "smi" }, { "text/smi", "smi" }, { "application/smil", "smi" },
		{ "srt", "srt" }, { "vtt", "vtt" }, { "ass", "ass" }, { "ssa", "ssa" }, { "smi", "smi" },
		{ NULL, NULL }
	};
	int i;
	for(i = 0; map[i].t; i++)
		if(strncasecmp(type, map[i].t, strlen(map[i].t)) == 0 &&
		   (type[strlen(map[i].t)] == 0 || type[strlen(map[i].t)] == ':' || type[strlen(map[i].t)] == ';'))
			return map[i].ext;
	return NULL;
}

// the mime type of a protocolInfo ("http-get:*:text/srt:*" -> "text/srt:*")
static const char *pi_mime(const char *pi)
{
	const char *m = pi ? strchr(pi, ':') : NULL;
	if(m) m = strchr(m + 1, ':');
	return m ? m + 1 : "";
}

// extension for an item: from the file address, else from the mime type
static void item_ext(const char *url, const char *protocolinfo, char *ext, int len)
{
	char path[DLNA_URL_MAX];
	char *q, *slash, *dot;
	int i;

	ext[0] = 0;
	snprintf(path, sizeof(path), "%s", url);
	q = strpbrk(path, "?#");
	if(q) *q = 0;
	slash = strrchr(path, '/');
	dot = strrchr(slash ? slash : path, '.');
	if(dot && strlen(dot + 1) >= 2 && strlen(dot + 1) <= 4)
	{
		for(i = 1; dot[i]; i++)
			if(!isalnum((unsigned char)dot[i]))
				break;
		if(!dot[i])
		{
			snprintf(ext, len, "%s", dot + 1);
			for(i = 0; ext[i]; i++) ext[i] = tolower((unsigned char)ext[i]);
			return;
		}
	}
	// "http-get:*:video/mp4:DLNA.ORG_PN=..."
	{
		const char *m = strchr(protocolinfo, ':');
		if(m) m = strchr(m + 1, ':');
		if(m)
			snprintf(ext, len, "%s", mime_ext(m + 1));
	}
}

static time_t parse_date(const char *d)
{
	struct tm tm;
	memset(&tm, 0, sizeof(tm));
	if(sscanf(d, "%d-%d-%d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday) != 3)
		return 0;
	sscanf(d + 10, "T%d:%d:%d", &tm.tm_hour, &tm.tm_min, &tm.tm_sec);
	tm.tm_year -= 1900;
	tm.tm_mon -= 1;
	return mktime(&tm);
}

// adds the containers and items of one DIDL-Lite document; returns how many
static int add_didl(dlna_node *parent, const char *didlorig)
{
	char *didltext = str_dup(didlorig);
	mxml_node_t *xml, *didl, *n;
	int added = 0;

	if(!didltext)
		return 0;
	xml_sanitize(didltext);
	xml_strip_ctrl_refs(didltext);
	xml = mxmlLoadString(NULL, didltext, MXML_OPAQUE_CALLBACK);

	if(!xml)
	{
		DLOG("!! DIDL-Lite not readable (%d bytes), start: %.1500s", (int)strlen(didltext), didltext);
		free(didltext);
		return 0;
	}
	didl = find_local(xml, "DIDL-Lite");
	if(!didl)
		didl = xml;

	for(n = mxmlGetFirstChild(didl); n; n = mxmlGetNextSibling(n))
	{
		const char *el, *id;
		char title[NAME_MAX + 1], name[NAME_MAX + 1], trackinfo[16];
		dlna_node *c;

		if(mxmlGetType(n) != MXML_ELEMENT)
			continue;
		el = local_name(mxmlGetElement(n));
		id = mxmlElementGetAttr(n, "id");
		if(!id)
		{
			DLOG("!! <%s> without id skipped", el);
			continue;
		}

		snprintf(title, sizeof(title), "%s", node_text(child_local(n, "title")));
		trim(title);

		if(strcmp(el, "container") == 0)
		{
			unique_name(parent, title, "", name, sizeof(name));
			c = node_new(name, id, true);
		}
		else if(strcmp(el, "item") == 0)
		{
			mxml_node_t *res, *pick = NULL;
			char ext[8], url[DLNA_URL_MAX];

			const char *subUrl = NULL, *subExt = NULL;
			for(res = mxmlGetFirstChild(n); res; res = mxmlGetNextSibling(res))
			{
				const char *pi, *rn, *k;
				if(mxmlGetType(res) != MXML_ELEMENT)
					continue;
				rn = local_name(mxmlGetElement(res));
				if(strcmp(rn, "CaptionInfoEx") == 0 || strcmp(rn, "CaptionInfo") == 0)
				{
					const char *t = mxmlElementGetAttr(res, "sec:type");
					if(!t) t = mxmlElementGetAttr(res, "type");
					k = sub_kind(t ? t : "srt");
					if(k && !subUrl && strncasecmp(skip_ws(node_text(res)), "http://", 7) == 0)
					{
						subUrl = skip_ws(node_text(res));
						subExt = k;
					}
					continue;
				}
				if(strcmp(rn, "res") != 0)
					continue;
				pi = mxmlElementGetAttr(res, "protocolInfo");
				if(pi && strncasecmp(pi, "http-get", 8) != 0)
					continue;
				k = pi ? sub_kind(pi_mime(pi)) : NULL;
				if(k)
				{
					if(!subUrl && strncasecmp(skip_ws(node_text(res)), "http://", 7) == 0)
					{
						subUrl = skip_ws(node_text(res));
						subExt = k;
					}
					continue;
				}
				if(!pick)
					pick = res; // the first one is the original file
			}
			if(!pick)
			{
				DLOG("!! item %s \"%s\": no http resource, skipped", id, title);
				continue;
			}
			snprintf(url, sizeof(url), "%s", node_text(pick));
			trim(url);
			if(strncasecmp(url, "http://", 7) != 0)
			{
				DLOG("!! item %s \"%s\": address \"%s\" not http, skipped", id, title, url);
				continue;
			}
			{
				const char *pi = mxmlElementGetAttr(pick, "protocolInfo");
				item_ext(url, pi ? pi : "", ext, sizeof(ext));
			}
			unique_name(parent, title, ext, name, sizeof(name));
			c = node_new(name, id, false);
			if(c)
			{
				const char *sz = mxmlElementGetAttr(pick, "size");
				c->url = str_dup(url);
				if(subUrl)
				{
					char su[DLNA_URL_MAX];
					snprintf(su, sizeof(su), "%s", subUrl);
					trim(su);
					c->sub_url = str_dup(su);
					snprintf(c->sub_ext, sizeof(c->sub_ext), "%s", subExt);
				}
				c->size = sz ? strtoull(sz, NULL, 10) : 0;
				c->mtime = parse_date(node_text(child_local(n, "date")));
				c->track = atoi(node_text(child_local(n, "originalTrackNumber")));
				if(c->track < 0)
					c->track = 0;
			}
		}
		else
		{
			DLOG("!! <%s> %s skipped", el, id);
			continue;
		}

		if(!c)
			break;
		DLOG("%s %-12s \"%s\" -> \"%s\"%s%s%s%s%s", c->dir ? "[D]" : "   ", id, title, c->name,
			c->url ? " " : "", c->url ? c->url : "",
			c->track ? (snprintf(trackinfo, sizeof(trackinfo), " track %d", c->track), trackinfo) : "",
			c->sub_url ? " subtitles " : "", c->sub_url ? c->sub_url : "");
		c->srv = parent->srv;
		append_child(parent, c);
		added++;
	}
	mxmlDelete(xml);
	free(didltext);
	return added;
}

// lists a folder of a server (always asks the server again)
static bool browse(dlna_node *dir)
{
	dlna_server *srv = dir->srv;
	char *body, id[512], hdr[256];
	int start = 0, total = -1, got = 0;
	bool answered = false; // fix299: no answer at all = error, not an empty folder

	if(!srv)
		return false;

	LWP_MutexLock(browse_lock);
	node_free_children(dir);
	xml_escape(dir->id, id, sizeof(id));
	snprintf(hdr, sizeof(hdr),
		"Content-Type: text/xml; charset=\"utf-8\"\r\n"
		"SOAPACTION: \"%s#Browse\"\r\n", srv->service);

	body = (char *)malloc(2048);
	if(!body)
	{
		LWP_MutexUnlock(browse_lock);
		return false;
	}

	{
		char what[600];
		snprintf(what, sizeof(what), "Browse \"%s\" (id %s) on %s", dir->name, dir->id, srv->control);
		dlog_open(what);
	}

	while(got < DLNA_MAX_ENTRIES && !NetCancel_Now())
	{
		int status, len, returned = 0;
		char *resp;
		mxml_node_t *xml, *n;

		len = snprintf(body, 2048,
			"<?xml version=\"1.0\" encoding=\"utf-8\"?>"
			"<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
			"s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">"
			"<s:Body><u:Browse xmlns:u=\"%s\">"
			"<ObjectID>%s</ObjectID>"
			"<BrowseFlag>BrowseDirectChildren</BrowseFlag>"
			"<Filter>*</Filter>"
			"<StartingIndex>%d</StartingIndex>"
			"<RequestedCount>%d</RequestedCount>"
			"<SortCriteria></SortCriteria>"
			"</u:Browse></s:Body></s:Envelope>",
			srv->service, id, start, DLNA_PAGE);

		resp = http_do(srv->control, "POST", hdr, body, len, DLNA_MAX_RESPONSE, &len, &status);
		if(!resp || status != 200)
		{
			printf("dlna: Browse %s failed (%d)\n", dir->id, status);
			DLOG("!! request from %d failed: http status %d%s %.500s", start, status, resp ? ", answer:" : "", resp ? resp : "");
			free(resp);
			break;
		}

		answered = true;
		xml_sanitize(resp);
		xml_strip_ctrl_refs(resp);
		xml = mxmlLoadString(NULL, resp, MXML_OPAQUE_CALLBACK);
		if(!xml)
		{
			DLOG("!! SOAP answer not readable (%d bytes), start: %.1500s", len, resp);
			free(resp);
			break;
		}
		free(resp);

		n = find_local(xml, "Result");
		if(n && node_text(n)[0])
			add_didl(dir, node_text(n));
		n = find_local(xml, "NumberReturned");
		if(n) returned = atoi(node_text(n));
		n = find_local(xml, "TotalMatches");
		if(n) total = atoi(node_text(n));
		mxmlDelete(xml);
		DLOG("-- from %d: returned %d, total %d", start, returned, total);

		if(returned <= 0)
			break;
		start += returned;
		got += returned;
		if(total >= 0 && start >= total)
			break;
	}
	free(body);
	dir->listed = !NetCancel_Now(); // stopped with B: a part only, list it again next time
	{
		int k = 0;
		dlna_node *c;
		for(c = dir->children; c; c = c->next) k++;
		DLOG("== %d entries kept", k);
	}
	dlog_close();
	HeapCheck("dlna browse");
	LWP_MutexUnlock(browse_lock);
	return answered;
}

/****************************************************************************
 * paths
 ***************************************************************************/

// "dlna:/server/folder/file" -> node (lists folders on the way when needed)
static dlna_node *resolve(const char *path)
{
	char p[DLNA_PATH_MAX], *part, *save;
	dlna_node *n = &root;
	const char *colon = strchr(path, ':');

	snprintf(p, sizeof(p), "%s", colon ? colon + 1 : path);

	for(part = strtok_r(p, "/", &save); part; part = strtok_r(NULL, "/", &save))
	{
		dlna_node *c;
		if(!n->dir)
			return NULL;
		c = child_named(n, part);
		if(!c && !n->listed)
		{
			if(n == &root) discover();
			else browse(n);
			c = child_named(n, part);
		}
		if(!c)
			return NULL;
		n = c;
	}
	return n;
}

/****************************************************************************
 * device
 ***************************************************************************/

static inline void lock(void)   { LWP_MutexLock(dlna_lock); }
static inline void unlock(void) { LWP_MutexUnlock(dlna_lock); }

/****************************************************************************
 * Folder Memory (fix322): background reading of folders
 ***************************************************************************/

static lwp_t refresh_thread = LWP_THREAD_NULL;
static u8 refresh_stack[64*1024] ATTRIBUTE_ALIGN(32);
static char refresh_req[DLNA_PATH_MAX];   // a folder just opened from memory
static char shown_path[DLNA_PATH_MAX];    // the folder the menu shows
static u32 shown_at = 0, last_check = 0;  // ms
static volatile int list_changes = 0;

// "dlna:/server/folder" -> node, without reading anything (lock held)
static dlna_node *lookup(const char *path)
{
	char p[DLNA_PATH_MAX], *part, *save;
	dlna_node *n = &root;
	const char *colon = strchr(path, ':');

	snprintf(p, sizeof(p), "%s", colon ? colon + 1 : path);
	for(part = strtok_r(p, "/", &save); part && n; part = strtok_r(NULL, "/", &save))
		n = n->dir ? child_named(n, part) : NULL;
	return n;
}

static void ask_refresh(const char *path) // lock held
{
	snprintf(refresh_req, sizeof(refresh_req), "%s", path);
}

static bool same_children(dlna_node *a, dlna_node *b)
{
	dlna_node *x = a->children, *y = b->children;
	for(; x && y; x = x->next, y = y->next)
		if(x->dir != y->dir || x->size != y->size || strcmp(x->name, y->name) != 0)
			return false;
	return !x && !y;
}

// reads the folder again into a copy, then, if it changed, puts the new
// list in place (the subfolders already listed keep their lists)
static void refresh_folder(const char *path)
{
	dlna_node tmp, *n;
	bool ok, changed = false;

	memset(&tmp, 0, sizeof(tmp));
	lock();
	n = lookup(path);
	if(!n || !n->dir || n == &root || !n->srv || !n->listed)
	{
		unlock();
		return;
	}
	tmp.dir = true;
	tmp.srv = n->srv; // servers are never freed
	tmp.id = str_dup(n->id);
	tmp.name = str_dup(n->name);
	unlock();

	ok = browse(&tmp) && tmp.listed;

	lock();
	n = lookup(path);
	if(ok && n && n->dir && n->srv == tmp.srv && strcmp(n->id, tmp.id) == 0 && !same_children(n, &tmp))
	{
		dlna_node *c, *old;
		for(c = tmp.children; c; c = c->next)
		{
			old = child_named(n, c->name);
			if(old && old->dir && c->dir && strcmp(old->id, c->id) == 0)
			{
				c->children = old->children;
				c->listed = old->listed;
				old->children = NULL;
			}
		}
		node_free_children(n);
		n->children = tmp.children;
		n->listed = true;
		tmp.children = NULL;
		changed = true;
		list_changes++;
	}
	unlock();
	printf("dlna: %s read again in the background: %s\n", path,
		!ok ? "no answer, the list in memory stays" : changed ? "changed" : "unchanged");
	node_free_children(&tmp);
	free(tmp.id);
	free(tmp.name);
}

static void *refresh_loop(void *arg)
{
	char p[DLNA_PATH_MAX];
	while(1)
	{
		usleep(200000);
		if(!DLNAFolderMemoryOn())
			continue;
		p[0] = 0;
		lock();
		u32 now = now_ms();
		if(refresh_req[0])
		{
			snprintf(p, sizeof(p), "%s", refresh_req);
			refresh_req[0] = 0;
		}
		else if(shown_path[0] && now - shown_at < 2000 && now - last_check >= DLNA_RECHECK_MS)
			snprintf(p, sizeof(p), "%s", shown_path);
		if(p[0])
			last_check = now;
		unlock();
		if(p[0])
			refresh_folder(p);
	}
	return NULL;
}

// called by the menu thread at every turn of its loop: it must never wait.
// The lock can be held for a long time by a thread listing a folder on the
// server (diropen and stat list under the lock, and wait for a background
// read of a big folder): the menu stopped taking A while the list and the
// arrows went on (user 25/11, DLNA > Musica and an album). Busy: next turn
void DLNAKeepFresh(const char *path)
{
	static u32 busySince = 0;
	if(!mounted || !path)
		return;
	if(LWP_MutexTryLock(dlna_lock) != 0)
	{
		if(busySince == 0)
		{
			busySince = now_ms() | 1;
			printf("dlna: busy with a request to the server, the menu does not wait for it\n");
		}
		return;
	}
	if(busySince)
	{
		printf("dlna: free again after %u ms\n", (unsigned)(now_ms() - busySince));
		busySince = 0;
	}
	if(strcmp(shown_path, path) != 0)
	{
		snprintf(shown_path, sizeof(shown_path), "%s", path);
		last_check = now_ms(); // just opened: read in the background already
	}
	shown_at = now_ms();
	unlock();
}

int DLNAListChanges(void)
{
	return list_changes;
}

static void node_stat(dlna_node *n, struct stat *st)
{
	memset(st, 0, sizeof(*st));
	st->st_mode = n->dir ? (S_IFDIR | 0555) : (S_IFREG | 0444);
	st->st_nlink = 1;
	st->st_size = n->size;
	st->st_mtime = n->mtime;
	st->st_blksize = 4096;
	st->st_blocks = (n->size + 511) / 512;
}

static int __dlna_stat(struct _reent *r, const char *file, struct stat *st)
{
	dlna_node *n;
	lock();
	n = resolve(file);
	if(!n)
	{
		unlock();
		r->_errno = ENOENT;
		return -1;
	}
	node_stat(n, st);
	unlock();
	return 0;
}

static DIR_ITER *__dlna_diropen(struct _reent *r, DIR_ITER *dirState, const char *path)
{
	dlna_dirstate *d = (dlna_dirstate *)dirState->dirStruct;
	dlna_node *n, *c;
	int count = 0, i = 0;

	memset(d, 0, sizeof(*d));
	lock();
	n = resolve(path);
	if(!n || !n->dir)
	{
		unlock();
		r->_errno = n ? ENOTDIR : ENOENT;
		return NULL;
	}
	// opening a folder lists it again (the server may have new files).
	// Folder Memory (fix322): a folder already listed is shown as it is, and
	// read again in the background; the server list is kept
	if(DLNAFolderMemoryOn() && n->listed && (n != &root || root.children))
	{
		printf("dlna: %s from memory\n", path);
		if(n != &root)
			ask_refresh(path);
	}
	else if(n == &root) discover();
	else if(!browse(n))
	{
		// the server did not answer (off, cable out, stopped with B): an
		// error, so the menu says so instead of showing an empty folder (fix299)
		extern void SaveDebugLog(const char *reason, const char *file);
		unlock();
		if(!NetCancel_Now())
			SaveDebugLog("DLNA: the server did not answer", path);
		r->_errno = ETIMEDOUT;
		return NULL;
	}

	for(c = n->children; c; c = c->next)
		count++;
	if(count > 0)
	{
		d->entries = (dlna_entry *)malloc(count * sizeof(dlna_entry));
		if(!d->entries)
		{
			unlock();
			r->_errno = ENOMEM;
			return NULL;
		}
		for(c = n->children; c; c = c->next, i++)
		{
			snprintf(d->entries[i].name, sizeof(d->entries[i].name), "%s", c->name);
			d->entries[i].dir = c->dir;
			d->entries[i].size = c->size;
			d->entries[i].mtime = c->mtime;
		}
	}
	d->count = count;
	unlock();
	return dirState;
}

static int __dlna_dirreset(struct _reent *r, DIR_ITER *dirState)
{
	((dlna_dirstate *)dirState->dirStruct)->pos = 0;
	return 0;
}

static int __dlna_dirnext(struct _reent *r, DIR_ITER *dirState, char *filename, struct stat *filestat)
{
	dlna_dirstate *d = (dlna_dirstate *)dirState->dirStruct;
	dlna_entry *e;

	if(d->pos >= d->count)
	{
		r->_errno = ENOENT;
		return -1;
	}
	e = &d->entries[d->pos++];
	snprintf(filename, NAME_MAX + 1, "%s", e->name);
	if(filestat)
	{
		memset(filestat, 0, sizeof(*filestat));
		filestat->st_mode = e->dir ? (S_IFDIR | 0555) : (S_IFREG | 0444);
		filestat->st_nlink = 1;
		filestat->st_size = e->size;
		filestat->st_mtime = e->mtime;
	}
	return 0;
}

static int __dlna_dirclose(struct _reent *r, DIR_ITER *dirState)
{
	dlna_dirstate *d = (dlna_dirstate *)dirState->dirStruct;
	free(d->entries);
	memset(d, 0, sizeof(*d));
	return 0;
}

static int __dlna_open(struct _reent *r, void *fileStruct, const char *path, int flags, int mode)
{
	dlna_file *f = (dlna_file *)fileStruct;
	dlna_node *n;

	memset(f, 0, sizeof(*f));
	if((flags & O_ACCMODE) != O_RDONLY)
	{
		r->_errno = EROFS;
		return -1;
	}
	lock();
	n = resolve(path);
	if(!n || n->dir || !n->url)
	{
		unlock();
		r->_errno = n ? EISDIR : ENOENT;
		return -1;
	}
	snprintf(f->url, sizeof(f->url), "%s", n->url);
	f->size = n->size;
	unlock();

	f->ra = (u8 *)malloc(DLNA_RA_SIZE);
	if(!f->ra)
	{
		r->_errno = ENOMEM;
		return -1;
	}
	f->open = true;
	return 0;
}

static int __dlna_close(struct _reent *r, void *fd)
{
	dlna_file *f = (dlna_file *)fd;
	if(f)
	{
		free(f->ra);
		f->ra = NULL;
		f->open = false;
	}
	return 0;
}

// fills the read-ahead buffer at pos with a Range request
static int fill_ra(dlna_file *f, off_t pos)
{
	char hdr[96];
	int status, len;
	char *data;

	snprintf(hdr, sizeof(hdr), "Range: bytes=%lld-%lld\r\n",
		(long long)pos, (long long)(pos + DLNA_RA_SIZE - 1));
	data = http_do(f->url, "GET", hdr, NULL, 0, DLNA_RA_SIZE, &len, &status);
	if(!data || (status != 206 && !(status == 200 && pos == 0)))
	{
		free(data);
		return -1;
	}
	if(len > DLNA_RA_SIZE) len = DLNA_RA_SIZE;
	memcpy(f->ra, data, len);
	free(data);
	f->ra_pos = pos;
	f->ra_len = len;
	HeapCheck("dlna read");
	return len;
}

static ssize_t __dlna_read(struct _reent *r, void *fd, char *ptr, size_t len)
{
	dlna_file *f = (dlna_file *)fd;
	size_t done = 0;

	if(!f || !f->open)
	{
		r->_errno = EBADF;
		return -1;
	}
	while(done < len)
	{
		if(f->ra_len > 0 && f->pos >= f->ra_pos && f->pos < f->ra_pos + f->ra_len)
		{
			size_t off = f->pos - f->ra_pos;
			size_t n = f->ra_len - off;
			if(n > len - done) n = len - done;
			memcpy(ptr + done, f->ra + off, n);
			done += n;
			f->pos += n;
			continue;
		}
		if(f->size > 0 && f->pos >= f->size)
			break;
		{
			int got = fill_ra(f, f->pos);
			if(got < 0)
			{
				if(done > 0) break;
				r->_errno = EIO;
				return -1;
			}
			if(got == 0)
				break;
		}
	}
	return done;
}

static off_t __dlna_seek(struct _reent *r, void *fd, off_t pos, int dir)
{
	dlna_file *f = (dlna_file *)fd;
	off_t np;

	if(!f || !f->open)
	{
		r->_errno = EBADF;
		return -1;
	}
	switch(dir)
	{
		case SEEK_SET: np = pos; break;
		case SEEK_CUR: np = f->pos + pos; break;
		case SEEK_END: np = f->size + pos; break;
		default: r->_errno = EINVAL; return -1;
	}
	if(np < 0)
	{
		r->_errno = EINVAL;
		return -1;
	}
	f->pos = np;
	return np;
}

static int __dlna_fstat(struct _reent *r, void *fd, struct stat *st)
{
	dlna_file *f = (dlna_file *)fd;
	if(!f || !f->open)
	{
		r->_errno = EBADF;
		return -1;
	}
	memset(st, 0, sizeof(*st));
	st->st_mode = S_IFREG | 0444;
	st->st_nlink = 1;
	st->st_size = f->size;
	return 0;
}

static int __dlna_chdir(struct _reent *r, const char *name)
{
	struct stat st;
	if(__dlna_stat(r, name, &st) < 0)
		return -1;
	if(!S_ISDIR(st.st_mode))
	{
		r->_errno = ENOTDIR;
		return -1;
	}
	return 0;
}

bool DLNAMount(void)
{
	u32 level;

	_CPU_ISR_Disable(level);
	if(dlna_lock == LWP_MUTEX_NULL)
		LWP_MutexInit(&dlna_lock, false);
	if(browse_lock == LWP_MUTEX_NULL)
		LWP_MutexInit(&browse_lock, false);
	_CPU_ISR_Restore(level);

	if(mounted)
		return true;

	memset(&dlna_devoptab, 0, sizeof(dlna_devoptab));
	dlna_devoptab.name = "dlna";
	dlna_devoptab.structSize = sizeof(dlna_file);
	dlna_devoptab.open_r = __dlna_open;
	dlna_devoptab.close_r = __dlna_close;
	dlna_devoptab.read_r = __dlna_read;
	dlna_devoptab.seek_r = __dlna_seek;
	dlna_devoptab.fstat_r = __dlna_fstat;
	dlna_devoptab.stat_r = __dlna_stat;
	dlna_devoptab.chdir_r = __dlna_chdir;
	dlna_devoptab.dirStateSize = sizeof(dlna_dirstate);
	dlna_devoptab.diropen_r = __dlna_diropen;
	dlna_devoptab.dirreset_r = __dlna_dirreset;
	dlna_devoptab.dirnext_r = __dlna_dirnext;
	dlna_devoptab.dirclose_r = __dlna_dirclose;
	dlna_devoptab.lstat_r = __dlna_stat;

	if(AddDevice(&dlna_devoptab) < 0)
		return false;
	mounted = true;
	if(refresh_thread == LWP_THREAD_NULL)
		ThreadStart(&refresh_thread, "refresh_loop", refresh_loop, NULL, refresh_stack, sizeof(refresh_stack), 40);
	return true;
}

bool DLNAGetUrl(const char *path, char *url, int len)
{
	dlna_node *n;

	if(!mounted || strncmp(path, "dlna:", 5) != 0)
		return false;
	lock();
	n = resolve(path);
	if(!n || n->dir || !n->url)
	{
		unlock();
		return false;
	}
	snprintf(url, len, "%s", n->url);
	unlock();
	return true;
}

bool DLNAGetSubUrl(const char *path, char *url, int len, char *ext, int extlen)
{
	dlna_node *n;
	bool ok = false;

	if(!mounted || strncmp(path, "dlna:", 5) != 0)
		return false;
	lock();
	n = resolve(path);
	if(n && !n->dir && n->sub_url)
	{
		snprintf(url, len, "%s", n->sub_url);
		snprintf(ext, extlen, "%s", n->sub_ext);
		ok = true;
	}
	unlock();
	return ok;
}

int DLNAGetTrack(const char *path)
{
	dlna_node *n;
	int track = 0;

	if(!mounted || strncmp(path, "dlna:", 5) != 0)
		return 0;
	lock();
	n = resolve(path);
	if(n && !n->dir)
		track = n->track;
	unlock();
	return track;
}
