/****************************************************************************
 * WiiMC
 * menu_audiobar.cpp - the music bar of the menu: buttons, progress, volume,
 * "now playing" (title, artist, album).
 *
 * Two layouts (SetAudiobarWide):
 * - the strip of the file list (fix197, drawing "A2" chosen by the user):
 *   560x62 at the bottom, nearly square corners, mini cover, title and
 *   artist, the time, five buttons on the right, a thin progress line
 *   inside at the bottom. No playlist button and no X any more (the
 *   playlist is in the music player; Home stops the music);
 * - the wide bar of the music player screen (the theme's bar, 480 px).
 ***************************************************************************/
#include <gccore.h>
#include <ogcsys.h>
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <wiiuse/wpad.h>
#include <ogc/lwp_watchdog.h>

#include "libwiigui/gui.h"
#include "menu.h"
#include "look/look.h" // new look (docs/LOOK.md)
#include "menu_internal.h"
#include "wiimc.h"
#include "settings.h"
#include "fileop.h"
#include "input.h"
#include "musicplaylist.h"
#include "filebrowser.h"
#include "utils/gettext.h"
#include "utils/mem2_manager.h"
#include "player.h"
#include "playback.h" // StartMusicPlaylist (fix286)
#include "menu_nonstop.h"

GuiWindow *audiobar = NULL;
GuiWindow *audiobar2 = NULL;
GuiImage *audiobarLeftImg = NULL;
GuiImage *audiobarMidImg = NULL;
GuiImage *audiobarRightImg = NULL;
GuiImage *audiobarProgressImg = NULL;
GuiImage *audiobarProgressLeftImg = NULL;
GuiImage *audiobarProgressMidImg = NULL;
GuiImage *audiobarProgressLineImg = NULL;
GuiImage *audiobarProgressRightImg = NULL;
GuiImage *audiobarBackwardImg = NULL;
GuiImage *audiobarPauseImg = NULL;
GuiImage *audiobarForwardImg = NULL;
GuiImage *audiobarModeImg = NULL;
GuiImage *audiobarVolumeImg = NULL;
GuiImage *audiobarVolumeLevelImg = NULL;
GuiImage *audiobarVolumeLevelTopImg = NULL;
GuiImage *audiobarVolumeLevelMidImg = NULL;
GuiImage *audiobarVolumeLevelLineImg = NULL;
GuiImage *audiobarVolumeLevelBottomImg = NULL;

GuiTooltip *audiobarBackwardTip = NULL;
GuiTooltip *audiobarPauseTip = NULL;
GuiTooltip *audiobarForwardTip = NULL;
GuiTooltip *audiobarModeTip = NULL;
GuiTooltip *audiobarVolumeTip = NULL;

GuiButton *audiobarProgressBtn = NULL;
GuiButton *audiobarBackwardBtn = NULL;
GuiButton *audiobarPauseBtn = NULL;
GuiButton *audiobarForwardBtn = NULL;
GuiButton *audiobarModeBtn = NULL;    // Repeat (user 25/11: off, the whole queue, one song)
GuiButton *audiobarShuffleBtn = NULL; // Shuffle, on / off
GuiButton *audiobarVolumeBtn = NULL;
static GuiImage *audiobarShuffleImg = NULL;
static GuiTooltip *audiobarShuffleTip = NULL;
static GuiImageData *plShuffle = NULL, *plRepeatOne = NULL;
// the two switches lit when on: a box of the selection's colour in place of
// the button's own (OrderLit)
static LookBox *shuffleLit = NULL, *repeatLit = NULL;
static GuiImage *shuffleUnlit = NULL, *repeatUnlit = NULL;
GuiButton *audiobarVolumeLevelBtn = NULL;

GuiText *audiobarNowPlaying[4] = { NULL, NULL, NULL, NULL };
GuiButton *audiobarNowPlayingBtn = NULL;

static void ModeIcon(); // below: the icon of the play order

// a switch lit (on) or not: its box of the selection's colour, as big as the button
static void OrderLit(GuiButton *b, LookBox *lit, GuiImage *unlit, bool on)
{
	if(!b || !lit || !unlit)
		return;
	lit->SetSize(b->GetWidth(), b->GetHeight());
	lit->SetRadius(b->GetWidth() / 2.0f);
	b->SetImage(on ? (GuiImage *)lit : unlit);
}

// Shuffle and Repeat as they are now: icons, lit or not, tooltips (user 25/11)
void UpdateAudiobarModeBtn()
{
	ModeIcon();
	static const char *repeatTips[3] = { "Repeat: off", "Repeat: the whole queue", "Repeat: this song" };
	audiobarModeTip->SetText(repeatTips[WiiSettings.musicRepeat % 3]);
	OrderLit(audiobarModeBtn, repeatLit, repeatUnlit, WiiSettings.musicRepeat != REPEAT_OFF);
	if(audiobarShuffleTip)
		audiobarShuffleTip->SetText(WiiSettings.musicShuffle ? "Shuffle: on" : "Shuffle: off");
	OrderLit(audiobarShuffleBtn, shuffleLit, shuffleUnlit, WiiSettings.musicShuffle != 0);
}

// x of the volume level bar (above the volume button), and the y of its
// bottom (10 px above the bar)
static int volumeLevelX = 320;
static int volumeLevelY = -90;
// width of the progress line (wider in the player)
static int barWidth = 360;
#define PROGRESS_Y 0 // the line of the wide bar (the drafts: above the buttons; it was at 60, under them)

// the strip of the file list (fix197)
// the drafts (pl-Mini): 36-604, 390-450 (30 px from the bottom), padding
// 8 / 12; the tile 44, the text 10 px right of it; |<< 36, play 44, >>| 36
// on the right, 10 px apart
#define STRIP_W       (screenwidth - 2 * LOOK_MARGIN) // 568 in 4:3; in 16:9 as wide as the list (user 26/11)
#define STRIP_H       60
#define STRIP_PAD     12
static bool strip = false;
static GuiImage *stripEdge = NULL, *stripBg = NULL;
static GuiTooltip *stripOpenTip = NULL; // "Open the player" over cover and title (user 25/11)
static GuiTooltip *stripOpenBtnTip = NULL; // the same on the enlarge button
static GuiImageData *stripOpenIcon = NULL;
static GuiImage *stripOpenImg = NULL;
static GuiButton *stripOpenBtn = NULL; // enlarge: the big player (user 25/11, bozze-ingrandisci 1 without the line)
static bool stripLeadsToPlayer = false; // AudiobarPlayerLink
static GuiImage *stripHover = NULL; // lit behind cover and title when the pointer is on them (as the paused video's strip)
static GuiImageData *stripNoteData = NULL, *stripCoverData = NULL;
static GuiImage *stripNote = NULL, *stripCover = NULL;
static LookBox *stripLineBg = NULL, *stripLineFill = NULL; // the line: 6 px, round ends
static GuiText *stripArtist = NULL; // "· Artist" after the title, text2 (the drafts)
static int stripTitleY = 6;         // 6, or in the middle when nothing is under it (a radio)
static GuiText *stripTime = NULL;  // the drafts (pl-Mini): elapsed time, left of the line
static GuiText *stripLen = NULL;   // the length, right of the line
static GuiText *stripTitle = NULL; // "Title · Artist" on one line
static GuiImage *stripTile = NULL; // the box of the cover / the note
static int stripLineW = 300;       // the progress line, between the times
static int stripTextEnd = 0;       // where the length ends (PlaceStrip)
static bool stripIsWide = false;   // the wide bar of the player: the strip's line not used
static int wideBaseX = 0, wideBaseY = 0, wideBaseW = 0; // its line as placed (wide bar or card)
// the line between the two times: 36 px each ("0:00"); longer times, as
// "1:02:10" (user 29/11: they covered the line), leave themselves room
static u32 stripTitleVersion = 0;
static int stripTextW = 300;      // the title, up to the buttons
#define STRIP_TILE  44
#define STRIP_TEXT_X (STRIP_PAD + STRIP_TILE + 10)
static char stripFitT[64] = "", stripFitL[16] = ""; // the times last fitted
static void StripLineFit(const char *t, const char *l)
{
	if(t != stripFitT) snprintf(stripFitT, sizeof(stripFitT), "%s", t ? t : "");
	if(l != stripFitL) snprintf(stripFitL, sizeof(stripFitL), "%s", l ? l : "");
	if(!stripTextEnd || stripIsWide)
		return;
	bool clock = t && t[0] && strspn(t, "0123456789:") == strlen(t);
	int timeW = 36, lenW = 36;
	if(clock) { int w = stripTime->GetTextWidth(); if(w > timeW) timeW = w; }
	if(l && l[0]) { int w = stripLen->GetTextWidth(); if(w > lenW) lenW = w; }
	stripLineW = stripTextEnd - STRIP_TEXT_X - timeW - lenW - 16;
	stripLineBg->SetSize(stripLineW, 6);
	barWidth = stripLineW;
	audiobarProgressBtn->SetSize(stripLineW, 16);
	audiobarProgressBtn->SetPosition(STRIP_TEXT_X + timeW + 8, 34);
}
static u32 stripCoverVersion = 0;

