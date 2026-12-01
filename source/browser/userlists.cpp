/****************************************************************************
 * WiiMC+ userlists.cpp: the user's own lists, see userlists.h
 *
 * A list in memory: the lines before the first entry (#EXTM3U, the user's
 * comments), then the entries. An entry keeps its own lines as the file had
 * them (#EXTINF, #EXTVLCOPT...) and its address; only the name after the
 * last comma of #EXTINF is changed by Rename, and a new entry gets
 *   #EXTINF:-1 tvg-logo="<logo>",<name>
 *   <address>
 ***************************************************************************/
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <strings.h>
#include <ctype.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/param.h>

#include "userlists.h"
#include "mylists.h"     // MyListsFolder
#include "wiimc.h"       // SILENT
#include "fileop.h"      // ChangeInterface
#include "utils/safesave.h"
#include "utils/natsort.h"
#include "utils/gettext.h"

// no fixed number of entries (a list of 1286 radios could not be changed,
// user 24/11: the limit was 500, and 256 KB a file); only a list too big for
// the Wii's memory is not touched
#define UL_ENTRIES_MAX 20000
#define UL_FILE_MAX    (4 * 1024 * 1024)

struct ULEntry
{
	char *lines;  // its # lines, each ending with "\n" ("" when none)
	char *url;
};

struct UList
{
	char *head;   // the lines before the first entry
	char *tail;   // the # lines after the last address
	int count;
	ULEntry *e;   // count of them, room for cap
	int cap;
};

// "#EXTINF" at the start of a line, any case
static bool IsInf(const char *s)
{
	return strncasecmp(s, "#EXTINF", 7) == 0;
}

static const char *NameComma(const char *inf, const char *end); // below

static const char *FindInf(const char *s)
{
	for(const char *p = s; *p; p++)
		if((p == s || p[-1] == '\n') && IsInf(p))
			return p;
	return NULL;
}

static void Path(const char *list, char *out, int len)
{
	char dir[MAXPATHLEN];
	MyListsFolder(dir, sizeof(dir));
	int n = strlen(dir);
	snprintf(out, len, "%s%s%s.m3u", dir, (n && dir[n-1] == '/') ? "" : "/", list);
}

static char *Dup(const char *s, int n)
{
	char *d = (char *)malloc(n + 1);
	if(d) { memcpy(d, s, n); d[n] = 0; }
	return d;
}

static void Free(UList *l)
{
	free(l->head);
	free(l->tail);
	l->tail = NULL;
	for(int i = 0; i < l->count; i++) { free(l->e[i].lines); free(l->e[i].url); }
	free(l->e);
	l->e = NULL;
	l->cap = 0;
	l->head = NULL;
	l->count = 0;
}

// room for one entry more
static bool Grow(UList *l)
{
	if(l->count < l->cap)
		return true;
	if(l->cap >= UL_ENTRIES_MAX)
		return false;
	int cap = l->cap ? l->cap * 2 : 64;
	ULEntry *e = (ULEntry *)realloc(l->e, cap * sizeof(ULEntry));
	if(!e)
		return false;
	l->e = e;
	l->cap = cap;
	return true;
}

// appends n chars and a new line to a growing string
static bool Append(char **str, const char *s, int n)
{
	int old = *str ? strlen(*str) : 0;
	char *d = (char *)realloc(*str, old + n + 2);
	if(!d)
		return false;
	memcpy(d + old, s, n);
	d[old + n] = '\n';
	d[old + n + 1] = 0;
	*str = d;
	return true;
}

