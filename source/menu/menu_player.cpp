/****************************************************************************
 * WiiMC
 * menu_player.cpp - the music player screen
 *
 * Opens by itself when a song is started from the Music area. The cover of
 * the song on the left, title/artist/album and the list of the songs that
 * will play on the right, the music bar (buttons, progress, volume) at the
 * bottom. B or "Back" returns to the file list; the music keeps playing.
 *
 * The list shows the playlist (songs added with +), what will play next;
 * without a playlist only the song playing (nothing else will play).
 * A held on a song (cursor or pointer) opens its menu, fix194: Move (up/down
 * move it in the playlist, A done, B puts it back) and Remove from playlist
 * (MusicPlaylistRemoveEntry/MusicPlaylistMove, musicplaylist.cpp). So A on a
 * song acts when it is let go.
 *
 * Made for 640x480 on a CRT: few elements, big text, wide margins.
 ***************************************************************************/
#include <gccore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <wiiuse/wpad.h>
#include <ogc/lwp_watchdog.h>

#include "libwiigui/gui.h"
#include "menu.h"
#include "menu_pathline.h" // PathMiddle
#include "menu_nonstop.h"  // NonStopNext
#include "songtitles.h"  // SongTitlesVersion
#include "menu_internal.h"
#include "menu_userlists.h"
#include "userlists.h"
#include "wiimc.h"
#include "settings.h"
#include "fileop.h"
#include "filebrowser.h"
#include "musicplaylist.h"
#include "utils/gettext.h"
#include "player.h"
#include "input.h"     // SeekScrubUpdate, seekPreview
#include "pointer.h"   // PointerKeyNav, PointerHoverPaused
#include "look/look.h"
#include "menu_topbar.h" // TopBarShowArea // new look (docs/LOOK.md)

#define PLAYER_ROWS   4     // songs shown in the queue (the drafts, mu-Compatto: 258-446)
#define ROW_HEIGHT    48    // the drafts (mu-Compatto): rows 44 + 4 apart, 4 from 258 to 446
#define TOP           122   // below the line under the bar of the areas (new look)
// Two layouts (new look, "A"; the user: a variant without the queue, so
// everyone chooses), switched with the "Queue" pill and kept in
// WiiSettings.playerQueue:
// - queue on: the song on a card (small cover, title, artist, album, "1 of 12"),
//   the queue under it;
// - queue off: big cover, the texts beside it, the next song on a strip.
#define CARD_H        104   // queue on (mu-Compatto): the card of the song, 120-224
#define CARD_Y        120
#define MINI_COVER    84    // its cover at 46,130
#define QLINE_X       187   // the line on the card, between the times
#define QLINE_W       106   // the card has Shuffle and Repeat too (user 25/11): the line shorter
#define QLINE_Y       196
#define QUEUE_LIST_Y  258   // the rows, under "QUEUE" and "1 of 12"
#define BIG_COVER     150   // queue off: 124-273 (the drafts, pl-Musica)
#define NEXT_Y        410   // queue off: the strip of the next song (the drafts: 410-449)
#define NEXT_H        44    // its box 40
#define TEXT_X        (LOOK_MARGIN + BIG_COVER + 18) // queue off: the texts right of the cover
#define HOLD_MS       700   // A held this long on a song: its menu (fix194; as "+" held in the list)
#define MENU_W        320   // the song's menu (multiple of 4: texture blocks); "Don't stop after this song" fits
#define MENU_ITEMS    4
#define MENU_MOVE     0
#define MENU_REMOVE   1
#define MENU_STOP     2     // "Stop after this song" (user 25/11: the old "Single")
#define MENU_CANCEL   3

// ---------------------------------------------------------------------------
// the list of songs
// ---------------------------------------------------------------------------

extern "C" int wiiRadioKbps(void); // mplayer.c: the bit rate of the radio playing
extern "C" int wiiAudioKbps(void);           // mplayer.c: the bit rate of the file playing
extern "C" const char *wiiAudioCodec(void);  // ...and its codec ("MP3"; "" unknown)

static BROWSERENTRY **songs = NULL; // what the list shows, in order
static int numSongs = 0;
static int currentSong = -1;        // the one playing, -1 if not in the list
static int listTop = 0;             // first song shown
static bool fromPlaylist = false;   // songs are the playlist, not the folder
static bool songsStale = false;     // an entry of songs[] left the playlist: collect again

// songs[] keeps pointers to entries of browserMusic. The playlist can be
// rebuilt (with the same number of songs, so the checks of the main loop
// don't notice) and its entries freed: a pointer must be checked before it
// is used, and its texts copied while the list is locked (fix142: a click
// in the list read e->file of a freed entry, DSI in strlen)
static bool SongInPlaylist(BROWSERENTRY *e)
{
	for(BROWSERENTRY *i = browserMusic.first; i && e; i = i->next)
		if(i == e)
			return true;
	return false;
}

static void SongPath(BROWSERENTRY *e, char *path)
{
	snprintf(path, MAXPATHLEN, "%s", e->file); // playlist entries keep the full path
}

// collects the songs again (the playlist or the folder) and finds the one
// playing
static void CollectSongs()
{
	fromPlaylist = (browserMusic.numEntries > 0);
	BROWSER *src = &browserMusic;

	free(songs);
	songs = NULL;
	numSongs = 0;
	currentSong = -1;

	// no playlist: only the song playing is shown (it is all that will play)
	if(!fromPlaylist || src->numEntries <= 0)
		return;

	songs = (BROWSERENTRY **)malloc(src->numEntries * sizeof(BROWSERENTRY *));
	if(!songs)
		return;

	char path[MAXPATHLEN];
	BrowserLock(); // the playlist is walked: nobody may change it meanwhile
	for(BROWSERENTRY *e = src->first; e; e = e->next)
	{
		if(numSongs >= src->numEntries)
			break;

		// the song playing: the play position, if it is the file loaded (after
		// "Remove" of the song playing it is the song before: fix194), else
		// the first entry of the file loaded
		SongPath(e, path);
		if(strcmp(path, loadedFile) == 0 && (currentSong < 0 || e == MusicPlaylistCurrent()))
			currentSong = numSongs;
		songs[numSongs++] = e;
	}
	BrowserUnlock();
	songsStale = false;
}

// copies the path and/or the name of song n; false (and songsStale) if its
// entry is no longer in the playlist
static bool SongTexts(int n, char *path, char *display, int displayLen)
{
	bool ok = false;

	if(n < 0 || n >= numSongs)
		return false;
	BrowserLock();
	if(SongInPlaylist(songs[n]))
	{
		if(path)
			SongPath(songs[n], path);
		if(display)
			GetDisplay(songs[n], display, displayLen);
		ok = true;
	}
	BrowserUnlock();
	if(!ok)
		songsStale = true;
	return ok;
}

// keeps the song playing in view (one row above it when possible)
static void ScrollToCurrent()
{
	if(currentSong >= 0)
		listTop = currentSong - 1;
	if(listTop > numSongs - PLAYER_ROWS)
		listTop = numSongs - PLAYER_ROWS;
	if(listTop < 0)
		listTop = 0;
}

// starts the song number n of the list
static void PlaySong(int n)
{
	if(n < 0 || n >= numSongs)
		return;

	char path[MAXPATHLEN], display[128];
	if(!SongTexts(n, path, display, sizeof(display)))
		return; // the playlist changed under the list: it is collected again
	snprintf(loadedFile, sizeof(loadedFile), "%s", path);
	snprintf(loadedFileDisplay, sizeof(loadedFileDisplay), "%s", display);
	MusicPlaylistFollow(loadedFile, "chosen in the music player");

	if(!mainWindow->Find(disabled))
		mainWindow->Append(disabled);
	mainWindow->SetState(STATE_DISABLED);
	ShowAction("Loading...");
	LoadNewFile();
	CancelAction();
	mainWindow->Remove(disabled);
	mainWindow->SetState(STATE_DEFAULT);
}

// ---------------------------------------------------------------------------
// the remote
// ---------------------------------------------------------------------------

enum { PAD_NONE, PAD_UP, PAD_DOWN, PAD_PLUS, PAD_MINUS, PAD_A, PAD_ONE, PAD_TWO };

// how each key repeats while it is held (times in ms). The volume works as
// in the video player (input.cpp, VOL_DELAY): one step every 30 ms.
struct PadKey
{
	int cmd;
	u32 wiimote;    // Wii Remote + Classic Controller bits
	u16 gamecube;   // GameCube pad bits (0: not used)
	u32 delay;      // first repeat after this long
	u32 every;      // then one repeat every ...
	u32 fastAfter;  // ... and, held longer than this,
	u32 fastEvery;  // one every ...
};

static const PadKey padKeys[] = {
	{ PAD_UP,    WPAD_BUTTON_UP | WPAD_CLASSIC_BUTTON_UP,       PAD_BUTTON_UP,    400, 150, 1500, 60 },
	{ PAD_DOWN,  WPAD_BUTTON_DOWN | WPAD_CLASSIC_BUTTON_DOWN,   PAD_BUTTON_DOWN,  400, 150, 1500, 60 },
	{ PAD_PLUS,  WPAD_BUTTON_PLUS | WPAD_CLASSIC_BUTTON_PLUS,   0,                 30,  30, 0, 0 },
	{ PAD_MINUS, WPAD_BUTTON_MINUS | WPAD_CLASSIC_BUTTON_MINUS, 0,                 30,  30, 0, 0 },
	{ PAD_A,     WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A,         PAD_BUTTON_A,      0,   0, 0, 0 }, // no repeat
	// the keys that change area everywhere else (AreaKeys in menu.cpp: 1 to
	// the right, 2 to the left) change song here, in the same direction
	{ PAD_ONE,   WPAD_BUTTON_1 | WPAD_CLASSIC_BUTTON_FULL_R,         PAD_TRIGGER_R,     0,   0, 0, 0 }, // no repeat
	{ PAD_TWO,   WPAD_BUTTON_2 | WPAD_CLASSIC_BUTTON_FULL_L,         PAD_TRIGGER_L,     0,   0, 0, 0 }, // no repeat
};
#define PAD_KEYS (int)(sizeof(padKeys) / sizeof(padKeys[0]))

// one command per press, then repeats while the key is held (padKeys).
// Only one key at a time: the first one pressed wins until it is released.
// (btns_d can't be used: this loop turns many times per video frame and
// would see the same press again)
// keys already down when the player opened (fix288: 1 held half a second
// opens the player, menu.cpp AreaKeys, and here it started the next song):
// ignored until they go up. Set by MenuPlayer()
static u32 padIgnoreWiimote = 0;
static u16 padIgnoreGamecube = 0;