// the wide bar (the drafts, pl-Musica): icons drawn at the size the draft
// shows them (tools/look/icone-bozze.py), the line drawn 8 px high
static GuiImageData *plPrev = NULL, *plNext = NULL, *plPlay = NULL, *plPause = NULL,
	*plVolume = NULL, *plRepeat = NULL;
// ...and of the strip (pl-Mini), smaller
static GuiImageData *plmPrev = NULL, *plmNext = NULL, *plmPlay = NULL, *plmPause = NULL;
static LookBox *wideLineBg = NULL, *wideLineFill = NULL;
// one box under the buttons of the music player (the colour "capsule"; none
// in the built-in themes; WiiMC Classic, user 27/11: "metti la 5")
static LookBox *wideCapsule = NULL;
static bool pauseShowsPlay = true; // the play/pause button shows play (UpdateAudiobarPlay)

// the icon of a button for the layout: the wide bar's and the strip's,
// both drawn at their size (the play order's: 32 px ones, smaller)
static void BarIcon(GuiImage *img, GuiImageData *wide, GuiImageData *small, float smallScale = 1.0f)
{
	img->SetImage(strip ? small : wide); // first: a new picture resets the scale
	img->SetScale(strip ? smallScale : 1.0f);
}

// "· Artist" right after the title, as far as the buttons
static void PlaceStripArtist()
{
	if(!stripArtist || !stripTitle)
		return;
	int tw = stripTitle->GetTextWidth();
	if(tw > stripTextW) tw = stripTextW;
	int left = stripTextW - tw - 6;
	stripArtist->SetPosition(STRIP_TEXT_X + tw + 6, stripTitleY);
	stripArtist->SetMaxWidth(left > 20 ? left : 20);
	stripArtist->SetVisible(strip && left > 20);
}

// the icons of the two switches: Repeat (with a "1" for one song) and Shuffle
static void ModeIcon()
{
	GuiImageData *r = (WiiSettings.musicRepeat == REPEAT_ONE && plRepeatOne) ? plRepeatOne : plRepeat;
	if(r)
		BarIcon(audiobarModeImg, r, r, 0.6f);
	if(audiobarShuffleImg && plShuffle)
		BarIcon(audiobarShuffleImg, plShuffle, plShuffle, 0.6f);
}

static void AudioProgressCallback(void *ptr)
{
	GuiButton *b = (GuiButton *)ptr;

	double total = Player_GetDuration();
	double done = Player_GetPosition();
	if(seekPreview >= 0)
		done = seekPreview; // an arrow held in the music player: where it will go (fix178)
	double percent = 0;
	double percent_2 = 0;

	if(!Player_IsAudioOnly())
		total = 0; // values are from a loaded video - do not show!

	percent = Player_ShareOf(done, total);

	if(b->GetState() == STATE_CLICKED)
	{
		if(b->GetStateChan() >= 0)
		{
/*			percent = (userInput[b->GetStateChan()].wpad->ir.x - b->GetLeft())/360.0;
			if(percent > 1.0) percent = 1.0;
			else if(percent < 0) percent = 0;
			done = total*percent;
			Player_SeekTo((int)done);*/

			// Figure out why above is glitchin'
			// the idea of percent_2 is to skip the progress bar
			// stuff from below and go directly to showing the current position.
			percent_2 = (userInput[b->GetStateChan()].wpad->ir.x - b->GetLeft())/(double)barWidth;
			if(percent_2 > 1.0) percent_2 = 1.0;
			else if(percent_2 < 0) percent_2 = 0;
			done = total*percent_2;
			Player_SeekTo((int)done);
		}
		b->ResetState();
	}

	if(strip)
	{
		// a thin line; the theme's pieces stay hidden
		int w = (int)(stripLineW * percent);
		stripLineFill->SetSize(w < 6 ? 6 : w, 6);
		stripLineFill->SetVisible(percent > 0.01);
		audiobarProgressLeftImg->SetVisible(false);
		audiobarProgressMidImg->SetTile(0);
		audiobarProgressLineImg->SetVisible(false);
		audiobarProgressRightImg->SetVisible(false);
		return;
	}

	// the wide bar (the drafts): the part played, drawn, round ends
	{
		int w = (int)(barWidth * percent); // the wide bar's or the card's line
		wideLineFill->SetSize(w < 8 ? 8 : w, 8);
		wideLineFill->SetVisible(percent > 0.01);
		audiobarProgressLeftImg->SetVisible(false);
		audiobarProgressMidImg->SetTile(0);
		audiobarProgressLineImg->SetVisible(false);
		audiobarProgressRightImg->SetVisible(false);
		return;
	}
}

// A pressed now with the pointer away from both elements (fix260): the volume
// level bars close like a menu, also with a click somewhere else (before
// only with a click on the volume button). Read in the thread that draws
// the bar, the one that has just read the remotes (menu or MPlayer)
bool PressedOutside(GuiElement *a, GuiElement *b)
{
	for(int i = 0; i < 4; i++)
	{
		WPADData *w = userInput[i].wpad;
		if(!w || !w->ir.valid)
			continue;
		if(!(w->btns_d & (WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A)))
			continue;
		if((a && a->IsInside(w->ir.x, w->ir.y)) || (b && b->IsInside(w->ir.x, w->ir.y)))
			continue;
		return true;
	}
	return false;
}

static void AudioVolumeLevelCallback(void *ptr)
{
	GuiButton *b = (GuiButton *)ptr;

	if(PressedOutside(b, audiobarVolumeBtn))
	{
		HideAudioVolumeLevelBar();
		return;
	}

	if(b->GetState() == STATE_CLICKED)
	{
		if(b->GetStateChan() >= 0)
		{
			WiiSettings.volume = 100 - 100*((userInput[b->GetStateChan()].wpad->ir.y-5 - b->GetTop())/140.0);

			if(WiiSettings.volume > 94)
				WiiSettings.volume = 100;
			else if(WiiSettings.volume < 8)
				WiiSettings.volume = 0;

			Player_SetVolume(WiiSettings.volume);
		}
		b->ResetState();
	}

	float percent = WiiSettings.volume/100.0;
	int tile = 32*percent;

	// fix265: the bar follows every step; before it looked full from 95
	// and empty below 5, so "-" from the top seemed to do nothing
	if(WiiSettings.volume <= 0)
	{
		audiobarVolumeLevelBottomImg->SetVisible(false);
		audiobarVolumeLevelLineImg->SetVisible(false);
		audiobarVolumeLevelTopImg->SetVisible(false);
	}
	else if(WiiSettings.volume >= 100)
	{
		audiobarVolumeLevelBottomImg->SetVisible(true);
		audiobarVolumeLevelLineImg->SetVisible(false);
		audiobarVolumeLevelTopImg->SetVisible(true);
		tile = 32;
	}
	else
	{
		audiobarVolumeLevelBottomImg->SetVisible(true);
		audiobarVolumeLevelLineImg->SetPosition(volumeLevelX, volumeLevelY-tile*4);
		audiobarVolumeLevelLineImg->SetVisible(true);
		audiobarVolumeLevelTopImg->SetVisible(false);
	}
	audiobarVolumeLevelMidImg->SetTileVertical(tile);
	audiobarVolumeLevelMidImg->SetPosition(volumeLevelX, volumeLevelY-tile*4);
}

void ShowAudioVolumeLevelBar()
{
	audiobarVolumeLevelBtn->SetVisible(true);
	audiobarVolumeLevelBtn->SetState(STATE_DEFAULT);
}

void HideAudioVolumeLevelBar()
{
	audiobarVolumeLevelBtn->SetVisible(false);
	audiobarVolumeLevelBtn->SetState(STATE_DISABLED);
	audiobarVolumeLevelTopImg->SetVisible(false);
	audiobarVolumeLevelMidImg->SetTileVertical(0);
	audiobarVolumeLevelLineImg->SetVisible(false);
	audiobarVolumeLevelBottomImg->SetVisible(false);
}