// reads a list; a missing file is an empty list (true); false: it cannot be
// read as one (there but unreadable, too big, too many entries, out of
// memory): it is not touched
static bool Load(const char *list, UList *l)
{
	l->head = l->tail = NULL;
	l->e = NULL;
	l->count = l->cap = 0;
	char path[MAXPATHLEN];
	Path(list, path, sizeof(path));
	if(!ChangeInterface(path, SILENT))
		return false;
	// the buffer as big as the file (its copy from SafeWriteFile may be the
	// one read: a little room more)
	struct stat st;
	size_t want = (stat(path, &st) == 0 ? (size_t)st.st_size : 0) + 64 * 1024;
	if(want > UL_FILE_MAX)
	{
		printf("userlists: %s is too big to change (%u bytes)\n", list, (unsigned)st.st_size);
		return false;
	}
	char *buf = (char *)malloc(want);
	if(!buf)
		return false;
	SafeFrom from;
	size_t size = SafeLoadFile(buf, want, path, &from);
	if(size >= want - 1 || (size == 0 && stat(path, &st) == 0 && st.st_size > 0))
	{
		free(buf); // too big, or there and not read: never written over
		return false;
	}
	// the head: the lines until the first #EXTINF or address; then every
	// address closes an entry with the # lines before it
	bool ok = true, inHead = true;
	char *acc = NULL;
	for(const char *p = buf; *p && ok; )
	{
		const char *end = strchr(p, '\n');
		const char *next = end ? end + 1 : p + strlen(p);
		int n = (end ? end : next) - p;
		if(n > 0 && p[n-1] == '\r') n--;
		const char *s = p;
		int k = n;
		while(k > 0 && (*s == ' ' || *s == '\t')) { s++; k--; }
		bool address = k > 0 && *s != '#';
		if(inHead && (address || IsInf(s)))
			inHead = false;
		if(inHead)
			ok = Append(&l->head, p, n);
		else if(!address)
			ok = (k == 0) || Append(&acc, p, n); // blank lines go
		else if(!Grow(l))
			ok = false;
		else
		{
			ULEntry &e = l->e[l->count];
			e.lines = acc ? acc : strdup("");
			e.url = Dup(s, k);
			acc = NULL;
			if(!e.lines || !e.url) { free(e.lines); free(e.url); ok = false; }
			else l->count++;
		}
		p = next;
	}
	l->tail = acc;
	free(buf);
	if(ok && !l->head)
		ok = (l->head = strdup("")) != NULL;
	if(!ok)
	{
		Free(l);
		return false;
	}
	return true;
}

static bool Save(const char *list, UList *l)
{
	char path[MAXPATHLEN];
	Path(list, path, sizeof(path));
	size_t size = 0;
	const char *head = l->head[0] ? l->head : "#EXTM3U\n";
	size += strlen(head) + 1;
	for(int i = 0; i < l->count; i++)
		size += strlen(l->e[i].lines) + strlen(l->e[i].url) + 2;
	size += l->tail ? strlen(l->tail) + 1 : 0;
	char *buf = (char *)malloc(size + 1);
	if(!buf)
		return false;
	char *w = buf;
	w += sprintf(w, "%s", head);
	if(w > buf && w[-1] != '\n') *w++ = '\n';
	for(int i = 0; i < l->count; i++)
	{
		w += sprintf(w, "%s", l->e[i].lines);
		if(w > buf && w[-1] != '\n') *w++ = '\n';
		w += sprintf(w, "%s\n", l->e[i].url);
	}
	if(l->tail)
		w += sprintf(w, "%s", l->tail);
	bool done = SafeWriteFile(path, buf, w - buf);
	printf("userlists: %s saved (%d entries)%s\n", list, l->count, done ? "" : ": FAILED");
	free(buf);
	return done;
}

template<typename F> static bool Change(const char *list, F what); // below

// the nth entry (from 0) with that address
static int Find(UList *l, const char *url, int nth = 0)
{
	for(int i = 0; i < l->count; i++)
		if(strcmp(l->e[i].url, url) == 0 && nth-- == 0)
			return i;
	return -1;
}

bool UserListIsFavourites(const char *list)
{
	return list && (strcasecmp(list, USERLIST_FAVOURITES) == 0 || strcasecmp(list, USERLIST_FAV_CHANNELS) == 0);
}

const char *UserListFavouritesOf(int kind)
{
	return kind == USERLIST_TV ? USERLIST_FAV_CHANNELS : USERLIST_FAVOURITES;
}

