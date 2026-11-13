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
GuiButton *audiobarModeBtn = NULL;
GuiButton *audiobarVolumeBtn = NULL;
GuiButton *audiobarVolumeLevelBtn = NULL;

GuiText *audiobarNowPlaying[4] = { NULL, NULL, NULL, NULL };
GuiButton *audiobarNowPlayingBtn = NULL;

void UpdateAudiobarModeBtn()
{
	switch(WiiSettings.playOrder)
	{
		case PLAY_SINGLE:
			audiobarModeImg->SetImage(actionbarSingle);
			audiobarModeTip->SetText("Single Play");
			break;
		case PLAY_CONTINUOUS:
			audiobarModeImg->SetImage(actionbarContinuous);
			audiobarModeTip->SetText("Continuous Play");
			break;
		case PLAY_SHUFFLE:
			audiobarModeImg->SetImage(actionbarShuffle);
			audiobarModeTip->SetText("Shuffle");
			break;
		case PLAY_LOOP:
			audiobarModeImg->SetImage(actionbarLoop);
			audiobarModeTip->SetText("Loop");
			break;
		case PLAY_THROUGH:
			audiobarModeImg->SetImage(actionbarThrough);
			audiobarModeTip->SetText("Through");
			break;
	}
}

// x of the volume level bar (above the volume button), and the y of its
// bottom (10 px above the bar)
static int volumeLevelX = 320;
static int volumeLevelY = -90;
// width of the progress line (wider in the player)
static int barWidth = 360;