static void AudioVolumeCallback(void *ptr)
{
	GuiButton *b = (GuiButton *)ptr;
	if(b->GetState() == STATE_CLICKED)
	{
		b->ResetState();

		// show/hide volume level bar
		if(audiobarVolumeLevelBtn->IsVisible())
			HideAudioVolumeLevelBar();
		else
			ShowAudioVolumeLevelBar();
	}
}

//int debug_space = 0;


void SetupAudiobar()
{
	// audio bar

	audiobarLeftImg = new GuiImage(actionbarLeft);
	audiobarMidImg = new GuiImage(actionbarMid);
	audiobarMidImg->SetPosition(40, 0);
	audiobarMidImg->SetTile(14); // 20x14 = 280
	audiobarRightImg = new GuiImage(actionbarRight);
	audiobarRightImg->SetPosition(320, 0);

	plPrev = new GuiImageData(look_pl_prev_png);
	plNext = new GuiImageData(look_pl_next_png);
	plPlay = new GuiImageData(look_pl_play_png);
	plPause = new GuiImageData(look_pl_pause_png);
	plVolume = new GuiImageData(look_pl_volume_png);
	plRepeat = new GuiImageData(look_pl_repeat_png);
	plRepeatOne = new GuiImageData(look_pl_repeat_one_png);
	plShuffle = new GuiImageData(look_pl_shuffle_png);
	plmPrev = new GuiImageData(look_plm_prev_png);
	plmNext = new GuiImageData(look_plm_next_png);
	plmPlay = new GuiImageData(look_plm_play_png);
	plmPause = new GuiImageData(look_plm_pause_png);
	wideLineBg = new LookBox(WIDEBAR_LINE_W, 8, look.track, 4);
	wideLineBg->SetPosition(0, 4); // in the middle of its button (16 px, for the pointer)
	wideLineFill = new LookBox(8, 8, look.fill, 4);
	wideLineFill->SetPosition(0, 4);

	audiobarProgressImg = new GuiImage(progressEmpty);
	audiobarProgressLeftImg = new GuiImage(progressLeft);
	audiobarProgressLeftImg->SetPosition(0, PROGRESS_Y);
	audiobarProgressLeftImg->SetVisible(false);
	audiobarProgressMidImg = new GuiImage(progressMid);
	audiobarProgressMidImg->SetPosition(8, PROGRESS_Y);
	audiobarProgressMidImg->SetTile(0);
	audiobarProgressLineImg = new GuiImage(progressLine);
	audiobarProgressLineImg->SetPosition(12, PROGRESS_Y);
	audiobarProgressLineImg->SetVisible(false);
	audiobarProgressRightImg = new GuiImage(progressRight);
	// new look (docs/LOOK.md): the pieces are white shapes in the theme's colours
	audiobarProgressImg->SetTint(look.track);
	audiobarProgressLeftImg->SetTint(look.fill);
	audiobarProgressMidImg->SetTint(look.fill);
	audiobarProgressRightImg->SetTint(look.fill);
	audiobarProgressLineImg->SetTint(look.text);
	audiobarProgressRightImg->SetAlignment(ALIGN_RIGHT, ALIGN_TOP);
	audiobarProgressRightImg->SetPosition(0, PROGRESS_Y);
	audiobarProgressRightImg->SetVisible(false);
	audiobarBackwardImg = new GuiImage(actionbarPrev); // the drafts: |<< (back to the start / the song before)
	audiobarBackwardImg->SetTint(look.text); // white icon, tinted by the theme (new look)
	audiobarBackwardImg->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	audiobarPauseImg = new GuiImage(actionbarPlay);
	audiobarPauseImg->SetTint(look.text); // white icon, tinted by the theme (new look)
	audiobarPauseImg->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	audiobarForwardImg = new GuiImage(actionbarNext); // the drafts: >>| (the next song)
	audiobarForwardImg->SetTint(look.text); // white icon, tinted by the theme (new look)
	audiobarForwardImg->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	audiobarModeImg = new GuiImage;
	audiobarModeImg->SetTint(look.text); // white icon, tinted by the theme (new look)
	audiobarModeImg->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	audiobarVolumeImg = new GuiImage(actionbarVolume);
	audiobarVolumeImg->SetTint(look.text); // white icon, tinted by the theme (new look)
	audiobarVolumeImg->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	audiobarVolumeLevelImg = new GuiImage(volumeEmpty);
	audiobarVolumeLevelImg->SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	audiobarVolumeLevelTopImg = new GuiImage(volumeTop);
	audiobarVolumeLevelTopImg->SetAlignment(ALIGN_LEFT, ALIGN_BOTTOM);
	audiobarVolumeLevelTopImg->SetPosition(320, -220);
	audiobarVolumeLevelTopImg->SetVisible(false);
	audiobarVolumeLevelMidImg = new GuiImage(volumeMid);
	audiobarVolumeLevelMidImg->SetAlignment(ALIGN_LEFT, ALIGN_BOTTOM);
	audiobarVolumeLevelMidImg->SetTileVertical(0);
	audiobarVolumeLevelLineImg = new GuiImage(volumeLine);
	audiobarVolumeLevelLineImg->SetAlignment(ALIGN_LEFT, ALIGN_BOTTOM);
	audiobarVolumeLevelLineImg->SetPosition(320, 0);
	audiobarVolumeLevelLineImg->SetVisible(false);
	audiobarVolumeLevelBottomImg = new GuiImage(volumeBottom);
	// new look: white shapes in the theme's colours (as the progress bar)
	audiobarVolumeLevelImg->SetTint(look.track);
	audiobarVolumeLevelTopImg->SetTint(look.fill);
	audiobarVolumeLevelMidImg->SetTint(look.fill);
	audiobarVolumeLevelBottomImg->SetTint(look.fill);
	audiobarVolumeLevelLineImg->SetTint(look.text);
	audiobarVolumeLevelBottomImg->SetAlignment(ALIGN_LEFT, ALIGN_BOTTOM);
	audiobarVolumeLevelBottomImg->SetPosition(320, -90);
	audiobarVolumeLevelBottomImg->SetVisible(false);

	audiobarBackwardTip = new GuiTooltip("Restart");
	audiobarPauseTip = new GuiTooltip("Play");
	audiobarForwardTip = new GuiTooltip("Next");
	audiobarModeTip = new GuiTooltip("Single Play");
	audiobarVolumeTip = new GuiTooltip("Volume");
	// names shown above the buttons of the bar, not over them
	audiobarBackwardTip->SetAbove(true);
	audiobarPauseTip->SetAbove(true);
	audiobarForwardTip->SetAbove(true);
	audiobarModeTip->SetAbove(true);
	audiobarVolumeTip->SetAbove(true);

	UpdateAudiobarModeBtn();

	audiobarProgressBtn = new GuiButton(audiobarProgressImg->GetWidth(), audiobarProgressImg->GetHeight());
	audiobarProgressBtn->SetImage(audiobarProgressImg);
	audiobarProgressBtn->SetPosition(0, 60);
	audiobarProgressBtn->SetTrigger(trigA);
	audiobarProgressBtn->SetSelectable(false);
	audiobarProgressBtn->SetState(STATE_DISABLED);
	audiobarProgressBtn->SetAlpha(128);
	audiobarProgressBtn->SetUpdateCallback(AudioProgressCallback);
	
	audiobarBackwardBtn = new GuiButton(40, 40);
	audiobarBackwardBtn->SetPosition(70, 4);
	LookRoundButton(audiobarBackwardBtn, audiobarBackwardImg, 40); // the drafts: round buttons
	audiobarBackwardBtn->SetTooltip(audiobarBackwardTip);
	audiobarBackwardBtn->SetTrigger(trigA);
	audiobarBackwardBtn->SetEffectGrow();
	audiobarBackwardBtn->SetState(STATE_DISABLED);
	audiobarBackwardBtn->SetAlpha(128);

	audiobarPauseBtn = new GuiButton(40, 40);
	audiobarPauseBtn->SetPosition(130, 4);
	LookRoundButton(audiobarPauseBtn, audiobarPauseImg, 40, true); // the drafts: round buttons
	audiobarPauseBtn->SetTooltip(audiobarPauseTip);
	audiobarPauseTip->SetPosition(-1, 0);
	audiobarPauseBtn->SetTrigger(trigA);
	audiobarPauseBtn->SetEffectGrow();
	audiobarPauseBtn->SetState(STATE_DISABLED);
	audiobarPauseBtn->SetAlpha(128);

	audiobarForwardBtn = new GuiButton(40, 40);
	audiobarForwardBtn->SetPosition(190, 4);
	LookRoundButton(audiobarForwardBtn, audiobarForwardImg, 40); // the drafts: round buttons
	audiobarForwardBtn->SetTooltip(audiobarForwardTip);
	audiobarForwardTip->SetPosition(-1, 0);
	audiobarForwardBtn->SetTrigger(trigA);
	audiobarForwardBtn->SetEffectGrow();
	audiobarForwardBtn->SetState(STATE_DISABLED);
	audiobarForwardBtn->SetAlpha(128);

	stripOpenIcon = new GuiImageData(look_strip_open_png);
	stripOpenImg = new GuiImage(stripOpenIcon);
	stripOpenImg->SetTint(look.text);
	stripOpenImg->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	stripOpenBtnTip = new GuiTooltip("Open the player");
	stripOpenBtnTip->SetAbove(true);
	stripOpenBtn = new GuiButton(36, 36);
	LookRoundButton(stripOpenBtn, stripOpenImg, 36);
	stripOpenImg->SetScale(0.66f); // a bit bigger than the others (0.6), away from the ring when it grows (user 25/11)
	stripOpenBtn->SetTooltip(stripOpenBtnTip);
	stripOpenBtn->SetTrigger(trigA);
	stripOpenBtn->SetEffectGrow();
	stripOpenBtn->SetVisible(false); // AudiobarPlayerLink
	stripOpenBtn->SetState(STATE_DISABLED);

	audiobarModeBtn = new GuiButton(40, 40);
	audiobarModeBtn->SetPosition(250, 4);
	LookRoundButton(audiobarModeBtn, audiobarModeImg, 40); // the drafts: round buttons
	audiobarModeBtn->SetTooltip(audiobarModeTip);
	audiobarModeTip->SetPosition(-1, 0);
	audiobarModeBtn->SetTrigger(trigA);
	audiobarModeBtn->SetEffectGrow();
	repeatUnlit = audiobarModeBtn->GetImage();
	repeatLit = new LookBox(40, 40, look.button, 20);

	audiobarShuffleImg = new GuiImage;
	audiobarShuffleImg->SetTint(look.text);
	audiobarShuffleTip = new GuiTooltip("Shuffle: off");
	audiobarShuffleBtn = new GuiButton(40, 40);
	LookRoundButton(audiobarShuffleBtn, audiobarShuffleImg, 40);
	audiobarShuffleBtn->SetTooltip(audiobarShuffleTip);
	audiobarShuffleBtn->SetTrigger(trigA);
	audiobarShuffleBtn->SetEffectGrow();
	audiobarShuffleBtn->SetVisible(false); // in the music player (SetAudiobarWide, SetAudiobarCard)
	audiobarShuffleBtn->SetState(STATE_DISABLED);
	shuffleUnlit = audiobarShuffleBtn->GetImage();
	shuffleLit = new LookBox(40, 40, look.button, 20);
	
	audiobarVolumeLevelBtn = new GuiButton(audiobarVolumeLevelImg->GetWidth(), audiobarVolumeLevelImg->GetHeight());
	audiobarVolumeLevelBtn->SetImage(audiobarVolumeLevelImg);
	audiobarVolumeLevelBtn->SetPosition(320, -90);
	audiobarVolumeLevelBtn->SetAlignment(ALIGN_LEFT, ALIGN_BOTTOM);
	audiobarVolumeLevelBtn->SetTrigger(trigA);
	audiobarVolumeLevelBtn->SetSelectable(false);
	audiobarVolumeLevelBtn->SetVisible(false);
	audiobarVolumeLevelBtn->SetState(STATE_DISABLED);
	audiobarVolumeLevelBtn->SetUpdateCallback(AudioVolumeLevelCallback);

	audiobarVolumeBtn = new GuiButton(40, 40);
	audiobarVolumeBtn->SetPosition(310, 4);
	LookRoundButton(audiobarVolumeBtn, audiobarVolumeImg, 40); // the drafts: round buttons
	audiobarVolumeBtn->SetTooltip(audiobarVolumeTip);
	audiobarVolumeTip->SetPosition(-1, 0);
	audiobarVolumeBtn->SetTrigger(trigA);
	audiobarVolumeBtn->SetUpdateCallback(AudioVolumeCallback);
	audiobarVolumeBtn->SetEffectGrow();
	
	audiobarNowPlaying[0] = new GuiText("now playing", 16, (GXColor){160, 160, 160, 255});
	audiobarNowPlaying[0]->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	audiobarNowPlaying[0]->SetPosition(10, 0);
	
	for(int i=1; i < 4; i++)
	{
		audiobarNowPlaying[i] = new GuiText(NULL, 16, look.text);
		audiobarNowPlaying[i]->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
		audiobarNowPlaying[i]->SetPosition(10, 20*i);
		audiobarNowPlaying[i]->SetScroll(SCROLL_HORIZONTAL); // a long title scrolls
	}

	audiobarNowPlayingBtn = new GuiButton(screenwidth-500, 80); // size and place: SetAudiobarWide
	audiobarNowPlayingBtn->SetLabel(audiobarNowPlaying[0], 0);
	audiobarNowPlayingBtn->SetLabel(audiobarNowPlaying[1], 1);
	audiobarNowPlayingBtn->SetLabel(audiobarNowPlaying[2], 2);
	audiobarNowPlayingBtn->SetLabel(audiobarNowPlaying[3], 3);
	audiobarNowPlayingBtn->SetSelectable(false);
	audiobarNowPlayingBtn->SetTrigger(trigA); // in the Music area: opens the music player
	audiobarNowPlayingBtn->SetRumble(false); // its texts are redrawn often: the remote buzzed nonstop
	audiobarNowPlayingBtn->SetUpdateCallback(AudioNowPlayingCallback);
	audiobarNowPlayingBtn->SetUpdateWhenHidden(true); // the callback shows it again, and fills the player's texts
	audiobarNowPlayingBtn->SetVisible(false);

	audiobar2 = new GuiWindow(360, 80);
	audiobar2->SetAlignment(ALIGN_RIGHT, ALIGN_TOP);

	audiobar2->Append(audiobarLeftImg);
	audiobar2->Append(audiobarMidImg);
	audiobar2->Append(audiobarRightImg);
	audiobar2->Append(audiobarProgressBtn);
	audiobar2->Append(audiobarProgressLeftImg);
	audiobar2->Append(audiobarProgressMidImg);
	audiobar2->Append(audiobarProgressLineImg);
	audiobar2->Append(audiobarProgressRightImg);
	wideCapsule = new LookBox(100, 46, look.capsule, 23);
	wideCapsule->SetRing(look.pillRing, 2);
	wideCapsule->SetVisible(false);
	audiobar2->Append(wideCapsule);
	audiobar2->Append(audiobarBackwardBtn);
	audiobar2->Append(audiobarPauseBtn);
	audiobar2->Append(audiobarForwardBtn);
	audiobar2->Append(audiobarModeBtn);
	audiobar2->Append(audiobarShuffleBtn);
	audiobar2->Append(audiobarVolumeBtn);
	audiobar2->Append(stripOpenBtn);
	audiobar2->Append(audiobarVolumeLevelBtn);
	audiobar2->Append(audiobarVolumeLevelTopImg);
	audiobar2->Append(audiobarVolumeLevelMidImg);
	audiobar2->Append(audiobarVolumeLevelLineImg);
	audiobar2->Append(audiobarVolumeLevelBottomImg);

	// the strip of the file list (fix197): a light edge 2 px wide around a
	// dark, slightly see-through middle; the cover (a note when the song has
	// none); the time; the progress line (as the progress button's picture,
	// so it hides with it)
	// new look (docs/LOOK.md): a drawn panel of the theme with a ring
	LookBox *edge = new LookBox(STRIP_W, STRIP_H, look.strip, 12);
	edge->SetRing(look.panelRing, 3); // panelRing: was track (27/11)
	stripEdge = edge;
	stripBg = new GuiImage; // nothing: the panel above is the whole strip
	// cover + title area: x 2 .. 8+56+textW (AudiobarNowPlayingLayout), the
	// colour of the paused video's strip
	stripHover = new LookBox(340, STRIP_H - 6, look.stripHover, 10);
	stripHover->SetPosition(3, 3);
	((LookBox *)stripHover)->SetCorners(LOOK_CORNERS_LEFT); // round as the strip on the left only (user 27/11)
	stripHover->SetVisible(false);
	// the drafts (pl-Mini): the cover on a box of the theme (a white note
	// when the song has none), "Title · Artist", under it the time, the
	// line and the length; on the right |<< play >>|
	LookBox *tile = new LookBox(STRIP_TILE, STRIP_TILE, look.sel, 12);
	tile->SetRing(look.ring, 3);
	tile->SetPosition(STRIP_PAD, (STRIP_H - STRIP_TILE) / 2);
	stripTile = tile;
	stripNoteData = new GuiImageData(look_plm_note_png); // 19 px, as the draft
	stripNote = new GuiImage(stripNoteData);
	stripNote->SetTint(look.text);
	stripNote->SetPosition(STRIP_PAD + (STRIP_TILE - 20) / 2, (STRIP_H - 20) / 2);
	stripCover = new GuiImage;
	stripCover->SetVisible(false);
	stripCover->Watch("strip cover"); // the flashes seen on the Wii (21/11)
	stripTitle = new GuiText(NULL, 18, look.text);
	stripTitle->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	stripTitle->SetPosition(STRIP_TEXT_X, 6);
	stripTitle->SetScroll(SCROLL_HORIZONTAL);
	stripArtist = new GuiText(NULL, 18, look.text2);
	stripArtist->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	stripTime = new GuiText(NULL, LOOK_TEXT2, look.text2);
	stripTime->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	stripTime->SetPosition(STRIP_TEXT_X, 30);
	stripTime->SetMaxWidth(260); // "Buffering 45%" & co. take the place of the line (fix285)
	stripTime->SetScroll(SCROLL_HORIZONTAL); // a longer state ("Connessione persa") scrolls as the long titles (the user, 19/11)
	stripLen = new GuiText(NULL, LOOK_TEXT2, look.text2);
	stripLen->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	stripLineBg = new LookBox(200, 6, look.track, 3);
	stripLineBg->SetPosition(0, 5); // in the middle of its button (16 px, for the pointer)
	stripLineFill = new LookBox(6, 6, look.fill, 3);
	stripLineFill->SetPosition(0, 5);
	stripLineFill->SetVisible(false);

	audiobar = new GuiWindow(screenwidth-90, 80);
	audiobar->SetAlignment(ALIGN_CENTRE, ALIGN_BOTTOM);
	audiobar->SetPosition(0, -30);
	audiobar->Append(stripEdge); // first: drawn under the rest
	audiobar->Append(stripBg);
	audiobar->Append(stripHover); // under cover and title
	audiobar->Append(stripTile);
	audiobar->Append(stripNote);
	audiobar->Append(stripCover);
	audiobar->Append(stripTitle);
	audiobar->Append(stripArtist);
	audiobar->Append(stripLen);
	audiobar->Append(audiobar2);
	audiobar->Append(audiobarNowPlayingBtn);
	audiobar->Append(stripTime);

	SetAudiobarWide(false); // the file list's strip first
}