static int PadInput()
{
	static int heldKey = -1;           // index in padKeys, -1 none
	static KeyRepeat rep = KEY_REPEAT(0, 0); // its repeat (keys.h), times from padKeys
	WPADData *wp = userInput[0].wpad;
	u32 held = wp ? remoteHeld : 0; // fix187: the copy made by UpdatePads
	u16 gc = userInput[0].pad.btns_h;

	padIgnoreWiimote &= held; // a key that went up counts again
	padIgnoreGamecube &= gc;
	held &= ~padIgnoreWiimote;
	gc &= ~padIgnoreGamecube;

	// the key being held was released
	if(heldKey >= 0 && !(held & padKeys[heldKey].wiimote) &&
		!(gc & padKeys[heldKey].gamecube))
		heldKey = -1;

	if(heldKey < 0)
	{
		for(int i = 0; i < PAD_KEYS; i++)
		{
			if((held & padKeys[i].wiimote) || (gc & padKeys[i].gamecube))
			{
				heldKey = i;
				KeyRepeat k = KEY_REPEAT_FAST(padKeys[i].delay, padKeys[i].every,
					padKeys[i].fastAfter, padKeys[i].fastEvery);
				rep = k;
				KeyRepeatUpdate(&rep, i + 1); // the press
				return padKeys[i].cmd;
			}
		}
		return PAD_NONE;
	}

	return KeyRepeatUpdate(&rep, heldKey + 1) ? padKeys[heldKey].cmd : PAD_NONE;
}

// ---------------------------------------------------------------------------
// the screen
// ---------------------------------------------------------------------------

