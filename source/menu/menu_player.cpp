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
#include <wiiuse/wpad.h>
#include <ogc/lwp_watchdog.h>

#include "libwiigui/gui.h"
#include "menu.h"
#include "songtitles.h"  // SongTitlesVersion
#include "menu_internal.h"
#include "wiimc.h"
#include "settings.h"
#include "fileop.h"
#include "filebrowser.h"
#include "musicplaylist.h"
#include "utils/gettext.h"
#include "player.h"
#include "input.h"     // SeekScrubUpdate, seekPreview

#define PLAYER_ROWS   5     // songs shown in the list (the music bar starts at y 370)
#define ROW_HEIGHT    32
#define COVER_SIZE    232
#define MARGIN        56    // from the screen edges (CRT overscan cuts the sides)
#define TOP           96    // below the navigation bar
#define HOLD_MS       700   // A held this long on a song: its menu (fix194; as "+" held in the list)
#define MENU_W        240   // the song's menu (multiple of 4: texture blocks)
#define MENU_ITEMS    3

// ---------------------------------------------------------------------------
// the list of songs
// ---------------------------------------------------------------------------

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
		if(strcmp(path, loadedFile) == 0 && (currentSong < 0 || e == browserMusic.selIndex))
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
	browserMusic.selIndex = MusicPlaylistFindIndex(loadedFile);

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
	static u64 heldSince = 0, lastRepeat = 0;
	WPADData *wp = userInput[0].wpad;
	u32 held = wp ? remoteHeld : 0; // fix187: the copy made by UpdatePads
	u16 gc = userInput[0].pad.btns_h;
	u64 now = gettime();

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
				heldSince = lastRepeat = now;
				return padKeys[i].cmd;
			}
		}
		return PAD_NONE;
	}

	const PadKey *k = &padKeys[heldKey];
	if(k->every == 0)
		return PAD_NONE;
	u32 held_ms = diff_usec(heldSince, now) / 1000;
	u32 since_ms = diff_usec(lastRepeat, now) / 1000;
	u32 every = (k->fastAfter && held_ms > k->fastAfter) ? k->fastEvery : k->every;
	if(held_ms >= k->delay && since_ms >= every)
	{
		lastRepeat = now;
		return k->cmd;
	}
	return PAD_NONE;
}

// ---------------------------------------------------------------------------
// the screen
// ---------------------------------------------------------------------------

