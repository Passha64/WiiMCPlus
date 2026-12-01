/****************************************************************************
 * WiiMC
 *
 * songtitles.cpp
 * Song titles read from the tags, for "Settings - Music - Song Names"
 *
 * The Music list shows file names. With "Song Names: Song Title" it shows
 * the title in the song's tags instead (GetDisplay, filebrowser.cpp), when
 * the song has one. The titles are read here, by a thread of their own, so
 * the list appears at once and the titles replace the names a moment later:
 * on SMB or FTP every song is one more request to the server.
 *
 * The thread runs with the Music list (MenuBrowse) and the player
 * (MenuPlayer). It works on the folder shown (browser), then on the
 * playlist (browserMusic, the player's list), one song at a time, and
 * only once the folder has been read: under BrowserLock it picks a song whose
 * title is not known yet and copies its path, reads the tag without the lock,
 * then stores the title under the lock if the entry is still in the list.
 * BROWSERENTRY.title is written once (NULL -> string, "" if no title) and
 * freed with the entry, so readers never see a freed string.
 * DLNA folders are skipped: the server already gives the titles.
 *
 * Tags read: ID3v2.2/2.3/2.4 (the TIT2/TT2 title and TRCK/TRK track frames;
 * big frames such as the cover picture are skipped, not read) and, for what
 * is missing, ID3v1/1.1 at the end of the file. Text in ISO-8859-1, UTF-16
 * or UTF-8, turned into UTF-8. The track number is read also with "Song
 * Names: File Name" when Music is sorted by track (fix189).
 ***************************************************************************/

#include <gccore.h>
#include <ogc/mutex.h>
#include <ogc/machine/processor.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <map>
#include <string>

#include "songtitles.h"
#include "filebrowser.h"
#include "fileop.h"
#include "settings.h"
#include "menu.h"   // UpdateBrowser
#include "utils/mem2_manager.h"
#include "threads.h" // ThreadStart, ThreadJoin (docs/THREADS.md)

#define TITLE_STACK (32*1024)
static u8 titlestack[TITLE_STACK] ATTRIBUTE_ALIGN (32);
static lwp_t titlethread = LWP_THREAD_NULL;
static volatile bool titleHalt = false;
static volatile unsigned int titlesVersion = 0;

unsigned int SongTitlesVersion() { return titlesVersion; }

/****************************************************************************
 * Text of a tag frame -> UTF-8
 ***************************************************************************/
static int put_utf8(char *out, int pos, int outlen, u32 c)
{
	char b[4];
	int n;
	if(c < 0x80) { b[0] = c; n = 1; }
	else if(c < 0x800) { b[0] = 0xC0 | (c >> 6); b[1] = 0x80 | (c & 0x3F); n = 2; }
	else if(c < 0x10000) { b[0] = 0xE0 | (c >> 12); b[1] = 0x80 | ((c >> 6) & 0x3F); b[2] = 0x80 | (c & 0x3F); n = 3; }
	else { b[0] = 0xF0 | (c >> 18); b[1] = 0x80 | ((c >> 12) & 0x3F); b[2] = 0x80 | ((c >> 6) & 0x3F); b[3] = 0x80 | (c & 0x3F); n = 4; }
	if(pos + n >= outlen)
		return -1; // no room (keep whole characters)
	memcpy(out + pos, b, n);
	return pos + n;
}

