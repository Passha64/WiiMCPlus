/****************************************************************************
 * WiiMC
 * player.cpp - the interface the menu uses to drive the player
 *
 * Phases 1-5 only forward to the MPlayer bridge, one call for one call:
 * behaviour is the same as calling the bridge directly. See player.h.
 ***************************************************************************/
#include <gccore.h> // IRQ_Disable
#include <unistd.h>
#include <math.h>   // floor
#include <ogc/lwp_watchdog.h> // gettime, diff_sec (fix551)

#include "wiimc.h"
#include "player.h"
#include "player_state.h" // PlayerState (Player_IsLive)
#include "errors.h" // WII_ERROR_STUCK
#include "player_internal.h"
#include "player_events.h" // PlayerNetState (fix285)
#include "utils/gettext.h"
#include "browser/fileop.h" // IsWebAddress
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ogc/lwp.h>
#include "threads.h"

extern "C" void SaveDebugLog(const char *reason, const char *file); // wiimc.cpp
extern "C" volatile unsigned wii_draw_count; // gx_supp.c: MPlayer drew a frame
extern "C" char *current_module;              // mplayer.c: what MPlayer is doing

#define STOP_POLL_USEC 200 // how often Player_WaitStopped() looks (as THREAD_SLEEP)

// --- the file and who has control ---------------------------------------

void Player_Open()    { LoadMPlayerFile(); }
void Player_Resume()  { ResumeMPlayerFile(); }
void Player_Stop()    { StopMPlayerFile(); }
void Player_GotoGui() { wiiGotoGui(); }

// check and change in one go: if the player handed control back to the menu
// in between, its idle loop would take our "stop" for an old one and turn it
// into "player has control", and the menu would wait for ever.
// Not once playback has started (wiiIsPlaying): the player draws then, the
// file goes on and B in the player stops it. MPlayer sets "playing" before it
// looks for this stop, so one of the two always sees the other (a stop seen
// while drawing hung both threads: another video opened after B never started)
bool Player_CancelOpening()
{
	bool done = false;
	u32 level = IRQ_Disable();
	if(controlledbygui == CONTROL_PLAYER && !wiiIsPlaying())
	{
		controlledbygui = CONTROL_STOP;
		done = true;
	}
	IRQ_Restore(level);
	if(done)
		printf("gui: opening cancelled by the user\n");
	return done;
}

// fix551: MPlayer stuck (the supervisor stopped it and it never answered):
// the menu waited here for ever, the GUI stopped (user 01/12, Slam Dunk
// paused). After 20 s the menu goes on without it; no file opens until it
// comes back (mplayer.c clears this when the file closes) or WiiMC+ restarts
#define STOP_GIVE_UP_S 20 // a stop not taken this long: MPlayer is stuck
extern "C" { volatile int wii_player_stuck = 0; }
// fix551: where MPlayer's thread and the menu's main thread are, written by
// them at the places they can wait; the supervisor and the GUI's watchdog
// put it in the log (a freeze told only "MPlayer in pause")
extern "C" { volatile const char *wii_player_where = "?"; volatile const char *wii_menu_where = "?"; }

bool Player_IsStuck() { return wii_player_stuck != 0; }

void Player_WaitStopped()
{
	u64 start = gettime();
	const char *was = (const char *)wii_menu_where;
	wii_menu_where = "waiting for the player to stop";
	while(controlledbygui == CONTROL_STOP)
	{
		usleep(STOP_POLL_USEC);
		if(diff_sec(start, gettime()) >= STOP_GIVE_UP_S)
		{
			printf("player: MPlayer did not stop in %d s: it is stuck, the menu goes on without it\n", STOP_GIVE_UP_S);
			SaveDebugLog("the player is stuck (diagnostics): the menu goes on without it", loadedFile);
			wii_player_stuck = 1;
			controlledbygui = CONTROL_GUI;
			break;
		}
	}
	wii_menu_where = was;
}

bool Player_HasGuiControl()    { return controlledbygui == CONTROL_GUI; }
bool Player_HasPlayerControl() { return controlledbygui == CONTROL_PLAYER; }
bool Player_IsStopping()       { return controlledbygui == CONTROL_STOP; }

// --- what is playing ------------------------------------------------------

bool Player_IsPlaying()   { return wiiIsPlaying(); }
bool Player_IsPaused()    { return wiiIsPaused(); }
bool Player_IsAudioOnly() { return wiiAudioOnly(); }

double Player_GetDuration() { return wiiGetTimeLength(); }
double Player_GetPosition() { return wiiGetTimePos(); }
double Player_GetDownloadedEnd() { return wiiGetDownloadedEnd(); }

bool Player_IsLive()
{
	// only once the file plays: while the next video of a list opens its
	// length is not known yet, and for a moment it looked like a channel (TV
	// buttons, LIVE pill; user 29/11, Online Media)
	if(PlayerState() == PS_OPENING || Player_GetPosition() < 1.0)
		return false;
	return IsWebAddress(loadedFile) && Player_GetDuration() <= 0 && !wiiStreamHasEnd();
}

