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

#include "wiimc.h"
#include "player.h"
#include "player_internal.h"
#include "player_events.h" // PlayerNetState (fix285)
#include "utils/gettext.h"
#include <stdio.h>

#define STOP_POLL_USEC 200 // how often Player_WaitStopped() looks (as THREAD_SLEEP)

// --- the file and who has control ---------------------------------------

void Player_Open()    { LoadMPlayerFile(); }
void Player_Resume()  { ResumeMPlayerFile(); }
void Player_Stop()    { StopMPlayerFile(); }
void Player_GotoGui() { wiiGotoGui(); }

// check and change in one go: if the player handed control back to the menu
// in between, its idle loop would take our "stop" for an old one and turn it
// into "player has control", and the menu would wait for ever
bool Player_CancelOpening()
{
	bool done = false;
	u32 level = IRQ_Disable();
	if(controlledbygui == CONTROL_PLAYER)
	{
		controlledbygui = CONTROL_STOP;
		done = true;
	}
	IRQ_Restore(level);
	if(done)
		printf("gui: opening cancelled by the user\n");
	return done;
}

void Player_WaitStopped()
{
	while(controlledbygui == CONTROL_STOP)
		usleep(STOP_POLL_USEC);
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