int UserListsGet(char names[][USERLIST_NAME_LEN], int max, int kind)
{
	int n = 0, fav = 0;
	if(max <= 0)
		return 0;
	// the favourites of the kind first
	if(kind == USERLIST_ANY || kind == USERLIST_RADIO)
		snprintf(names[n++], USERLIST_NAME_LEN, "%s", USERLIST_FAVOURITES);
	if((kind == USERLIST_ANY || kind == USERLIST_TV) && n < max)
		snprintf(names[n++], USERLIST_NAME_LEN, "%s", USERLIST_FAV_CHANNELS);
	fav = n;
	char dir[MAXPATHLEN];
	MyListsFolder(dir, sizeof(dir));
	if(!dir[0] || !ChangeInterface(dir, SILENT))
		return n;
	DIR *d = opendir(dir);
	if(!d)
		return n;
	struct dirent *ent;
	while((ent = readdir(d)) != NULL && n < max)
	{
		int l = strlen(ent->d_name);
		if(ent->d_name[0] == '.' || l < 5 || strcasecmp(ent->d_name + l - 4, ".m3u") != 0)
			continue;
		if(l - 4 >= USERLIST_NAME_LEN)
			continue;
		char name[USERLIST_NAME_LEN];
		snprintf(name, sizeof(name), "%.*s", l - 4, ent->d_name);
		if(UserListIsFavourites(name))
			continue;
		if(kind != USERLIST_ANY && UserListKind(name) != kind)
			continue; // the other kind, or not known yet: not mixed (user 25/11)
		snprintf(names[n++], USERLIST_NAME_LEN, "%s", name);
	}
	closedir(d);
	// the others in alphabetical order, as the user sees them
	for(int i = fav; i < n; i++)
		for(int j = i + 1; j < n; j++)
			if(strnatcasecmp(names[j], names[i]) < 0)
			{
				char t[USERLIST_NAME_LEN];
				strcpy(t, names[i]); strcpy(names[i], names[j]); strcpy(names[j], t);
			}
	return n;
}

const char *UserListShownName(const char *list)
{
	if(strcasecmp(list, USERLIST_FAVOURITES) == 0)
		return gettext("Favourite radios");
	if(strcasecmp(list, USERLIST_FAV_CHANNELS) == 0)
		return gettext("Favourite channels");
	return list;
}

/****************************************************************************
 * The kind of a list (25/11): #EXTM3U wiimc-list="radio" / "tv"
 ***************************************************************************/
#define KIND_ATTR "wiimc-list=\""

// the lists whose kind could not be written: not tried again until WiiMC
// starts again (a card locked against writing: no loop, no error each time)
static char unwritable[16][USERLIST_NAME_LEN];
static int unwritableCount = 0;

static bool Unwritable(const char *list)
{
	for(int i = 0; i < unwritableCount; i++)
		if(strcasecmp(unwritable[i], list) == 0)
			return true;
	return false;
}

// the kind written in the first line of a text ("" none)
static int KindOfHead(const char *head)
{
	const char *eol = strchr(head, '\n');
	int n = eol ? eol - head : (int)strlen(head);
	char first[512];
	snprintf(first, sizeof(first), "%.*s", n < 511 ? n : 511, head);
	const char *a = strcasestr(first, KIND_ATTR);
	if(!a)
		return USERLIST_UNKNOWN;
	a += strlen(KIND_ATTR);
	if(strncasecmp(a, "tv\"", 3) == 0)
		return USERLIST_TV;
	if(strncasecmp(a, "radio\"", 6) == 0)
		return USERLIST_RADIO;
	return USERLIST_UNKNOWN;
}

// a word in a text, any case, not inside another word ("tv" in "IPTV" too)
static bool HasWord(const char *text, const char *word)
{
	int w = strlen(word);
	for(const char *p = text; (p = strcasestr(p, word)) != NULL; p++)
	{
		bool before = p == text || !isalpha((unsigned char)p[-1]) || (w == 2 && p - text >= 2 && strncasecmp(p - 2, "ip", 2) == 0);
		bool after = !isalpha((unsigned char)p[w]);
		if(before && after)
			return true;
	}
	return false;
}

// the kind told by the text of a list: its name, its entries' groups and
// addresses (never the network). A side wins with twice the other's clues
static int KindOfText(const char *list, UList *l)
{
	int tv = 0, radio = 0;
	if(HasWord(list, "tv") || HasWord(list, "canali") || HasWord(list, "channels") || HasWord(list, "iptv"))
		tv += 3;
	if(HasWord(list, "radio") || HasWord(list, "radios"))
		radio += 3;
	for(int i = 0; i < l->count; i++)
	{
		const char *u = l->e[i].url, *x = l->e[i].lines;
		const char *grp = strcasestr(x, "group-title=\"");
		char g[128] = "";
		if(grp)
		{
			grp += 13;
			const char *e = strchr(grp, '"');
			snprintf(g, sizeof(g), "%.*s", e ? (int)(e - grp) : 0, grp);
		}
		if(strcasestr(u, ".m3u8") || strcasestr(u, ".ts") || strcasestr(u, ".mpd") || strcasestr(u, "/hls/") ||
		   strcasestr(x, "tvg-id=\"") || strcasestr(x, "tvg-chno=") || HasWord(g, "tv"))
			tv++;
		if(strcasestr(u, ".mp3") || strcasestr(u, ".aac") || strcasestr(u, ".ogg") || strcasestr(u, ".opus") ||
		   strcasestr(u, ".pls") || strcasestr(u, "icecast") || strcasestr(u, "shoutcast") || strcasestr(u, "radio") ||
		   HasWord(g, "radio"))
			radio++;
	}
	if(tv > 0 && tv >= 2 * radio)
		return USERLIST_TV;
	if(radio > 0 && radio >= 2 * tv)
		return USERLIST_RADIO;
	return USERLIST_UNKNOWN;
}