double Player_ShareOf(double at, double total)
{
	if(total <= 0 || at <= 0)
		return 0;
	return at >= total ? 1.0 : at / total;
}

// network state while playing (fix285): written by the MPlayer thread, read
// by the GUI thread. Two plain numbers: a mismatched pair only lasts until
// the next call (the GUI asks every frame).
static volatile int netState = PLAYER_NET_OK;
static volatile int netPercent = 0;

void PlayerNetState(int state, int percent)
{
	netPercent = percent < 0 ? 0 : (percent > 99 ? 99 : percent);
	netState = state;
}

bool Player_NetStatusText(char *buf, int len, bool shortText)
{
	int state = netState;
	int percent = netPercent;

	if(!wiiIsPlaying())
		state = PLAYER_NET_OK; // a stale state never outlives the file
	switch(state)
	{
		case PLAYER_NET_RECONNECTING:
			snprintf(buf, len, "%s", gettext(shortText ? "Reconnecting..." : "Reconnecting to server..."));
			return true;
		case PLAYER_NET_BUFFERING:
			snprintf(buf, len, "%s %d%%", gettext("Buffering"), percent);
			return true;
		case PLAYER_NET_NO_DATA:
			snprintf(buf, len, "%s", gettext(shortText ? "No data" : "Server not responding"));
			return true;
		case PLAYER_NET_WAITING_NETWORK: // the user's words, 18/11
			snprintf(buf, len, "%s", gettext(shortText ? "Connection lost" : "Connection lost: waiting for it to come back..."));
			return true;
	}
	return false;
}

// --- commands -------------------------------------------------------------

void Player_TogglePause() { wiiPause(); }

void Player_SetPaused(bool paused)
{
	if(wiiIsPaused() != paused)
		wiiPause();
}

// fix195: an absolute seek lands on the keyframe at or after the time asked
// (demux_lavf seeks without AVSEEK_FLAG_BACKWARD). With keyframes up to ~10 s
// apart, a jump of a few seconds back landed where the video already was
// (user's report: one press of the left arrow near the end came back at
// once, it had to be held). Going back, a relative seek: it looks for the
// keyframe before the point. Going forward the absolute seek is right.
void Player_SeekTo(int sec)
{
	double pos = Player_GetPosition();
	if(sec < pos - 0.5)
	{
		int rel = (int)floor(sec - pos);
		wiiSeekRel(rel < -1 ? rel : -1);
	}
	else
		wiiSeekPos(sec);
}
void Player_FastForward()       { wiiFastForward(); }
void Player_Rewind()            { wiiRewind(); }
void Player_SetVolume(int vol)  { wiiSetVolume(vol); }
void Player_Sync()              { wiiSync(); }

// --- song details and info panel -----------------------------------------

char * Player_GetTitle()  { return wiiGetMetaTitle(); }
char * Player_GetArtist() { return wiiGetMetaArtist(); }
char * Player_GetAlbum()  { return wiiGetMetaAlbum(); }
char * Player_GetYear()   { return wiiGetMetaYear(); }

void Player_GetTimeDisplay(char *buf)   { wiiGetTimeDisplay(buf); }
void Player_GetDroppedFrames(char *buf) { wiiGetDroppedFrames(buf); }
void Player_GetMemory(char *buf)        { wiiGetMemory(buf); }
void Player_GetFPS(char *buf)           { wiiGetFPS(buf); }
void Player_GetCacheDebug(char *buf, int len) { wiiGetCacheDebug(buf, len); }
void Player_GetNetDebug(char *buf, int len)   { wiiGetNetDebug(buf, len); }

// --- DVD ------------------------------------------------------------------

bool Player_IsPlayingDVD() { return wiiPlayingDVD(); }
bool Player_InDVDMenu()    { return wiiInDVDMenu(); }

void Player_DVDNav(int cmd)             { wiiDVDNav(cmd); }
void Player_DVDPointer(int x, int y)    { wiiUpdatePointer(x, y); }

// --- settings passed on to the player -------------------------------------

void Player_ApplyFullScreen()   { wiiSetVidFull(); }
void Player_ApplyVolumeNorm()   { wiiSetVolNorm(); }
void Player_VolumeNormOff()     { wiiSetVolNorm0(); }
void Player_ApplyVIScale()      { wiiSetVIscale(); }
void Player_ApplyDeflicker()    { wiiSetDf(); }
void Player_ApplyDoubleStrike() { wiiSetDoubleStrike(); }
void Player_Apply576p()         { wiiSet576p(); }
void Player_SetTiledRender()    { wiiSetTiledVar(); }
void Player_SetTiledAuto()      { wiiSetTiledAuto(); }
void Player_SetTiledOff()       { wiiSetTiledOFF(); }

void Player_UseMonoFont(bool mono)
{
	if(mono)
		wiiUseAltFont();
	else
		wiiMainFont();
}

// --- other commands ---------------------------------------------------------

void Player_SetProperty(int cmd, float val) { wiiSetProperty(cmd, val); }
void Player_SetSpecialLoops(int times)      { wiiSpecialLoops(times); }
void Player_LoadFile(char *filename, char *partitionlabel) { wiiLoadFile(filename, partitionlabel); }

