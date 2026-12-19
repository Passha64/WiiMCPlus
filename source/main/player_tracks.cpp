/****************************************************************************
 * WiiMC+ player: tracks and picture format of the video playing (player.h)
 *
 * The audio tracks (languages), the subtitles and the picture format, in
 * one place for everything that shows or changes them: Down / Up during a
 * video (input.cpp), the panel "Audio and subtitles" (menu_trackpanel.cpp),
 * the Format button of the video bar and the window that says what a key
 * did (look_infopopup.cpp). MPlayer is read and told through wiiListTracks /
 * wiiSelectTrack (mplayer.c) and GX_SetFit (gx_supp.c).
 *
 * Rules (user 24/11):
 * - the next audio track goes only through the real ones, never "no sound"
 *   (command.c); with one track nothing changes;
 * - the picture format is for the video playing: whole again at the next.
 ***************************************************************************/

#include <stdio.h>
#include <string.h>
#include <strings.h> // strcasecmp

#include "wiimc.h"
#include "player.h"
#include "settings.h" // WiiSettings: the zoom of the video
#include "utils/gettext.h"

extern "C" void GX_SetFit(int mode); // mplayer/osdep/gx_supp.c
extern "C" int GX_GetFit();
extern "C" int GX_FitUseful(int mode); // the Format changes this video's picture

// a language code of the file ("jpn", "ita", "en"...) as a word in the
// language of the menus; an unknown code is shown as it is
static const char *LanguageName(const char *code);
const char *Player_LanguageName(const char *code)
{
	return LanguageName(code);
}

static const char *LanguageName(const char *code)
{
	static const struct { const char *c1, *c2, *c3, *name; } names[] = {
		{ "it", "ita", "ita", "Italian" },  { "en", "eng", "eng", "English" },
		{ "ja", "jpn", "jap", "Japanese" }, { "es", "spa", "esp", "Spanish" },
		{ "fr", "fre", "fra", "French" },   { "de", "ger", "deu", "German" },
		{ "pt", "por", "por", "Portuguese" },{ "ru", "rus", "rus", "Russian" },
		{ "zh", "chi", "zho", "Chinese" },  { "ko", "kor", "kor", "Korean" },
		{ "nl", "dut", "nld", "Dutch" },    { "pl", "pol", "pol", "Polish" },
	};
	for(unsigned i = 0; i < sizeof(names) / sizeof(names[0]); i++)
		if(strcasecmp(code, names[i].c1) == 0 || strcasecmp(code, names[i].c2) == 0 || strcasecmp(code, names[i].c3) == 0)
			return gettext(names[i].name);
	return code;
}

// the kind of a DVD's subtitle track as words (NULL: not said, or plain)
static const char *SubKindName(int kind)
{
	switch(kind)
	{
		case 2:  return "large";
		case 3:  return "for children";
		case 5:  return "for the deaf";
		case 6:  return "for the deaf, large";
		case 7:  return "for the deaf, for children";
		case 9:  return "forced";
		case 13: return "commentary";
		case 14: return "commentary, large";
		case 15: return "commentary, for children";
		default: return NULL;
	}
}

int Player_GetTracks(int kind, PlayerTracks *t)
{
	char raw[PLAYER_TRACKS_MAX][48];
	int isLang[PLAYER_TRACKS_MAX];
	t->count = wiiListTracks(kind == PLAYER_TRACK_SUBS ? 1 : 0, raw, isLang, PLAYER_TRACKS_MAX, &t->cur);
	for(int i = 0; i < t->count; i++)
	{
		t->known[i] = raw[i][0] != 0;
		if(!t->known[i]) // nothing known about it: its number
			snprintf(t->name[i], sizeof(t->name[i]), gettext("Track %d"), i + 1);
		else
			snprintf(t->name[i], sizeof(t->name[i]), "%s", isLang[i] ? LanguageName(raw[i]) : raw[i]);
		// a DVD: what the track is for, when the disc says it and it is not
		// plain subtitles (user 08/12: two "Italian", the disc's menu tells
		// which is which)
		const char *what = kind == PLAYER_TRACK_SUBS ? SubKindName(wiiSubKind(i)) : NULL;
		if(what)
		{
			size_t l = strlen(t->name[i]);
			snprintf(t->name[i] + l, sizeof(t->name[i]) - l, " (%s)", gettext(what));
		}
	}
	return t->count;
}