// enc: 0 ISO-8859-1, 1 UTF-16 with BOM, 2 UTF-16BE, 3 UTF-8
static void decode_text(int enc, const u8 *s, int len, char *out, int outlen)
{
	int pos = 0, i;
	out[0] = 0;

	if(enc == 3)
	{
		for(i = 0; i < len && s[i] && pos < outlen - 1; i++)
			out[pos++] = s[i];
		// don't end in the middle of a character: drop the last one only if
		// it has fewer bytes than its first byte says (before fix189 the
		// last non-Latin character was always dropped)
		int start = pos;
		while(start > 0 && (out[start-1] & 0xC0) == 0x80) start--;
		if(start > 0 && (out[start-1] & 0x80))
		{
			u8 lead = out[start-1];
			int need = (lead & 0xE0) == 0xC0 ? 2 : (lead & 0xF0) == 0xE0 ? 3 : (lead & 0xF8) == 0xF0 ? 4 : 0;
			if(pos - (start - 1) != need)
				pos = start - 1;
		}
		out[pos] = 0;
	}
	else if(enc == 1 || enc == 2)
	{
		bool le = false;
		i = 0;
		if(enc == 1 && len >= 2)
		{
			if(s[0] == 0xFF && s[1] == 0xFE) { le = true; i = 2; }
			else if(s[0] == 0xFE && s[1] == 0xFF) { i = 2; }
		}
		for(; i + 1 < len; i += 2)
		{
			u32 c = le ? (s[i] | (s[i+1] << 8)) : ((s[i] << 8) | s[i+1]);
			if(c == 0)
				break;
			if(c >= 0xD800 && c < 0xDC00 && i + 3 < len) // surrogate pair
			{
				u32 c2 = le ? (s[i+2] | (s[i+3] << 8)) : ((s[i+2] << 8) | s[i+3]);
				if(c2 >= 0xDC00 && c2 < 0xE000)
				{
					c = 0x10000 + ((c - 0xD800) << 10) + (c2 - 0xDC00);
					i += 2;
				}
			}
			int p = put_utf8(out, pos, outlen, c);
			if(p < 0)
				break;
			pos = p;
		}
		out[pos] = 0;
	}
	else // ISO-8859-1
	{
		for(i = 0; i < len && s[i]; i++)
		{
			int p = put_utf8(out, pos, outlen, s[i]);
			if(p < 0)
				break;
			pos = p;
		}
		out[pos] = 0;
	}

	// trim spaces at both ends
	while(pos > 0 && (out[pos-1] == ' ' || out[pos-1] == '\t')) out[--pos] = 0;
	i = 0;
	while(out[i] == ' ' || out[i] == '\t') i++;
	if(i > 0)
		memmove(out, out + i, strlen(out + i) + 1);
}

static u32 syncsafe(const u8 *b) { return ((b[0] & 0x7F) << 21) | ((b[1] & 0x7F) << 14) | ((b[2] & 0x7F) << 7) | (b[3] & 0x7F); }
static u32 be32(const u8 *b)     { return (b[0] << 24) | (b[1] << 16) | (b[2] << 8) | b[3]; }

// leading number of a track text: "7", "07", "7/12" -> 7 (0 if none)
static int track_number(const char *s)
{
	int n = 0;
	while(*s == ' ')
		s++;
	while(*s >= '0' && *s <= '9' && n < 100000)
		n = n * 10 + (*s++ - '0');
	return n;
}

// reads the title (TIT2/TT2) and the track (TRCK/TRK) frames; stops when it
// has both. true if it found at least one of them
static bool read_id3v2_tags(FILE *f, char *out, int outlen, int *track)
{
	u8 h[10];
	if(fread(h, 1, 10, f) != 10 || memcmp(h, "ID3", 3) != 0)
		return false;

	int ver = h[3];
	u8 flags = h[5];
	if(ver < 2 || ver > 4 || (flags & 0x80)) // unknown version, unsynchronised tag
		return false;

	long end = 10 + (long)syncsafe(h + 6);
	long pos = 10;

	if(ver >= 3 && (flags & 0x40)) // extended header
	{
		u8 e[4];
		if(fread(e, 1, 4, f) != 4)
			return false;
		pos += (ver == 4) ? (long)syncsafe(e) : (long)be32(e) + 4;
		if(fseek(f, pos, SEEK_SET) != 0)
			return false;
	}

	int hdr = (ver == 2) ? 6 : 10;
	while(pos + hdr <= end && (!out[0] || *track == 0))
	{
		u8 fh[10];
		u32 fsize;
		bool isTitle, isTrack;

		if(fread(fh, 1, hdr, f) != (size_t)hdr || fh[0] == 0) // padding: no more frames
			break;

		if(ver == 2)
		{
			fsize = (fh[3] << 16) | (fh[4] << 8) | fh[5];
			isTitle = memcmp(fh, "TT2", 3) == 0;
			isTrack = memcmp(fh, "TRK", 3) == 0;
		}
		else
		{
			fsize = (ver == 4) ? syncsafe(fh + 4) : be32(fh + 4);
			isTitle = memcmp(fh, "TIT2", 4) == 0;
			isTrack = memcmp(fh, "TRCK", 4) == 0;
		}
		pos += hdr;
		if(fsize == 0 || pos + (long)fsize > end)
			break;

		if(isTitle || isTrack)
		{
			u8 buf[512];
			int n = fsize < sizeof(buf) ? fsize : sizeof(buf);
			if(fread(buf, 1, n, f) != (size_t)n || n < 2)
				break;
			if(isTitle)
				decode_text(buf[0], buf + 1, n - 1, out, outlen);
			else
			{
				char num[32];
				decode_text(buf[0], buf + 1, n - 1, num, sizeof(num));
				*track = track_number(num);
			}
		}

		pos += fsize; // skip the rest of the frame (the cover picture can be big)
		if(fseek(f, pos, SEEK_SET) != 0)
			break;
	}
	return out[0] != 0 || *track > 0;
}