// the head with the kind in its first line (#EXTM3U kept with its own
// attributes, the old kind taken away)
static char *HeadWithKind(const char *head, int kind)
{
	const char *eol = strchr(head, '\n');
	int n = eol ? eol - head : (int)strlen(head);
	const char *rest = eol ? eol + 1 : "";
	char first[512];
	if(n > 0 && strncasecmp(head, "#EXTM3U", 7) == 0)
		snprintf(first, sizeof(first), "%.*s", n < 511 ? n : 511, head);
	else
	{
		snprintf(first, sizeof(first), "#EXTM3U");
		rest = head; // no #EXTM3U line: all of it stays under the new one
	}
	int fl = strlen(first);
	while(fl > 0 && first[fl-1] == '\r') first[--fl] = 0;
	char *a = strcasestr(first, " " KIND_ATTR);
	if(a)
	{
		char *e = strchr(a + 1 + strlen(KIND_ATTR), '"');
		memmove(a, e ? e + 1 : a + strlen(a), strlen(e ? e + 1 : a + strlen(a)) + 1);
	}
	size_t size = strlen(first) + strlen(rest) + 32;
	char *out = (char *)malloc(size);
	if(out)
		snprintf(out, size, "%s " KIND_ATTR "%s\"\n%s", first, kind == USERLIST_TV ? "tv" : "radio", rest);
	return out;
}

bool UserListSetKind(const char *list, int kind)
{
	if(kind != USERLIST_RADIO && kind != USERLIST_TV)
		return false;
	bool done = Change(list, [&](UList *l) {
		char *h = HeadWithKind(l->head ? l->head : "", kind);
		if(!h)
			return false;
		free(l->head);
		l->head = h;
		return true;
	});
	if(!done && !Unwritable(list) && unwritableCount < 16)
		snprintf(unwritable[unwritableCount++], USERLIST_NAME_LEN, "%s", list);
	printf("userlists: \"%s\" is a list of %s%s\n", list, kind == USERLIST_TV ? "TV channels" : "radios", done ? "" : " (not written)");
	return done;
}

int UserListKind(const char *list)
{
	if(strcasecmp(list, USERLIST_FAVOURITES) == 0)
		return USERLIST_RADIO;
	if(strcasecmp(list, USERLIST_FAV_CHANNELS) == 0)
		return USERLIST_TV;
	// the first line only: quick, also for a list of a thousand stations
	char path[MAXPATHLEN], first[512] = "";
	Path(list, path, sizeof(path));
	if(!ChangeInterface(path, SILENT))
		return USERLIST_UNKNOWN;
	FILE *f = fopen(path, "rb");
	if(!f)
		return USERLIST_UNKNOWN;
	if(!fgets(first, sizeof(first), f))
		first[0] = 0;
	fclose(f);
	int kind = KindOfHead(first);
	if(kind != USERLIST_UNKNOWN || Unwritable(list))
		return kind;
	// none written yet: from its text, once (written into it)
	UList *l = (UList *)malloc(sizeof(UList));
	if(!l)
		return USERLIST_UNKNOWN;
	if(Load(list, l))
	{
		kind = KindOfText(list, l);
		Free(l);
	}
	free(l);
	if(kind == USERLIST_UNKNOWN)
	{
		// not said by its text: asked to the user when a station is saved
		// from it; not looked at again in this run
		if(unwritableCount < 16)
			snprintf(unwritable[unwritableCount++], USERLIST_NAME_LEN, "%s", list);
		printf("userlists: \"%s\": its text does not say radio or TV\n", list);
		return kind;
	}
	UserListSetKind(list, kind);
	return kind;
}

