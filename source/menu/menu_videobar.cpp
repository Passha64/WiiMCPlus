/****************************************************************************
 * WiiMC
 * menu_videobar.cpp - the bar shown over a video: progress, time, skip
 * back/forward, pause, previous/next video of the folder, audio and
 * subtitles (its panel, menu_trackpanel.cpp), picture format.
 * Split out of menu.cpp: the code is unchanged.
 *
 * LINKS: the bar lives in mplayerWindow (menu.cpp, SetupGui) and is drawn
 * only while MPlayerMenu() shows the menu over a video. MPlayerMenu() calls
 * PrepareVideobar() for every file and SetVideobarPaused() when the pause
 * state changes. + / - show the volume's window (look.h), not the bar.
 * The debug panel it fills each frame
 * belongs to menu.cpp (UpdateDebugPanel).
 ***************************************************************************/
#include <gccore.h>
#include <ogcsys.h>
#include <stdio.h>
#include <string.h>
#include <wiiuse/wpad.h>
#include <ogc/lwp_watchdog.h> // gettime (fix287)

#include "libwiigui/gui.h"
#include "menu.h"
#include "look/look.h"
#include "filelist.h" // new look (docs/LOOK.md)
#include "menu_internal.h"
#include "wiimc.h"
#include "player.h"
#include "settings.h"
#include "fileop.h"
#include "input.h"
#include "filebrowser.h"
#include "utils/gettext.h"
#include "menu_trackpanel.h"
#include "userlists.h"   // the star: UserListsHaveAny
#include "look/look_infopopup.h"
#include <time.h>

extern unsigned guiDelay;

GuiWindow *videobar = NULL;

static GuiImage *videobarLeftImg = NULL;
static GuiImage *videobarMidImg = NULL;
static GuiImage *videobarRightImg = NULL;
static GuiImage *videobarProgressImg = NULL;
static GuiImage *videobarProgressLeftImg = NULL;
static GuiImage *videobarProgressMidImg = NULL;
static GuiImage *videobarProgressLineImg = NULL;
static GuiImage *videobarProgressRightImg = NULL;
static GuiImage *videobarBackwardImg = NULL;
static GuiImage *videobarPauseImg = NULL;
static GuiImage *videobarForwardImg = NULL;
static GuiImage *videobarPrevImg = NULL;
static GuiImage *videobarNextImg = NULL;

static GuiTooltip *videobarBackwardTip = NULL;
static GuiTooltip *videobarPauseTip = NULL;
static GuiTooltip *videobarForwardTip = NULL;
static GuiTooltip *videobarPrevTip = NULL;
static GuiTooltip *videobarNextTip = NULL;

static GuiButton *videobarProgressBtn = NULL;
static GuiButton *videobarBackwardBtn = NULL;
static GuiButton *videobarPauseBtn = NULL;
static GuiButton *videobarForwardBtn = NULL;
static GuiButton *videobarPrevBtn = NULL;
static GuiButton *videobarNextBtn = NULL;

static GuiText *videobarTime = NULL;  // the drafts (pl-Video): elapsed, left of the line
static GuiText *videobarLen = NULL;   // the length, right of the line
static GuiText *videobarTitle = NULL; // the name of the video
static GuiText *videobarEnds = NULL;  // "ends at 18:34"
static GuiText *videobarPath = NULL;  // top left: where it comes from
static GuiText *videobarClock = NULL; // top right: the time of day
static GuiImage *videobarPathBox = NULL, *videobarClockBox = NULL;
// a channel of a list (the drafts, pl-TV): its number on a box, "3 of 12",
// and a red LIVE pill when it has no end
static GuiImage *videobarChanBox = NULL, *videobarLiveBox = NULL;
static GuiText *videobarChanNum = NULL, *videobarChanOf = NULL, *videobarLive = NULL;
// on the right (24/11, bozza bv-1, as the players of Android and smart TVs):
// "Audio and subtitles" opens its panel (menu_trackpanel.cpp), "Picture
// format" goes whole -> fill -> stretch for the video playing (player.h).
// No mute (+ / - down to 0) and no list of the channels (user 24/11)
static GuiButton *videobarTracksBtn = NULL, *videobarAspectBtn = NULL;
// the star of a TV channel (25/11, bozze t6a/t6b): left of audio and format;
// full when the channel is in a list of channels. A asks the menu thread
// for "Save to a list" (a modal panel cannot run in the GUI thread)
static GuiButton *videobarStarBtn = NULL;
static GuiImage *videobarStarIcon = NULL;
static GuiImageData *vbStar = NULL, *vbStarFull = NULL;
static LookBox *videobarStarBg = NULL, *videobarStarOver = NULL;
static volatile bool starAsked = false;
// the bar of the drafts: a panel 560 x 132 at the bottom; title and "ends
// at" on top, then the time, the line and the length, then the buttons
// the drafts (pl-Video): 30-610 x 308-452 (28 px from the bottom), padding
// 16; the title, under it the times and the line (8 px), under them the
// round buttons: |<< << play >> >>| on the left (40, 52 for play, 10 px
// apart), audio and subtitles, format on the right
#define VB_W      (screenwidth - 60) // 580 in 4:3; in 16:9 the same margins (user 26/11)
#define VB_H      144
#define VB_PAD    16
#define VB_LINE_X 66
#define VB_LINE_W (VB_W - 136) // 444 in 4:3
#define VB_LINE_Y 55
// the line as it is now: shorter when the times have the hours ("1:02:10",
// user 29/11: the length of a 2-hour video covered the end of the line)
static int vbLineX = 0, vbLineW = 0;
static int vbFitL = -1, vbFitR = -1; // lengths of the two times last fitted
#define VB_BTN_Y  86    // the 40 px buttons; play (52) at 80
static LookBox *videobarLineBg = NULL, *videobarLineFill = NULL; // the line, drawn
// a web file the server cannot seek (RiiTube): the part downloaded, where the
// video can jump to (user 28/11: "A"). The colour of the part played, light,
// over it: nothing changes on the part played, past it the line is lighter
static LookBox *videobarLineLoaded = NULL;
static GuiImageData *vbPlay = NULL, *vbPause = NULL; // play/pause, drawn at their size
// a TV channel (the drafts, pl-Tv): ^ v change channel, the hint between
static GuiImageData *vbPrev = NULL, *vbNext = NULL, *vbUp = NULL, *vbDown = NULL;
static GuiText *videobarHint = NULL;
static GuiImage *videobarHintUp = NULL, *videobarHintDown = NULL;
#define VB_TV_H   136   // the drafts: 316-452
static bool tvShown = false; // the bar of a TV channel (TvLayout)
static bool chanFile = false; // the file is a stream of a list (a channel: PrepareVideobar)
static bool liveShown = false; // ...with no end (the LIVE pill: the progress callback)
static void TvLayout(bool tv);
static GuiText *videobarDropped = NULL;
static GuiText *videobarMemory = NULL;
static GuiText *videobarFPS = NULL;