void MenuPlayer()
{
	bool queueOn = WiiSettings.playerQueue != 0;
	// a radio (a live stream from the network: no length): the song layout
	// without the queue and without the Queue pill, "Live" in place of
	// "1 of 12" (the user, 19/11: the radio in the player A)
	bool live = false;
	auto showQueue = [&]() { return queueOn && !live; };
	int listX = LOOK_MARGIN;
	int listW = screenwidth - 2*LOOK_MARGIN;
	int play = -1; // icon shown on the play/pause button (UpdateAudiobarPlay)

	padIgnoreWiimote = userInput[0].wpad ? remoteHeld : 0; // fix288
	padIgnoreGamecube = userInput[0].pad.btns_h;

	// cover, or a dark square with a note when the song has none
	// new look: a drawn box of the theme, a white note in it
	// (sizes and places: PlaceLayout below)
	LookBox cardBox(listW, CARD_H, look.strip, 12); // queue on: the card of the song (no ring)
	LookBox coverBox(BIG_COVER, BIG_COVER, look.sel, 12); // the drafts: the colour of the chosen row, a light ring
	coverBox.SetRing(look.ring, LOOK_RING);
	GuiImageData noteData(look_icon_note_png); // the drafts: a note (the small cover)
	GuiImageData noteBigData(look_pl_note_png);
	GuiImageData noteCardData(look_plc_note_png); // ...37 px on the card (mu-Compatto) // ...and drawn at its size in the big one (67 px)
	GuiImage note(&noteData);
	note.SetTint(look.text);
	GuiImage cover;
	cover.SetVisible(false);
	cover.Watch("player cover"); // the flashes seen on the Wii (21/11)
	GuiImageData *coverData = NULL;
	u32 coverVersion = 0;

	// title, artist, album
	GuiText titleTxt(NULL, 26, look.text); // the drafts: 26, 19, 17
	titleTxt.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	titleTxt.SetScroll(SCROLL_HORIZONTAL);
	GuiText artistTxt(NULL, 19, look.text2);
	artistTxt.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	artistTxt.SetScroll(SCROLL_HORIZONTAL);
	GuiText albumTxt(NULL, 17, look.text2);
	albumTxt.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	albumTxt.SetScroll(SCROLL_HORIZONTAL);
	// "1 of 12": on the card (queue on), on a pill under the texts (queue off)
	GuiText countTxt(NULL, LOOK_TEXT2, look.text2);
	countTxt.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	LookBox countBox(80, 28, look.pill, 14);
	countBox.SetRing(look.pillRing, 2);
	char shownCountStr[32] = "";
	// queue off: the next song on a strip at the bottom
	LookBox nextBox(listW, NEXT_H - 4, look.nextStrip, 12);
	nextBox.SetRing(look.nextRing, 2); // none in the built-in themes (WiiMC Classic: user's photo 27/11)
	nextBox.SetPosition(listX, NEXT_Y);
	// the drafts: "UP NEXT" (DOPO) in the accent colour, the song, "2 of 12"
	GuiText nextLbl("UP NEXT", LOOK_TEXT2, look.accent);
	nextLbl.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	nextLbl.SetPosition(listX + 14, NEXT_Y + (NEXT_H - 4) / 2 - 240);
	GuiText nextTxt(NULL, 18, look.text);
	nextTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	nextTxt.SetPosition(listX + 14 + nextLbl.GetTextWidth() + 10, NEXT_Y + (NEXT_H - 4) / 2 - 240);
	nextTxt.SetMaxWidth(listW - nextLbl.GetTextWidth() - 140);
	GuiText nextCount(NULL, LOOK_TEXT2, look.text2);
	nextCount.SetAlignment(ALIGN_RIGHT, ALIGN_MIDDLE);
	nextCount.SetPosition(-(screenwidth - listX - listW) - 14, NEXT_Y + (NEXT_H - 4) / 2 - 240);
	u32 textVersion = nowPlayingVersion - 1; // fill them at the first turn

	// the time of the song (user's request, fix178): fix180 (user's choice
	// from a drawing and a photo of the screen) moves it from under the
	// cover into the music bar, between the buttons and the progress line:
	// elapsed time over its left end, length over its right end. While an
	// arrow is held, the elapsed time is the point the song will jump to.
	// A window of its own, drawn over the music bar, so the bar (shared with
	// the Music list) does not change. The bar: 80 px high, 30 px from the
	// bottom; wide here, 480 px (SetAudiobarWide); buttons -6-34 (moved up
	// in fix181), line at 60. The time at 38-54 (fix182: closer to the line
	// than to the buttons, user's request from a photo)
	// the drafts (pl-Musica): the times left and right of the line, white
	GuiWindow timeWin(screenwidth, screenheight);
	GuiText posTxt(NULL, 17, look.text);
	posTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	GuiText lenTxt(NULL, 17, look.text);
	lenTxt.SetAlignment(ALIGN_RIGHT, ALIGN_MIDDLE);
	// queue off (pl-Musica): at the ends of the line of the bar, 17 px;
	// queue on (mu-Compatto): on the card, 16 px, around its line
	auto placeTimes = [&]() {
		if(showQueue())
		{
			int y = QLINE_Y + 4 - screenheight / 2;
			posTxt.SetFontSize(16);
			lenTxt.SetFontSize(16);
			posTxt.SetPosition(LOOK_MARGIN + 10 + MINI_COVER + 13, y);
			lenTxt.SetPosition(-(screenwidth - (QLINE_X + QLINE_W + 47)), y); // the drafts: ends at 428
			return;
		}
		int y = WIDEBAR_TOP + WIDEBAR_LINE_Y + 4 - screenheight / 2; // the middle of the line
		posTxt.SetFontSize(17);
		lenTxt.SetFontSize(17);
		posTxt.SetPosition(LOOK_MARGIN, y);
		lenTxt.SetPosition(-LOOK_MARGIN, y);
	};
	timeWin.Append(&posTxt);
	timeWin.Append(&lenTxt);
	char shownPos[64] = "", shownLen[16] = "";
	// the line between the times: as placed while they are short ("4:12");
	// with the hours ("1:02:10") it leaves them room (user 29/11)
	auto fitLine = [&]() {
		bool clock = shownPos[0] && strspn(shownPos, "0123456789:") == strlen(shownPos);
		int pw = clock && strlen(shownPos) > 5 ? posTxt.GetTextWidth() : 0;
		int lw = strlen(shownLen) > 5 ? lenTxt.GetTextWidth() : 0;
		int l = 0, r = 0;
		if(showQueue())
		{
			int ps = LOOK_MARGIN + 10 + MINI_COVER + 13, le = QLINE_X + QLINE_W + 47;
			if(pw) l = ps + pw + 8 - QLINE_X;
			if(lw) r = (QLINE_X + QLINE_W) - (le - lw - 8);
		}
		else
		{
			int ps = LOOK_MARGIN, le = screenwidth - LOOK_MARGIN;
			if(pw) l = ps + pw + 10 - WIDEBAR_LINE_X;
			if(lw) r = (WIDEBAR_LINE_X + WIDEBAR_LINE_W) - (le - lw - 10);
		}
		AudiobarLineInset(l > 0 ? l : 0, r > 0 ? r : 0);
	};

	// the list: rows like the file list's, the playing song with the play icon
	int listY = QUEUE_LIST_Y;
	int rowW = listW - 28; // the scroll bar on the right of the rows (the drafts: 36-576)
	GuiImageData iconPlayData(look_icon_play_png); // white, tinted (new look)
	GuiText *rowTxt[PLAYER_ROWS];
	GuiText *rowNum[PLAYER_ROWS]; // the drafts: "1" lighter before the name
	GuiImageData rowNoteData(look_row_note_png); // every row: a note (26 px)
	GuiImage *rowBg[PLAYER_ROWS];
	GuiImage *rowOver[PLAYER_ROWS];
	GuiImage *rowIcon[PLAYER_ROWS];
	GuiButton *rowBtn[PLAYER_ROWS];

	for(int i = 0; i < PLAYER_ROWS; i++)
	{
		rowTxt[i] = new GuiText(NULL, LOOK_TEXT, look.text);
		rowTxt[i]->SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
		rowTxt[i]->SetPosition(68, -LOOK_ROW_GAP / 2); // placed after the number (refresh)
		rowTxt[i]->SetMaxWidth(rowW - 68 - 90);
		rowNum[i] = new GuiText(NULL, LOOK_TEXT, look.text2);
		rowNum[i]->SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
		rowNum[i]->SetPosition(52, -LOOK_ROW_GAP / 2);
		// new look: drawn rows as the file list's
		rowBg[i] = new LookBox(rowW, ROW_HEIGHT - LOOK_ROW_GAP, (i & 1) ? look.rowAlt : look.row);
		rowOver[i] = new LookBox(rowW, ROW_HEIGHT - LOOK_ROW_GAP, look.sel);
		((LookBox *)rowOver[i])->SetRing(look.ring, LOOK_RING);
		rowIcon[i] = new GuiImage(&rowNoteData);
		rowIcon[i]->SetTint(look.text);
		rowIcon[i]->SetPosition(13, (ROW_HEIGHT - LOOK_ROW_GAP - 28) / 2); // the drafts: 14 px in
		rowBtn[i] = new GuiButton(rowW, ROW_HEIGHT - LOOK_ROW_GAP);
		rowBtn[i]->SetPosition(listX, listY + i*ROW_HEIGHT);
		rowBtn[i]->SetLabel(rowTxt[i]);
		rowBtn[i]->SetLabel(rowNum[i], 1);
		rowBtn[i]->SetImage(rowBg[i]);
		rowBtn[i]->SetImageOver(rowOver[i]);
		rowBtn[i]->SetIcon(rowIcon[i]);
		rowBtn[i]->SetTrigger(trigA);
		rowBtn[i]->SetVisible(false);
		rowBtn[i]->SetState(STATE_DISABLED);
	}

	// the radio of Non-stop music under the last song (user 25/11): a row
	// with a ring, the radio's icon, its name, "Non-stop music" on the right
	LookBox nsBox(rowW, ROW_HEIGHT - LOOK_ROW_GAP, look.row, 8);
	nsBox.SetRing(look.track, 2);
	if(lookNoteStyle)
	{
		nsBox.SetFill(look.strip); // as the card of the player (a ring of 2 px
		nsBox.SetRing(look.strip, 0); // almost vanished on a CRT, user 28/11)
		nsBox.SetAlpha(lookNoteAlpha);
		nsBox.SetFlat(true);
	}
	LookBox nsStripe(4, ROW_HEIGHT - LOOK_ROW_GAP - 16, look.accent, 2); // lookNoteStyle 2
	nsStripe.SetVisible(false);
	GuiImageData nsIconData(look_ch_radio_png);
	GuiImage nsIcon(&nsIconData);
	nsIcon.SetTint(look.accent);
	GuiText nsTxt(NULL, LOOK_TEXT, look.text);
	nsTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	nsTxt.SetMaxWidth(rowW - 52 - 150);
	GuiText nsLbl("Non-stop music", 15, look.text2);
	nsLbl.SetAlignment(ALIGN_RIGHT, ALIGN_MIDDLE);
	nsBox.SetVisible(false);
	nsIcon.SetVisible(false);
	nsTxt.SetVisible(false);
	nsLbl.SetVisible(false);
	// Repeat off, not shuffled: the queue ends and the radio of Non-stop
	// music is next (with shuffle, which song is last is not known)
	auto nonStopAfterQueue = [&]() {
		return WiiSettings.musicRepeat == REPEAT_OFF && !WiiSettings.musicShuffle;
	};

	// the scroll bar of every list (libwiigui/gui_scrollbar.cpp, docs/SCROLLBAR.md),
	// where the arrows were: on the right of the rows
	GuiScrollbar listBar(PLAYER_ROWS*ROW_HEIGHT);
	listBar.SetPosition(listX + listW - 34 + 7, listY); // the drafts: its bars at 587-600
	// "QUEUE" and "1 of 12" over the rows; "♪ now" on the row of the song playing
	GuiText queueLbl("QUEUE", 17, look.accent);
	queueLbl.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	queueLbl.SetPosition(listX, 232);
	GuiText queueCount(NULL, LOOK_TEXT2, look.text2);
	queueCount.SetAlignment(ALIGN_RIGHT, ALIGN_TOP);
	queueCount.SetPosition(-LOOK_MARGIN, 232);
	GuiText nowTxt2("now", 15, look.accent);
	nowTxt2.SetAlignment(ALIGN_RIGHT, ALIGN_MIDDLE);
	GuiImageData nowNoteData(look_plm_note_png); // the font has no ♪: a little note
	GuiImage nowNote(&nowNoteData);
	nowNote.SetTint(look.accent);
	nowNote.SetScale(0.7f);

	// back to the file list: B, or "Music" in the line under the bar (the
	// drafts, pl-Musica: "Music › folder › Now playing", as the path of the
	// lists; the first part takes back to the list, lit when pointed at)
	GuiText backTxt("Music", LOOK_PATH, look.text2);
	backTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	backTxt.SetPosition(8, 2); // the drafts: the path 2 px lower than the middle of the line
	GuiText dirTxt(NULL, LOOK_PATH, look.text2); // "› folder ›"
	dirTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	GuiText nowTxt(NULL, LOOK_PATH, look.text);
	nowTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	LookBox backBoxOver(64, 36, look.sel, 18);
	backBoxOver.SetAlpha(110);
	GuiButton backBtn(64, 36);
	backBtn.SetImageOver(&backBoxOver);
	backBtn.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	backBtn.SetPosition(LOOK_MARGIN - 8, LOOK_NAV_Y);
	backBtn.SetLabel(&backTxt);
	backBtn.SetTrigger(trigA);
	backBtn.SetTrigger(trigB);
	backBtn.SetSelectable(false);

	// the right of the line (the drafts): shuffle, round, and the "Queue
	// 1/12 ▾" pill, that shows or hides the queue (lit when it is shown).
	// Repeat is the first button of the music bar
	GuiText queueTxt(NULL, 17, look.text2);
	queueTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	queueTxt.SetPosition(10, 0);
	GuiImageData queueArrowData(look_icon_dropdown_png); // the font has no ▾: the triangle of the page pill
	GuiImage queueArrow(&queueArrowData);
	queueArrow.SetTint(look.text2);
	queueArrow.SetAlignment(ALIGN_RIGHT, ALIGN_MIDDLE);
	queueArrow.SetPosition(-4, 0);
	LookBox queueBoxOff(64, 28, look.pillAlt, 12); // the pills: roles of their own (27/11)
	queueBoxOff.SetRing(look.pillRing, 2);
	LookBox queueBoxOn(64, 28, look.pillOn, 12);
	queueBoxOn.SetRing(look.pillRingOn, 2);
	LookBox queueBoxOver(64, 28, look.pill, 12);
	queueBoxOver.SetRing(look.pillRingOn, 2);
	GuiButton queueBtn(64, 28);
	int queueW = 0;
	char shownQueueStr[48] = "-";

	// Shuffle and Repeat are the two switches of the bar (user 25/11,
	// bozze-lettore): the round buttons that were up here are gone
	queueBtn.SetImageOver(&queueBoxOver);
	queueBtn.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	queueBtn.SetLabel(&queueTxt);
	queueBtn.SetIcon(&queueArrow);
	queueBtn.SetTrigger(trigA);
	queueBtn.SetSelectable(false);
	// "Queue 1/12 ▾": its width follows the text, shuffle left of it
	char shownQueueCount[16] = "";
	GuiImageData queueListData(look_vb_list_png); // queue on (mu-Compatto): "≡ Queue"
	auto setQueueLabel = [&](const char *count) {
		char t[48];
		snprintf(shownQueueCount, sizeof(shownQueueCount), "%s", count);
		bool on = showQueue();
		if(on)
			snprintf(t, sizeof(t), "%s", gettext("Queue"));
		else
			snprintf(t, sizeof(t), "%s%s%s", gettext("Queue"), count[0] ? " " : "", count);
		if(strcmp(t, shownQueueStr) == 0)
			return;
		snprintf(shownQueueStr, sizeof(shownQueueStr), "%s", t);
		queueTxt.SetText(t);
		if(on)
		{
			// the list icon (20 px) on the left, the text after it, 32 high
			queueArrow.SetImage(&queueListData);
			queueArrow.SetScale(20 / 24.0f);
			queueArrow.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
			queueArrow.SetPosition(12 - 2, 0);
			queueTxt.SetPosition(12 + 20 + 6, 0);
			queueW = 12 + 20 + 6 + queueTxt.GetTextWidth() + 12;
		}
		else
		{
			queueArrow.SetImage(&queueArrowData);
			queueArrow.SetScale(1);
			queueArrow.SetAlignment(ALIGN_RIGHT, ALIGN_MIDDLE);
			queueArrow.SetPosition(-4, 0);
			queueTxt.SetPosition(10, 0);
			queueW = 10 + queueTxt.GetTextWidth() + queueArrow.GetWidth() + 4; // the drafts: the triangle close to the text
		}
		queueTxt.SetColor(on ? look.text : look.text2);
		queueArrow.SetTint(on ? look.text : look.text2);
		int qh = on ? 32 : 28;
		queueBoxOff.SetSize(queueW, qh);
		queueBoxOn.SetSize(queueW, qh);
		queueBoxOver.SetSize(queueW, qh);
		queueBoxOn.SetRadius(16);
		queueBoxOver.SetRadius(on ? 16 : 12); // pointed at, the same corners as shown (27/11: they changed, video of the user)
		queueBtn.SetSize(queueW, qh);
		queueBtn.SetPosition(screenwidth - LOOK_MARGIN - queueW, LOOK_NAV_Y + 2 + (36 - qh) / 2);
	};
	setQueueLabel("");

	// the path: "Music › folder › Now playing" (a radio: "Online Media › station")
	char pathArea[64] = "", pathDir[128] = "", pathNow[256] = ""; // the path shown (rePath)
	auto placePath = [&](const char *area, const char *dir, const char *now) {
		char t[300];
		if(area != pathArea) snprintf(pathArea, sizeof(pathArea), "%s", area);
		if(dir != pathDir) snprintf(pathDir, sizeof(pathDir), "%s", dir ? dir : "");
		if(now != pathNow) snprintf(pathNow, sizeof(pathNow), "%s", now);
		if(showQueue())
			dir = NULL; // the queue (mu-Compatto): "Music \xe2\x80\xba Now playing"
		backTxt.SetText(area);
		nowTxt.SetMaxWidth(0);
		nowTxt.SetText(now);
		int nowW = nowTxt.GetTextWidth();
		int right = screenwidth - LOOK_MARGIN - queueW - 10; // the Queue pill
		if(live)
			right = screenwidth - LOOK_MARGIN - 36 - 10; // a radio: only the star on the right
		int x0 = LOOK_MARGIN + backTxt.GetTextWidth() + 6;
		// the folders in between shortened from the left ("… › last"), the
		// name at the end (the station, the song) whole if it can
		// (PathMiddle, menu_pathline.cpp, as the lists; user 25/11)
		int n = PathMiddle(NULL, 0, dir, 0);
		for(int keep = n; ; keep--)
		{
			char mid[300];
			PathMiddle(mid, sizeof(mid), dir, keep);
			if(mid[0])
				snprintf(t, sizeof(t), "\xe2\x80\xba %s \xe2\x80\xba", mid);
			else
				snprintf(t, sizeof(t), "\xe2\x80\xba");
			dirTxt.SetText(t);
			if(keep <= 0 || x0 + dirTxt.GetTextWidth() + 6 + nowW <= right)
				break;
		}
		int bw = backTxt.GetTextWidth() + 16;
		backBtn.SetSize(bw, 36);
		backBoxOver.SetSize(bw, 36);
		int x = x0;
		dirTxt.SetPosition(x, LOOK_NAV_Y + 20 - screenheight / 2);
		x += dirTxt.GetTextWidth() + 6;
		nowTxt.SetPosition(x, LOOK_NAV_Y + 20 - screenheight / 2);
		nowTxt.SetMaxWidth(right - x > 40 ? right - x : 40);
	};
	// the folder of the song: the name of the last folder of its path
	auto songFolder = [&](char *out, int len) {
		out[0] = 0;
		const char *end = strrchr(loadedFile, '/');
		if(!end)
			return;
		const char *start = end;
		while(start > loadedFile && start[-1] != '/')
			start--;
		int n = end - start;
		if(n <= 0 || n >= len || memchr(start, ':', n)) // the root of a device: no folder
			return;
		memcpy(out, start, n);
		out[n] = 0;
	};
	{
		char dir[128];
		songFolder(dir, sizeof(dir));
		placePath("Music", dir, "Now playing");
	}

	// A held on a song (fix194, user's choice): Move / Remove / Stop after / Cancel, on a
	// dark box over the list. Up/down and A, or the pointer; B closes it
	static const char *menuLabels[MENU_ITEMS] = { "Move", "Remove from playlist", "Stop after this song", "Cancel" };
	int menuH = MENU_ITEMS*ROW_HEIGHT + 48;
	GuiWindow menuWin(MENU_W, menuH);
	// on the list, but all on the screen (4 items since "Stop after this
	// song": it went past the bottom)
	int menuY = listY + 4;
	if(menuY + menuH > screenheight - 12)
		menuY = screenheight - 12 - menuH;
	menuWin.SetPosition(listX + (listW - MENU_W)/2, menuY);
	menuWin.SetVisible(false);
	// opaque, with a light edge: the songs behind (dimmed) must not look
	// like part of the menu (fix196, user's choice)
	// new look: one drawn box with a ring (the edge)
	GuiImage menuEdge; // nothing: the ring of the box below
	LookBox menuBox(MENU_W, menuH, look.popup, 12);
	menuBox.SetRing(look.popupLine, LOOK_RING);
	GuiText menuTitle(NULL, LOOK_TEXT2, look.text2);
	menuTitle.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	menuTitle.SetPosition(0, 10);
	menuTitle.SetMaxWidth(MENU_W - 20);
	menuWin.Append(&menuEdge);
	menuWin.Append(&menuBox);
	menuWin.Append(&menuTitle);
	GuiText *menuTxt[MENU_ITEMS];
	GuiImage *menuOver[MENU_ITEMS];
	GuiButton *menuBtn[MENU_ITEMS];
	for(int i = 0; i < MENU_ITEMS; i++)
	{
		menuTxt[i] = new GuiText(menuLabels[i], 18, look.text);
		menuOver[i] = new LookBox(MENU_W - 16, ROW_HEIGHT - LOOK_ROW_GAP, look.sel);
		((LookBox *)menuOver[i])->SetRing(look.ring, 2);
		menuBtn[i] = new GuiButton(MENU_W - 16, ROW_HEIGHT);
		menuBtn[i]->SetPosition(8, 36 + i*ROW_HEIGHT);
		menuBtn[i]->SetLabel(menuTxt[i]);
		menuBtn[i]->SetImageOver(menuOver[i]);
		menuBtn[i]->SetTrigger(trigA);
		menuBtn[i]->SetState(STATE_DISABLED);
		menuWin.Append(menuBtn[i]);
	}

	// while a song is moved: the keys
	GuiText moveHint("Up/Down: move  -  A: done  -  B: cancel", 16, (GXColor){255, 220, 100, 255});
	// on the line of "QUEUE" and "1 of 12", in the middle, just over the rows
	// it is about (user 26/11: on the line of the path the Queue pill hid it)
	moveHint.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	moveHint.SetPosition(0, 232 + 1);
	moveHint.SetMaxWidth(screenwidth - 2*LOOK_MARGIN - 2*90); // clear of "QUEUE" and "12 of 99"
	moveHint.SetVisible(false);

	// the cover picture in its box (the size of the box depends on the layout)
	auto placeCover = [&](GuiImageData *d) {
		if(!d)
			return;
		int cs = showQueue() ? MINI_COVER : BIG_COVER;
		int cx = showQueue() ? listX + 8 : listX, cy = showQueue() ? TOP + 8 : TOP + 2;
		// drawn scaled around the centre of its own size; the position is
		// the top left of the scaled picture (GetLeft/GetTop already
		// correct for the scale)
		cover.SetScale(cs, cs);
		int sw = (int)(d->GetWidth() * cover.GetScaleX());
		int sh = (int)(d->GetHeight() * cover.GetScaleY());
		cover.SetPosition(cx + (cs - sw)/2, cy + (cs - sh)/2);
	};

	// a radio (the drafts, pl-Radio): "● LIVE" on a red pill, the station
	// big, "ON AIR" and the song under it, "Listening since 12:31"
	LookBox liveBox(80, 24, (GXColor){0xc0, 0x39, 0x2b, 0xff}, 8); // the drafts: #c0392b
	GuiText liveTxt(NULL, 15, (GXColor){0xff, 0xff, 0xff, 0xff});
	{
		char t[48];
		snprintf(t, sizeof(t), "\xe2\x80\xa2 %s", gettext("LIVE"));
		liveTxt.SetText(t);
		liveBox.SetSize(liveTxt.GetTextWidth() + 18, 24);
	}
	liveTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	GuiText onAirTxt("ON AIR", LOOK_TEXT2, look.accent);
	// the artist of the song on air (the stream writes "Artist - Title")
	GuiText liveArtistTxt(NULL, 17, look.text2);
	liveArtistTxt.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	onAirTxt.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	GuiText sinceTxt(NULL, LOOK_TEXT2, look.text2);
	sinceTxt.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	GuiImageData radioData(look_pl_radio_png); // the drafts: 67 px, drawn at its size
	// the bit rate on a pill ("128 kbit/s"), the hint of the arrows, the star
	// of the lists (menu_userlists). STYLE ONLY for the arrows (they do not
	// work yet: STATO-LAVORI, "da completare")
	GuiText rateTxt(NULL, 15, look.text);
	rateTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	LookBox rateBox(80, 24, look.track, 8);
	int shownRate = -1;
	char shownRateStr[48] = "";
	// no "Reserve 100%" pill (user 24/11: it went 99-100% and said nothing;
	// a radio that fights shows its loading and reconnection, not a number)
	// the hint at the bottom (the drafts): "◀ ▶ previous / next station"; the font
	// has no triangles: two little pictures before the text
	GuiText hintTxt("previous / next station", LOOK_TEXT2, look.text2);
	hintTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	GuiImageData hintLeftData(look_pl_left_png), hintRightData(look_pl_right_png);
	GuiImage hintLeft(&hintLeftData), hintRight(&hintRightData);
	hintLeft.SetTint(look.text2);
	hintRight.SetTint(look.text2);
	{
		// the triangles: 14 px in pictures of 24, 5 px of air each side
		int hw = 14 + 6 + 14 + 6 + hintTxt.GetTextWidth();
		int hx = (screenwidth - hw) / 2, hy = 440;
		hintLeft.SetPosition(hx - 5, hy - 12);
		hintRight.SetPosition(hx + 20 - 5, hy - 12);
		hintTxt.SetPosition(hx + 40, hy - screenheight / 2);
	}
	// the star of the lists (the drafts, r1): round, track; full (the colour
	// of the chosen row, the star filled in the accent colour) when the
	// station is in one of the user's lists. A: "Save to a list"
	GuiImageData starData(look_pl_star_png), starFullData(look_pl_star_full_png);
	GuiImage starIcon(&starData);
	starIcon.SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	starIcon.SetTint(look.text);
	LookBox starBox(36, 36, look.roundButton, 18), starOver(36, 36, look.roundOn, 18);
	starOver.SetRing(look.mainRingOn, 2); // pointed at: as the other round buttons (27/11: no hover in WiiMC Classic)
	char starFile[MAXPATHLEN] = "";  // the station the star shows
	char stationName[256] = "";       // its name as shown (the title)
	auto showStar = [&](bool full) {
		starIcon.SetImage(full ? &starFullData : &starData);
		starIcon.SetTint(full ? look.accent : look.text);
		starBox.SetFill(full ? look.button : look.roundButton);
		starOver.SetFill(full ? look.button : look.roundOn);
	};
	GuiButton starBtn(36, 36);
	starBtn.SetImage(&starBox);
	starBtn.SetImageOver(&starOver);
	starBtn.SetIcon(&starIcon);
	starBtn.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	starBtn.SetPosition(screenwidth - LOOK_MARGIN - 36, LOOK_NAV_Y + 2);
	starBtn.SetTrigger(trigA);
	starBtn.SetSelectable(false);
	time_t liveSince = 0;

	// queue off (the drafts, pl-Musica): two pills under the texts, the
	// format of the song ("MP3 · 320k": the codec and the bit rate the
	// player found, mplayer.c) and the play order ("Repeat: all")
	GuiText fmtTxt(NULL, 15, look.text), ordTxt(NULL, 15, look.text);
	fmtTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	ordTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	LookBox fmtBox(64, 24, look.track, 8), ordBox(64, 24, look.track, 8);
	char shownFmt[48] = "-";
	auto placePills = [&]() {
		int y = TOP + 128;
		int fw = fmtTxt.GetTextWidth() + 18;
		fmtBox.SetSize(fw, 24);
		fmtBox.SetPosition(TEXT_X, y);
		fmtTxt.SetPosition(TEXT_X + 9, y + 12 - screenheight / 2);
		int ox = shownFmt[0] ? TEXT_X + fw + 6 : TEXT_X;
		ordBox.SetSize(ordTxt.GetTextWidth() + 18, 24);
		ordBox.SetPosition(ox, y);
		ordTxt.SetPosition(ox + 9, y + 12 - screenheight / 2);
		bool on = !showQueue() && !live;
		fmtBox.SetVisible(on && shownFmt[0]);
		fmtTxt.SetVisible(on && shownFmt[0]);
		ordBox.SetVisible(false); // the switches show the order (user 25/11)
		ordTxt.SetVisible(false);
	};
	// "MP3 \xc2\xb7 320k": the codec the player found (the extension if none),
	// the bit rate when known
	auto fmtString = [&](char *f, int len) {
		f[0] = 0;
		const char *codec = wiiAudioCodec();
		if(codec && codec[0])
			snprintf(f, len, "%s", codec);
		else
		{
			const char *dot = strrchr(loadedFile, '.');
			if(dot && !strchr(dot, '/') && strlen(dot + 1) < 8)
			{
				int n = 0;
				for(const char *c = dot + 1; *c && n < 7 && n < len - 1; c++)
					f[n++] = (*c >= 'a' && *c <= 'z') ? *c - 32 : *c;
				f[n] = 0;
			}
		}
		int kbps = live ? wiiRadioKbps() : wiiAudioKbps();
		if(f[0] && kbps > 0)
			snprintf(f + strlen(f), len - strlen(f), " \xc2\xb7 %dk", kbps);
		else if(kbps > 0)
			snprintf(f, len, "%dk", kbps);
	};
	auto setPills = [&]() {
		char f[48];
		fmtString(f, sizeof(f));
		if(strcmp(f, shownFmt) == 0)
			return;
		snprintf(shownFmt, sizeof(shownFmt), "%s", f);
		fmtTxt.SetText(f[0] ? f : NULL);
		// the order is not a pill any more: the two switches show it (user 25/11)
		ordTxt.SetText(NULL);
		placePills();
	};

	// the music bar for the layout: a radio (pl-Radio: no line, no play
	// order), the queue (mu-Compatto: on the card), the songs (pl-Musica)
	auto placeBar = [&]() {
		if(live)
			SetAudiobarWide(true, WIDEBAR_TOP + 2, true);
		else if(showQueue())
			SetAudiobarCard(listX, CARD_Y, listW, CARD_H, QLINE_X, QLINE_Y, QLINE_W);
		else
			SetAudiobarWide(true, WIDEBAR_TOP, false);
		fitLine();
	};

	// the two layouts (see CARD_H). Called with the GUI suspended
	auto placeLayout = [&]() {
		int cs, cx, cy, tx, tw;
		// first: a new picture resets the scale
		note.SetImage(live ? &radioData : (showQueue() ? &noteCardData : &noteBigData));
		if(showQueue())
		{
			// the drafts (mu-Compatto): the card 36-604 x 120-224, the cover
			// 84 at 46,130, the title (21) and the artist (17) right of it,
			// the times and the line under them; the buttons on the card's
			// right (SetAudiobarCard)
			cs = MINI_COVER; cx = listX + 10; cy = CARD_Y + 10;
			tx = cx + cs + 13;
			tw = QLINE_X + QLINE_W + 48 - tx;
			titleTxt.SetPosition(tx, CARD_Y + 13);
			artistTxt.SetPosition(tx, CARD_Y + 45);
			albumTxt.SetPosition(tx, CARD_Y + 66);
			note.SetScale(1.0f); // 37 px, drawn at its size
		}
		else
		{
			// the drafts (pl-Musica): the cover 150 px at 36,124; the texts
			// 18 px right of it; the pills at the cover's bottom
			cs = BIG_COVER; cx = listX; cy = TOP + 2;
			tx = TEXT_X;
			tw = listX + listW - tx;
			titleTxt.SetPosition(tx, TOP + 2);
			artistTxt.SetPosition(tx, TOP + 38);
			albumTxt.SetPosition(tx, TOP + 67);
			note.SetScale(1.0f); // the big note and the radio: drawn at their size (67 px)
			if(live)
			{
				// the drafts (pl-Radio): "• LIVE" at 128, the station (26), "ON
				// AIR", the song (19), its artist (17); "Listening since" and
				// the pills under the cover
				// (user 24/11: more room between "LIVE" and the station)
				liveBox.SetPosition(tx, TOP + 2);
				liveTxt.SetPosition(tx + 9, TOP + 2 + 12 - screenheight / 2);
				titleTxt.SetPosition(tx, TOP + 38);  // the station
				onAirTxt.SetPosition(tx, TOP + 81);
				artistTxt.SetPosition(tx, TOP + 107); // the song on air
				liveArtistTxt.SetPosition(tx, TOP + 136);
				sinceTxt.SetPosition(listX, TOP + 165);
			}
		}
		liveBox.SetVisible(live);
		liveTxt.SetVisible(live);
		hintTxt.SetVisible(live);
		starBtn.SetVisible(live);
		starBtn.SetState(live ? STATE_DEFAULT : STATE_DISABLED);
		rateBox.SetVisible(live && shownRate > 0);
		rateTxt.SetVisible(live && shownRate > 0);
		onAirTxt.SetVisible(live);
		liveArtistTxt.SetVisible(live);
		hintLeft.SetVisible(live);
		hintRight.SetVisible(live);
		sinceTxt.SetVisible(live && !shownPos[0]); // "Buffering" in its place while it loads
		albumTxt.SetVisible(!live && !showQueue()); // the card has no album (the drafts)
		titleTxt.SetFontSize(showQueue() ? 21 : 26);
		artistTxt.SetFontSize(showQueue() ? 17 : 19);
		artistTxt.SetColor(look.text2);
		queueLbl.SetVisible(showQueue());
		queueCount.SetVisible(showQueue());
		if(!showQueue())
		{
			nowTxt2.SetVisible(false);
			nowNote.SetVisible(false);
		}
		titleTxt.SetMaxWidth(tw);
		liveArtistTxt.SetMaxWidth(tw);
		artistTxt.SetMaxWidth(tw);
		albumTxt.SetMaxWidth(tw);
		cardBox.SetPosition(listX, CARD_Y);
		cardBox.SetVisible(showQueue());
		coverBox.SetSize(cs, cs);
		coverBox.SetPosition(cx, cy);
		// scaled around its centre: the position is the top left of the
		// scaled picture
		{
			int nw = (int)(note.GetWidth() * note.GetScaleX()), nh = (int)(note.GetHeight() * note.GetScaleY());
			note.SetPosition(cx + (cs - nw) / 2, cy + (cs - nh) / 2);
		}
		placeCover(coverData);
		countBox.SetVisible(false); // the count is on the Queue pill (the drafts)
		countTxt.SetVisible(false);
		placePills();
		nextBox.SetVisible(false); // shown with a next song (the list update)
		nextLbl.SetVisible(false);
		nextTxt.SetVisible(false);
		nextCount.SetVisible(false);
		listBar.SetVisible(showQueue());
		listBar.SetState(showQueue() ? STATE_DEFAULT : STATE_DISABLED);
		queueBtn.SetVisible(!live);
		queueBtn.SetState(live ? STATE_DISABLED : STATE_DEFAULT);
		queueBtn.SetImage(showQueue() ? &queueBoxOn : &queueBoxOff);
		placeTimes();
		fitLine();
		shownQueueStr[0] = '-'; // the pill of the queue: its other look (setQueueLabel)
		setQueueLabel(shownQueueCount);
	};

	GuiWindow w(screenwidth, screenheight);
	w.Append(&cardBox);
	w.Append(&coverBox);
	w.Append(&note);
	w.Append(&cover);
	w.Append(&titleTxt);
	w.Append(&artistTxt);
	w.Append(&albumTxt);
	w.Append(&rateBox);
	w.Append(&rateTxt);
	w.Append(&hintTxt);
	w.Append(&starBtn);
	w.Append(&liveBox);
	w.Append(&liveTxt);
	w.Append(&onAirTxt);
	w.Append(&liveArtistTxt);
	w.Append(&hintLeft);
	w.Append(&hintRight);
	w.Append(&sinceTxt);
	w.Append(&queueLbl);
	w.Append(&queueCount);
	w.Append(&fmtBox);
	w.Append(&fmtTxt);
	w.Append(&ordBox);
	w.Append(&ordTxt);
	w.Append(&countBox);
	w.Append(&countTxt);
	w.Append(&nextBox);
	w.Append(&nsBox);
	w.Append(&nsStripe);
	w.Append(&nsIcon);
	w.Append(&nsTxt);
	w.Append(&nsLbl);
	w.Append(&nextLbl);
	w.Append(&nextTxt);
	w.Append(&nextCount);
	for(int i = 0; i < PLAYER_ROWS; i++)
		w.Append(rowBtn[i]);
	w.Append(&listBar);
	w.Append(&backBtn);
	w.Append(&dirTxt);
	w.Append(&nowTxt);
	w.Append(&queueBtn);
	w.Append(&moveHint);
	placeLayout();
	setPills();
	w.Append(&nowNote); // over the rows
	w.Append(&nowTxt2);
	w.Append(&menuWin); // last: over the list

	StartSongTitles(); // titles of the playlist songs (Song Names: Song Title)

	SuspendGui();
	// the music bar with its music buttons
	audiobar->SetState(STATE_DEFAULT);
	HideAudioVolumeLevelBar();
	AudiobarPlaylistButtons(true); // the wide bar is set just below
	audiobar2->SetAlignment(ALIGN_CENTRE, ALIGN_TOP); // the buttons in the middle: nothing on their left here
	placeBar();
	// the pad is handled by this screen (see PadInput): no moving of the
	// selection between buttons, which jumped one row with left/right and two
	// with up/down
	w.SetFocus(-1);
	audiobar->SetFocus(-1);
	// the drafts: the logo stays (it was hidden: "Back to list" was in its place)
	mainWindow->Append(&w);
	mainWindow->Append(audiobar);
	mainWindow->Append(&timeWin); // after the bar: drawn over it
	ResumeGui();

	char shownFile[MAXPATHLEN] = "";
	int shownTop = -1, shownCurrent = -2, shownCount = -1;
	BROWSERENTRY *shownSel = NULL;
	bool listDirty = true;
	unsigned int titlesShown = SongTitlesVersion(); // titles read from the tags (songtitles.cpp)
	int cursor = -1;          // song chosen with the pad (-1: not used yet)
	bool padMode = false;     // the pad drives the list (the pointer doesn't
	                          // highlight rows until it moves again)
	u64 volumeShownMs = 0;    // when +/- showed the volume bar

	// fix194: A held on a song opens its menu (Move / Remove / Cancel), so
	// A on a song acts when it is let go (before: when it went down)
	enum { MODE_LIST, MODE_MENU, MODE_MOVE };
	int mode = MODE_LIST;
	int aSong = -1;             // song A went down on (cursor or row clicked), -1 none
	bool aFromPad = false;      // ...with the cursor (else with the pointer)
	KeyHold aHold = KEY_HOLD(HOLD_MS, "A on a song (its menu)"); // keys.h
	int menuChoice = 0;         // item of the menu chosen with up/down
	BROWSERENTRY *editEntry = NULL; // the song of the menu, or being moved (only compared
	                            // with songs[]: SongInPlaylist checks it before use)
	int moveFrom = -1;          // its place before Move: B puts it back
	bool bWasDown = true;       // B counts when it goes down (not one still held)

	while(menuCurrent == MENU_PLAYER && !guiShutdown)
	{
		CheckFontLevel(); // names in Japanese/Chinese/Korean: load the font for them
		usleep(THREAD_SLEEP);

		// a radio now, or no more (another song)
		{
			bool nowLive = Player_IsAudioOnly() && IsWebAddress(loadedFile) && Player_GetDuration() <= 0;
			// another station (StationStep) or its new name: the path and
			// the time again (user 25/11: the path kept the first station)
			static char liveFile[MAXPATHLEN] = "", liveName[128] = "";
			bool newStation = nowLive && strcmp(liveFile, loadedFile) != 0;
			bool newName = nowLive && strcmp(liveName, loadedFileDisplay) != 0;
			if(nowLive)
			{
				snprintf(liveFile, sizeof(liveFile), "%s", loadedFile);
				snprintf(liveName, sizeof(liveName), "%s", loadedFileDisplay);
			}
			else
				liveFile[0] = liveName[0] = 0;
			if(nowLive != live || newStation || newName)
			{
				bool sinceAgain = nowLive != live || newStation;
				live = nowLive;
				if(live && mode == MODE_LIST)
				{
					padMode = false;
					cursor = -1;
				}
				if(live && sinceAgain)
				{
					liveSince = time(NULL);
					struct tm *lt = localtime(&liveSince);
					char t[64];
					snprintf(t, sizeof(t), "%s %02d:%02d", gettext("Listening since"), lt->tm_hour, lt->tm_min);
					sinceTxt.SetText(t);
				}
				textVersion = nowPlayingVersion - 1; // the texts change places
				// the drafts (pl-Radio): "Online Media › station", the area it
				// came from lit at the top; songs: "Music › Now playing"
				{
					// menuPlayerFrom: menu.h
					const char *area = "Music";
					if(live)
						area = menuPlayerFrom == MENU_BROWSE_VIDEOS ? "Videos" :
							menuPlayerFrom == MENU_BROWSE_ONLINEMEDIA ? "Online Media" : "Music";
					char dir[128];
					songFolder(dir, sizeof(dir));
					SuspendGui();
					if(live)
					{
						// the folder of the list it came from (the drafts:
						// "Online Media › Radio › station")
						char lbl[256] = "";
						const char *in = NULL;
						if(menuPlayerFrom == MENU_BROWSE_ONLINEMEDIA)
						{
							BrowserPathLabelOnline(lbl, sizeof(lbl));
							in = strstr(lbl, " \xe2\x80\xba ");
							if(in) in += 5;
						}
						placePath(area, in, loadedFileDisplay);
					}
					else
						placePath(area, dir, "Now playing");
					TopBarShowArea(live ? menuPlayerFrom : MENU_PLAYER);
					ResumeGui();
				}
				SuspendGui();
				placeLayout();
				placeBar();
				audiobarProgressBtn->SetVisible(!live); // a radio has no line (the drafts)
				ResumeGui();
				listDirty = true;
				printf("player: %s\n", live ? "a radio (no queue, Live)" : "songs");
			}
		}

		// another song (next song, a click in the list, the end of the list)
		if(strcmp(shownFile, loadedFile) != 0 || shownSel != MusicPlaylistCurrent() ||
			browserMusic.numEntries != shownCount || songsStale)
		{
			snprintf(shownFile, sizeof(shownFile), "%s", loadedFile);
			if(!live) // the folder of the new song in the path
			{
				char dir[128];
				songFolder(dir, sizeof(dir));
				SuspendGui();
				placePath("Music", dir, "Now playing");
				setPills();
				ResumeGui();
			}
			shownSel = MusicPlaylistCurrent();
			CollectSongs();
			shownCount = browserMusic.numEntries;
			ScrollToCurrent();
			listDirty = true;
		}

		// a song title arrived (Song Names: Song Title): redraw the rows
		if(SongTitlesVersion() != titlesShown)
		{
			titlesShown = SongTitlesVersion();
			listDirty = true;
		}

		// the cover
		SongCoverPoll();
		if(SongCoverVersion() != coverVersion)
		{
			coverVersion = SongCoverVersion();
			GuiImageData *d = SongCoverDecode();
			SuspendGui();
			cover.SetVisible(false);
			cover.SetImage(d);
			if(d)
			{
				placeCover(d);
				cover.SetVisible(true);
			}
			note.SetVisible(d == NULL);
			ResumeGui();
			delete coverData; // off the screen now
			coverData = d;
		}

		// title, artist, album (filled in by the music bar)
		if(nowPlayingVersion != textVersion)
		{
			char t[3][256];
			u32 v;
			do {
				v = nowPlayingVersion;
				for(int i = 0; i < 3; i++)
					snprintf(t[i], 256, "%s", nowPlayingLine[i+1]);
			} while(v != nowPlayingVersion); // changed while copying: again
			textVersion = v;
			if(live)
			{
				// the station big, the song on air under "ON AIR"
				titleTxt.SetText(t[1][0] ? t[1] : loadedFileDisplay);
				snprintf(stationName, sizeof(stationName), "%s", t[1][0] ? t[1] : loadedFileDisplay);
				// "Artist - Title": the title, the artist under it (the drafts)
				char *dash = strstr(t[0], " - ");
				if(dash)
				{
					*dash = 0;
					artistTxt.SetText(dash + 3);
					liveArtistTxt.SetText(t[0]);
				}
				else
				{
					artistTxt.SetText(t[0][0] ? t[0] : NULL);
					liveArtistTxt.SetText(NULL);
				}
			}
			else
			{
				titleTxt.SetText(t[0][0] ? t[0] : loadedFileDisplay);
				artistTxt.SetText(t[1][0] ? t[1] : NULL);
			}
			albumTxt.SetText(t[2][0] ? t[2] : NULL);
		}

		// scrolling: the bar (a click, a drag, a page)
		listBar.SetList(numSongs, PLAYER_ROWS, listTop);
		{
			int want = listBar.TakeFirst();
			if(want >= 0 && want != listTop)
			{
				listTop = want;
				listDirty = true;
			}
		}

		// the remote: up/down move the cursor (held: faster and faster), A
		// plays it (on the song playing, or with no cursor: pause / play), left/right move in the
		// song as in the video (fix178, SeekScrubUpdate in input.cpp), +/-
		// volume (held: it keeps going, as in the video player), 1 / 2
		// next / previous song (fix176)
		{
			static SeekScrub scrub = SEEK_SCRUB_INIT;
			int arrow = 0;
			WPADData *sw = userInput[0].wpad;
			u32 swHeld = sw ? remoteHeld : 0; // fix187
			u16 gcHeld = userInput[0].pad.btns_h;
			if(mode == MODE_LIST && Player_IsAudioOnly() && Player_GetDuration() > 0)
			{
				if(swHeld & (WPAD_BUTTON_RIGHT | WPAD_CLASSIC_BUTTON_RIGHT) || gcHeld & PAD_BUTTON_RIGHT)
					arrow = 1;
				else if(swHeld & (WPAD_BUTTON_LEFT | WPAD_CLASSIC_BUTTON_LEFT) || gcHeld & PAD_BUTTON_LEFT)
					arrow = -1;
			}
			// a radio: left / right the station before / after, as the hint
			// at the bottom says (user 25/11: it did nothing)
			if(live && mode == MODE_LIST)
			{
				u32 swDown = sw ? sw->btns_d : 0;
				u16 gcDown = userInput[0].pad.btns_d;
				if(swDown & (WPAD_BUTTON_RIGHT | WPAD_CLASSIC_BUTTON_RIGHT) || gcDown & PAD_BUTTON_RIGHT)
					{ StationStep(1); listDirty = true; }
				else if(swDown & (WPAD_BUTTON_LEFT | WPAD_CLASSIC_BUTTON_LEFT) || gcDown & PAD_BUTTON_LEFT)
					{ StationStep(-1); listDirty = true; }
			}
			double seekTo = SeekScrubUpdate(&scrub, arrow, Player_GetPosition(), Player_GetDuration());
			if(seekTo >= 0 && Player_IsAudioOnly())
				Player_SeekTo((int)seekTo);

			char posStr[64] = "", lenStr[16] = "";
			if(Player_IsAudioOnly() && Player_NetStatusText(posStr, sizeof(posStr), false))
				; // "Buffering 45%" & co. in place of the position (fix285)
			else if(Player_IsAudioOnly() && Player_GetDuration() > 0)
			{
				int len = (int)Player_GetDuration();
				int pos = scrub.dir != 0 ? (int)scrub.target : (int)Player_GetPosition();
				if(pos < 0) pos = 0;
				if(pos > len) pos = len;
				if(len >= 3600) // hours only for long files
				{
					snprintf(posStr, sizeof(posStr), "%d:%02d:%02d", pos/3600, (pos/60)%60, pos%60);
					snprintf(lenStr, sizeof(lenStr), "%d:%02d:%02d", len/3600, (len/60)%60, len%60);
				}
				else
				{
					snprintf(posStr, sizeof(posStr), "%d:%02d", pos/60, pos%60);
					snprintf(lenStr, sizeof(lenStr), "%d:%02d", len/60, len%60);
				}
			}
			if(strcmp(posStr, shownPos) != 0) // only when it changes (once a second)
			{
				snprintf(shownPos, sizeof(shownPos), "%s", posStr);
				posTxt.SetText(posStr[0] ? posStr : NULL);
				fitLine();
				// a radio: "Buffering 83%" in the place of "Listening since",
				// not over it (user 25/11, photo of a station change)
				if(live)
					sinceTxt.SetVisible(posStr[0] == 0);
			}
			if(strcmp(lenStr, shownLen) != 0)
			{
				snprintf(shownLen, sizeof(shownLen), "%s", lenStr);
				lenTxt.SetText(lenStr[0] ? lenStr : NULL);
				fitLine();
			}
		}
		{
			int cmd = PadInput();

			// the pointer moved: it takes the list back. As in the lists of
			// files: only once the remote really moved (48 px from where it
			// was at the arrow press); the 12 px of before were less than a
			// resting hand shakes, so the pointer took the selection back
			WPADData *wp = userInput[0].wpad;
			if(wp && wp->ir.valid)
			{
				if(mode == MODE_LIST && padMode && !PointerHoverPaused(wp))
				{
					printf("player: the pointer moved (%d,%d): it takes the list back\n", (int)wp->ir.x, (int)wp->ir.y);
					padMode = false;
					cursor = -1;
					SuspendGui();
					for(int i = 0; i < PLAYER_ROWS; i++)
					{
						rowBtn[i]->SetClickable(true);
						if(rowBtn[i]->GetState() == STATE_SELECTED)
							rowBtn[i]->ResetState();
					}
					ResumeGui();
				}
			}

			u32 heldNow = wp ? remoteHeld : 0;
			u16 gcNow = userInput[0].pad.btns_h;
			bool aDown = (heldNow & (WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A)) || (gcNow & PAD_BUTTON_A);
			bool bDown = (heldNow & (WPAD_BUTTON_B | WPAD_CLASSIC_BUTTON_B)) || (gcNow & PAD_BUTTON_B);
			bool bPressed = bDown && !bWasDown;
			bWasDown = bDown;

			if(mode == MODE_MENU)
			{
				int choose = -1;
				if(cmd == PAD_UP || cmd == PAD_DOWN)
				{
					menuChoice += (cmd == PAD_DOWN) ? 1 : -1;
					if(menuChoice < 0) menuChoice = 0;
					if(menuChoice >= MENU_ITEMS) menuChoice = MENU_ITEMS - 1;
					SuspendGui();
					for(int i = 0; i < MENU_ITEMS; i++)
						menuBtn[i]->SetState(i == menuChoice ? STATE_SELECTED : STATE_DEFAULT);
					ResumeGui();
				}
				else if(cmd == PAD_A)
				{
					// with the pointer on the menu its click decides (it may come
					// a turn later than the key): A takes the item chosen with
					// up/down only when the pointer is elsewhere
					bool onMenu = wp && wp->ir.valid && menuWin.IsInside((int)wp->ir.x, (int)wp->ir.y);
					if(!onMenu)
						choose = menuChoice;
				}
				for(int i = 0; i < MENU_ITEMS; i++)
				{
					if(menuBtn[i]->GetState() == STATE_CLICKED)
					{
						menuBtn[i]->ResetState();
						choose = i;
					}
				}
				if(bPressed)
					choose = MENU_CANCEL;
				if(cmd != PAD_PLUS && cmd != PAD_MINUS)
					cmd = PAD_NONE; // the volume still works

				if(choose >= 0)
				{
					SuspendGui();
					menuWin.SetVisible(false);
					for(int i = 0; i < MENU_ITEMS; i++)
						menuBtn[i]->SetState(STATE_DISABLED);
					backBtn.SetState(STATE_DEFAULT);
					queueBtn.SetState(STATE_DEFAULT);
					ResumeGui();
					mode = MODE_LIST;
					listDirty = true;

					BrowserLock();
					bool still = SongInPlaylist(editEntry);
					BrowserUnlock();
					if(!still)
						choose = MENU_CANCEL; // the playlist changed meanwhile: nothing to do

					if(choose == MENU_STOP)
					{
						// on the song, or off again if it was on it
						MusicStopAfter(MusicStopsAfter() == editEntry ? NULL : editEntry);
						editEntry = NULL;
					}
					else if(choose == MENU_REMOVE)
					{
						MusicPlaylistRemoveEntry(editEntry);
						editEntry = NULL;
						CollectSongs();
						shownCount = browserMusic.numEntries; // already collected
						shownSel = MusicPlaylistCurrent();
						if(cursor >= numSongs) cursor = numSongs - 1;
						if(listTop > numSongs - PLAYER_ROWS) listTop = numSongs - PLAYER_ROWS;
						if(listTop < 0) listTop = 0;
					}
					else if(choose == MENU_MOVE)
					{
						moveFrom = -1;
						for(int i = 0; i < numSongs; i++)
							if(songs[i] == editEntry) moveFrom = i;
						if(moveFrom >= 0)
						{
							mode = MODE_MOVE;
							cursor = moveFrom;
							padMode = true; // the rows don't follow the pointer meanwhile
							SuspendGui();
							for(int i = 0; i < PLAYER_ROWS; i++)
								rowBtn[i]->SetClickable(false);
							moveHint.SetVisible(true);
							backBtn.SetState(STATE_DISABLED); // B puts the song back, not leaves
							queueBtn.SetState(STATE_DISABLED);
							ResumeGui();
						}
					}
					else
						editEntry = NULL;
				}
			}
			else if(mode == MODE_MOVE)
			{
				bool done = false;
				if(cmd == PAD_UP || cmd == PAD_DOWN)
					MusicPlaylistMove(editEntry, cmd == PAD_DOWN ? 1 : -1);
				else if(cmd == PAD_A)
					done = true;
				if(bPressed)
				{
					// back where it was
					CollectSongs();
					int at = -1;
					for(int i = 0; i < numSongs; i++)
						if(songs[i] == editEntry) at = i;
					while(at >= 0 && at != moveFrom && MusicPlaylistMove(editEntry, at < moveFrom ? 1 : -1))
						at += (at < moveFrom) ? 1 : -1;
					done = true;
				}
				if(cmd != PAD_PLUS && cmd != PAD_MINUS)
					cmd = PAD_NONE;

				// the list in its new order, the cursor on the song moved
				CollectSongs();
				shownCount = browserMusic.numEntries;
				shownSel = MusicPlaylistCurrent();
				int at = -1;
				for(int i = 0; i < numSongs; i++)
					if(songs[i] == editEntry) at = i;
				if(at < 0)
					done = true; // it left the playlist meanwhile
				else
				{
					cursor = at;
					if(cursor < listTop) listTop = cursor;
					if(cursor >= listTop + PLAYER_ROWS) listTop = cursor - PLAYER_ROWS + 1;
				}
				listDirty = true;
				if(done)
				{
					mode = MODE_LIST;
					editEntry = NULL;
					SuspendGui();
					moveHint.SetVisible(false);
					backBtn.SetState(STATE_DEFAULT);
					queueBtn.SetState(STATE_DEFAULT);
					ResumeGui();
				}
			}

			if(cmd == PAD_A && padMode)
			{
				// acts when A is let go, or opens the menu if A is held (below)
				if(cursor >= 0 && cursor < numSongs)
				{
					aSong = cursor;
					aFromPad = true;
					KeyHoldDown(&aHold);
				}
				cmd = PAD_NONE;
			}
			else if(cmd == PAD_A)
			{
				// fix179 (user's request): A pauses / plays the song, as in the
				// video, unless the pointer is on something A presses: a row,
				// the scroll bar of the list, the bars, the area buttons at the top
				bool onSomething = false;
				if(wp && wp->ir.valid)
				{
					int ix = (int)wp->ir.x, iy = (int)wp->ir.y;
					onSomething = iy < TOP || audiobar->IsInside(ix, iy) || backBtn.IsInside(ix, iy) ||
						(!live && queueBtn.IsInside(ix, iy)) || (showQueue() && listBar.IsInside(ix, iy));
					for(int i = 0; i < PLAYER_ROWS && !onSomething; i++)
						onSomething = rowBtn[i]->IsVisible() && rowBtn[i]->IsInside(ix, iy);
				}
				if(!onSomething && Player_IsAudioOnly())
					Player_TogglePause();
				cmd = PAD_NONE;
			}

			// A on a song: let go soon, it plays (or pauses the song playing);
			// held, the song's menu
			if(aSong >= 0 && mode == MODE_LIST)
			{
				if(!aDown)
				{
					KeyHoldUp(&aHold);
					int n = aSong;
					aSong = -1;
					if(n == currentSong && Player_IsAudioOnly())
					{
						if(aFromPad)
							Player_TogglePause(); // fix176 (the pointer on it: already playing)
					}
					else
						PlaySong(n);
					listDirty = true; // row states were reset by the loading
				}
				else if(KeyHoldLong(&aHold))
				{
					int n = aSong;
					aSong = -1;
					char name[256];
					if(SongTexts(n, NULL, name, sizeof(name)))
					{
						editEntry = songs[n];
						menuChoice = 0;
						SuspendGui();
						menuTitle.SetText(name);
						menuTxt[MENU_STOP]->SetText(MusicStopsAfter() == editEntry ?
							"Don't stop after this song" : "Stop after this song");
						// the songs stay, dimmed and off (fix196: seen through the
						// menu, the cursor seemed to move on them)
						for(int i = 0; i < PLAYER_ROWS; i++)
						{
							if(rowBtn[i]->IsVisible())
								rowTxt[i]->SetColor((GXColor){110, 110, 110, 255});
							rowIcon[i]->SetAlpha(90);
							rowBtn[i]->SetState(STATE_DISABLED);
						}
						listBar.SetState(STATE_DISABLED);
						backBtn.SetState(STATE_DISABLED); // B closes the menu, not the screen
						queueBtn.SetState(STATE_DISABLED);
						for(int i = 0; i < MENU_ITEMS; i++)
							menuBtn[i]->SetState(i == 0 ? STATE_SELECTED : STATE_DEFAULT);
						menuWin.SetVisible(true);
						ResumeGui();
						mode = MODE_MENU;
					}
				}
			}

			if(cmd == PAD_ONE)
			{
				AudioNextSong(); // in the play order, as the button of the bar
				listDirty = true;
			}
			else if(cmd == PAD_TWO)
			{
				// the song before in the list; the first one starts again
				if(live && StationStep(-1))
					; // a radio: the station before (user 25/11)
				else if(currentSong > 0)
					PlaySong(currentSong - 1);
				else if(Player_IsAudioOnly())
					Player_SeekTo(0);
				listDirty = true;
			}

			if(!showQueue() && (cmd == PAD_UP || cmd == PAD_DOWN))
				cmd = PAD_NONE; // no queue on the screen: nothing to move on

			if((cmd == PAD_UP || cmd == PAD_DOWN) && !padMode)
			{
				// rows stop following the pointer, so it can't leave a second
				// highlight behind (the cursor seemed to jump back)
				padMode = true;
				SuspendGui();
				for(int i = 0; i < PLAYER_ROWS; i++)
				{
					rowBtn[i]->SetClickable(false);
					if(rowBtn[i]->GetState() == STATE_SELECTED)
						rowBtn[i]->ResetState();
				}
				ResumeGui();
				cursor = -1; // starts on the song playing
			}
			if(cmd == PAD_UP || cmd == PAD_DOWN)
			{
				if(wp)
					PointerKeyNav(wp); // the pointer waits until the remote really moves
				if(cursor < 0)
					cursor = currentSong >= 0 ? currentSong : listTop;
				else
					cursor += (cmd == PAD_DOWN) ? 1 : -1;
				if(cursor >= numSongs) cursor = numSongs - 1;
				if(cursor < 0) cursor = 0;
				if(cursor < listTop) listTop = cursor;
				if(cursor >= listTop + PLAYER_ROWS) listTop = cursor - PLAYER_ROWS + 1;
				listDirty = true;
				printf("player: cursor on song %d of %d\n", cursor + 1, numSongs);
			}
			else if(cmd == PAD_PLUS || cmd == PAD_MINUS)
			{
				WiiSettings.volume += (cmd == PAD_PLUS) ? 1 : -1; // repeats while held
				if(WiiSettings.volume > 100) WiiSettings.volume = 100;
				if(WiiSettings.volume < 0) WiiSettings.volume = 0;
				Player_SetVolume(WiiSettings.volume);
				volumePopup->Show(WiiSettings.volume); // the window in the middle (look.h)
				volumeShownMs = gettime();
			}
			if(volumeShownMs && diff_usec(volumeShownMs, gettime()) > 2000000)
			{
				volumeShownMs = 0;
				HideAudioVolumeLevelBar();
			}
		}

		if(listDirty || listTop != shownTop || currentSong != shownCurrent)
		{
			listDirty = false;
			shownTop = listTop;
			shownCurrent = currentSong;
			SuspendGui();

			// "1 of 12", and the next song (queue off)
			{
				char cnt[32] = "";
				if(live)
					cnt[0] = 0; // the red LIVE pill says it
				else if(currentSong >= 0 && numSongs > 1)
					snprintf(cnt, sizeof(cnt), "%d %s %d", currentSong + 1, gettext("of"), numSongs);
				if(strcmp(cnt, shownCountStr) != 0)
				{
					snprintf(shownCountStr, sizeof(shownCountStr), "%s", cnt);
				}
				// the drafts: "Queue 1/12 ▾"
				{
					char q[16] = "";
					if(!live && currentSong >= 0 && numSongs > 1)
						snprintf(q, sizeof(q), "%d/%d", currentSong + 1, numSongs);
					setQueueLabel(q);
				}

				// in the list order: only with the orders that follow it
				// (shuffle picks at random, repeat one stays on the song)
				int nx = -1;
				char nextName[256];
				if(!showQueue() && !live && currentSong >= 0 && currentSong + 1 < numSongs &&
					!WiiSettings.musicShuffle && WiiSettings.musicRepeat != REPEAT_ONE &&
					SongTexts(currentSong + 1, NULL, nextName, sizeof(nextName)))
					nx = currentSong + 1;
				if(nx >= 0)
				{
					char c[32];
					snprintf(c, sizeof(c), "%d %s %d", nx + 1, gettext("of"), numSongs);
					nextTxt.SetText(nextName);
					nextCount.SetText(c);
				}
				// the last song: the radio of Non-stop music after it (user 25/11);
				// not after a radio (user 26/11: started in Online Media, it said
				// the Non-stop radio came next: that is only for the music queue)
				else if(!showQueue() && !live && nonStopAfterQueue() &&
					currentSong == numSongs - 1 && NonStopNext(nextName, sizeof(nextName)))
				{
					nx = numSongs;
					nextTxt.SetText(nextName);
					nextCount.SetText(gettext("Non-stop music"));
				}
				nextBox.SetVisible(nx >= 0);
				nextLbl.SetVisible(nx >= 0);
				nextTxt.SetVisible(nx >= 0);
				nextCount.SetVisible(nx >= 0);
			}

			int nowShownRow = -1; // the row with "♪ now"
			for(int i = 0; i < PLAYER_ROWS; i++)
			{
				int n = listTop + i;
				if(!showQueue())
				{
					rowBtn[i]->SetVisible(false); // queue off
					rowBtn[i]->SetState(STATE_DISABLED);
					continue;
				}
				rowIcon[i]->SetAlpha(mode == MODE_MENU ? 90 : 255);
				if(n < numSongs)
				{
					char name[256];
					if(!SongTexts(n, NULL, name, sizeof(name)))
						name[0] = 0; // collected again on the next turn
					rowTxt[i]->SetText(name);
					char num[12];
					snprintf(num, sizeof(num), "%d", n + 1);
					rowNum[i]->SetText(num);
					rowTxt[i]->SetPosition(52 + rowNum[i]->GetTextWidth() + 8, -LOOK_ROW_GAP / 2);
					GXColor c = look.text;
					if(mode == MODE_MENU)
						c = (GXColor){110, 110, 110, 255}; // dimmed under the song's menu (fix196)
					else if(mode == MODE_MOVE && songs[n] == editEntry)
						c = (GXColor){255, 220, 100, 255}; // the song being moved
					rowTxt[i]->SetColor(c);
					if(n == currentSong) // the drafts: "♪ now" on its right
					{
						int ry = listY + i * ROW_HEIGHT + (ROW_HEIGHT - LOOK_ROW_GAP) / 2;
						nowTxt2.SetPosition(-(screenwidth - listX - rowW) - 14, ry - screenheight / 2);
						int nx = listX + rowW - 14 - nowTxt2.GetTextWidth() - 4 - 14;
						nowNote.SetPosition(nx, ry - 7);
						nowShownRow = i;
					}
					rowBtn[i]->SetVisible(true);
					if(rowBtn[i]->GetState() == STATE_DISABLED && mode != MODE_MENU)
						rowBtn[i]->SetState(STATE_DEFAULT);
				}
				else if(i == 0 && numSongs == 0 && loadedFile[0])
				{
					// no playlist: just the song playing, not clickable
					rowTxt[i]->SetText(loadedFileDisplay);
					rowTxt[i]->SetColor(look.text);
					rowNum[i]->SetText("1");
					rowTxt[i]->SetPosition(52 + rowNum[i]->GetTextWidth() + 8, -LOOK_ROW_GAP / 2);
					{
						int ry = listY + (ROW_HEIGHT - LOOK_ROW_GAP) / 2;
						nowTxt2.SetPosition(-(screenwidth - listX - rowW) - 14, ry - screenheight / 2);
						nowNote.SetPosition(listX + rowW - 14 - nowTxt2.GetTextWidth() - 4 - 14, ry - 7);
						nowShownRow = 0;
					}
					rowBtn[i]->SetVisible(true);
					rowBtn[i]->SetState(STATE_DISABLED);
				}
				else
				{
					rowBtn[i]->SetVisible(false);
					rowBtn[i]->SetState(STATE_DISABLED);
				}
			}
			nowTxt2.SetVisible(showQueue() && nowShownRow >= 0);
			nowNote.SetVisible(showQueue() && nowShownRow >= 0);
			// under the last song of the queue: the radio of Non-stop music
			// (user 25/11, bozze-lettore A3), when there is room for it
			{
				char ns[256];
				int k = numSongs - listTop;
				bool on = showQueue() && !live && numSongs > 0 && k >= 0 && k < PLAYER_ROWS &&
					nonStopAfterQueue() && NonStopNext(ns, sizeof(ns));
				if(on)
				{
					int y = listY + k * ROW_HEIGHT;
					nsBox.SetPosition(listX, y);
					nsStripe.SetPosition(listX + 8, y + 8);
					int in = lookNoteStyle == 2 ? 8 : 0; // room for the stripe
					nsIcon.SetPosition(listX + 14 + in, y + (ROW_HEIGHT - LOOK_ROW_GAP - 24) / 2);
					nsTxt.SetText(ns);
					nsTxt.SetPosition(listX + 52 + in, y + (ROW_HEIGHT - LOOK_ROW_GAP) / 2 - screenheight / 2);
					nsLbl.SetPosition(-(screenwidth - listX - rowW) - 14, y + (ROW_HEIGHT - LOOK_ROW_GAP) / 2 - screenheight / 2);
				}
				nsBox.SetVisible(on);
				nsStripe.SetVisible(on && lookNoteStyle == 2);
				nsIcon.SetVisible(on);
				nsTxt.SetVisible(on);
				nsLbl.SetVisible(on);
			}
			{
				char q[32] = "";
				if(currentSong >= 0 && numSongs > 0) // the drafts: "1 of 12 · 41:20" (the total: TO COMPLETE)
					snprintf(q, sizeof(q), "%d %s %d", currentSong + 1, gettext("of"), numSongs);
				queueCount.SetText(q[0] ? q : NULL);
			}
			listBar.SetState(mode != MODE_MENU && showQueue() ? STATE_DEFAULT : STATE_DISABLED); // not while the song menu is open
			if(showQueue() && mode != MODE_MENU && padMode && cursor >= listTop && cursor < listTop + PLAYER_ROWS && cursor < numSongs)
			{
				for(int i = 0; i < PLAYER_ROWS; i++)
					if(rowBtn[i]->GetState() == STATE_SELECTED)
						rowBtn[i]->ResetState();
				rowBtn[cursor - listTop]->SetState(STATE_SELECTED); // A plays it
			}
			ResumeGui();
		}

		// a song of the list clicked
		for(int i = 0; i < PLAYER_ROWS; i++)
		{
			if(rowBtn[i]->GetState() != STATE_CLICKED)
				continue;
			rowBtn[i]->ResetState();
			// acts when A is let go, or opens the menu if A is held (fix194)
			if(mode == MODE_LIST && aSong < 0 && listTop + i < numSongs)
			{
				aSong = listTop + i;
				aFromPad = false;
				KeyHoldDown(&aHold);
			}
			break;
		}

		if(queueBtn.GetState() == STATE_CLICKED)
		{
			queueBtn.ResetState();
			if(mode == MODE_LIST && !live)
			{
				queueOn = !queueOn;
				WiiSettings.playerQueue = queueOn ? 1 : 0; // kept for the next time
				padMode = false;
				cursor = -1;
				SuspendGui();
				for(int i = 0; i < PLAYER_ROWS; i++)
					rowBtn[i]->SetClickable(true);
				placeLayout();
				placeBar();
				placePath(pathArea, pathDir, pathNow); // with or without the folder
				ResumeGui();
				ScrollToCurrent();
				listDirty = true;
			}
		}

		if(backBtn.GetState() == STATE_CLICKED)
		{
			backBtn.ResetState();
			ChangeMenu(menuPlayerFrom); // back to the file list it came from (not
			// UndoChangeMenu: after the settings that went back to them, in a loop)
		}

		// Home: the file list stops the music (as when Home is pressed there)
		if(PlayerRequestPending(PLAYER_REQ_STOP_AUDIO))
			ChangeMenu(menuPlayerFrom);

		// the bar's own title lines: the player shows them bigger (but the
		// screensaver borrows them)
		if(!ssIsActive && audiobarNowPlayingBtn->IsVisible())
			audiobarNowPlayingBtn->SetVisible(false);

		// the music bar's buttons
		UpdateAudiobarPlay(MENU_BROWSE_MUSIC, &play);
		UpdateAudiobarSong();

		// starting a song re-enables the whole screen (mainWindow->SetState
		// passes STATE_DEFAULT to every element): the hidden logo became
		// clickable again under "Back to list" and opened the credits. Keep
		// it off.
		// a radio (the drafts): on the right of "Listening since" its codec
		// and bit rate ("AAC \xc2\xb7 64k")
		if(live)
		{
			int r = wiiRadioKbps();
			char t[48];
			fmtString(t, sizeof(t)); // "AAC \xc2\xb7 64k"
			if(r != shownRate || strcmp(t, shownRateStr) != 0)
			{
				shownRate = r;
				snprintf(shownRateStr, sizeof(shownRateStr), "%s", t);
				SuspendGui();
				rateTxt.SetText(t);
				int y = TOP + 164, x = listX + listW;
				int rw = rateTxt.GetTextWidth() + 18;
				rateBox.SetSize(rw, 24);
				rateBox.SetPosition(x - rw, y);
				rateTxt.SetPosition(x - rw + 9, y + 12 - screenheight / 2);
				rateBox.SetVisible(t[0] != 0);
				rateTxt.SetVisible(t[0] != 0);
				ResumeGui();
			}
		}
		// a song: its codec and bit rate, known once the player has started it
		if(!live)
		{
			char f[48];
			fmtString(f, sizeof(f));
			if(strcmp(f, shownFmt) != 0)
			{
				SuspendGui();
				setPills();
				ResumeGui();
			}
		}
		// the star: full when the station is in a list (read when the station
		// changes and after the panel)
		if(live && strcmp(starFile, loadedFile) != 0)
		{
			snprintf(starFile, sizeof(starFile), "%s", loadedFile);
			bool full = UserListsHaveAny(loadedFile);
			SuspendGui();
			showStar(full);
			ResumeGui();
		}
		if(starBtn.GetState() == STATE_CLICKED)
		{
			starBtn.ResetState();
			char url[MAXPATHLEN], logo[512];
			snprintf(url, sizeof(url), "%s", loadedFile);
			RadioCoverLogo(logo, sizeof(logo));
			// the name the station had in the list it was opened from (user
			// 24/11: the server's name is often missing or another one, and
			// the station had to be renamed every time); the server's name
			// only when the list had none
			const char *name = (loadedFileDisplay[0] && !IsWebAddress(loadedFileDisplay)) ? loadedFileDisplay
				: stationName[0] ? stationName : loadedFileDisplay;
			SaveToListPanel(url, name, logo, screenwidth - LOOK_MARGIN, starBtn.GetTop() + 44, USERLIST_RADIO);
			bool full = UserListsHaveAny(url);
			SuspendGui();
			showStar(full);
			ResumeGui();
		}

		// Shuffle or Repeat changed (in Settings, or by a key): the switches
		{
			static int shownSwitches = -1;
			int now = WiiSettings.musicShuffle * 4 + WiiSettings.musicRepeat;
			if(now != shownSwitches)
			{
				shownSwitches = now;
				SuspendGui();
				UpdateAudiobarModeBtn();
				ResumeGui();
			}
		}
		SIM_FRAME(); // the simulator draws the screen here (nothing on the Wii)
	}

	// "Back to list" is where the WiiMC logo is: wait until A is let go,
	// or the same press clicked the logo as soon as it came back (credits
	// over the list)
	for(int waited = 0; waited < 1500 && userInput[0].wpad &&
		(remoteHeld & (WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A)); waited += 10)
		usleep(10000);

	StopSongTitles();
	SuspendGui();
	mainWindow->Remove(&timeWin);
	mainWindow->Remove(audiobar);
	seekPreview = -1; // left with an arrow held: the music bar shows the song again
	mainWindow->Remove(&w);
	cover.SetImage(NULL);
	delete coverData;
	for(int i = 0; i < MENU_ITEMS; i++)
	{
		delete menuBtn[i];
		delete menuTxt[i];
		delete menuOver[i];
	}
	for(int i = 0; i < PLAYER_ROWS; i++)
	{
		delete rowBtn[i];
		delete rowTxt[i];
		delete rowNum[i];
		delete rowBg[i];
		delete rowOver[i];
		delete rowIcon[i];
	}
	free(songs);
	songs = NULL;
	numSongs = 0;
	// the title lines were hidden here (shown bigger above): the list shows
	// them again, and clicking them brings back the player
	if(Player_IsAudioOnly())
		audiobarNowPlayingBtn->SetVisible(true);
	SetAudiobarWide(false); // back to the strip of the file list (places audiobar2 too)
	audiobar->SetFocus(0);
	logoBtn->SetVisible(true);
	logoBtn->SetState(STATE_DEFAULT);
	ResumeGui();
}
