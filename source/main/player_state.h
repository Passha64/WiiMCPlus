/****************************************************************************
 * WiiMC+
 * player_state.h - the state of the player, in one place (docs/PLAYER-STATE.md)
 ***************************************************************************/
#ifndef _PLAYER_STATE_H_
#define _PLAYER_STATE_H_

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
	PS_IDLE,          // nothing loaded
	PS_OPENING,       // a file is being opened (the menu waits)
	PS_VIDEO,         // a video plays: the player has the screen
	PS_VIDEO_IN_MENU, // a video is loaded, paused behind the menu
	PS_AUDIO,         // music or a radio plays, the menu has the screen
	PS_STOPPING       // a file was asked to end and has not ended yet
} PlayerStateKind;

PlayerStateKind PlayerState(void);
const char *PlayerStateName(PlayerStateKind s);

// opening a file (LoadNewFile): begin, and how it ended ("audio", "video",
// "cancelled", "failed", ...: written in the log)
// area: where the file was chosen (MENU_BROWSE_ONLINEMEDIA, _VIDEOS, _MUSIC):
// kept with the file, the player's choices ask PlayerFileArea() and never
// the menu shown now
void PlayerOpeningBegin(int area);
int PlayerFileArea(void);

// a device was taken out (the device thread tells: DEVICE_SD, DEVICE_USB,
// DEVICE_DVD): the player drops its file if it was there. True: it was
int PlayerDeviceGone(int device, const char *why);
void PlayerOpeningEnd(const char *how);
int PlayerIsOpening(void);

// the helper threads stopped while a file plays and started again after
#define HELPER_DEVICE 1   // the device thread (USB/SD/network checks)
#define HELPER_PARSE  2   // the folder reading thread
#define HELPER_ALL    3
void PlayerHelpersPause(int which, const char *why);
void PlayerHelpersResume(int which, const char *why);

// the log of the state changes (a task of the watch thread)
void PlayerStateStartWatch(void);

// --- what the menu does with the player (step 2, docs/PLAYER-STATE.md) ---

// the strip under a file list: the paused video's, the music's, or none.
// The one rule: a video paused behind the menu has its strip (not in the
// Music area, where the music strip holds the playlist); the Music area
// always has the music strip; Online Media and Videos have it while music or
// a radio plays
typedef enum { STRIP_NONE, STRIP_VIDEO, STRIP_MUSIC } PlayerStripKind;
PlayerStripKind PlayerStripFor(int menu);
// a song of the Music playlist is playing (it has its place in the playlist:
// a radio or a file opened by itself has none). Then the strip has the
// playlist buttons also outside the Music area
int PlayerPlaylistPlaying(void);
const char *PlayerStripName(PlayerStripKind s);

// Home in the menu closes what plays first, then the app: a video paused
// behind a list -> close it; music playing -> stop it; nothing -> exit.
// The closing itself is done by the screen showing the list (main thread):
// Home only leaves a request
typedef enum {
	PLAYER_HOME_WAIT,        // a request is still pending, or the list just opened
	PLAYER_HOME_CLOSE_VIDEO, // request left
	PLAYER_HOME_STOP_AUDIO,  // request left
	PLAYER_HOME_EXIT         // nothing plays: the app may exit
} PlayerHomeKind;
PlayerHomeKind PlayerOnHome(int inBrowser, int justEntered);

#define PLAYER_REQ_CLOSE_VIDEO 1
#define PLAYER_REQ_STOP_AUDIO  2
int PlayerRequestPending(int which); // asked, not taken yet
int PlayerRequestTake(int which);    // true once if asked (and forgets it)
void PlayerRequestsClear(void);

// the actions (main thread: they wait for the player). True if something
// was closed. The screens update their own elements afterwards
int PlayerCloseVideo(const char *why); // the video paused behind the menu
int PlayerStopAudio(const char *why);  // the song or radio playing, no next song
// any thread, does not wait: the device of the loaded file is gone
void PlayerDropFile(const char *why);

#ifdef __cplusplus
}
#endif

#endif