// the mini cover and the time of the strip; main thread (UpdateAudiobarPlay)
static void UpdateStrip()
{
	// the cover of the song (decoded here: the GUI thread only draws it)
	SongCoverPoll();
	if(SongCoverVersion() != stripCoverVersion)
	{
		stripCoverVersion = SongCoverVersion();
		GuiImageData *d = SongCoverDecode();
		int sw = STRIP_TILE, sh = STRIP_TILE;
		if(d)
		{
			// made 44 px here, before it is shown, and drawn at its size: the
			// 256 px picture handed over with its 17% a moment later showed
			// big for a frame on the Wii (user's video 21/11, the logo of a
			// radio down on the left). The longer side 44, the other in
			// proportion (multiples of 4)
			if(d->GetWidth() > d->GetHeight())
				sh = ((STRIP_TILE * d->GetHeight() / d->GetWidth()) + 2) & ~3;
			else if(d->GetHeight() > d->GetWidth())
				sw = ((STRIP_TILE * d->GetWidth() / d->GetHeight()) + 2) & ~3;
			if(sw < 4) sw = 4;
			if(sh < 4) sh = 4;
			if(!d->ResizeTo(sw, sh))
			{
				delete d; // no memory: the note stays
				d = NULL;
			}
		}
		SuspendGui();
		stripCover->SetImage(d);
		if(d)
		{
			// the whole tile (44), the tile itself not drawn: its rounded box
			// with the ring showed over the square cover (photo of the user
			// 21/11)
			stripCover->SetScale(1);
			stripCover->SetPosition(STRIP_PAD + (STRIP_TILE - sw)/2, (STRIP_H - STRIP_TILE)/2 + (STRIP_TILE - sh)/2);
		}
		stripCover->SetVisible(d != NULL && strip);
		stripNote->SetVisible(d == NULL && strip);
		stripTile->SetVisible(d == NULL && strip);
		ResumeGui();
		delete stripCoverData; // off the screen now
		stripCoverData = d;
	}

	// "Title · Artist" (the drafts), when the lines change
	if(nowPlayingVersion != stripTitleVersion)
	{
		stripTitleVersion = nowPlayingVersion;
		char t[520];
		// the title white, "· Artist" after it in text2 (the drafts)
		snprintf(t, sizeof(t), "%s", nowPlayingLine[1][0] ? nowPlayingLine[1] : nowPlayingLine[2]);
		stripTitle->SetText(t[0] ? t : NULL);
		if(nowPlayingLine[1][0] && nowPlayingLine[2][0])
			snprintf(t, sizeof(t), "\xc2\xb7 %s", nowPlayingLine[2]);
		else
			t[0] = 0;
		stripArtist->SetText(t[0] ? t : NULL);
		PlaceStripArtist();
	}

	// "1:24" left of the line, "3:51" right of it; "Buffering 45%" & co. in
	// the place of the line while a network file waits (fix285)
	static char shown[64] = "", shownLen[16] = "";
	char t[64] = "", l[16] = "";
	if(Player_IsAudioOnly() && Player_NetStatusText(t, sizeof(t), true))
		;
	else if(Player_IsAudioOnly() && Player_GetDuration() > 0)
	{
		int len = (int)Player_GetDuration();
		int pos = (int)(seekPreview >= 0 ? seekPreview : Player_GetPosition());
		if(pos < 0) pos = 0;
		if(pos > len) pos = len;
		if(len >= 3600)
		{
			snprintf(t, sizeof(t), "%d:%02d:%02d", pos/3600, (pos/60)%60, pos%60);
			snprintf(l, sizeof(l), "%d:%02d:%02d", len/3600, (len/60)%60, len%60);
		}
		else
		{
			snprintf(t, sizeof(t), "%d:%02d", pos/60, pos%60);
			snprintf(l, sizeof(l), "%d:%02d", len/60, len%60);
		}
	}
	if(strcmp(t, shown) != 0 || strcmp(l, shownLen) != 0) // once a second
	{
		snprintf(shown, sizeof(shown), "%s", t);
		snprintf(shownLen, sizeof(shownLen), "%s", l);
		stripTime->SetText(t[0] ? t : NULL); // texts have their own lock
		stripLen->SetText(l[0] ? l : NULL);
		StripLineFit(t, l);
		// nothing under the title (a radio): the title in the middle
		stripTitleY = t[0] ? 6 : (STRIP_H - 22) / 2;
		stripTitle->SetPosition(STRIP_TEXT_X, stripTitleY);
		PlaceStripArtist();
	}
}