void MenuPlayer()
{
	int listX = MARGIN + COVER_SIZE + 24;
	int listW = screenwidth - MARGIN - listX;
	int play = -1; // icon shown on the play/pause button (UpdateAudiobarPlay)

	padIgnoreWiimote = userInput[0].wpad ? remoteHeld : 0; // fix288
	padIgnoreGamecube = userInput[0].pad.btns_h;

	// cover, or a dark square with a note when the song has none
	GuiImage coverBox(COVER_SIZE, COVER_SIZE, (GXColor){0, 0, 0, 96});
	coverBox.SetPosition(MARGIN, TOP + 4);
	GuiImageData noteData(nav_music_png);
	GuiImage note(&noteData);
	note.SetPosition(MARGIN + (COVER_SIZE - note.GetWidth())/2, TOP + 4 + (COVER_SIZE - note.GetHeight())/2);
	GuiImage cover;
	cover.SetVisible(false);
	GuiImageData *coverData = NULL;
	u32 coverVersion = 0;

	// title, artist, album
	GuiText titleTxt(NULL, 22, (GXColor){255, 255, 255, 255});
	titleTxt.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	titleTxt.SetPosition(listX, TOP + 4);
	titleTxt.SetMaxWidth(listW);
	titleTxt.SetScroll(SCROLL_HORIZONTAL);
	GuiText artistTxt(NULL, 18, (GXColor){210, 210, 210, 255});
	artistTxt.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	artistTxt.SetPosition(listX, TOP + 32);
	artistTxt.SetMaxWidth(listW);
	artistTxt.SetScroll(SCROLL_HORIZONTAL);
	GuiText albumTxt(NULL, 16, (GXColor){160, 160, 160, 255});
	albumTxt.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	albumTxt.SetPosition(listX, TOP + 56);
	albumTxt.SetMaxWidth(listW);
	albumTxt.SetScroll(SCROLL_HORIZONTAL);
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
	int barLeft = (screenwidth - 480) / 2;
	int barTop = screenheight - 30 - 80;
	GuiWindow timeWin(screenwidth, screenheight);
	GuiText posTxt(NULL, 16, (GXColor){210, 210, 210, 255});
	posTxt.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	posTxt.SetPosition(barLeft + 12, barTop + 41); // fix294: under the bar's background (ends at 38)
	GuiText lenTxt(NULL, 16, (GXColor){210, 210, 210, 255});
	lenTxt.SetAlignment(ALIGN_RIGHT, ALIGN_TOP);
	lenTxt.SetPosition(-(screenwidth - barLeft - 480) - 12, barTop + 41);
	timeWin.Append(&posTxt);
	timeWin.Append(&lenTxt);
	char shownPos[64] = "", shownLen[16] = "";

	// the list: rows like the file list's, the playing song with the play icon
	int listY = TOP + 84;
	int rowW = listW - 40; // the arrows to scroll go on the right of the rows
	GuiImageData rowBgData(bg_entry_png);
	GuiImageData rowOverData(bg_entry_over_png);
	GuiImageData iconPlayData(icon_play_png);
	GuiText *rowTxt[PLAYER_ROWS];
	GuiImage *rowBg[PLAYER_ROWS];
	GuiImage *rowOver[PLAYER_ROWS];
	GuiImage *rowIcon[PLAYER_ROWS];
	GuiButton *rowBtn[PLAYER_ROWS];

	for(int i = 0; i < PLAYER_ROWS; i++)
	{
		rowTxt[i] = new GuiText(NULL, 18, (GXColor){255, 255, 255, 255});
		rowTxt[i]->SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
		rowTxt[i]->SetPosition(36, -2);
		rowTxt[i]->SetMaxWidth(rowW - 48);
		rowBg[i] = new GuiImage(&rowBgData);
		rowBg[i]->SetTile(rowW/16);
		rowOver[i] = new GuiImage(&rowOverData);
		rowOver[i]->SetTile(rowW/16);
		rowOver[i]->SetPosition(0, -2);
		rowIcon[i] = new GuiImage;
		rowIcon[i]->SetPosition(2, -2);
		rowBtn[i] = new GuiButton(rowW, ROW_HEIGHT);
		rowBtn[i]->SetPosition(listX, listY + i*ROW_HEIGHT);
		rowBtn[i]->SetLabel(rowTxt[i]);
		rowBtn[i]->SetImage(rowBg[i]);
		rowBtn[i]->SetImageOver(rowOver[i]);
		rowBtn[i]->SetIcon(rowIcon[i]);
		rowBtn[i]->SetTrigger(trigA);
		rowBtn[i]->SetVisible(false);
		rowBtn[i]->SetState(STATE_DISABLED);
	}

	// arrows to scroll the list with the pointer
	GuiImageData upData(arrow_up_png), upOverData(arrow_up_over_png);
	GuiImageData downData(arrow_down_png), downOverData(arrow_down_over_png);
	GuiImage upImg(&upData), upOverImg(&upOverData), downImg(&downData), downOverImg(&downOverData);
	GuiButton upBtn(upImg.GetWidth(), upImg.GetHeight());
	upBtn.SetImage(&upImg);
	upBtn.SetImageOver(&upOverImg);
	upBtn.SetPosition(listX + listW - upImg.GetWidth(), listY + 4);
	upBtn.SetTrigger(trigA);
	upBtn.SetSelectable(false);
	GuiButton downBtn(downImg.GetWidth(), downImg.GetHeight());
	downBtn.SetImage(&downImg);
	downBtn.SetImageOver(&downOverImg);
	downBtn.SetPosition(listX + listW - downImg.GetWidth(), listY + PLAYER_ROWS*ROW_HEIGHT - downImg.GetHeight() - 4);
	downBtn.SetTrigger(trigA);
	downBtn.SetSelectable(false);

	// back to the file list: B, or this button at the top right (in place of
	// the logo, on the line of the area buttons)
	GuiText backTxt("Back to list", 18, (GXColor){255, 255, 255, 255});
	backTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	backTxt.SetPosition(28, 0);
	GuiImageData backArrowData(arrow_left_png);
	GuiImage backArrow(&backArrowData);
	backArrow.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	// as wide as its text, so the text ends at the right margin
	int backW = backTxt.GetTextWidth() + 28;
	GuiButton backBtn(backW, 40);
	backBtn.SetAlignment(ALIGN_RIGHT, ALIGN_TOP);
	backBtn.SetPosition(-MARGIN, 34);
	backBtn.SetLabel(&backTxt);
	backBtn.SetIcon(&backArrow);
	backBtn.SetTrigger(trigA);
	backBtn.SetTrigger(trigB);
	backBtn.SetEffectGrow();
	backBtn.SetSelectable(false);

	// A held on a song (fix194, user's choice): Move / Remove / Cancel, on a
	// dark box over the list. Up/down and A, or the pointer; B closes it
	static const char *menuLabels[MENU_ITEMS] = { "Move", "Remove from playlist", "Cancel" };
	int menuH = MENU_ITEMS*ROW_HEIGHT + 48;
	GuiWindow menuWin(MENU_W, menuH);
	menuWin.SetPosition(listX + (listW - MENU_W)/2, listY + 4);
	menuWin.SetVisible(false);
	// opaque, with a light edge: the songs behind (dimmed) must not look
	// like part of the menu (fix196, user's choice)
	GuiImage menuEdge(MENU_W + 4, menuH + 4, (GXColor){120, 130, 160, 255});
	menuEdge.SetPosition(-2, -2);
	GuiImage menuBox(MENU_W, menuH, (GXColor){20, 22, 30, 255});
	GuiText menuTitle(NULL, 16, (GXColor){180, 180, 180, 255});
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
		menuTxt[i] = new GuiText(menuLabels[i], 18, (GXColor){255, 255, 255, 255});
		menuOver[i] = new GuiImage(&rowOverData);
		menuOver[i]->SetTile((MENU_W - 16)/16);
		menuBtn[i] = new GuiButton(MENU_W - 16, ROW_HEIGHT);
		menuBtn[i]->SetPosition(8, 36 + i*ROW_HEIGHT);
		menuBtn[i]->SetLabel(menuTxt[i]);
		menuBtn[i]->SetImageOver(menuOver[i]);
		menuBtn[i]->SetTrigger(trigA);
		menuBtn[i]->SetState(STATE_DISABLED);
		menuWin.Append(menuBtn[i]);
	}

	// while a song is moved: the keys, under the list
	GuiText moveHint("Up/Down: move  -  A: done  -  B: cancel", 16, (GXColor){255, 220, 100, 255});
	moveHint.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	moveHint.SetPosition(listX, listY + PLAYER_ROWS*ROW_HEIGHT + 4);
	moveHint.SetMaxWidth(listW);
	moveHint.SetVisible(false);

	GuiWindow w(screenwidth, screenheight);
	w.Append(&coverBox);
	w.Append(&note);
	w.Append(&cover);
	w.Append(&titleTxt);
	w.Append(&artistTxt);
	w.Append(&albumTxt);
	for(int i = 0; i < PLAYER_ROWS; i++)
		w.Append(rowBtn[i]);
	w.Append(&upBtn);
	w.Append(&downBtn);
	w.Append(&backBtn);
	w.Append(&moveHint);
	w.Append(&menuWin); // last: over the list

	StartSongTitles(); // titles of the playlist songs (Song Names: Song Title)

	SuspendGui();
	// the music bar with its music buttons
	audiobar->SetState(STATE_DEFAULT);
	HideAudioVolumeLevelBar();
	audiobarModeBtn->SetVisible(true);
	audiobarBackwardBtn->SetVisible(true);
	audiobarForwardBtn->SetVisible(true);
	audiobarModeBtn->SetState(STATE_DEFAULT);
	audiobarBackwardBtn->SetState(STATE_DEFAULT);
	audiobarForwardBtn->SetState(STATE_DEFAULT);
	UpdateAudiobarModeBtn();
	audiobar2->SetAlignment(ALIGN_CENTRE, ALIGN_TOP); // the buttons in the middle: nothing on their left here
	SetAudiobarWide(true);
	// the pad is handled by this screen (see PadInput): no moving of the
	// selection between buttons, which jumped one row with left/right and two
	// with up/down
	w.SetFocus(-1);
	audiobar->SetFocus(-1);
	logoBtn->SetVisible(false);
	logoBtn->SetState(STATE_DISABLED);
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
	int lastIrX = -1000, lastIrY = -1000;
	u64 volumeShownMs = 0;    // when +/- showed the volume bar

	// fix194: A held on a song opens its menu (Move / Remove / Cancel), so
	// A on a song acts when it is let go (before: when it went down)
	enum { MODE_LIST, MODE_MENU, MODE_MOVE };
	int mode = MODE_LIST;
	int aSong = -1;             // song A went down on (cursor or row clicked), -1 none
	bool aFromPad = false;      // ...with the cursor (else with the pointer)
	u64 aSince = 0;
	int menuChoice = 0;         // item of the menu chosen with up/down
	BROWSERENTRY *editEntry = NULL; // the song of the menu, or being moved (only compared
	                            // with songs[]: SongInPlaylist checks it before use)
	int moveFrom = -1;          // its place before Move: B puts it back
	bool bWasDown = true;       // B counts when it goes down (not one still held)

	while(menuCurrent == MENU_PLAYER && !guiShutdown)
	{
		CheckFontLevel(); // names in Japanese/Chinese/Korean: load the font for them
		usleep(THREAD_SLEEP);

		// another song (next song, a click in the list, the end of the list)
		if(strcmp(shownFile, loadedFile) != 0 || shownSel != browserMusic.selIndex ||
			browserMusic.numEntries != shownCount || songsStale)
		{
			snprintf(shownFile, sizeof(shownFile), "%s", loadedFile);
			shownSel = browserMusic.selIndex;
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
				// drawn scaled around the centre of its own size
				// the position is the top left of the scaled picture
				// (GetLeft/GetTop already correct for the scale)
				cover.SetScale(COVER_SIZE, COVER_SIZE);
				int sw = (int)(d->GetWidth() * cover.GetScaleX());
				int sh = (int)(d->GetHeight() * cover.GetScaleY());
				cover.SetPosition(MARGIN + (COVER_SIZE - sw)/2, TOP + 4 + (COVER_SIZE - sh)/2);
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
			titleTxt.SetText(t[0][0] ? t[0] : loadedFileDisplay);
			artistTxt.SetText(t[1][0] ? t[1] : NULL);
			albumTxt.SetText(t[2][0] ? t[2] : NULL);
		}

		// scrolling
		if(upBtn.GetState() == STATE_CLICKED)
		{
			upBtn.ResetState();
			if(listTop > 0) { listTop--; listDirty = true; }
		}
		if(downBtn.GetState() == STATE_CLICKED)
		{
			downBtn.ResetState();
			if(listTop + PLAYER_ROWS < numSongs) { listTop++; listDirty = true; }
		}

		// the remote: up/down move the cursor (held: faster and faster), A
		// plays it (on the song playing, or with no cursor: pause / play), left/right move in the
		// song as in the video (fix178, SeekScrubUpdate in input.cpp), +/-
		// volume (held: it keeps going, as in the video player), 1 / 2
		// next / previous song (fix176)
		{
			static SeekScrub scrub = { 0, 0, 0, 0, -1 };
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
			}
			if(strcmp(lenStr, shownLen) != 0)
			{
				snprintf(shownLen, sizeof(shownLen), "%s", lenStr);
				lenTxt.SetText(lenStr[0] ? lenStr : NULL);
			}
		}
		{
			int cmd = PadInput();

			// the pointer moved: it takes the list back
			WPADData *wp = userInput[0].wpad;
			if(wp && wp->ir.valid)
			{
				int ix = (int)wp->ir.x, iy = (int)wp->ir.y;
				if(mode == MODE_LIST && padMode && lastIrX > -1000 && (abs(ix - lastIrX) > 12 || abs(iy - lastIrY) > 12))
				{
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
				if(!padMode || lastIrX <= -1000)
				{
					lastIrX = ix;
					lastIrY = iy;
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
					choose = 2; // Cancel
				if(cmd != PAD_PLUS && cmd != PAD_MINUS)
					cmd = PAD_NONE; // the volume still works

				if(choose >= 0)
				{
					SuspendGui();
					menuWin.SetVisible(false);
					for(int i = 0; i < MENU_ITEMS; i++)
						menuBtn[i]->SetState(STATE_DISABLED);
					backBtn.SetState(STATE_DEFAULT);
					ResumeGui();
					mode = MODE_LIST;
					listDirty = true;

					BrowserLock();
					bool still = SongInPlaylist(editEntry);
					BrowserUnlock();
					if(!still)
						choose = 2; // the playlist changed meanwhile: nothing to do

					if(choose == 1) // Remove
					{
						MusicPlaylistRemoveEntry(editEntry);
						editEntry = NULL;
						CollectSongs();
						shownCount = browserMusic.numEntries; // already collected
						shownSel = browserMusic.selIndex;
						if(cursor >= numSongs) cursor = numSongs - 1;
						if(listTop > numSongs - PLAYER_ROWS) listTop = numSongs - PLAYER_ROWS;
						if(listTop < 0) listTop = 0;
					}
					else if(choose == 0) // Move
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
				shownSel = browserMusic.selIndex;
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
					aSince = gettime();
				}
				cmd = PAD_NONE;
			}
			else if(cmd == PAD_A)
			{
				// fix179 (user's request): A pauses / plays the song, as in the
				// video, unless the pointer is on something A presses: a row,
				// the arrows of the list, the bars, the area buttons at the top
				bool onSomething = false;
				if(wp && wp->ir.valid)
				{
					int ix = (int)wp->ir.x, iy = (int)wp->ir.y;
					onSomething = iy < TOP || audiobar->IsInside(ix, iy) || backBtn.IsInside(ix, iy) ||
						upBtn.IsInside(ix, iy) || downBtn.IsInside(ix, iy);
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
				else if(diff_usec(aSince, gettime()) >= HOLD_MS*1000)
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
						// the songs stay, dimmed and off (fix196: seen through the
						// menu, the cursor seemed to move on them)
						for(int i = 0; i < PLAYER_ROWS; i++)
						{
							if(rowBtn[i]->IsVisible())
								rowTxt[i]->SetColor((GXColor){110, 110, 110, 255});
							rowIcon[i]->SetAlpha(90);
							rowBtn[i]->SetState(STATE_DISABLED);
						}
						upBtn.SetState(STATE_DISABLED);
						downBtn.SetState(STATE_DISABLED);
						backBtn.SetState(STATE_DISABLED); // B closes the menu, not the screen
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
				if(currentSong > 0)
					PlaySong(currentSong - 1);
				else if(Player_IsAudioOnly())
					Player_SeekTo(0);
				listDirty = true;
			}

			if((cmd == PAD_UP || cmd == PAD_DOWN) && !padMode)
			{
				// rows stop following the pointer, so it can't leave a second
				// highlight behind (the cursor seemed to jump back)
				padMode = true;
				if(wp && wp->ir.valid) { lastIrX = (int)wp->ir.x; lastIrY = (int)wp->ir.y; }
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
				if(cursor < 0)
					cursor = currentSong >= 0 ? currentSong : listTop;
				else
					cursor += (cmd == PAD_DOWN) ? 1 : -1;
				if(cursor >= numSongs) cursor = numSongs - 1;
				if(cursor < 0) cursor = 0;
				if(cursor < listTop) listTop = cursor;
				if(cursor >= listTop + PLAYER_ROWS) listTop = cursor - PLAYER_ROWS + 1;
				listDirty = true;
			}
			else if(cmd == PAD_PLUS || cmd == PAD_MINUS)
			{
				WiiSettings.volume += (cmd == PAD_PLUS) ? 1 : -1; // repeats while held
				if(WiiSettings.volume > 100) WiiSettings.volume = 100;
				if(WiiSettings.volume < 0) WiiSettings.volume = 0;
				Player_SetVolume(WiiSettings.volume);
				ShowAudioVolumeLevelBar();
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
			for(int i = 0; i < PLAYER_ROWS; i++)
			{
				int n = listTop + i;
				rowIcon[i]->SetAlpha(mode == MODE_MENU ? 90 : 255);
				if(n < numSongs)
				{
					char name[256];
					if(!SongTexts(n, NULL, name, sizeof(name)))
						name[0] = 0; // collected again on the next turn
					rowTxt[i]->SetText(name);
					GXColor c = (GXColor){255, 255, 255, 255};
					if(mode == MODE_MENU)
						c = (GXColor){110, 110, 110, 255}; // dimmed under the song's menu (fix196)
					else if(mode == MODE_MOVE && songs[n] == editEntry)
						c = (GXColor){255, 220, 100, 255}; // the song being moved
					else if(n == currentSong)
						c = (GXColor){120, 200, 255, 255};
					rowTxt[i]->SetColor(c);
					rowIcon[i]->SetImage(n == currentSong ? &iconPlayData : NULL); // only the one playing
					rowBtn[i]->SetVisible(true);
					if(rowBtn[i]->GetState() == STATE_DISABLED && mode != MODE_MENU)
						rowBtn[i]->SetState(STATE_DEFAULT);
				}
				else if(i == 0 && numSongs == 0 && loadedFile[0])
				{
					// no playlist: just the song playing, not clickable
					rowTxt[i]->SetText(loadedFileDisplay);
					rowTxt[i]->SetColor((GXColor){120, 200, 255, 255});
					rowIcon[i]->SetImage(&iconPlayData);
					rowBtn[i]->SetVisible(true);
					rowBtn[i]->SetState(STATE_DISABLED);
				}
				else
				{
					rowBtn[i]->SetVisible(false);
					rowBtn[i]->SetState(STATE_DISABLED);
				}
			}
			bool up = listTop > 0, down = listTop + PLAYER_ROWS < numSongs;
			upBtn.SetVisible(up);
			upBtn.SetState(up && mode != MODE_MENU ? STATE_DEFAULT : STATE_DISABLED);
			downBtn.SetVisible(down);
			downBtn.SetState(down && mode != MODE_MENU ? STATE_DEFAULT : STATE_DISABLED);
			if(mode != MODE_MENU && padMode && cursor >= listTop && cursor < listTop + PLAYER_ROWS && cursor < numSongs)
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
				aSince = gettime();
			}
			break;
		}

		if(backBtn.GetState() == STATE_CLICKED)
		{
			backBtn.ResetState();
			UndoChangeMenu(); // back to the file list
		}

		// Home: the file list stops the music (as when Home is pressed there)
		if(stopAudioRequested)
			UndoChangeMenu();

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
		if(logoBtn->GetState() != STATE_DISABLED)
			logoBtn->SetState(STATE_DISABLED);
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