bool UserListHas(const char *list, const char *url)
{
	UList *l = (UList *)malloc(sizeof(UList));
	if(!l || !Load(list, l)) { free(l); return false; }
	bool has = Find(l, url) >= 0;
	Free(l);
	free(l);
	return has;
}

void UserListPath(const char *list, char *out, int len)
{
	Path(list, out, len);
}

int UserListEntries(const char *list, UserListItem *out, int max)
{
	UList *l = (UList *)malloc(sizeof(UList));
	if(!l || !Load(list, l)) { free(l); return 0; }
	int n = 0;
	for(int i = 0; i < l->count && n < max; i++)
	{
		UserListItem *it = &out[n++];
		snprintf(it->url, sizeof(it->url), "%s", l->e[i].url);
		it->name[0] = 0;
		const char *inf = FindInf(l->e[i].lines);
		if(inf)
		{
			const char *eol = strchr(inf, '\n');
			if(!eol) eol = inf + strlen(inf);
			const char *comma = NameComma(inf, eol);
			if(comma)
				snprintf(it->name, sizeof(it->name), "%.*s", (int)(eol - comma - 1), comma + 1);
		}
		if(!it->name[0]) // no name: its address
			snprintf(it->name, sizeof(it->name), "%s", it->url);
	}
	Free(l);
	free(l);
	return n;
}

bool UserListsHaveAny(const char *url)
{
	char names[USERLISTS_MAX][USERLIST_NAME_LEN];
	int n = UserListsGet(names, USERLISTS_MAX, USERLIST_ANY);
	for(int i = 0; i < n; i++)
		if(UserListHas(names[i], url))
			return true;
	return false;
}

// a list read, changed by what, written back
template<typename F> static bool Change(const char *list, F what)
{
	UList *l = (UList *)malloc(sizeof(UList));
	if(!l)
		return false;
	if(!Load(list, l))
	{
		printf("userlists: %s cannot be read as a list: not changed\n", list);
		free(l);
		return false;
	}
	bool done = what(l) && Save(list, l);
	Free(l);
	free(l);
	return done;
}

// a name as it can stand after the comma of #EXTINF (one line)
static void OneLine(const char *in, char *out, int len)
{
	// one line, no spaces at its start and end (user 25/11: " Radio" was kept)
	while(*in == ' ' || *in == '\t')
		in++;
	int j = 0;
	for(int i = 0; in[i] && j < len - 1; i++)
		out[j++] = (in[i] == '\n' || in[i] == '\r') ? ' ' : in[i];
	while(j > 0 && (out[j-1] == ' ' || out[j-1] == '\t'))
		j--;
	out[j] = 0;
}

bool UserListAdd(const char *list, const char *name, const char *url, const char *logo)
{
	return Change(list, [&](UList *l) {
		if(Find(l, url) >= 0)
			return false; // already there: nothing to write
		if(!Grow(l))
			return false;
		char n1[256], line[MAXPATHLEN + 300];
		OneLine(name && name[0] ? name : url, n1, sizeof(n1));
		if(logo && logo[0] && !strchr(logo, '"'))
			snprintf(line, sizeof(line), "#EXTINF:-1 tvg-logo=\"%s\",%s\n", logo, n1);
		else
			snprintf(line, sizeof(line), "#EXTINF:-1,%s\n", n1);
		ULEntry &e = l->e[l->count];
		e.lines = strdup(line);
		e.url = strdup(url);
		if(!e.lines || !e.url) { free(e.lines); free(e.url); return false; }
		l->count++;
		return true;
	});
}

bool UserListRemove(const char *list, const char *url, int nth)
{
	return Change(list, [&](UList *l) {
		int i = Find(l, url, nth);
		if(i < 0)
			return false;
		free(l->e[i].lines);
		free(l->e[i].url);
		memmove(&l->e[i], &l->e[i + 1], (l->count - i - 1) * sizeof(ULEntry));
		l->count--;
		return true;
	});
}

// the first comma of #EXTINF not inside "...": the name follows it, as
// MPlayer reads it (playtreeparser.c), so a name can have commas
static const char *NameComma(const char *inf, const char *end)
{
	bool quoted = false;
	for(const char *p = inf; p < end; p++)
	{
		if(*p == '"') quoted = !quoted;
		else if(*p == ',' && !quoted) return p;
	}
	return NULL;
}

