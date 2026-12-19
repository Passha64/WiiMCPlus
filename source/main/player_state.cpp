/****************************************************************************
 * WiiMC+
 * player_state.cpp - the state of the player, in one place
 *
 * Before, the state was in several flags read and written all over the menu
 * (isLoadingFile, controlledbygui, the picture of a paused video, ...) and
 * the helper threads were stopped and started again from several places.
 * Here: one state worked out from them, every change of it in the log
 * ("player: idle -> opening (file)"), the opening of a file with how it
 * ended, and the pauses of the helper threads with their reason.
 * docs/PLAYER-STATE.md
 ***************************************************************************/
#include <gccore.h>
#include <ogc/machine/processor.h> // _CPU_ISR_Disable
#include <stdio.h>
#include <string.h>

#include "player_state.h"
#include "player.h"
#include "menu.h"
#include "fileop.h"
#include "wiimc.h"
#include "filebrowser.h" // ResetVideos, browserMusic
#include "musicplaylist.h" // MusicPlaylistCurrent

bool DisableVideoImg(); // menu.cpp (also in player_events.h, for mplayer.c)

extern "C" {
#include "threads.h"
}

static volatile bool opening = false;

static const char *names[] = { "idle", "opening", "video", "video in the menu", "audio", "stopping" };

const char *PlayerStateName(PlayerStateKind s)
{
	return (s >= PS_IDLE && s <= PS_STOPPING) ? names[s] : "?";
}

PlayerStateKind PlayerState(void)
{
	if(opening)
		return PS_OPENING;
	if(Player_IsStopping())
		return PS_STOPPING;
	if(VideoImgVisible())
		return PS_VIDEO_IN_MENU;
	if(Player_IsPlaying() && Player_IsAudioOnly())
		return PS_AUDIO;
	if(Player_HasPlayerControl())
		return PS_VIDEO;
	return PS_IDLE;
}

// the file's name, for the log
static const char *FileName()
{
	const char *s = strrchr(loadedFile, '/');
	return s ? s + 1 : loadedFile;
}

// the name of the file the player has open, for the log: loadedFile is
// already the next file when a new one is chosen with a video paused. A DVD
// copy plays as dvdnav://, its .iso or VIDEO_TS folder is dvd_device
extern "C" char fileplaying[];
extern "C" char *dvd_device;
static const char *PlayingName()
{
	const char *f = (strncmp(fileplaying, "dvd", 3) == 0 && dvd_device) ? dvd_device : fileplaying;
	if(strncmp(f, "/dev/", 5) == 0)
		return "DVD"; // the disc in the drive
	const char *s = strrchr(f, '/');
	return s && s[1] ? s + 1 : f;
}

static volatile int fileArea = 0; // where the file playing was chosen

void PlayerOpeningBegin(int area)
{
	opening = true;
	fileArea = area;
	printf("player: opening %s\n", FileName());
}

int PlayerFileArea(void)
{
	return fileArea;
}

void PlayerOpeningEnd(const char *how)
{
	opening = false;
	printf("player: opening over: %s\n", how);
}

int PlayerIsOpening(void)
{
	return opening;
}

void PlayerHelpersPause(int which, const char *why)
{
	if(which & HELPER_DEVICE)
		SuspendDeviceThread();
	if(which & HELPER_PARSE)
		SuspendParseThread(); // waits at most 5 s (docs/WAITS.md)
	printf("player: helper threads paused (%s%s): %s\n",
		which & HELPER_DEVICE ? "devices" : "", which == HELPER_ALL ? ", folders" : (which & HELPER_PARSE ? "folders" : ""), why);
}

void PlayerHelpersResume(int which, const char *why)
{
	if(which & HELPER_DEVICE)
		ResumeDeviceThread();
	if(which & HELPER_PARSE)
		ResumeParseThread();
	printf("player: helper threads going again (%s%s): %s\n",
		which & HELPER_DEVICE ? "devices" : "", which == HELPER_ALL ? ", folders" : (which & HELPER_PARSE ? "folders" : ""), why);
}

// every change of the state in the log
static PlayerStateKind lastState = PS_IDLE;

static bool StateWatch(void)
{
	PlayerStateKind s = PlayerState();
	if(s != lastState)
	{
		if(s == PS_VIDEO || s == PS_AUDIO || s == PS_OPENING)
			printf("player: %s -> %s (%s)\n", PlayerStateName(lastState), PlayerStateName(s), FileName());
		else
			printf("player: %s -> %s\n", PlayerStateName(lastState), PlayerStateName(s));
		lastState = s;
	}
	return true; // keep watching
}

