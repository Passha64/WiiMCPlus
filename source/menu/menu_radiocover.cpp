/****************************************************************************
 * WiiMC
 * menu_radiocover.cpp - the picture of the radio that is playing (fix266)
 *
 * A radio sends the song title ("Artist - Title", stream/http.c) but no
 * cover. When the title changes, a thread of its own looks the song up in
 * the iTunes catalogue (one small request, a 100x100 picture); if nothing
 * fits, it uses the station's logo from the list (tvg-logo), downloaded once
 * per station. The bytes go to the song cover (menu_songcover.cpp), which
 * the music strip already shows.
 *
 * Kept light on purpose (user's request): one lookup per song, only while a
 * radio plays, at a low priority, never in the thread that draws or plays.
 * Titles that are not "Artist - Title" (jingles, ads, codes) are not looked
 * up, and an answer whose artist does not match is not used.
 ***************************************************************************/
#include <gccore.h>
#include <ogcsys.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <unistd.h>
#include <ogc/machine/processor.h>

#include "libwiigui/gui.h"
#include "netmanager.h"   // NetUpCount
#include "menu_internal.h"
#include "wiimc.h"
#include "player.h"
#include "utils/http.h"
#include "utils/mem2_manager.h"

extern "C" {
#include "mplayer/stream/url.h"
#include "threads.h" // ThreadStart, ThreadJoin (docs/THREADS.md)
extern char streamtitle[128]; // ICY title (stream/http.c)
}

#define RC_STACK        (64*1024)
#define RC_PRIORITY     30            // below the menu threads (60)
#define RC_POLL_US      (500*1000)
#define RC_JSON_MAX     (16*1024)
#define RC_PICTURE_MAX  (256*1024)    // bigger logos are not used

static u8 rcStack[RC_STACK] ATTRIBUTE_ALIGN(32);
static lwp_t rcThread = LWP_THREAD_NULL;
static mutex_t rcMutex = LWP_MUTEX_NULL;

// set by the menu when a radio starts (under the lock)
static char station[1024];   // its address (= loadedFile)
static char logoUrl[512];    // its logo in the list, or ""

// a picture ready for SongCoverPoll (under the lock)
static u8 *ready = NULL;
static int readyLen = 0;
static char readyFor[1024];

static void Lock()
{
	if(rcMutex == LWP_MUTEX_NULL)
	{
		u32 level;
		_CPU_ISR_Disable(level);
		if(rcMutex == LWP_MUTEX_NULL)
			LWP_MutexInit(&rcMutex, false);
		_CPU_ISR_Restore(level);
	}
	LWP_MutexLock(rcMutex);
}

static void Unlock()
{
	LWP_MutexUnlock(rcMutex);
}

// downloads into a new MEM2 buffer (freed by the song cover); NULL if it fails
static u8 *Download(char *url, int max, int *len)
{
	u8 *buf = (u8 *)mem2_malloc(max + 1, MEM2_OTHER);
	if(!buf)
		return NULL;
	u32 n = http_request(url, NULL, (char *)buf, max, SILENT);
	if(n == 0 || n >= (u32)max) // nothing, or too big to be whole
	{
		mem2_free(buf, MEM2_OTHER);
		return NULL;
	}
	buf[n] = 0;
	*len = n;
	return buf;
}

// the value of "key":"..." in a JSON answer, "\/" turned into "/"
static bool JsonString(const char *json, const char *key, char *out, int size)
{
	char pat[64];
	snprintf(pat, sizeof(pat), "\"%s\":\"", key);
	const char *s = strstr(json, pat);
	if(!s)
		return false;
	s += strlen(pat);
	int o = 0;
	while(*s && *s != '"' && o < size - 1)
	{
		if(s[0] == '\\' && s[1])
			s++;
		out[o++] = *s++;
	}
	out[o] = 0;
	return o > 0;
}

// lowercase letters and digits only: "The B-52's" -> "theb52s"
static void Plain(const char *in, char *out, int size)
{
	int o = 0;
	for(; *in && o < size - 1; in++)
		if(isalnum((unsigned char)*in))
			out[o++] = tolower((unsigned char)*in);
	out[o] = 0;
}

// the artist of the answer is the one of the radio (one contains the other:
// "Queen" / "Queen & David Bowie")
static bool SameArtist(const char *a, const char *b)
{
	char pa[128], pb[128];
	Plain(a, pa, sizeof(pa));
	Plain(b, pb, sizeof(pb));
	if(strlen(pa) < 2 || strlen(pb) < 2)
		return false;
	return strstr(pa, pb) || strstr(pb, pa);
}