// ID3v1 at the end of the file: title, and the track in ID3v1.1 (byte 126,
// when byte 125 is 0). Only what ID3v2 did not give is taken
static bool read_id3v1_tags(FILE *f, char *out, int outlen, int *track)
{
	u8 t[128];
	if(fseek(f, -128, SEEK_END) != 0 || fread(t, 1, 128, f) != 128 || memcmp(t, "TAG", 3) != 0)
		return false;
	if(!out[0])
		decode_text(0, t + 3, 30, out, outlen);
	if(*track == 0 && t[125] == 0 && t[126] != 0)
		*track = t[126];
	return out[0] != 0 || *track > 0;
}

bool ReadSongTags(const char *path, char *out, int outlen, int *track)
{
	out[0] = 0;
	*track = 0;
	FILE *f = fopen(path, "rb");
	if(!f)
		return false;
	read_id3v2_tags(f, out, outlen, track);
	if(!out[0] || *track == 0) // one more request on SMB: only if something is missing
		read_id3v1_tags(f, out, outlen, track);
	fclose(f);
	return out[0] != 0 || *track > 0;
}

/****************************************************************************
 * Titles already read (fix167)
 *
 * Coming back from the player the folder is read again: new entries, no
 * titles, and the list showed the file names until the tags were read again.
 * The titles read are kept here by full path; the folder reading
 * (ParseDirEntries, fileop.cpp) takes them at once and the thread only reads
 * the songs it has never seen. Used by the parse thread and the title
 * thread: a lock of its own (never held while taking BrowserLock).
 ***************************************************************************/
#define TITLE_CACHE_MAX 4000 // ~ a few hundred KB at most; emptied when full
struct SongTags
{
	std::string title; // "" if the song has none
	int track;         // 0 if the song has none
};
static std::map<std::string, SongTags> titleCache;
static mutex_t titleCacheLock = LWP_MUTEX_NULL;

static void cache_lock()
{
	if(titleCacheLock == LWP_MUTEX_NULL)
	{
		u32 level;
		_CPU_ISR_Disable(level);
		if(titleCacheLock == LWP_MUTEX_NULL)
			LWP_MutexInit(&titleCacheLock, false);
		_CPU_ISR_Restore(level);
	}
	LWP_MutexLock(titleCacheLock);
}

static void cache_unlock()
{
	LWP_MutexUnlock(titleCacheLock);
}

bool SongTagsLookup(const char *path, char *out, int outlen, int *track)
{
	bool found = false;
	out[0] = 0;
	*track = 0;
	cache_lock();
	std::map<std::string, SongTags>::const_iterator it = titleCache.find(path);
	if(it != titleCache.end())
	{
		snprintf(out, outlen, "%s", it->second.title.c_str());
		*track = it->second.track;
		found = true;
	}
	cache_unlock();
	return found;
}

static void SongTagsRemember(const char *path, const char *title, int track)
{
	cache_lock();
	if(titleCache.size() >= TITLE_CACHE_MAX)
		titleCache.clear();
	SongTags &t = titleCache[path];
	t.title = title;
	t.track = track;
	cache_unlock();
}