// ---------------------------------------------------------------------------
// what the buttons do (update callbacks, run by the GUI thread)
// ---------------------------------------------------------------------------

// the line between the two times: as in the drafts (66 .. VB_W - 70) while
// they are short ("24:12"); with the hours it leaves them room
static void VideobarLineFit(const char *tl, const char *tr)
{
	int l = tl ? (int)strlen(tl) : 0;
	int r = tr ? (int)strlen(tr) : 0;
	if(l == vbFitL && r == vbFitR)
		return;
	vbFitL = l; vbFitR = r;
	int x0 = VB_LINE_X, x1 = VB_LINE_X + VB_LINE_W;
	if(l > 5) { int x = VB_PAD + videobarTime->GetTextWidth() + 10; if(x > x0) x0 = x; }
	if(r > 5) { int x = VB_W - VB_PAD - videobarLen->GetTextWidth() - 10; if(x < x1) x1 = x; }
	if(x0 == vbLineX && x1 - x0 == vbLineW)
		return;
	vbLineX = x0; vbLineW = x1 - x0;
	videobarLineBg->SetSize(vbLineW, 8);
	videobarProgressBtn->SetSize(vbLineW, 16);
	videobarProgressBtn->SetPosition(vbLineX, VB_LINE_Y - 4);
	videobarLineLoaded->SetPosition(vbLineX, VB_LINE_Y);
}

static void VideoProgressCallback(void *ptr)
{
	GuiButton *b = (GuiButton *)ptr;

	double total = Player_GetDuration();
	double done = Player_GetPosition();
	double preview = seekPreview; // an arrow held: where the video will go (fix178)
	if(preview >= 0)
		done = preview;
	double percent = 0;
	double percent_2 = 0; // This fixes the seekbar delay when tiled rendering.
	
	percent = Player_ShareOf(done, total);
	
	if(b->GetState() == STATE_CLICKED)
	{
		// no length: a point of the line is no time (it went to the start)
		if(b->GetStateChan() >= 0 && total > 0)
		{
			guiDelay = 4;
			percent_2 = (userInput[b->GetStateChan()].wpad->ir.x - b->GetLeft())/(double)vbLineW;
			if(percent_2 > 1.0) percent_2 = 1.0;
			else if(percent_2 < 0) percent_2 = 0;
			done = total*percent_2;
			ShutoffRumble();
			printf("videobar: the line pressed at %d%%, to %d s of %d\n", (int)(percent_2 * 100), (int)done, (int)total);
			Player_SeekTo((int)done);
		}
		b->ResetState();
	}
	
	// the drafts: the part played, drawn, round ends (the old pieces stay hidden)
	{
		int w = (int)(vbLineW * percent);
		videobarLineFill->SetSize(w < 8 ? 8 : w, 8);
		videobarLineFill->SetVisible(percent > 0.01);
	}
	// how far the video can jump: shown only while the download is behind
	{
		double loaded = Player_GetDownloadedEnd();
		bool show = loaded >= 0 && total > 0 && loaded < total - 1 && videobarProgressBtn->IsVisible();
		if(show)
		{
			int w = (int)(vbLineW * Player_ShareOf(loaded, total));
			videobarLineLoaded->SetSize(w < 8 ? 8 : w, 8);
		}
		if(videobarLineLoaded->IsVisible() != show)
			videobarLineLoaded->SetVisible(show);
	}
	char time[50] = { 0 };
	char frames[32] = { 0 };
	char mem[128] = { 0 };
	char fps[32] = { 0 };
	if(preview >= 0 && total > 0)
	{
		int p = (int)preview, l = (int)total;
		snprintf(time, sizeof(time), "%02d:%02d:%02d / %02d:%02d:%02d",
			p/3600, (p/60)%60, p%60, l/3600, (l/60)%60, l%60);
	}
	else
		Player_GetTimeDisplay(time);
	Player_GetDroppedFrames(frames);
	Player_GetMemory(mem);
	Player_GetFPS(fps);

	// "00:12:41 / 00:24:12": the two halves left and right of the line
	char *half = strstr(time, " / ");
	const char *lenShown = NULL;
	if(half)
	{
		*half = 0;
		const char *l = half + 3;
		if(strncmp(l, "00:", 3) == 0) l += 3; // the drafts: "24:12", hours only for long videos
		lenShown = total > 0 ? l : NULL;
		videobarLen->SetText(lenShown); // unknown length: only the time played
		// the time played with the hours too when the length has them: "00:01:27
		// / 02:02:10", not "01:27" against the line (user 29/11, photo of GTA)
		if(strncmp(time, "00:", 3) == 0 && l != half + 3)
			memmove(time, time + 3, strlen(time + 3) + 1);
	}
	else
		videobarLen->SetText(NULL);
	videobarTime->SetText(time[0] ? time : NULL);
	VideobarLineFit(time[0] ? time : NULL, lenShown);

	// no end (a live channel): the red LIVE pill in place of "ends at"
	{
		bool live = Player_IsLive();
		if(live != liveShown)
		{
			// a channel with no end is a TV (pl-TV); with an end, a video
			liveShown = live;
			printf("videobar: live %d (TV buttons %d)\n", live ? 1 : 0, chanFile && live ? 1 : 0);
			TvLayout(chanFile && live);
		}
		if(videobarLiveBox->IsVisible() != live)
		{
			videobarLiveBox->SetVisible(live);
			videobarLive->SetVisible(live);
		}
	}


	// the pills of the path and the clock go while the panel "Audio and
	// subtitles" is open: it reaches the top of the screen (the draft bv-2;
	// user 24/11, they showed through its title). By their alpha: their
	// visibility belongs to the layout (TV channel, no path)
	{
		bool panel = TrackPanelIsOpen();
		videobarPathBox->SetAlpha(panel ? 0 : 235);
		videobarClockBox->SetAlpha(panel ? 0 : 235);
		videobarPath->SetAlpha(panel ? 0 : 255);
		videobarClock->SetAlpha(panel ? 0 : 255);
	}

	// "ends at 18:34" and the clock, once a second is enough
	{
		static time_t shownAt = 0;
		time_t now = ::time(NULL);
		if(now != shownAt)
		{
			shownAt = now;
			struct tm *lt = localtime(&now);
			char c[16];
			snprintf(c, sizeof(c), "%02d:%02d", lt->tm_hour, lt->tm_min);
			videobarClock->SetText(c);
			double left = Player_GetDuration() - Player_GetPosition();
			if(Player_GetDuration() > 0 && left >= 0)
			{
				time_t end = now + (time_t)left;
				struct tm *et = localtime(&end);
				char e[48];
				snprintf(e, sizeof(e), "%s %02d:%02d", gettext("ends at"), et->tm_hour, et->tm_min);
				videobarEnds->SetText(e);
			}
			else
				videobarEnds->SetText(NULL);
		}
	}

	// debug data goes to its own panel (menu.cpp)
	UpdateDebugPanel(frames, fps, mem);
}