// the cover of "Artist - Title" from the iTunes catalogue, or NULL
static u8 *LookUpSong(const char *title, int *len)
{
	const char *sep = strstr(title, " - ");
	if(!sep || sep == title || !sep[3])
		return NULL; // not "Artist - Title": a jingle, an ad, the station's name

	char artist[128];
	int alen = sep - title;
	if(alen >= (int)sizeof(artist)) alen = sizeof(artist) - 1;
	memcpy(artist, title, alen);
	artist[alen] = 0;

	char term[128];
	snprintf(term, sizeof(term), "%s %s", artist, sep + 3);
	char esc[sizeof(term)*3 + 1];
	url_escape_string(esc, term);

	char url[600];
	snprintf(url, sizeof(url), "https://itunes.apple.com/search?media=music&entity=song&limit=1&term=%s", esc);
	int jlen = 0;
	u8 *json = Download(url, RC_JSON_MAX, &jlen);
	if(!json)
		return NULL;

	char found[128], art[512];
	bool ok = JsonString((char *)json, "artistName", found, sizeof(found)) &&
		SameArtist(found, artist) &&
		JsonString((char *)json, "artworkUrl100", art, sizeof(art));
	mem2_free(json, MEM2_OTHER);
	if(!ok)
	{
		printf("radio cover: no match for \"%s\"\n", title);
		return NULL;
	}
	printf("radio cover: %s\n", art);
	return Download(art, RC_PICTURE_MAX, len);
}

static void Hand(const char *file, u8 *pic, int len)
{
	Lock();
	if(ready)
		mem2_free(ready, MEM2_OTHER);
	ready = pic;
	readyLen = len;
	snprintf(readyFor, sizeof(readyFor), "%s", file);
	Unlock();
}

static void *RadioCoverThread(void *)
{
	char lastStation[1024] = "";
	char lastTitle[128] = "";
	u8 *logo = NULL;       // the logo of lastStation, kept for the songs without a cover
	int logoLen = 0;
	bool logoTried = false;
	unsigned logoUp = 0;   // NetUpCount when the logo failed: again when it changes

	while(1)
	{
		usleep(RC_POLL_US);

		if(!Player_IsPlaying() || !Player_IsAudioOnly())
			continue;

		char st[1024], lu[512], title[128];
		Lock();
		snprintf(st, sizeof(st), "%s", station);
		snprintf(lu, sizeof(lu), "%s", logoUrl);
		Unlock();
		if(!st[0] || strcmp(st, loadedFile) != 0)
			continue; // not a radio started from Online Media

		memcpy(title, streamtitle, sizeof(title)); // written by the player thread
		title[sizeof(title)-1] = 0;

		bool newStation = strcmp(st, lastStation) != 0;
		// the logo did not come, and the network came up since (user 24/11:
		// right after the start the radio kept the note instead of its logo
		// until it was started again): its logo and the song's cover again
		if(!newStation && logoTried && !logo && NetUpCount() != logoUp)
		{
			printf("radio cover: the network is up, the logo tried again\n");
			logoTried = false;
			lastTitle[0] = 1;
		}
		if(!newStation && strcmp(title, lastTitle) == 0)
			continue;

		if(newStation)
		{
			snprintf(lastStation, sizeof(lastStation), "%s", st);
			if(logo)
				mem2_free(logo, MEM2_OTHER);
			logo = NULL;
			logoLen = 0;
			logoTried = false;
		}
		snprintf(lastTitle, sizeof(lastTitle), "%s", title);

		int len = 0;
		u8 *pic = title[0] ? LookUpSong(title, &len) : NULL;

		if(!pic)
		{
			if(!logoTried && lu[0])
			{
				logoTried = true;
				logoUp = NetUpCount();
				logo = Download(lu, RC_PICTURE_MAX, &logoLen);
				printf("radio cover: logo %s: %s\n", lu, logo ? "downloaded" : "failed");
			}
			if(logo)
			{
				pic = (u8 *)mem2_malloc(logoLen, MEM2_OTHER);
				if(pic)
				{
					memcpy(pic, logo, logoLen);
					len = logoLen;
				}
			}
		}

		if(http_cancel && !pic)
		{
			lastTitle[0] = 1; // cut short: try this song again
			continue;
		}

		if(pic && strcmp(st, loadedFile) == 0)
			Hand(st, pic, len);
		else if(pic)
			mem2_free(pic, MEM2_OTHER);
	}
	return NULL;
}

void RadioCoverStation(const char *file, const char *logo)
{
	Lock();
	snprintf(station, sizeof(station), "%s", file ? file : "");
	snprintf(logoUrl, sizeof(logoUrl), "%s", logo ? logo : "");
	if(ready)
	{
		mem2_free(ready, MEM2_OTHER);
		ready = NULL;
	}
	Unlock();

	if(file && file[0])
		printf("radio cover: station %s, logo %s\n", file, logo && logo[0] ? logo : "(none)");
	if(rcThread == LWP_THREAD_NULL && file && file[0] &&
	   ThreadStart(&rcThread, "RadioCoverThread", RadioCoverThread, NULL, rcStack, RC_STACK, RC_PRIORITY) < 0)
		rcThread = LWP_THREAD_NULL; // ThreadStart logged it
}

void RadioCoverLogo(char *out, int len)
{
	Lock();
	snprintf(out, len, "%s", logoUrl);
	Unlock();
}

u8 *RadioCoverTakeFor(const char *file, int *len)
{
	u8 *pic = NULL;
	Lock();
	if(ready && strcmp(readyFor, file) == 0)
	{
		pic = ready;
		*len = readyLen;
		ready = NULL;
	}
	Unlock();
	return pic;
}