// ---------------------------------------------------------------------------
// What the music bar's buttons do, and whether they can be used right now.
// Called every turn of a screen's loop (the browser, the player).
// Moved here from MenuBrowse() unchanged.
// ---------------------------------------------------------------------------

// play/pause, and whether play/pause and the progress bar can be used.
// *play remembers which icon is shown (-1 at first: none yet)
void UpdateAudiobarPlay(int menu, int *play)
{
	NonStopPoll(); // the queue over: the radio of Non-stop music (menu_nonstop.cpp)
	if(strip)
		UpdateStrip(); // the mini cover and the time (fix197)

	if(audiobarPauseBtn->GetState() == STATE_CLICKED)
	{
		audiobarPauseBtn->ResetState();

		if(Player_IsAudioOnly())
		{
			Player_TogglePause();
		}
		else if(StartMusicPlaylist()) // first song of the playlist (fix286)
		{
			// start playlist
			if(!mainWindow->Find(disabled))
				mainWindow->Append(disabled);
			mainWindow->SetState(STATE_DISABLED);
			ShowAction("Loading...");

			LoadNewFile();

			CancelAction();
			mainWindow->Remove(disabled);
			mainWindow->SetState(STATE_DEFAULT);
		}
	}

	if(!Player_IsPlaying() || Player_IsPaused() || !Player_IsAudioOnly())
	{
		if(*play != 1)
		{
			BarIcon(audiobarPauseImg, plPlay, plmPlay);
			pauseShowsPlay = true;
			audiobarPauseTip->SetText("Play");
			*play = 1;
		}
	}
	else
	{
		if(*play != 0)
		{
			BarIcon(audiobarPauseImg, plPause, plmPause);
			pauseShowsPlay = false;
			audiobarPauseTip->SetText("Pause");
			*play = 0;
		}
	}

	if(Player_IsAudioOnly() || (browserMusic.numEntries > 0 && menu == MENU_BROWSE_MUSIC))
	{
		if(audiobarPauseBtn->GetAlpha() == 128 || audiobarPauseBtn->GetState() == STATE_DISABLED)
		{
			audiobarPauseBtn->SetState(STATE_DEFAULT);
			audiobarPauseBtn->SetAlpha(255);
		}
	}
	else
	{		
		if(audiobarPauseBtn->GetAlpha() == 255 || audiobarPauseBtn->GetState() != STATE_DISABLED)
		{
			audiobarPauseBtn->SetState(STATE_DISABLED);
			audiobarPauseBtn->SetAlpha(128);
		}
	}
	
	if(Player_IsAudioOnly())
	{
		if(Player_GetDuration() > 0)
		{
			if(audiobarProgressBtn->GetAlpha() == 128)
			{
				audiobarProgressBtn->SetState(STATE_DEFAULT);
				audiobarProgressBtn->SetAlpha(255);
			}
		}
		else
		{
			if(audiobarProgressBtn->GetState() != STATE_DISABLED)
			{
				audiobarProgressBtn->SetState(STATE_DISABLED);
				audiobarProgressBtn->SetAlpha(128);
				wideLineFill->SetVisible(false);
				audiobarProgressLeftImg->SetVisible(false);
				audiobarProgressMidImg->SetTile(0);
				audiobarProgressLineImg->SetVisible(false);
				audiobarProgressRightImg->SetVisible(false);
			}
		}
	}
	else
	{
		if(audiobarProgressBtn->GetAlpha() == 255 || audiobarProgressBtn->GetState() != STATE_DISABLED)
		{
			audiobarProgressBtn->SetState(STATE_DISABLED);
			audiobarProgressBtn->SetAlpha(128);
			wideLineFill->SetVisible(false);
			audiobarProgressLeftImg->SetVisible(false);
			audiobarProgressMidImg->SetTile(0);
			audiobarProgressLineImg->SetVisible(false);
			audiobarProgressRightImg->SetVisible(false);
		}
	}
}