bool SongTagsNeeded()
{
	return WiiSettings.songNames == SONG_NAMES_TITLE || WiiSettings.musicSortMode == SORT_TRACK;
}

/****************************************************************************
 * Sorting again once the tags of the folder are in (fix189)
 *
 * The folder is sorted while it is read, with the tags known by then. When
 * the thread has read the others, the order by track (or by title) can be
 * different: the thread raises this flag once per folder, and the Music list
 * (MenuBrowse, main thread) sorts again, keeping the cursor on its song.
 * The thread never touches the GUI.
 ***************************************************************************/
static volatile bool tagsResort = false;

bool SongTagsTakeResort()
{
	if(!tagsResort)
		return false;
	tagsResort = false;
	return true;
}

/****************************************************************************
 * The title thread
 ***************************************************************************/
static void *TitleThread(void *arg)
{
	char path[MAXPATHLEN];
	char title[256];
	char ext[7];
	int track;
	bool folderChanged = false; // tags stored in the folder shown since the last sort

	while(!titleHalt)
	{
		if(!SongTagsNeeded() || !ParseDone())
		{
			usleep(200*1000);
			continue;
		}

		// the next song whose tags are not known yet: first the folder shown,
		// then the playlist (the player's list, only for the titles; fix168).
		// DLNA songs already have the server's titles and track numbers.
		BROWSERENTRY *target = NULL;
		BROWSER *list = NULL;
		BrowserLock();
		if(strncmp(browser.dir, "dlna:", 5) != 0)
		{
			for(BROWSERENTRY *e = browser.first; e; e = e->next)
			{
				if(e->type != TYPE_FILE || e->title || !e->file)
					continue;
				GetExt(e->file, ext);
				if(!IsAudioExt(ext))
					continue;
				GetFullPath(e, path);
				target = e;
				list = &browser;
				break;
			}
		}
		if(!target && folderChanged)
		{
			// the folder shown is complete: sort it again (fix189)
			folderChanged = false;
			tagsResort = true;
		}
		if(!target && WiiSettings.songNames == SONG_NAMES_TITLE)
		{
			for(BROWSERENTRY *e = browserMusic.first; e; e = e->next)
			{
				if(e->title || !e->file || strncmp(e->file, "dlna:", 5) == 0 ||
				   strncmp(e->file, "http", 4) == 0)
					continue;
				snprintf(path, sizeof(path), "%s", e->file); // playlist entries keep the full path
				target = e;
				list = &browserMusic;
				break;
			}
		}
		BrowserUnlock();

		if(!target)
		{
			usleep(200*1000); // all done: wait for another folder
			continue;
		}

		if(!SongTagsLookup(path, title, sizeof(title), &track))
		{
			ReadSongTags(path, title, sizeof(title), &track); // slow over the network: no lock
			SongTagsRemember(path, title, track);
		}

		bool stored = false, shown = false;
		BrowserLock();
		if(BrowserHasEntry(list, target) && !target->title)
		{
			char *t = mem2_strdup(title, MEM2_BROWSER);
			if(t)
			{
				target->title = t; // also marks the tags as read
				if(target->track == 0)
					target->track = track;
				stored = true;
				shown = (title[0] != 0 && WiiSettings.songNames == SONG_NAMES_TITLE);
			}
		}
		BrowserUnlock();

		if(stored && list == &browser)
			folderChanged = true;

		if(shown && !titleHalt)
		{
			titlesVersion = titlesVersion + 1;
			if(list == &browser)
				UpdateBrowser(); // redraw the list with the title
		}
		else if(!stored)
			usleep(1000); // no memory or the entry went away: don't spin
	}
	return NULL;
}

void StartSongTitles()
{
	if(titlethread != LWP_THREAD_NULL)
		return;
	titleHalt = false;
	ThreadStart(&titlethread, "TitleThread", TitleThread, NULL, titlestack, TITLE_STACK, 40);
}

void StopSongTitles()
{
	if(titlethread == LWP_THREAD_NULL)
		return;
	titleHalt = true;
	ThreadJoin(&titlethread);
}