// "Audio and subtitles": its panel over the bar (menu_trackpanel.cpp)
static void VideoTracksCallback(void *ptr)
{
	GuiButton *b = (GuiButton *)ptr;
	if(b->GetState() == STATE_CLICKED)
	{
		b->ResetState();
		if(trackPanel->IsOpen())
			trackPanel->Close();
		else
			trackPanel->Open();
	}
}

// "Picture format": the next way for the picture to fit the screen, said by
// the window in the middle as Down / Up do (look_infopopup.cpp)
static void VideoStarCallback(void *ptr)
{
	GuiButton *b = (GuiButton *)ptr;
	if(b->GetState() == STATE_CLICKED)
	{
		b->ResetState();
		starAsked = true; // MPlayerMenu opens the panel (menu.cpp)
	}
}

bool VideobarStarAsked()
{
	bool a = starAsked;
	starAsked = false;
	return a;
}

extern "C" void VideoGuiLock(), VideoGuiUnlock(); // menu.cpp (fix552)

void VideobarStarSet(bool full)
{
	VideoGuiLock(); // during a video MPlayer's thread draws the bar (fix552)
	SuspendGui();
	videobarStarIcon->SetImage(full ? vbStarFull : vbStar);
	videobarStarIcon->SetScale(1);
	videobarStarIcon->SetTint(full ? look.accent : look.text);
	videobarStarBg->SetFill(full ? look.button : look.roundButton);
	videobarStarOver->SetFill(full ? look.button : look.roundButton);
	ResumeGui();
	VideoGuiUnlock();
}

static void VideoAspectCallback(void *ptr)
{
	GuiButton *b = (GuiButton *)ptr;
	if(b->GetState() == STATE_CLICKED)
	{
		b->ResetState();
		Player_NextFit();
		infoPopup->ShowTrack(PLAYER_INFO_FIT);
	}
}

// Previous/next playable file of the folder (in the order chosen with Sort),
// starting from the video being played. NULL if there is none.
// Call with the browser lock held, and use the entry before releasing it.
static BROWSERENTRY *FindAdjacentVideo(int dir)
{
	char path[MAXPATHLEN];
	char ext[7];
	BROWSERENTRY *cur = NULL;

	for(BROWSERENTRY *i = browser.first; i; i = i->next)
	{
		if(i->type != TYPE_FILE || !i->file)
			continue;
		GetFullPath(i, path);
		if(strcmp(path, loadedFile) == 0) { cur = i; break; }
	}
	if(!cur)
		return NULL;

	for(BROWSERENTRY *i = (dir > 0) ? cur->next : cur->prior; i; i = (dir > 0) ? i->next : i->prior)
	{
		if(i->type != TYPE_FILE || !i->file)
			continue;
		if(menuCurrent == MENU_BROWSE_ONLINEMEDIA)
			return i; // web links often have no extension (e.g. "...?v=id")
		GetExt(i->file, ext);
		if(IsAllowedExt(ext)) // skip playlists, subtitles, other files
			return i;
	}
	return NULL;
}

// Runs in the MPlayer thread (the video bar is drawn by DrawMPlayerGui),
// while the folder list may still be filled by the parse thread.
// Used by the previous/next buttons of the bar and by the 1 / 2 keys during
// a video (MPlayerInput, input.cpp; fix177).
void PlayAdjacentVideo(int dir)
{
	char path[MAXPATHLEN];
	char display[128];

	// a DVD: the next / previous scene, from the last scene the next episode
	// (user 08/12: the buttons were off on a DVD)
	if(Player_IsPlayingDVD())
	{
		if(!Player_InDVDMenu())
			wiiDVDScene(dir);
		return;
	}

	BrowserLock();
	BROWSERENTRY *e = FindAdjacentVideo(dir);

	if(!e)
	{
		BrowserUnlock();
		return; // first/last video of the folder: nothing to do
	}
	GetFullPath(e, path);
	GetDisplay(e, display, sizeof(display));
	browser.selIndex = e; // highlighted in the list when we come back
	BrowserUnlock();

	PlayVideoNext(path, display);
}