bool UserListRename(const char *list, const char *url, const char *name, int nth)
{
	return Change(list, [&](UList *l) {
		int i = Find(l, url, nth);
		if(i < 0)
			return false;
		char n1[256];
		OneLine(name, n1, sizeof(n1));
		const char *lines = l->e[i].lines;
		const char *inf = FindInf(lines);
		size_t size = strlen(lines) + strlen(n1) + 32;
		char *out = (char *)malloc(size);
		if(!out)
			return false;
		if(!inf)
			snprintf(out, size, "#EXTINF:-1,%s\n%s", n1, lines); // it had no name line
		else
		{
			const char *eol = strchr(inf, '\n');
			if(!eol) eol = inf + strlen(inf);
			const char *comma = NameComma(inf, eol);
			if(comma) // up to the comma as it was, the new name, the rest
				snprintf(out, size, "%.*s,%s%s", (int)(comma - lines), lines, n1, eol);
			else
				snprintf(out, size, "%.*s,%s%s", (int)(eol - lines), lines, n1, eol);
		}
		free(l->e[i].lines);
		l->e[i].lines = out;
		return true;
	});
}

bool UserListMove(const char *list, const char *url, int step, int nth)
{
	return Change(list, [&](UList *l) {
		int i = Find(l, url, nth);
		int j = i + (step < 0 ? -1 : 1);
		if(i < 0 || j < 0 || j >= l->count)
			return false;
		ULEntry t = l->e[i];
		l->e[i] = l->e[j];
		l->e[j] = t;
		return true;
	});
}

bool UserListFromPath(const char *path, char *list, int len)
{
	if(!path || !path[0])
		return false;
	char dir[MAXPATHLEN];
	MyListsFolder(dir, sizeof(dir));
	int n = strlen(dir);
	while(n > 0 && dir[n-1] == '/') n--;
	if(n == 0 || strncasecmp(path, dir, n) != 0 || path[n] != '/')
		return false;
	const char *name = path + n + 1;
	int l = strlen(name);
	if(strchr(name, '/') || l < 5 || strcasecmp(name + l - 4, ".m3u") != 0)
		return false;
	snprintf(list, len, "%.*s", l - 4, name);
	return true;
}

bool UserListNameGood(const char *name)
{
	if(!name || !name[0] || name[0] == '.' || strlen(name) >= USERLIST_NAME_LEN)
		return false;
	return strpbrk(name, "/\\:*?\"<>|") == NULL;
}


// the file and its copies (.tmp, .bak of SafeWriteFile)
static void Copies(const char *path, char out[3][MAXPATHLEN])
{
	snprintf(out[0], MAXPATHLEN, "%s", path);
	snprintf(out[1], MAXPATHLEN, "%s.tmp", path);
	snprintf(out[2], MAXPATHLEN, "%s.bak", path);
}

bool UserListRenameList(const char *list, const char *newName)
{
	if(UserListIsFavourites(list) || UserListIsFavourites(newName) || !UserListNameGood(newName))
		return false;
	char from[MAXPATHLEN], to[MAXPATHLEN];
	Path(list, from, sizeof(from));
	Path(newName, to, sizeof(to));
	if(!ChangeInterface(from, SILENT))
		return false;
	struct stat st;
	// another list with that name (any case: FAT does not tell them apart),
	// unless it is the same list written another way
	if(strcasecmp(list, newName) != 0 && stat(to, &st) == 0)
		return false;
	char f[3][MAXPATHLEN], t[3][MAXPATHLEN];
	Copies(from, f);
	Copies(to, t);
	if(rename(f[0], t[0]) != 0)
	{
		printf("userlists: %s could not be renamed\n", list);
		return false;
	}
	for(int i = 1; i < 3; i++)
	{
		remove(t[i]);   // old copies of a list once called so
		rename(f[i], t[i]);
	}
	printf("userlists: \"%s\" renamed \"%s\"\n", list, newName);
	return true;
}

bool UserListDelete(const char *list)
{
	if(UserListIsFavourites(list))
		return false;
	char path[MAXPATHLEN], c[3][MAXPATHLEN];
	Path(list, path, sizeof(path));
	if(!ChangeInterface(path, SILENT))
		return false;
	Copies(path, c);
	bool done = remove(c[0]) == 0;
	remove(c[1]);
	remove(c[2]);
	printf("userlists: \"%s\" deleted%s\n", list, done ? "" : ": FAILED");
	return done;
}