// the next song of the playlist, as the "next" button of the bar: in the
// play order chosen (shuffle too), also in "single" mode; with nothing
// playing it starts the playlist. Main thread. Used by the bar and by the
// 1 key of the music player (fix176)
void AudioNextSong()
{
	if(StationStep(1)) // a radio of a list: the next station
		return;
	if(browserMusic.numEntries <= 0)
		return;

	// a song is loaded (also in the instant it ends and the next one
	// starts, when Player_IsAudioOnly() says no): just go to the next one.
	// Starting the playlist from the beginning in that instant left
	// the player and the menu waiting for each other
	if(Player_IsAudioOnly() || (Player_IsPlaying() && !VideoImgVisible()))
	{
		Player_Stop(); // end this song
		Player_WaitStopped();
		musicSkipRequested = true; // next song also in "single" mode
		FindNextFile(true); // find next song
	}
	else if(StartMusicPlaylist()) // nothing loaded: first song (fix286)
	{
		// start playlist
		if(!mainWindow->Find(disabled))
			mainWindow->Append(disabled);
		mainWindow->SetState(STATE_DISABLED);
		ShowAction("Loading...");

		LoadNewFile();

		CancelAction();
		mainWindow->Remove(disabled);
		mainWindow->SetState(STATE_DEFAULT);
	}
}

// back to the start, next song, play order; whether they can be used
void UpdateAudiobarSong()
{
	if(audiobarBackwardBtn->GetState() == STATE_CLICKED)
	{
		audiobarBackwardBtn->ResetState();
		if(!StationStep(-1)) // a radio of a list: the station before
			Player_SeekTo(0);
	}

	if(audiobarForwardBtn->GetState() == STATE_CLICKED)
	{
		audiobarForwardBtn->ResetState();
		AudioNextSong();
	}

	if(audiobarModeBtn->GetState() == STATE_CLICKED)
	{
		audiobarModeBtn->ResetState();
		MusicRepeatSwitch(); // off -> the whole queue -> one song
		UpdateAudiobarModeBtn();
	}

	if(audiobarShuffleBtn->GetState() == STATE_CLICKED)
	{
		audiobarShuffleBtn->ResetState();
		MusicShuffleSwitch();
		UpdateAudiobarModeBtn();
	}

	// a radio playing: previous / next station (StationStep)
	bool radio = Player_IsAudioOnly() && IsWebAddress(loadedFile) && Player_GetDuration() <= 0;
	if(radio)
	{
		if(audiobarForwardBtn->GetAlpha() == 128 || audiobarForwardBtn->GetState() == STATE_DISABLED)
		{
			audiobarForwardBtn->SetState(STATE_DEFAULT);
			audiobarForwardBtn->SetAlpha(255);
		}
	}
	else if(browserMusic.numEntries > 0)
	{
		if(browserMusic.numEntries == 1)
		{
			if(audiobarForwardBtn->GetAlpha() == 255 || audiobarForwardBtn->GetState() != STATE_DISABLED)
			{
				audiobarForwardBtn->SetState(STATE_DISABLED);
				audiobarForwardBtn->SetAlpha(128);
			}
		}
		else if(audiobarForwardBtn->GetAlpha() == 128)
		{
			audiobarForwardBtn->SetState(STATE_DEFAULT);
			audiobarForwardBtn->SetAlpha(255);
		}
	}
	else
	{
		if(audiobarForwardBtn->GetAlpha() == 255 || audiobarForwardBtn->GetState() != STATE_DISABLED)
		{
			audiobarForwardBtn->SetState(STATE_DISABLED);
			audiobarForwardBtn->SetAlpha(128);
		}
	}

	if(Player_IsAudioOnly())
	{
		// (only when disabled: every turn it reset the pointer-over state, and
		// the remote rumbled again and again over the title)
		if(audiobarNowPlayingBtn->GetState() == STATE_DISABLED)
			audiobarNowPlayingBtn->SetState(STATE_DEFAULT);

		if(Player_GetDuration() > 0 || radio)
		{
			if(audiobarBackwardBtn->GetAlpha() == 128)
			{
				audiobarBackwardBtn->SetState(STATE_DEFAULT);
				audiobarBackwardBtn->SetAlpha(255);
			}
		}
		else
		{
			if(audiobarBackwardBtn->GetState() != STATE_DISABLED)
			{
				audiobarBackwardBtn->SetState(STATE_DISABLED);
				audiobarBackwardBtn->SetAlpha(128);
			}
		}
	}
	else
	{
		if(audiobarBackwardBtn->GetState() != STATE_DISABLED)
		{
			audiobarBackwardBtn->SetState(STATE_DISABLED);
			audiobarBackwardBtn->SetAlpha(128);
		}

		if(audiobarNowPlayingBtn->IsVisible())
			audiobarNowPlayingBtn->SetVisible(false);
	}
}

// The lines of "now playing" (1 title, 2 artist, 3 album), also kept as
// plain text for the music player screen, which shows them bigger.
char nowPlayingLine[4][256];
volatile u32 nowPlayingVersion = 0;

void SetNowPlayingLine(int n, const char *t)
{
	audiobarNowPlaying[n]->SetText(t);
	snprintf(nowPlayingLine[n], sizeof(nowPlayingLine[n]), "%s", t ? t : "");
	nowPlayingVersion++;
}