void Player_SelectTrack(int kind, int index)
{
	if(kind == PLAYER_TRACK_AUDIO)
	{
		PlayerTracks t;
		if(Player_GetTracks(kind, &t) < 2 || index == t.cur)
			return; // one track: nothing to change
		printf("player: audio track %d of %d (%s)\n", index + 1, t.count, t.name[index]);
		wiiSelectTrack(0, index);
		// a small de-sync after changing the audio track: jump back to re-sync
		Player_Sync();
		return;
	}
	printf("player: subtitle %d\n", index + 1); // 0: none
	wiiSelectTrack(1, index);
}

void Player_NextTrack(int kind)
{
	PlayerTracks t;
	int n = Player_GetTracks(kind, &t);
	if(kind == PLAYER_TRACK_AUDIO)
	{
		if(n >= 2)
			Player_SelectTrack(kind, (t.cur + 1) % n);
		return;
	}
	// subtitles: none -> 1 -> 2 ... -> none (as MPlayer's turn did)
	Player_SelectTrack(kind, t.cur + 1 < n ? t.cur + 1 : -1);
}

int Player_AudioTracks()
{
	PlayerTracks t;
	return Player_GetTracks(PLAYER_TRACK_AUDIO, &t);
}

int Player_GetFit()
{
	return GX_GetFit();
}

// the next Format that changes this video's picture, then back to the first
void Player_NextFit()
{
	int f = GX_GetFit();
	do
		f = (f + 1) % PLAYER_FITS;
	while(f != PLAYER_FIT_ORIGINAL && !GX_FitUseful(f));
	GX_SetFit(f);
	printf("player: format %s\n", Player_FitName(f));
}

const char *Player_FitName(int fit)
{
	switch(fit)
	{
		case PLAYER_FIT_NO_SIDES:     return gettext("No side bands");
		case PLAYER_FIT_NO_TOPBOTTOM: return gettext("No top and bottom bands");
		case PLAYER_FIT_STRETCH:      return gettext("Stretch");
		default:                      return gettext("Original");
	}
}

void Player_GetTrackLine(int kind, char *buf, int len)
{
	buf[0] = 0;
	if(kind == PLAYER_INFO_ZOOM) // B + arrows (input.cpp): width x height, and how to undo it
	{
		int n = snprintf(buf, len, "%d%% x %d%% \xc2\xb7 ", (int)(WiiSettings.videoZoomHor * 100 + 0.5f),
			(int)(WiiSettings.videoZoomVert * 100 + 0.5f));
		snprintf(buf + n, len - n, "%s", gettext("B + A: back to 100%"));
		return;
	}
	if(kind == PLAYER_INFO_FIT)
	{
		// "2 of 3": among the Formats of this video
		int f = Player_GetFit(), at = 0, of = 0;
		for(int i = 0; i < PLAYER_FITS; i++)
			if(i == PLAYER_FIT_ORIGINAL || GX_FitUseful(i))
			{
				of++;
				if(i <= f) at = of;
			}
		snprintf(buf, len, "%s \xc2\xb7 ", Player_FitName(f));
		int n = strlen(buf);
		snprintf(buf + n, len - n, gettext("%d of %d"), at, of);
		return;
	}
	PlayerTracks t;
	int n = Player_GetTracks(kind, &t);
	if(kind == PLAYER_TRACK_AUDIO)
	{
		if(n <= 1)
			snprintf(buf, len, "%s", gettext("Only one track"));
		else if(t.cur >= 0)
			snprintf(buf, len, gettext("%d of %d"), t.cur + 1, n);
		if(n >= 1 && t.cur >= 0 && t.known[t.cur]) // " · Japanese"
		{
			int l = strlen(buf);
			snprintf(buf + l, len - l, " \xc2\xb7 %s", t.name[t.cur]);
		}
		return;
	}
	if(t.cur < 0)
		snprintf(buf, len, "%s", gettext("None")); // no subtitles
	else
		snprintf(buf, len, "%d \xc2\xb7 %s", t.cur + 1, t.name[t.cur]);
}