// the strip of the file list (fix197)
#define STRIP_W       560   // multiple of 4 (texture blocks)
#define STRIP_H       64    // multiple of 4, as STRIP_W (GuiImage colour blocks: fix198)
#define STRIP_COVER   48
#define STRIP_LINE_W  544   // the progress line: 136 tiles of 4 px
#define STRIP_BTN_Y   12    // 40 px buttons in the middle of the strip
static bool strip = false;
static GuiImage *stripEdge = NULL, *stripBg = NULL;
static GuiImageData *stripNoteData = NULL, *stripCoverData = NULL;
static GuiImage *stripNote = NULL, *stripCover = NULL;
static GuiImage *stripLineBg = NULL, *stripLineFill = NULL;
static GuiText *stripTime = NULL;
static u32 stripCoverVersion = 0;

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

	if(total > 0)
		percent = done/total;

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
		int tiles = (int)(STRIP_LINE_W / 4 * percent);
		stripLineFill->SetTile(percent > 0.01 ? tiles : 0);
		audiobarProgressLeftImg->SetVisible(false);
		audiobarProgressMidImg->SetTile(0);
		audiobarProgressLineImg->SetVisible(false);
		audiobarProgressRightImg->SetVisible(false);
		return;
	}

	if(percent <= 0.01)
	{
		audiobarProgressLeftImg->SetVisible(false);
		audiobarProgressMidImg->SetTile(0);
		audiobarProgressLineImg->SetVisible(false);
		audiobarProgressRightImg->SetVisible(false);
	}
	else if(percent <= 0.03)
	{
		audiobarProgressLeftImg->SetVisible(true);
		audiobarProgressMidImg->SetTile(0);
		audiobarProgressLineImg->SetPosition(8, 60);
		audiobarProgressLineImg->SetVisible(true);
		audiobarProgressRightImg->SetVisible(false);
	}
	else if(percent >= 0.98)
	{
		audiobarProgressLeftImg->SetVisible(true);
		audiobarProgressMidImg->SetTile((barWidth - 16) / 4);
		audiobarProgressLineImg->SetVisible(false);
		audiobarProgressRightImg->SetVisible(true);
	}
	else
	{
		audiobarProgressLeftImg->SetVisible(true);
		int tile = (barWidth - 16) / 4 * percent;
		audiobarProgressMidImg->SetTile(tile);
		audiobarProgressLineImg->SetPosition(8 + tile*4, 60);
		audiobarProgressLineImg->SetVisible(true);
		audiobarProgressRightImg->SetVisible(false);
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

	audiobarProgressImg = new GuiImage(progressEmpty);
	audiobarProgressLeftImg = new GuiImage(progressLeft);
	audiobarProgressLeftImg->SetPosition(0, 60);
	audiobarProgressLeftImg->SetVisible(false);
	audiobarProgressMidImg = new GuiImage(progressMid);
	audiobarProgressMidImg->SetPosition(8, 60);
	audiobarProgressMidImg->SetTile(0);
	audiobarProgressLineImg = new GuiImage(progressLine);
	audiobarProgressLineImg->SetPosition(12, 60);
	audiobarProgressLineImg->SetVisible(false);
	audiobarProgressRightImg = new GuiImage(progressRight);
	audiobarProgressRightImg->SetAlignment(ALIGN_RIGHT, ALIGN_TOP);
	audiobarProgressRightImg->SetPosition(0, 60);
	audiobarProgressRightImg->SetVisible(false);
	audiobarBackwardImg = new GuiImage(actionbarBackward);
	audiobarBackwardImg->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	audiobarPauseImg = new GuiImage(actionbarPlay);
	audiobarPauseImg->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	audiobarForwardImg = new GuiImage(actionbarForward);
	audiobarForwardImg->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	audiobarModeImg = new GuiImage;
	audiobarModeImg->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	audiobarVolumeImg = new GuiImage(actionbarVolume);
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
	audiobarBackwardBtn->SetImage(audiobarBackwardImg);
	audiobarBackwardBtn->SetTooltip(audiobarBackwardTip);
	audiobarBackwardBtn->SetTrigger(trigA);
	audiobarBackwardBtn->SetEffectGrow();
	audiobarBackwardBtn->SetState(STATE_DISABLED);
	audiobarBackwardBtn->SetAlpha(128);

	audiobarPauseBtn = new GuiButton(40, 40);
	audiobarPauseBtn->SetPosition(130, 4);
	audiobarPauseBtn->SetImage(audiobarPauseImg);
	audiobarPauseBtn->SetTooltip(audiobarPauseTip);
	audiobarPauseTip->SetPosition(-1, 0);
	audiobarPauseBtn->SetTrigger(trigA);
	audiobarPauseBtn->SetEffectGrow();
	audiobarPauseBtn->SetState(STATE_DISABLED);
	audiobarPauseBtn->SetAlpha(128);

	audiobarForwardBtn = new GuiButton(40, 40);
	audiobarForwardBtn->SetPosition(190, 4);
	audiobarForwardBtn->SetImage(audiobarForwardImg);
	audiobarForwardBtn->SetTooltip(audiobarForwardTip);
	audiobarForwardTip->SetPosition(-1, 0);
	audiobarForwardBtn->SetTrigger(trigA);
	audiobarForwardBtn->SetEffectGrow();
	audiobarForwardBtn->SetState(STATE_DISABLED);
	audiobarForwardBtn->SetAlpha(128);

	audiobarModeBtn = new GuiButton(40, 40);
	audiobarModeBtn->SetPosition(250, 4);
	audiobarModeBtn->SetImage(audiobarModeImg);
	audiobarModeBtn->SetTooltip(audiobarModeTip);
	audiobarModeTip->SetPosition(-1, 0);
	audiobarModeBtn->SetTrigger(trigA);
	audiobarModeBtn->SetEffectGrow();
	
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
	audiobarVolumeBtn->SetImage(audiobarVolumeImg);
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
		audiobarNowPlaying[i] = new GuiText(NULL, 16, (GXColor){255, 255, 255, 255});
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
	audiobar2->Append(audiobarBackwardBtn);
	audiobar2->Append(audiobarPauseBtn);
	audiobar2->Append(audiobarForwardBtn);
	audiobar2->Append(audiobarModeBtn);
	audiobar2->Append(audiobarVolumeBtn);
	audiobar2->Append(audiobarVolumeLevelBtn);
	audiobar2->Append(audiobarVolumeLevelTopImg);
	audiobar2->Append(audiobarVolumeLevelMidImg);
	audiobar2->Append(audiobarVolumeLevelLineImg);
	audiobar2->Append(audiobarVolumeLevelBottomImg);

	// the strip of the file list (fix197): a light edge 2 px wide around a
	// dark, slightly see-through middle; the cover (a note when the song has
	// none); the time; the progress line (as the progress button's picture,
	// so it hides with it)
	stripEdge = new GuiImage(STRIP_W, STRIP_H, (GXColor){90, 100, 130, 255});
	stripBg = new GuiImage(STRIP_W - 4, STRIP_H - 4, (GXColor){10, 12, 20, 225});
	stripBg->SetPosition(2, 2);
	stripNoteData = new GuiImageData(nav_music_png); // 48x48
	stripNote = new GuiImage(stripNoteData);
	stripNote->SetPosition(8, (STRIP_H - STRIP_COVER) / 2);
	stripCover = new GuiImage;
	stripCover->SetVisible(false);
	stripTime = new GuiText(NULL, 14, (GXColor){190, 190, 190, 255});
	stripTime->SetAlignment(ALIGN_RIGHT, ALIGN_TOP);
	stripTime->SetMaxWidth(100); // the artist ends 100 px before (fix285: "Buffering 45%")
	stripLineBg = new GuiImage(4, 4, (GXColor){0, 0, 0, 160});
	stripLineBg->SetTile(STRIP_LINE_W / 4);
	stripLineBg->SetPosition(0, 6);
	stripLineFill = new GuiImage(4, 4, (GXColor){120, 200, 255, 255});
	stripLineFill->SetTile(0);
	stripLineFill->SetPosition(0, 6);

	audiobar = new GuiWindow(screenwidth-90, 80);
	audiobar->SetAlignment(ALIGN_CENTRE, ALIGN_BOTTOM);
	audiobar->SetPosition(0, -30);
	audiobar->Append(stripEdge); // first: drawn under the rest
	audiobar->Append(stripBg);
	audiobar->Append(stripNote);
	audiobar->Append(stripCover);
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
		SuspendGui();
		stripCover->SetImage(d);
		if(d)
		{
			// scaled around the centre of its own size (as menu_player.cpp)
			stripCover->SetScale(STRIP_COVER, STRIP_COVER);
			int sw = (int)(d->GetWidth() * stripCover->GetScaleX());
			int sh = (int)(d->GetHeight() * stripCover->GetScaleY());
			stripCover->SetPosition(8 + (STRIP_COVER - sw)/2, (STRIP_H - STRIP_COVER)/2 + (STRIP_COVER - sh)/2);
		}
		stripCover->SetVisible(d != NULL && strip);
		stripNote->SetVisible(d == NULL && strip);
		ResumeGui();
		delete stripCoverData; // off the screen now
		stripCoverData = d;
	}

	// "1:24 / 3:51" next to the artist; "Buffering 45%" & co. in its place
	// while a network file waits (fix285)
	static char shown[64] = "";
	char t[64] = "";
	if(Player_IsAudioOnly() && Player_NetStatusText(t, sizeof(t), true))
		;
	else if(Player_IsAudioOnly() && Player_GetDuration() > 0)
	{
		int len = (int)Player_GetDuration();
		int pos = (int)(seekPreview >= 0 ? seekPreview : Player_GetPosition());
		if(pos < 0) pos = 0;
		if(pos > len) pos = len;
		if(len >= 3600)
			snprintf(t, sizeof(t), "%d:%02d:%02d / %d:%02d:%02d", pos/3600, (pos/60)%60, pos%60, len/3600, (len/60)%60, len%60);
		else
			snprintf(t, sizeof(t), "%d:%02d / %d:%02d", pos/60, pos%60, len/60, len%60);
	}
	if(strcmp(t, shown) != 0) // once a second
	{
		snprintf(shown, sizeof(shown), "%s", t);
		stripTime->SetText(t[0] ? t : NULL); // texts have their own lock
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
			audiobarPauseImg->SetImage(actionbarPlay);
			audiobarPauseTip->SetText("Play");
			*play = 1;
		}
	}
	else
	{
		if(*play != 0)
		{
			audiobarPauseImg->SetImage(actionbarPause);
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
		WiiSettings.playOrder++;
		if(WiiSettings.playOrder > PLAY_THROUGH)
			WiiSettings.playOrder = PLAY_SINGLE;

		UpdateAudiobarModeBtn();
	}

	if(browserMusic.numEntries > 0)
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

		if(Player_GetDuration() > 0)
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
		int textW = STRIP_W - 64 - (STRIP_W - 350) - 8;
		audiobarNowPlayingBtn->SetSize(56 + textW, STRIP_H);
		audiobarNowPlayingBtn->SetPosition(8, 0);
		audiobarNowPlaying[0]->SetVisible(false);
		audiobarNowPlaying[3]->SetVisible(false);
		audiobarNowPlaying[1]->SetVisible(true);
		audiobarNowPlaying[2]->SetVisible(true);
		audiobarNowPlaying[1]->SetFontSize(18);
		audiobarNowPlaying[1]->SetPosition(56, 8);
		audiobarNowPlaying[1]->SetMaxWidth(textW);
		audiobarNowPlaying[2]->SetFontSize(14);
		audiobarNowPlaying[2]->SetColor((GXColor){190, 190, 190, 255});
		audiobarNowPlaying[2]->SetPosition(56, 34);
		audiobarNowPlaying[2]->SetMaxWidth(textW - 100); // the time is on its right
	}
	else
	{
		// the music player screen shows title, artist and album itself,
		// bigger: here the lines stay hidden. Shown, they flashed in the
		// strip under the pointer while the player opened (fix278, photo)
		NowPlayingLinesFull();
		for(int i = 0; i < 4; i++)
			audiobarNowPlaying[i]->SetVisible(false);
	}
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
	audiobarNowPlaying[2]->SetColor((GXColor){255, 255, 255, 255});
}