// previous / next look disabled (half transparent, no click) at the first /
// last video of the folder (fix287: they stayed active and did nothing).
// The folder list may still be filling (parse thread): checked again every
// half second. MPlayer thread, from the update of the Pause button (a
// disabled button gets no update of its own)
static u64 prevNextChecked = 0; // 0: check now (new file, PrepareVideobar)

static void SetButtonUsable(GuiButton *b, bool usable)
{
	if(usable && b->GetState() == STATE_DISABLED)
	{
		b->SetState(STATE_DEFAULT);
		b->SetAlpha(255);
	}
	else if(!usable && b->GetState() != STATE_DISABLED)
	{
		b->SetState(STATE_DISABLED);
		b->SetAlpha(128);
	}
}

static void UpdatePrevNextButtons()
{
	u64 now = gettime();
	if(prevNextChecked && ticks_to_millisecs(now - prevNextChecked) < 500)
		return;
	prevNextChecked = now;

	bool prev, next;
	if(Player_IsPlayingDVD()) // scenes and episodes; none in the disc's menu
		prev = next = !Player_InDVDMenu();
	else
	{
		BrowserLock();
		prev = FindAdjacentVideo(-1) != NULL;
		next = FindAdjacentVideo(1) != NULL;
		BrowserUnlock();
	}
	SetButtonUsable(videobarPrevBtn, prev);
	SetButtonUsable(videobarNextBtn, next);
}

static void VideoPrevCallback(void *ptr)
{
	GuiButton *b = (GuiButton *)ptr;
	if(b->GetState() == STATE_CLICKED)
	{
		b->ResetState();
		ShutoffRumble();
		PlayAdjacentVideo(-1);
	}
}

static void VideoNextCallback(void *ptr)
{
	GuiButton *b = (GuiButton *)ptr;
	if(b->GetState() == STATE_CLICKED)
	{
		b->ResetState();
		ShutoffRumble();
		PlayAdjacentVideo(1);
	}
}

static void VideoBackwardCallback(void *ptr)
{
	GuiButton *b = (GuiButton *)ptr;
	if(b->GetState() == STATE_CLICKED)
	{
		b->ResetState();
		ShutoffRumble();
		Player_Rewind();
	}
}

static void VideoPauseCallback(void *ptr)
{
	GuiButton *b = (GuiButton *)ptr;
	UpdatePrevNextButtons(); // fix287
	if(b->GetState() == STATE_CLICKED)
	{
		b->ResetState();
		ShutoffRumble();
		Player_TogglePause();
	}
}

static void VideoForwardCallback(void *ptr)
{
	GuiButton *b = (GuiButton *)ptr;
	if(b->GetState() == STATE_CLICKED)
	{
		b->ResetState();
		ShutoffRumble();
		Player_FastForward();
	}
}

// ---------------------------------------------------------------------------
// called by menu.cpp
// ---------------------------------------------------------------------------

// pause button icon: "play" while the video is paused
void SetVideobarPaused(bool paused)
{
	if(paused)
	{
		videobarPauseImg->SetImage(vbPlay); // first: a new picture resets the scale
		videobarPauseImg->SetScale(1);
		videobarPauseTip->SetText("Play");
	}
	else
	{
		videobarPauseImg->SetImage(vbPause);
		videobarPauseImg->SetScale(1);
		videobarPauseTip->SetText("Pause");
	}
}

// the two layouts of the bar (the drafts): a video (pl-Video: the line,
// the times, the pills of the path and the clock) and a TV channel (pl-TV:
// the number, the name and the list, ^ v to change channel, no line)

static void TvLayout(bool tv)
{
	tvShown = tv;
	videobarTitle->SetFontSize(tv ? 21 : LOOK_TEXT); // the drafts: the channel 21, a video 20
	int h = tv ? VB_TV_H : VB_H;
	videobar->SetSize(VB_W, h);
	((LookBox *)videobarLeftImg)->SetSize(VB_W, h);
	int topY = 26 - (screenheight - 28 - h); // the pills over the video: y 26
	videobarPathBox->SetPosition(0, topY);
	videobarPath->SetPosition(12, topY + 6);
	videobarClockBox->SetPosition(VB_W - 64, topY);
	videobarClock->SetPosition(VB_W / 2 - 32, topY + 6);

	videobarProgressBtn->SetVisible(!tv); // hidden it still runs its callback (LIVE, the clock)
	if(tv)
		videobarLineLoaded->SetVisible(false); // the callback shows it, with the line
	videobarTime->SetVisible(!tv);
	videobarLen->SetVisible(!tv);
	videobarEnds->SetVisible(!tv);
	videobarPathBox->SetVisible(!tv && videobarPathBox->GetWidth() > 0);
	videobarPath->SetVisible(!tv);
	videobarClockBox->SetVisible(!tv);
	videobarClock->SetVisible(!tv);
	videobarChanBox->SetVisible(tv);
	videobarChanNum->SetVisible(tv);
	videobarChanOf->SetVisible(tv);
	videobarHint->SetVisible(tv);
	videobarHintUp->SetVisible(tv);
	videobarHintDown->SetVisible(tv);
	videobarStarBtn->SetVisible(tv); // a TV channel only
	videobarStarBtn->SetState(tv ? STATE_DEFAULT : STATE_DISABLED);

	// |<< >>| of a video, ^ v of a channel (42 px)
	int bs = tv ? 42 : 40;
	videobarPrevImg->SetImage(tv ? vbUp : vbPrev); // first: a new picture resets the scale
	videobarPrevImg->SetScale(1);
	videobarNextImg->SetImage(tv ? vbDown : vbNext);
	videobarNextImg->SetScale(1);
	LookRoundButtonSize(videobarPrevBtn, bs);
	LookRoundButtonSize(videobarNextBtn, bs);
	if(tv)
	{
		// the drafts (pl-TV): ^ 16, v 68, play 120 (52), the hint in the
		// middle; audio and subtitles, the format on the right
		videobarPrevBtn->SetPosition(VB_PAD, 76);
		videobarNextBtn->SetPosition(VB_PAD + 52, 76);
		videobarPauseBtn->SetPosition(VB_PAD + 104, 71);
		videobarStarBtn->SetPosition(VB_W - VB_PAD - 40 - 100, 77);
		videobarTracksBtn->SetPosition(VB_W - VB_PAD - 40 - 50, 77);
		videobarAspectBtn->SetPosition(VB_W - VB_PAD - 40, 77);
		// the number on a tile 58x44, the name and "list · 3 of 12"
		((LookBox *)videobarChanBox)->SetSize(58, 44);
		videobarChanBox->SetPosition(VB_PAD, 15);
		videobarChanNum->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
		videobarChanNum->SetPosition(VB_PAD + 29 - VB_W / 2, 15 + 22 - h / 2);
		videobarTitle->SetPosition(VB_PAD + 58 + 13, 13);
		videobarTitle->SetMaxWidth(VB_W - VB_PAD - 58 - 13 - 140);
		videobarChanOf->SetPosition(VB_PAD + 58 + 13, 40);
		// "• LIVE" on the right of the name
		videobarLiveBox->SetPosition(VB_W - VB_PAD - videobarLiveBox->GetWidth(), 25);
		videobarLive->SetPosition(VB_W - VB_PAD - videobarLiveBox->GetWidth() + 9, 25 + 12 - h / 2);
		// the hint between play and the list: "▲▼ change channel"
		// (the triangles: 14 px in pictures of 24, drawn at 0.6: 8 px, the
		// position is the corner of the scaled picture)
		int hw = 9 + 5 + 9 + 6 + videobarHint->GetTextWidth();
		int hx = (VB_PAD + 156 + VB_W - VB_PAD - 140 - 10) / 2 - hw / 2 + 7; // the drafts: centred on 299
		videobarHintUp->SetPosition(hx - 3, 97 - 7);
		videobarHintDown->SetPosition(hx + 14 - 3, 97 - 7);
		videobarHint->SetPosition(hx + 29, 97 - h / 2);
	}
	else
	{
		videobarTracksBtn->SetPosition(VB_W - VB_PAD - 40 - 50, VB_BTN_Y);
		videobarAspectBtn->SetPosition(VB_W - VB_PAD - 40, VB_BTN_Y);
		videobarTitle->SetPosition(VB_PAD, 11);
		videobarTitle->SetMaxWidth(VB_W - VB_PAD - 200);
		videobarLiveBox->SetPosition(VB_W - VB_PAD - videobarLiveBox->GetWidth(), 12);
		videobarLive->SetPosition(VB_W - VB_PAD - videobarLiveBox->GetWidth() + 9, 12 + 12 - h / 2);
	}
}