void PlayerStateStartWatch(void)
{
	WatchAdd("player state", StateWatch, 500);
}

// --- what the menu does with the player (step 2) ---

static const char *stripNames[] = { "none", "video", "music" };

const char *PlayerStripName(PlayerStripKind s)
{
	return (s >= STRIP_NONE && s <= STRIP_MUSIC) ? stripNames[s] : "?";
}

PlayerStripKind PlayerStripFor(int menu)
{
	if(VideoImgVisible() && menu != MENU_BROWSE_MUSIC)
		return STRIP_VIDEO;
	if(menu == MENU_BROWSE_MUSIC)
		return STRIP_MUSIC;
	// Online Media and, since fix363, Videos: while music or a radio plays
	if((menu == MENU_BROWSE_ONLINEMEDIA || menu == MENU_BROWSE_VIDEOS) && Player_IsAudioOnly())
		return STRIP_MUSIC;
	return STRIP_NONE;
}

int PlayerPlaylistPlaying(void)
{
	// the place stays set between two songs (when Player_IsAudioOnly() says
	// no for an instant) and is cleared when the playlist ends, Home stops it,
	// or a radio or another file starts (LoadNewFile)
	return MusicPlaylistCurrent() != NULL && !VideoImgVisible();
}

// requests left by Home (GUI thread) for the screen with the list (main thread)
static volatile int requests = 0;

int PlayerRequestPending(int which)
{
	return (requests & which) != 0;
}

int PlayerRequestTake(int which)
{
	u32 level;
	_CPU_ISR_Disable(level);
	int asked = requests & which;
	requests &= ~which;
	_CPU_ISR_Restore(level);
	return asked != 0;
}

void PlayerRequestsClear(void)
{
	requests = 0;
}

static void RequestAdd(int which)
{
	u32 level;
	_CPU_ISR_Disable(level);
	requests |= which;
	_CPU_ISR_Restore(level);
}

PlayerHomeKind PlayerOnHome(int inBrowser, int justEntered)
{
	if(requests)
		return PLAYER_HOME_WAIT; // still being handled

	if(inBrowser && VideoImgVisible())
	{
		// the press that opened the list (back from the video) must not
		// also close the video
		if(justEntered)
			return PLAYER_HOME_WAIT;
		RequestAdd(PLAYER_REQ_CLOSE_VIDEO);
		printf("player: Home: close the paused video\n");
		return PLAYER_HOME_CLOSE_VIDEO;
	}
	if(inBrowser && Player_IsPlaying() && Player_IsAudioOnly())
	{
		RequestAdd(PLAYER_REQ_STOP_AUDIO);
		printf("player: Home: stop the music\n");
		return PLAYER_HOME_STOP_AUDIO;
	}
	return PLAYER_HOME_EXIT;
}

int PlayerCloseVideo(const char *why)
{
	if(!VideoImgVisible())
		return 0;

	printf("player: closing the paused video (%s): %s\n", PlayingName(), why);
	Player_Stop();
	Player_WaitStopped();

	DisableVideoImg();
	loadedFile[0] = 0;
	loadedFileDisplay[0] = 0;
	ResetVideos();
	return 1;
}

int PlayerStopAudio(const char *why)
{
	if(!(Player_IsPlaying() && Player_IsAudioOnly()))
		return 0;

	printf("player: stopping the music (%s): %s\n", FileName(), why);
	MusicPlaylistForget("music stopped"); // no next song
	Player_Stop();
	Player_WaitStopped();
	loadedFile[0] = 0;
	loadedFileDisplay[0] = 0;
	return 1;
}

int PlayerDeviceGone(int device, const char *why)
{
	bool there = false;
	if(device == DEVICE_SD)
		there = strlen(loadedFile) > 2 && strncmp(loadedFile, "sd", 2) == 0;
	else if(device == DEVICE_USB) // a file on it, or a DVD image on it
		there = strlen(loadedFile) > 3 && (strncmp(loadedFile, "usb", 3) == 0 ||
			(strncmp(loadedFile, "dvd", 3) == 0 && strcmp(loadedDevice, "/dev/usb") == 0));
	else if(device == DEVICE_DVD)
		there = strlen(loadedFile) > 3 && strncmp(loadedFile, "dvd", 3) == 0 && strcmp(loadedDevice, "/dev/di") == 0;
	if(there)
		PlayerDropFile(why);
	return there;
}

void PlayerDropFile(const char *why)
{
	printf("player: file dropped (%s): %s\n", FileName(), why);
	loadedFile[0] = 0;
	Player_Stop();
	DisableVideoImg();
}