// --- restore points (where to resume a video) ------------------------------

bool Player_FindRestorePoint(char *filename, char *partitionlabel) { return wiiFindRestorePoint(filename, partitionlabel); }
void Player_LoadRestorePoints(char *buffer, int size)              { wiiLoadRestorePoints(buffer, size); }
char * Player_SaveRestorePoints(char *path)                        { return wiiSaveRestorePoints(path); }

// --- video watchdog -------------------------------------------------------
// A video on the screen: MPlayer has control and draws every frame (paused
// and buffering too). 10 s without one drawing means it is stuck, and the
// menu does not draw either: loading window closed, screen dimmed, pointer
// frozen (user, 17 nov). Nothing was in the log; now the last messages are
// saved with what MPlayer was doing. A task of the watch thread (threads.cpp): the GUI threads,
// watchdog included, are stopped while a video plays.


/****************************************************************************
 * The supervisor of playback (docs/PLAYBACK.md). A task of the watch (main/threads.cpp), always on:
 * the GUI threads are stopped while a video plays.
 *  - a video (MPlayer drawing, menuMode 1) whose picture does not change for
 *    10 s: the log is saved with what MPlayer was doing (fix337); for 20 s:
 *    it is stopped, with a message (before: frozen screen, only a reset).
 *    MPlayer draws while it waits for data (Buffering, Reconnecting), so no
 *    frame for 20 s means it is stuck in a read or a call
 *  - a stop not taken by MPlayer for 5 s (the menu waits for it): logged and
 *    the network read stopped; logged again every 15 s
 ***************************************************************************/
extern bool menuMode;                                 // menu.cpp: 1 = MPlayer draws
extern "C" volatile int wii_supervisor_stop;          // mplayer.c
extern "C" int wii_error;                             // mplayer.c
extern "C" void wii_stream_kick(void);                // stream.c
#define WATCH_LOG_S   10
#define WATCH_STOP_S  20
#define STOP_SLOW_S    5

// a task of the watch (main/threads.cpp), every 0.5 s
static bool VideoWatchdog()
{
	static unsigned lastDraws = 0;
	static int still = 0;   // half seconds without a frame
	static int stopFor = 0; // half seconds of a stop not taken
	static bool logged = false, stopped = false;

	// 1) a video that does not draw
	if(controlledbygui == CONTROL_PLAYER && menuMode == 1)
	{
		if(wii_draw_count != lastDraws)
		{
			lastDraws = wii_draw_count;
			still = 0;
			logged = stopped = false;
		}
		else
		{
			still++;
			if(still >= WATCH_LOG_S * 2 && !logged)
			{
				char why[200];
				snprintf(why, sizeof(why), "video stopped drawing for %d s (diagnostics): MPlayer in %s (%s), at %.1f s%s",
					WATCH_LOG_S, current_module ? current_module : "?", (const char *)wii_player_where, wiiGetTimePos(),
					wiiIsPlaying() ? "" : ", not playing yet");
				printf("%s\n", why);
				SaveDebugLog(why, loadedFile);
				logged = true;
			}
			if(still >= WATCH_STOP_S * 2 && !stopped)
			{
				printf("player: supervisor: no picture for %d s (MPlayer in %s): the video is stopped\n",
					WATCH_STOP_S, current_module ? current_module : "?");
				stopped = true;
				wii_supervisor_stop = 1;
				wii_error = WII_ERROR_STUCK; // the message (menu_errors.cpp, main/errors.h)
				controlledbygui = CONTROL_STOP;
				wii_stream_kick();
			}
		}
	}
	else
	{
		lastDraws = wii_draw_count;
		still = 0;
		logged = stopped = false;
	}

	// 2) a stop that MPlayer does not take (the menu waits for it)
	if(controlledbygui == CONTROL_STOP)
	{
		stopFor++;
		if(stopFor == STOP_SLOW_S * 2 || (stopFor > STOP_SLOW_S * 2 && stopFor % 30 == 0))
		{
			char why[200];
			snprintf(why, sizeof(why), "stop not taken for %d s (diagnostics): MPlayer in %s (%s), the menu: %s",
				stopFor / 2, current_module ? current_module : "?", (const char *)wii_player_where, (const char *)wii_menu_where);
			printf("%s\n", why);
			if(stopFor == STOP_SLOW_S * 2)
				SaveDebugLog(why, loadedFile);
			wii_stream_kick();
		}
		// fix551: 20 s and still not taken: MPlayer is stuck, no file opens
		// until it answers again (mplayer.c) or WiiMC+ restarts
		if(stopFor == STOP_GIVE_UP_S * 2 && !wii_player_stuck)
		{
			printf("player: the stop not taken in %d s: MPlayer is stuck, no file opens\n", STOP_GIVE_UP_S);
			wii_player_stuck = 1;
		}
	}
	else
		stopFor = 0;
	return true;
}

void Player_StartWatchdog()
{
	static bool started = false;
	if(!started)
		WatchAdd("playback", VideoWatchdog, 500);
	started = true;
}