// Where the title lines go, for the layout in use. Also called by the
// screensaver when it gives them back (it borrows them: menu_screensaver.cpp)
void AudiobarNowPlayingLayout()
{
	if(strip)
	{
		// title (18) and artist (14) after the cover; the time is on the
		// right of the artist; "now playing" and the album are not shown.
		// The button starts on the cover: a click on the cover or on the
		// title opens the music player and its playlist (fix199, user's idea)
		// new look (pl-Mini): the lines are written by stripTitle ("Title ·
		// Artist"); the button stays over cover and title for the click
		int textW = stripTextW;
		audiobarNowPlayingBtn->SetSize(STRIP_TEXT_X + textW, 32);
		audiobarNowPlayingBtn->SetPosition(8, 4);
		for(int i = 0; i < 4; i++)
			audiobarNowPlaying[i]->SetVisible(false);
	}
	else
	{
		// the music player screen shows title, artist and album itself,
		// bigger: here the lines stay hidden. Shown, they flashed in the
		// strip under the pointer while the player opened (fix278, photo)
		NowPlayingLinesFull();
		for(int i = 0; i < 4; i++)
			audiobarNowPlaying[i]->SetVisible(false);
		if(stripHover)
			stripHover->SetVisible(false); // lit when the player opened: not over the wide bar
	}
}

// The strip leads to the player (a radio in any area, a song in Music:
// menu_browse.cpp decides, every turn): cover and title light up under the
// pointer, as on the paused video's strip, with "Open the player" (user
// 25/11: it was lit only in Music, nothing said the player was there)
void AudiobarPlayerLink(bool leads)
{
	if(!stripOpenTip)
	{
		stripOpenTip = new GuiTooltip("Open the player");
		stripOpenTip->SetAbove(true);
	}
	if(leads != stripLeadsToPlayer)
	{
		stripLeadsToPlayer = leads;
		audiobarNowPlayingBtn->SetTooltip(leads ? stripOpenTip : NULL);
		if(strip)
			SetAudiobarWide(false); // the enlarge button in or out of the strip
	}
	if(stripHover)
	{
		bool lit = strip && leads && audiobarNowPlayingBtn->GetState() == STATE_SELECTED;
		if(stripHover->IsVisible() != lit)
			stripHover->SetVisible(lit);
	}
}

// cover, title or the enlarge button pressed (once): open the player
bool AudiobarPlayerAsked()
{
	bool asked = false;
	if(audiobarNowPlayingBtn->GetState() == STATE_CLICKED)
	{
		audiobarNowPlayingBtn->ResetState();
		asked = true;
	}
	if(stripOpenBtn && stripOpenBtn->GetState() == STATE_CLICKED)
	{
		stripOpenBtn->ResetState();
		asked = true;
	}
	return asked && stripLeadsToPlayer;
}

// the four lines one under the other ("now playing", title, artist, album),
// all shown: the screensaver borrows them like this
void NowPlayingLinesFull()
{
	audiobarNowPlayingBtn->SetSize(screenwidth-500, 80);
	audiobarNowPlayingBtn->SetPosition(0, 0);
	for(int i = 0; i < 4; i++)
	{
		audiobarNowPlaying[i]->SetVisible(true);
		audiobarNowPlaying[i]->SetFontSize(16);
		audiobarNowPlaying[i]->SetPosition(10, 20*i);
		if(i > 0)
			audiobarNowPlaying[i]->SetMaxWidth(screenwidth-506);
	}
	audiobarNowPlaying[2]->SetColor(look.text);
}

// The playlist buttons of the strip (Restart, Next, play order): always in
// the Music area; in Online Media and Videos while a song of the playlist
// plays (fix364, BrowseStrips::UpdatePlaylistButtons). The buttons shown are
// packed again on the right of the strip
void AudiobarPlaylistButtons(bool show)
{
	GuiButton *btn[3] = { audiobarModeBtn, audiobarBackwardBtn, audiobarForwardBtn };
	for(int i = 0; i < 3; i++)
	{
		btn[i]->SetVisible(show);
		btn[i]->SetState(show ? STATE_DEFAULT : STATE_DISABLED);
	}
	if(show)
		UpdateAudiobarModeBtn();
	SetAudiobarWide(false);
}