// the video's GUI shown again (menu.cpp: the window shown makes every
// element of it visible): what each layout hides, hidden again
void VideobarShown()
{
	TvLayout(tvShown);
	videobarLiveBox->SetVisible(liveShown);
	videobarLive->SetVisible(liveShown);
	videobarLineFill->SetVisible(false); // the callback shows it with the part played
	videobarLineLoaded->SetVisible(false); // ...and this with the part downloaded
	videobarProgressLeftImg->SetVisible(false);
	videobarProgressMidImg->SetVisible(false);
	videobarProgressLineImg->SetVisible(false);
	videobarProgressRightImg->SetVisible(false);
}

// buttons for the file about to play: web streams can't seek
void PrepareVideobar()
{
	prevNextChecked = 0; // previous/next for the new file at the next frame (fix287)
	if(IsWebAddress(loadedFile))
	{
		videobar->Remove(videobarBackwardBtn);
		videobar->Remove(videobarForwardBtn);
		// no seek buttons: |<< play >>|
		videobarPrevBtn->SetPosition(VB_PAD, VB_BTN_Y);
		videobarPauseBtn->SetPosition(VB_PAD + 50, VB_BTN_Y - 6);
		videobarNextBtn->SetPosition(VB_PAD + 50 + 62, VB_BTN_Y); // a TV channel: TvLayout
	}
	else
	{
		videobar->Append(videobarBackwardBtn);
		videobar->Append(videobarForwardBtn);
		videobarPrevBtn->SetPosition(VB_PAD, VB_BTN_Y);
		videobarPauseBtn->SetPosition(VB_PAD + 100, VB_BTN_Y - 6);
		videobarNextBtn->SetPosition(VB_PAD + 212, VB_BTN_Y);
	}
	// the title and where it comes from
	videobarTitle->SetText(loadedFileDisplay[0] ? loadedFileDisplay : NULL);

	// a stream of a list (a TV channel): its number and "3 of 12"
	{
		int n = 0, count = 0, at = -1;
		if(IsWebAddress(loadedFile))
		{
			BrowserLock();
			for(BROWSERENTRY *e = browser.first; e; e = e->next)
			{
				if(e->type != TYPE_FILE || !e->file)
					continue;
				count++;
				if(at < 0 && strcmp(e->file, loadedFile) == 0)
					at = count;
			}
			BrowserUnlock();
			n = at;
		}
		bool chan = n > 0;
		if(chan)
		{
			// the drafts (pl-TV): "003", the name, "TV channels · 3 of 12"
			// (the list: the last folder of the path)
			char t[16], o[300], lbl[256] = "";
			snprintf(t, sizeof(t), "%03d", n);
			videobarChanNum->SetText(t);
			BrowserPathLabelOnline(lbl, sizeof(lbl));
			const char *list = lbl, *sep;
			while((sep = strstr(list, " \xe2\x80\xba ")) != NULL)
				list = sep + 5;
			if(list[0])
				snprintf(o, sizeof(o), "%s \xc2\xb7 %d %s %d", list, n, gettext("of"), count);
			else
				snprintf(o, sizeof(o), "%d %s %d", n, gettext("of"), count);
			videobarChanOf->SetText(o);
		}
		chanFile = chan;
		liveShown = false; // known when the player has the length (the callback)
		TvLayout(false);
		starAsked = false;
		VideobarStarSet(chan && UserListsHaveAny(loadedFile)); // menu thread: files read here
	}
	{
		char path[256] = "";
		if(menuCurrent == MENU_BROWSE_ONLINEMEDIA)
			BrowserPathLabelOnline(path, sizeof(path));
		else
			BrowserPathLabel(path, sizeof(path));
		videobarPath->SetText(path[0] ? path : NULL);
		int w = path[0] ? videobarPath->GetTextWidth() + 24 : 0; // the drafts: 12 px each side
		((LookBox *)videobarPathBox)->SetSize(w, 34);
		videobarPathBox->SetVisible(path[0] != 0 && !tvShown); // a TV channel: none (the drafts)
	}
}