// The music player screen (wide): the theme's bar, 480 px, five buttons
// spread out, a longer progress bar. The file list (not wide): the strip
// (fix197). Call it again after hiding or showing buttons of the bar: in
// the strip the buttons that are shown are packed on the right.
void SetAudiobarWide(bool wide)
{
	GuiButton *btn[5] = { audiobarBackwardBtn, audiobarPauseBtn, audiobarForwardBtn,
		audiobarModeBtn, audiobarVolumeBtn };
	int i;
	strip = !wide;
	int barH = wide ? 80 : STRIP_H;
	int volumeX = 0; // x of the volume button: its level bar goes above it

	// the whole bar
	if(wide)
	{
		audiobar->SetSize(screenwidth-90, 80);
		audiobar->SetPosition(0, -30);
	}
	else
	{
		audiobar->SetSize(STRIP_W, STRIP_H);
		// y 380-444: 36 px from the bottom (fix199: at 24 it was too close to
		// the frame of the CRT, photo); the 9th row of the list ends at 378
		audiobar->SetPosition(0, -36);
	}
	stripEdge->SetVisible(!wide);
	stripBg->SetVisible(!wide);
	stripCover->SetVisible(!wide && stripCoverData != NULL);
	stripNote->SetVisible(!wide && stripCoverData == NULL);
	stripTime->SetVisible(!wide);
	// the theme's black background of the wide bar is not drawn any more
	// (fix295, user's choice): in the music player only the buttons show,
	// over the screen's background. The pictures stay, placed (fix294), so
	// it can come back by showing them in the wide layout
	audiobarLeftImg->SetVisible(false);
	audiobarMidImg->SetVisible(false);
	audiobarRightImg->SetVisible(false);

	if(wide)
	{
		barWidth = 480;
		audiobar2->SetSize(barWidth, 80);
		audiobarMidImg->SetTile((barWidth - 80) / 20); // 20 px tiles between the 40 px ends

		// the black background (48 px) goes up with the buttons (fix292):
		// fix181 had moved only the buttons 10 px higher, so the dark bottom
		// of the background ran under the time. Centred on the buttons
		// (40x40 at -6, centre 14; fix294, fix292 counted 32 px): -10 to 38
		audiobarLeftImg->SetPosition(0, -10);
		audiobarMidImg->SetPosition(40, -10);
		audiobarRightImg->SetPosition(barWidth - 40, -10);

		// five buttons spread evenly, 28 px from the ends; 10 px higher, to
		// leave room for the time between them and the progress line
		// (fix181, from a photo of the screen)
		int step = (barWidth - 2*28 - 40) / 4;
		for(i = 0; i < 5; i++)
			btn[i]->SetPosition(28 + i * step, -6);
		volumeX = 28 + 4 * step;

		// the empty progress bar is a 360 px picture: stretched (drawn from
		// the left: GetLeft corrects for the scale); the button that takes
		// the clicks gets the real width
		audiobarProgressImg->SetScaleX(barWidth / 360.0f);
		audiobarProgressBtn->SetImage(audiobarProgressImg);
		audiobarProgressBtn->SetIcon(NULL);
		audiobarProgressBtn->SetSize(barWidth, audiobarProgressImg->GetHeight());
		audiobarProgressBtn->SetPosition(0, 60);
	}
	else
	{
		barWidth = STRIP_LINE_W;
		audiobar2->SetSize(STRIP_W, STRIP_H);
		audiobar2->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
		audiobar2->SetPosition(0, 0);

		// the buttons shown, packed on the right, 40 px apart (in Online
		// Media only play/pause and volume)
		int x = STRIP_W - 10 - 40;
		volumeX = x; // the volume button is always shown, the last one
		for(i = 4; i >= 0; i--)
		{
			if(!btn[i]->IsVisible())
				continue;
			btn[i]->SetPosition(x, STRIP_BTN_Y);
			x -= 40;
		}

		// the thin line inside, at the bottom; the button (taller, for the
		// pointer) has it as picture, the part played as icon
		audiobarProgressBtn->SetImage(stripLineBg);
		audiobarProgressBtn->SetIcon(stripLineFill);
		audiobarProgressBtn->SetSize(STRIP_LINE_W, 16);
		audiobarProgressBtn->SetPosition(8, STRIP_H - 16);
		audiobarProgressLeftImg->SetVisible(false);
		audiobarProgressMidImg->SetTile(0);
		audiobarProgressLineImg->SetVisible(false);
		audiobarProgressRightImg->SetVisible(false);
		stripTime->SetPosition(-(STRIP_W - 340), 34);
	}

	AudiobarNowPlayingLayout();

	volumeLevelX = volumeX + 10;
	volumeLevelY = -(barH + 10);
	audiobarVolumeLevelBtn->SetPosition(volumeLevelX, volumeLevelY);
	audiobarVolumeLevelTopImg->SetPosition(volumeLevelX, volumeLevelY - 130);
	audiobarVolumeLevelBottomImg->SetPosition(volumeLevelX, volumeLevelY);
	audiobarVolumeLevelLineImg->SetPosition(volumeLevelX, 0);
}