// The music player screen (wide): the theme's bar, 480 px, five buttons
// spread out, a longer progress bar. The file list (not wide): the strip
// (fix197). Call it again after hiding or showing buttons of the bar: in
// the strip the buttons that are shown are packed on the right.
void SetAudiobarWide(bool wide, int top, bool noOrder)
{
	stripIsWide = wide;
	GuiButton *btn[5] = { audiobarBackwardBtn, audiobarPauseBtn, audiobarForwardBtn,
		audiobarModeBtn, audiobarVolumeBtn };
	int i;
	strip = !wide;
	int barH = wide ? WIDEBAR_H : STRIP_H;
	int volumeX = 0; // x of the volume button: its level bar goes above it

	// the whole bar
	if(wide)
	{
		// the drafts (pl-Musica): from `top` to top + 92, 36-604
		audiobar->SetSize(WIDEBAR_W, WIDEBAR_H);
		audiobar->SetPosition(0, top + WIDEBAR_H - screenheight);
	}
	else
	{
		audiobar->SetSize(STRIP_W, STRIP_H);
		// the drafts (pl-Mini): y 390-450, 30 px from the bottom (fix199: at
		// 24 it was too close to the frame of the CRT, photo)
		audiobar->SetPosition(0, -30);
	}
	stripEdge->SetVisible(!wide);
	if(wideCapsule)
		wideCapsule->SetVisible(wide && look.capsule.a > 0);
	stripBg->SetVisible(!wide);
	stripCover->SetVisible(!wide && stripCoverData != NULL);
	stripNote->SetVisible(!wide && stripCoverData == NULL);
	stripTime->SetVisible(!wide);
	stripLen->SetVisible(!wide);
	stripTitle->SetVisible(!wide);
	stripArtist->SetVisible(!wide);
	stripTile->SetVisible(!wide && stripCoverData == NULL); // a cover takes its place (user 21/11)
	// the theme's black background of the wide bar is not drawn any more
	// (fix295, user's choice): in the music player only the buttons show,
	// over the screen's background. The pictures stay, placed (fix294), so
	// it can come back by showing them in the wide layout
	audiobarLeftImg->SetVisible(false);
	audiobarMidImg->SetVisible(false);
	audiobarRightImg->SetVisible(false);

	if(wide)
	{
		// the drafts (pl-Musica): the line on top between the times (the
		// player's), under it repeat, |<<, play, >>|, volume, round, 12 px
		// apart, in the middle: 42, 48, 58, 48, 42 px
		barWidth = WIDEBAR_LINE_W;
		wideLineBg->SetSize(WIDEBAR_LINE_W, 8);
		audiobar2->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
		audiobar2->SetPosition(0, 0);
		audiobar2->SetSize(WIDEBAR_W, WIDEBAR_H);
		audiobarModeBtn->SetVisible(!noOrder);
		audiobarModeBtn->SetState(noOrder ? STATE_DISABLED : STATE_DEFAULT);
		audiobarShuffleBtn->SetVisible(!noOrder);
		audiobarShuffleBtn->SetState(noOrder ? STATE_DISABLED : STATE_DEFAULT);
		audiobarVolumeBtn->SetVisible(true);
		audiobarVolumeBtn->SetState(STATE_DEFAULT);
		audiobarProgressBtn->SetVisible(true);
		stripOpenBtn->SetVisible(false); // the player is open
		stripOpenBtn->SetState(STATE_DISABLED);
		// Shuffle, |<<, play, >>|, Repeat, volume (user 25/11, bozze-lettore A1);
		// a radio (pl-Radio): without the two switches
		GuiButton *order[6] = { audiobarShuffleBtn, audiobarBackwardBtn, audiobarPauseBtn, audiobarForwardBtn, audiobarModeBtn, audiobarVolumeBtn };
		static const int size[6] = { 42, 48, 58, 48, 42, 42 };
		int total = -12;
		for(i = 0; i < 6; i++)
			if(!noOrder || (order[i] != audiobarShuffleBtn && order[i] != audiobarModeBtn))
				total += size[i] + 12;
		int x = (WIDEBAR_W - total) / 2;
		wideCapsule->SetSize(total + 28, 46);
		wideCapsule->SetPosition(x - 14, 61 - 23);
		wideCapsule->SetVisible(look.capsule.a > 0); // none in the built-in themes
		for(i = 0; i < 6; i++)
		{
			if(noOrder && (order[i] == audiobarShuffleBtn || order[i] == audiobarModeBtn))
				continue;
			LookRoundButtonSize(order[i], size[i]);
			order[i]->SetPosition(x, 61 - size[i] / 2); // centred on 349 (top 288)
			if(order[i] == audiobarVolumeBtn)
				volumeX = x;
			x += size[i] + 12;
		}
		BarIcon(audiobarBackwardImg, plPrev, plmPrev);
		BarIcon(audiobarForwardImg, plNext, plmNext);
		BarIcon(audiobarVolumeImg, plVolume, actionbarVolume, 0.6f);
		UpdateAudiobarModeBtn(); // icons and lit, at the new sizes

		// the line: drawn (the theme's colours), the button a little taller
		// for the pointer
		audiobarProgressBtn->SetImage(wideLineBg);
		audiobarProgressBtn->SetIcon(wideLineFill);
		wideLineFill->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
		audiobarProgressBtn->SetSize(WIDEBAR_LINE_W, 16);
		audiobarProgressBtn->SetPosition(WIDEBAR_LINE_X - WIDEBAR_X, WIDEBAR_LINE_Y - 4);
		wideBaseX = WIDEBAR_LINE_X - WIDEBAR_X; wideBaseY = WIDEBAR_LINE_Y - 4; wideBaseW = WIDEBAR_LINE_W;
	}
	else
	{
		audiobar2->SetSize(STRIP_W, STRIP_H);
		audiobar2->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
		audiobar2->SetPosition(0, 0);

		// the drafts (pl-Mini): |<< play >>| on the right, 8 px apart; the
		// play order and the volume are not in the mini player (the volume:
		// + / -, its window)
		audiobarModeBtn->SetVisible(false);
		audiobarModeBtn->SetState(STATE_DISABLED);
		audiobarShuffleBtn->SetVisible(false);
		audiobarShuffleBtn->SetState(STATE_DISABLED);
		audiobarVolumeBtn->SetVisible(false);
		audiobarVolumeBtn->SetState(STATE_DISABLED);
		// |<< 36, play 44, >>| 36, 10 px apart, 12 from the right edge
		static const int size[3] = { 36, 44, 36 };
		for(i = 0; i < 3; i++)
			LookRoundButtonSize(btn[i], size[i]);
		BarIcon(audiobarBackwardImg, plPrev, plmPrev);
		BarIcon(audiobarForwardImg, plNext, plmNext);
		BarIcon(audiobarVolumeImg, plVolume, actionbarVolume, 0.6f);
		ModeIcon();
		int x = STRIP_W - STRIP_PAD;
		volumeX = x - 40;
		for(i = 2; i >= 0; i--)
		{
			if(!btn[i]->IsVisible())
				continue;
			x -= size[i];
			btn[i]->SetPosition(x, (STRIP_H - size[i]) / 2);
			x -= 10;
		}
		// enlarge (36), left of them, where the strip leads to the player
		bool open = !wide && stripLeadsToPlayer;
		stripOpenBtn->SetVisible(open);
		stripOpenBtn->SetState(open ? STATE_DEFAULT : STATE_DISABLED);
		if(open)
		{
			x -= 36;
			stripOpenBtn->SetPosition(x, (STRIP_H - 36) / 2);
			x -= 10;
		}
		int textEnd = x; // 10 px left of the buttons
		stripTextEnd = textEnd;

		// title, then the time, the line and the length under it (8 px apart)
		stripTextW = textEnd - STRIP_TEXT_X;
		// the light under the pointer: cover, title, time, line and length,
		// up to 4 px past the length (as the paused video's strip; it stopped
		// in the middle of the line: photo of the user 21/11)
		((LookBox *)stripHover)->SetSize(textEnd + 4 - 3, STRIP_H - 6);
		stripTitle->SetMaxWidth(stripTextW);
		PlaceStripArtist();
		int timeW = 36, lenW = 36; // "0:00" at 16 px (longer times: the line is shorter)
		stripLineW = textEnd - STRIP_TEXT_X - timeW - lenW - 16;
		stripLineBg->SetSize(stripLineW, 6);
		barWidth = stripLineW; // a click on the line: where it goes
		stripLen->SetAlignment(ALIGN_RIGHT, ALIGN_TOP);
		stripLen->SetPosition(textEnd - STRIP_W, 30);

		// the line: the button (taller, for the pointer) has it as picture,
		// the part played as icon
		audiobarProgressBtn->SetImage(stripLineBg);
		audiobarProgressBtn->SetIcon(stripLineFill);
		stripLineFill->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
		audiobarProgressBtn->SetSize(stripLineW, 16);
		audiobarProgressBtn->SetPosition(STRIP_TEXT_X + timeW + 8, 34);
		StripLineFit(stripFitT, stripFitL); // the times shown now may be longer
		audiobarProgressLeftImg->SetVisible(false);
		audiobarProgressMidImg->SetTile(0);
		audiobarProgressLineImg->SetVisible(false);
		audiobarProgressRightImg->SetVisible(false);

	}

	// the icon of play/pause for the new layout
	if(plPlay)
		BarIcon(audiobarPauseImg, pauseShowsPlay ? plPlay : plPause, pauseShowsPlay ? plmPlay : plmPause);

	AudiobarNowPlayingLayout();

	volumeLevelX = volumeX + 10;
	volumeLevelY = -(barH + 10);
	audiobarVolumeLevelBtn->SetPosition(volumeLevelX, volumeLevelY);
	audiobarVolumeLevelTopImg->SetPosition(volumeLevelX, volumeLevelY - 130);
	audiobarVolumeLevelBottomImg->SetPosition(volumeLevelX, volumeLevelY);
	audiobarVolumeLevelLineImg->SetPosition(volumeLevelX, 0);
}

// the music player with the queue (the drafts, mu-Compatto): the song on a
// card on top (x, y, w x h; the card is the player's), |<< play >>| on its
// right (40, 50, 40, 12 px apart, 10 from the edge), the line between the
// times (the player's) from lineX to lineX + lineW at lineY, all inside
// the card. No play order and no volume buttons (+ / -: the volume window)
void SetAudiobarCard(int x, int y, int w, int h, int lineX, int lineY, int lineW)
{
	SetAudiobarWide(true, WIDEBAR_TOP, true); // the wide bar's pictures, then moved
	wideCapsule->SetVisible(false); // the buttons on the card: no box under them
	audiobar->SetSize(w, h);
	audiobar->SetPosition(x + w / 2 - screenwidth / 2, y + h - screenheight);
	audiobar2->SetSize(w, h);
	audiobarVolumeBtn->SetVisible(false);
	audiobarVolumeBtn->SetState(STATE_DISABLED);
	// Shuffle, |<<, play, >>|, Repeat on the card's right (user 25/11,
	// bozze-lettore A2): 8 px apart, the switches a little smaller
	GuiButton *b[5] = { audiobarShuffleBtn, audiobarBackwardBtn, audiobarPauseBtn, audiobarForwardBtn, audiobarModeBtn };
	static const int size[5] = { 34, 40, 50, 40, 34 };
	audiobarShuffleBtn->SetVisible(true);
	audiobarShuffleBtn->SetState(STATE_DEFAULT);
	audiobarModeBtn->SetVisible(true);
	audiobarModeBtn->SetState(STATE_DEFAULT);
	int bx = w - 10 - (34 + 8 + 40 + 8 + 50 + 8 + 40 + 8 + 34);
	for(int i = 0; i < 5; i++)
	{
		LookRoundButtonSize(b[i], size[i]);
		b[i]->SetPosition(bx, h / 2 - size[i] / 2 + 2);
		bx += size[i] + 8;
	}
	UpdateAudiobarModeBtn(); // lit at the new sizes
	// the icons: 22 and 27 px in the draft, the wide bar's (26, 31) a little smaller
	audiobarBackwardImg->SetScale(22 / 26.0f);
	audiobarForwardImg->SetScale(22 / 26.0f);
	audiobarPauseImg->SetScale(27 / 31.0f);
	barWidth = lineW;
	wideLineBg->SetSize(lineW, 8);
	audiobarProgressBtn->SetSize(lineW, 16);
	audiobarProgressBtn->SetPosition(lineX - x, lineY - y - 4);
	wideBaseX = lineX - x; wideBaseY = lineY - y - 4; wideBaseW = lineW;
}

// the line of the wide bar or of the card shortened at its ends: the player's
// times with the hours ("1:02:10") covered it (user 29/11). 0, 0: as placed
void AudiobarLineInset(int left, int right)
{
	if(!stripIsWide || wideBaseW <= 0)
		return;
	int w = wideBaseW - left - right;
	if(w < 40) w = 40;
	barWidth = w;
	wideLineBg->SetSize(w, 8);
	audiobarProgressBtn->SetSize(w, 16);
	audiobarProgressBtn->SetPosition(wideBaseX + left, wideBaseY);
}