// builds the bar (called once by SetupGui)
void SetupVideobar()
{
	// new look (docs/LOOK.md): one drawn panel of the theme where the three
	// pictures were (560x48); the middle and the right one draw nothing
	LookBox *panel = new LookBox(VB_W, VB_H, look.strip, 14); // the drafts: no ring, 92%
	panel->SetAlpha(235);
	videobarLeftImg = panel;
	videobarMidImg = new GuiImage;
	videobarRightImg = new GuiImage;

	videobarProgressImg = new GuiImage(progressLongEmpty);
	videobarProgressLeftImg = new GuiImage(progressLeft);
	videobarProgressLeftImg->SetPosition(VB_LINE_X + 0, VB_LINE_Y);
	videobarProgressLeftImg->SetVisible(false);
	videobarProgressMidImg = new GuiImage(progressMid);
	videobarProgressMidImg->SetPosition(VB_LINE_X + 8, VB_LINE_Y);
	videobarProgressMidImg->SetTile(0);
	videobarProgressLineImg = new GuiImage(progressLine);
	videobarProgressLineImg->SetPosition(VB_LINE_X + 8, VB_LINE_Y);
	videobarProgressRightImg = new GuiImage(progressRight);
	// new look (docs/LOOK.md): the pieces are white shapes in the theme's colours
	videobarProgressImg->SetTint(look.track);
	videobarProgressLeftImg->SetTint(look.fill);
	videobarProgressMidImg->SetTint(look.fill);
	videobarProgressRightImg->SetTint(look.fill);
	videobarProgressLineImg->SetTint(look.text);
	videobarProgressRightImg->SetAlignment(ALIGN_RIGHT, ALIGN_TOP);
	videobarProgressRightImg->SetPosition(VB_LINE_X + 0, VB_LINE_Y);
	videobarProgressRightImg->SetVisible(false);
	videobarBackwardImg = new GuiImage(new GuiImageData(look_vb_back_png));
	videobarBackwardImg->SetTint(look.text); // white icon, tinted by the theme (new look)
	videobarBackwardImg->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	vbPlay = new GuiImageData(look_vb_play_png);
	vbPause = new GuiImageData(look_vb_pause_png);
	videobarPauseImg = new GuiImage(vbPause);
	videobarPauseImg->SetTint(look.text); // white icon, tinted by the theme (new look)
	videobarPauseImg->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	videobarForwardImg = new GuiImage(new GuiImageData(look_vb_fwd_png));
	videobarForwardImg->SetTint(look.text); // white icon, tinted by the theme (new look)
	videobarForwardImg->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	vbPrev = new GuiImageData(look_vb_prev_png);
	vbNext = new GuiImageData(look_vb_next_png);
	vbUp = new GuiImageData(look_vb_up_png);
	vbDown = new GuiImageData(look_vb_down_png);
	videobarPrevImg = new GuiImage(vbPrev);
	videobarPrevImg->SetTint(look.text); // white icon, tinted by the theme (new look)
	videobarPrevImg->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	videobarNextImg = new GuiImage(vbNext);
	videobarNextImg->SetTint(look.text); // white icon, tinted by the theme (new look)
	videobarNextImg->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	
	
	videobarBackwardTip = new GuiTooltip("Skip Backward");
	videobarPauseTip = new GuiTooltip("Pause");
	videobarForwardTip = new GuiTooltip("Skip Forward");
	videobarBackwardTip->SetAbove(true);
	videobarPauseTip->SetAbove(true);
	videobarForwardTip->SetAbove(true);
	videobarPrevTip = new GuiTooltip("Previous");
	videobarNextTip = new GuiTooltip("Next");
	videobarPrevTip->SetAbove(true);
	videobarNextTip->SetAbove(true);
	
	// the line (the drafts): drawn 8 px high, in a button 16 px high for the pointer
	videobarLineBg = new LookBox(VB_LINE_W, 8, look.track, 4);
	videobarLineBg->SetPosition(0, 4);
	videobarLineFill = new LookBox(8, 8, look.fill, 4);
	videobarLineFill->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	videobarLineFill->SetPosition(0, 4);
	videobarLineFill->SetVisible(false);
	videobarLineLoaded = new LookBox(8, 8, look.fill, 4);
	videobarLineLoaded->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	videobarLineLoaded->SetPosition(VB_LINE_X, VB_LINE_Y);
	videobarLineLoaded->SetAlpha(90);
	videobarLineLoaded->SetVisible(false);
	videobarProgressLineImg->SetVisible(false);
	videobarProgressMidImg->SetVisible(false);
	vbLineX = VB_LINE_X; vbLineW = VB_LINE_W; vbFitL = vbFitR = -1; // as the drafts until the times are known
	videobarProgressBtn = new GuiButton(VB_LINE_W, 16);
	videobarProgressBtn->SetImage(videobarLineBg);
	videobarProgressBtn->SetIcon(videobarLineFill);
	videobarProgressBtn->SetPosition(VB_LINE_X, VB_LINE_Y - 4);
	videobarProgressBtn->SetTrigger(trigA);
	videobarProgressBtn->SetSelectable(false);
	videobarProgressBtn->SetUpdateCallback(VideoProgressCallback);
	videobarProgressBtn->SetUpdateWhenHidden(true); // a TV channel: no line, LIVE and the clock still kept
	

	// previous / next video (left and right of the seek buttons)
	videobarPrevBtn = new GuiButton(40, 40);
	videobarPrevBtn->SetPosition(VB_PAD, VB_BTN_Y);
	videobarPrevBtn->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	LookRoundButton(videobarPrevBtn, videobarPrevImg, 40); // the drafts: round buttons
	videobarPrevImg->SetScale(1);
	videobarPrevBtn->SetTooltip(videobarPrevTip);
	videobarPrevBtn->SetTrigger(trigA);
	videobarPrevBtn->SetSelectable(false);
	videobarPrevBtn->SetUpdateCallback(VideoPrevCallback);
	videobarPrevBtn->SetEffectGrow();

	videobarNextBtn = new GuiButton(40, 40);
	videobarNextBtn->SetPosition(VB_PAD + 212, VB_BTN_Y);
	videobarNextBtn->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	LookRoundButton(videobarNextBtn, videobarNextImg, 40); // the drafts: round buttons
	videobarNextImg->SetScale(1);
	videobarNextBtn->SetTooltip(videobarNextTip);
	videobarNextBtn->SetTrigger(trigA);
	videobarNextBtn->SetSelectable(false);
	videobarNextBtn->SetUpdateCallback(VideoNextCallback);
	videobarNextBtn->SetEffectGrow();

	videobarBackwardBtn = new GuiButton(40, 40);
	videobarBackwardBtn->SetPosition(VB_PAD + 50, VB_BTN_Y);
	videobarBackwardBtn->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	LookRoundButton(videobarBackwardBtn, videobarBackwardImg, 40); // the drafts: round buttons
	videobarBackwardImg->SetScale(1);
	videobarBackwardBtn->SetTooltip(videobarBackwardTip); // back on (fix287; WiiMC had taken them off)
	videobarBackwardBtn->SetTrigger(trigA);
	videobarBackwardBtn->SetSelectable(false);
	videobarBackwardBtn->SetUpdateCallback(VideoBackwardCallback);
	videobarBackwardBtn->SetEffectGrow();

	videobarPauseBtn = new GuiButton(52, 52);
	videobarPauseBtn->SetPosition(VB_PAD + 100, VB_BTN_Y - 6);
	videobarPauseBtn->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	LookRoundButton(videobarPauseBtn, videobarPauseImg, 52, true); // the drafts: round buttons, play 52
	videobarPauseImg->SetScale(1);
	videobarPauseBtn->SetTooltip(videobarPauseTip); // back on (fix287; WiiMC had taken them off)
	videobarPauseBtn->SetTrigger(trigA);
	videobarPauseBtn->SetSelectable(false);
	videobarPauseBtn->SetUpdateCallback(VideoPauseCallback);
	videobarPauseBtn->SetEffectGrow();
	
	videobarForwardBtn = new GuiButton(40, 40);
	videobarForwardBtn->SetPosition(VB_PAD + 162, VB_BTN_Y);
	videobarForwardBtn->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	LookRoundButton(videobarForwardBtn, videobarForwardImg, 40); // the drafts: round buttons
	videobarForwardImg->SetScale(1);
	videobarForwardBtn->SetTooltip(videobarForwardTip); // back on (fix287; WiiMC had taken them off)
	videobarForwardBtn->SetTrigger(trigA);
	videobarForwardBtn->SetSelectable(false);
	videobarForwardBtn->SetUpdateCallback(VideoForwardCallback);
	videobarForwardBtn->SetEffectGrow();
	
	// the drafts: the times white, 17 px, at the ends of the line
	videobarTime = new GuiText(NULL, 17, look.text);
	videobarTime->SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	videobarTime->SetPosition(VB_PAD, VB_LINE_Y + 4 - VB_H / 2);
	videobarLen = new GuiText(NULL, 17, look.text);
	videobarLen->SetAlignment(ALIGN_RIGHT, ALIGN_MIDDLE);
	videobarLen->SetPosition(-VB_PAD, VB_LINE_Y + 4 - VB_H / 2);
	videobarTitle = new GuiText(NULL, LOOK_TEXT, look.text);
	videobarTitle->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	videobarTitle->SetPosition(VB_PAD, 11);
	videobarTitle->SetMaxWidth(VB_W - VB_PAD - 200);
	videobarTitle->SetScroll(SCROLL_HORIZONTAL);
	videobarEnds = new GuiText(NULL, LOOK_TEXT2, look.text2);
	videobarEnds->SetAlignment(ALIGN_RIGHT, ALIGN_TOP);
	videobarEnds->SetPosition(-VB_PAD, 15);
	{
		const u8 *png[2] = { look_vb_tracks_png, look_vb_aspect_png };
		GuiButton **btn[2] = { &videobarTracksBtn, &videobarAspectBtn };
		static const char *tip[2] = { "Audio and subtitles", "Picture format" };
		static UpdateCallback what[2] = { VideoTracksCallback, VideoAspectCallback };
		for(int i = 0; i < 2; i++)
		{
			GuiButton *b = new GuiButton(40, 40);
			GuiImage *ic = new GuiImage(new GuiImageData(png[i]));
			ic->SetTint(look.text);
			LookRoundButton(b, ic, 40);
			ic->SetScale(1); // the drafts' icons, at their size
			b->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
			// audio and subtitles, then the format at the right edge
			b->SetPosition(VB_W - VB_PAD - 40 - 50 * (1 - i), VB_BTN_Y);
			GuiTooltip *t = new GuiTooltip(tip[i]);
			t->SetAbove(true);
			b->SetTooltip(t);
			b->SetTrigger(trigA);
			b->SetSelectable(false);
			b->SetUpdateCallback(what[i]);
			b->SetEffectGrow();
			*btn[i] = b;
		}
	}
	{
		// the star of a TV channel (bozze t6a/t6b)
		vbStar = new GuiImageData(look_pl_star_png);
		vbStarFull = new GuiImageData(look_pl_star_full_png);
		GuiButton *b = new GuiButton(40, 40);
		videobarStarIcon = new GuiImage(vbStar);
		videobarStarIcon->SetTint(look.text);
		LookRoundButton(b, videobarStarIcon, 40);
		videobarStarIcon->SetScale(1);
		videobarStarBg = (LookBox *)b->GetImage();
		videobarStarOver = (LookBox *)b->GetImageOver();
		b->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
		b->SetPosition(VB_W - VB_PAD - 40 - 100, 77);
		GuiTooltip *t = new GuiTooltip("Save to a list");
		t->SetAbove(true);
		b->SetTooltip(t);
		b->SetTrigger(trigA);
		b->SetSelectable(false);
		b->SetUpdateCallback(VideoStarCallback);
		b->SetEffectGrow();
		b->SetVisible(false);
		videobarStarBtn = b;
	}
	trackPanel = new TrackPanel(); // menu.cpp puts it over the bar
	LookBox *chb = new LookBox(58, 44, look.sel, 8); // the drafts (pl-TV): the number on a tile
	chb->SetPosition(VB_PAD, 9);
	chb->SetVisible(false);
	videobarChanBox = chb;
	videobarChanNum = new GuiText(NULL, 22, look.text);
	videobarChanNum->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	videobarChanNum->SetPosition(VB_PAD + 10, 12);
	videobarChanNum->SetVisible(false);
	videobarChanOf = new GuiText(NULL, 16, look.text2);
	videobarChanOf->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	videobarChanOf->SetPosition(18 + 64 + 12, 36);
	videobarChanOf->SetVisible(false);
	char lt[48];
	snprintf(lt, sizeof(lt), "\xe2\x80\xa2 %s", gettext("LIVE"));
	videobarLive = new GuiText(lt, 15, (GXColor){0xff, 0xff, 0xff, 0xff});
	int lw = videobarLive->GetTextWidth() + 18;
	LookBox *lb = new LookBox(lw, 24, (GXColor){0xc0, 0x39, 0x2b, 0xff}, 8); // the drafts: #c0392b
	lb->SetPosition(VB_W - VB_PAD - lw, 12);
	lb->SetVisible(false);
	videobarLiveBox = lb;
	videobarLive->SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	videobarLive->SetPosition(VB_W - VB_PAD - lw + 9, 12 + 12 - VB_H / 2);
	// the hint of a TV channel (the font has no triangles: two pictures)
	videobarHint = new GuiText("change channel", 16, look.text2);
	videobarHint->SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	videobarHint->SetVisible(false);
	videobarHintUp = new GuiImage(new GuiImageData(look_pl_up_png));
	videobarHintDown = new GuiImage(new GuiImageData(look_pl_down_png));
	videobarHintUp->SetTint(look.text2);
	videobarHintDown->SetTint(look.text2);
	videobarHintUp->SetScale(0.6f);
	videobarHintDown->SetScale(0.6f);
	videobarHintUp->SetVisible(false);
	videobarHintDown->SetVisible(false);
	videobarLive->SetVisible(false);

	// top left and top right of the screen: pills over the video (the
	// drafts: at y 26, 34 px high, the bar's left and right edges, 92%)
	int topY = 26 - (screenheight - 28 - VB_H); // the bar's top is screenheight - 28 - VB_H
	LookBox *pb = new LookBox(200, 34, look.strip, 10);
	pb->SetAlpha(235);
	pb->SetPosition(0, topY);
	videobarPathBox = pb;
	videobarPath = new GuiText(NULL, 17, look.text);
	videobarPath->SetAlignment(ALIGN_LEFT, ALIGN_TOP); // in the bar's window, over its box
	videobarPath->SetPosition(12, topY + 6);
	LookBox *cb = new LookBox(64, 34, look.strip, 10);
	cb->SetAlpha(235);
	cb->SetPosition(VB_W - 64, topY);
	videobarClockBox = cb;
	videobarClock = new GuiText(NULL, 17, look.text);
	videobarClock->SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	videobarClock->SetPosition(VB_W / 2 - 32, topY + 6);

	videobarDropped = new GuiText(NULL, 16, (GXColor){255, 255, 255, 255});
	videobarDropped->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	videobarDropped->SetPosition(50, 12);
	
	videobarMemory = new GuiText(NULL, 14, (GXColor){255, 255, 255, 255});
	videobarMemory->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	videobarMemory->SetPosition(50, 0);
	
	videobarFPS = new GuiText(NULL, 14, (GXColor){255, 255, 255, 255});
	videobarFPS->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	videobarFPS->SetPosition(50, 28);

	videobar = new GuiWindow(VB_W, VB_H);

	videobar->Append(videobarLeftImg);
	videobar->Append(videobarMidImg);
	videobar->Append(videobarRightImg);
	videobar->Append(videobarProgressBtn);
	videobar->Append(videobarLineLoaded); // over the line: see its declaration
	videobar->Append(videobarProgressLeftImg);
	videobar->Append(videobarProgressMidImg);
	videobar->Append(videobarProgressLineImg);
	videobar->Append(videobarProgressRightImg);
	videobar->Append(videobarBackwardBtn);
	videobar->Append(videobarPauseBtn);
	videobar->Append(videobarForwardBtn);
	videobar->Append(videobarPrevBtn);
	videobar->Append(videobarNextBtn);
	videobar->Append(videobarTime);
	videobar->Append(videobarLen);
	videobar->Append(videobarTitle);
	videobar->Append(videobarEnds);
	videobar->Append(videobarPathBox);
	videobar->Append(videobarTracksBtn);
	videobar->Append(videobarAspectBtn);
	videobar->Append(videobarStarBtn);
	videobar->Append(videobarChanBox);
	videobar->Append(videobarChanNum);
	videobar->Append(videobarChanOf);
	videobar->Append(videobarLiveBox);
	videobar->Append(videobarLive);
	videobar->Append(videobarHint);
	videobar->Append(videobarHintUp);
	videobar->Append(videobarHintDown);
	videobar->Append(videobarClockBox);
	videobar->Append(videobarDropped);
	videobar->Append(videobarMemory);
	videobar->Append(videobarFPS);

	videobar->SetAlignment(ALIGN_CENTRE, ALIGN_BOTTOM);
	videobar->SetPosition(0, -28); // the drafts: 28 px from the bottom
	// texts drawn by their boxes (a box draws only itself): appended after
	videobar->Append(videobarPath);
	videobar->Append(videobarClock);
}
