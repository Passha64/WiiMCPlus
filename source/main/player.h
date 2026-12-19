/****************************************************************************
 * WiiMC
 * player.h - the interface the menu uses to drive the player
 *
 * The menu asks the player what it is doing and tells it what to do through
 * these functions, instead of calling the MPlayer bridge (the wii*()
 * functions at the end of mplayer/mplayer.c and LoadMPlayerFile() & co. in
 * playback.cpp) or reading controlledbygui itself. Like a small API in front of
 * a backend: if the way MPlayer is driven changes, only player.cpp changes.
 *
 * The interface grows a little at a time (docs/RESTRUCTURING.md, "Player
 * interface"). Phases 1-5 cover opening/stopping a file, handing control
 * between menu and player, play state, pause, seek, volume, timing, song
 * details (title, artist, album, year), the info panel and debug values,
 * DVD menus and navigation, settings passed on to the player,
 * subtitle/audio track commands and restore points.
 * The menu no longer calls the bridge directly, and since phase 5 it cannot
 * see controlledbygui either: only player.cpp and the MPlayer glue in
 * playback.cpp include player_internal.h. Still outside: the settings
 * playback.cpp passes to MPlayer before each file (see RESTRUCTURING.md).
 ***************************************************************************/
#ifndef _PLAYER_H_
#define _PLAYER_H_

// --- the file and who has control ---------------------------------------
// (who has control is kept in player_internal.h: CONTROL_PLAYER, CONTROL_GUI,
// CONTROL_STOP; the menu asks with the three functions below)

void Player_Open();            // play loadedFile; control passes to the player
void Player_Resume();          // back to the player after the menu was shown
void Player_Stop();            // ask the current file to end (does not wait)
void Player_WaitStopped();     // wait until the file asked to end has ended
// B while a file opens (fix206): asks the player to give up, but only while
// it still has control; false if it had already handed it back to the menu
bool Player_CancelOpening();
// once at start-up: a thread that saves the log when a video stops drawing for 10 s
void Player_StartWatchdog();
void Player_GotoGui();         // during a video: hand control to the menu

bool Player_HasGuiControl();    // the menu has control (nothing plays, or a video waits)
bool Player_HasPlayerControl(); // the player has control
bool Player_IsStopping();       // a file was asked to end and has not ended yet
bool Player_IsStuck();          // MPlayer did not take a stop in 20 s: no file opens (fix551)

// --- what is playing ------------------------------------------------------
bool Player_IsPlaying();       // a file is loaded (paused or not)
bool Player_IsPaused();
bool Player_IsAudioOnly();     // the loaded file is music (no picture)

double Player_GetDuration();   // seconds, 0 if unknown
double Player_GetPosition();   // seconds from the start
double Player_GetDownloadedEnd(); // a web file the server cannot seek (RiiTube): up to where it can go, -1 everywhere
// how much of the length a time is, 0..1 (0 if the length is unknown): the
// bars never go past their end, even when a file tells a wrong length (fix521)
double Player_ShareOf(double at, double total);
// a live channel: a web address with no length and no end. A web video of
// unknown length (RiiTube's fragmented MP4s) has an end: it is no channel
bool Player_IsLive();

// --- commands -------------------------------------------------------------
void Player_TogglePause();
void Player_SetPaused(bool paused); // only toggles when the state differs
void Player_SeekTo(int sec);
void Player_FastForward();
void Player_Rewind();
void Player_SetVolume(int vol);     // 0-100
void Player_Sync();                 // jump back 2 s, so audio and video line up again

// --- tracks and picture format of the video playing (player_tracks.cpp) ----
// One place for the keys (Down / Up), the panel "Audio and subtitles" and
// the Format button of the video bar, and for the window that says what
// changed. Names are ready to show: the language in the menus' language
// ("Italian"), the subtitle's file name, or "Track 2".
enum { PLAYER_TRACK_AUDIO, PLAYER_TRACK_SUBS, PLAYER_INFO_FIT, PLAYER_INFO_ZOOM };
#define PLAYER_TRACKS_MAX 16
struct PlayerTracks
{
	int count;  // tracks of the file (subtitles: not counting "None")
	int cur;    // the one in use, -1: none (subtitles off)
	char name[PLAYER_TRACKS_MAX][64]; // a DVD adds what the track is for
	bool known[PLAYER_TRACKS_MAX]; // a language or a file name, not just "Track 2"
};
int Player_GetTracks(int kind, PlayerTracks *t); // returns count
void Player_SelectTrack(int kind, int index);    // subtitles: -1 = none
void Player_NextTrack(int kind);                 // Down / Up: the next one
int Player_AudioTracks();                        // how many audio tracks
// the picture format, for the video playing (back to whole at each video)
// the Format of the video (user 24/11); the ones that do not change the
// picture of this video are skipped (a 4:3 video has no bands over and under)
enum { PLAYER_FIT_ORIGINAL, PLAYER_FIT_NO_SIDES, PLAYER_FIT_NO_TOPBOTTOM, PLAYER_FIT_STRETCH, PLAYER_FITS };
int Player_GetFit();
void Player_NextFit();          // the Format button: whole -> fill -> stretch
const char *Player_FitName(int fit); // in the menus' language
const char *Player_LanguageName(const char *code); // "it", "ita" -> "Italian" in the menus' language
// the line of the window after a key: "2 of 3 · Japanese", "Only one
// track", "None", "Fill · 2 of 3"
void Player_GetTrackLine(int kind, char *buf, int len);

// --- song details and info panel -----------------------------------------

// tags of the playing file: a copy the caller must free(), NULL if missing
char * Player_GetTitle();
char * Player_GetArtist();
char * Player_GetAlbum();
char * Player_GetYear();

// texts for the video bar and the debug panel: buf is left as it is when
// nothing plays
void Player_GetTimeDisplay(char *buf);   // "00:00:12 / 00:03:45"
void Player_GetDroppedFrames(char *buf); // frames dropped, for the debug panel

// what the network file is doing besides playing ("Buffering 45%",
// "Reconnecting to server...", "Server not responding"): true and the text in
// buf, translated; false when it plays normally. GUI thread (music player,
// strip); set by MPlayer with PlayerNetState() (fix285)
bool Player_NetStatusText(char *buf, int len, bool shortText); // short: for the strip
void Player_GetMemory(char *buf);        // MEM1/MEM2 arena size (MB), cache fill
void Player_GetFPS(char *buf);           // resolution, fps, audio (debug panel)
void Player_GetCacheDebug(char *buf, int len); // cache state (debug panel)
void Player_GetNetDebug(char *buf, int len);   // network state (debug panel)

// --- DVD ------------------------------------------------------------------

// Not tested on a Wii yet: no compatible DVD drive at hand (phase 3).
bool Player_IsPlayingDVD();             // a DVD is playing (dvd:// or dvdnav://)
bool Player_InDVDMenu();                // a DVD menu, not the film, is on screen
void Player_DVDNav(int cmd);            // cmd is one of the MP_CMD_DVDNAV_* of MPlayer
void Player_DVDPointer(int x, int y);   // pointer position (screen pixels) for DVD menus

// --- settings passed on to the player -------------------------------------
// Each one reads its value from WiiSettings: change the setting first.
void Player_ApplyFullScreen();   // videoFull: full screen or normal size
void Player_ApplyVolumeNorm();   // audioNorm 1 or 2: turn that normalisation on
void Player_VolumeNormOff();     // remove the normalisation filters
void Player_ApplyVIScale();      // viWidth
void Player_ApplyDeflicker();    // videoDf
void Player_ApplyDoubleStrike(); // doubleStrike (240p); turns videoDf off
void Player_Apply576p();         // force576p
void Player_SetTiledRender();    // draw the video in tiles
void Player_SetTiledAuto();      // let the player decide when to use tiles
void Player_SetTiledOff();       // no tiles
void Player_UseMonoFont(bool mono); // subtitles: the "mono font" setting

// --- other commands ---------------------------------------------------------
void Player_SetProperty(int cmd, float val); // an MPlayer MP_CMD_* (next subtitle, next audio track...)
void Player_SetSpecialLoops(int times);      // loops left for ADX/BRSTM files; 0 = none
void Player_LoadFile(char *filename, char *partitionlabel); // low level: open a file now, without the checks of Player_Open()

// --- restore points (where to resume a video) ------------------------------
bool Player_FindRestorePoint(char *filename, char *partitionlabel);
void Player_LoadRestorePoints(char *buffer, int size);
char * Player_SaveRestorePoints(char *path); // text to save; free with mem2_free(..., MEM2_OTHER)

#endif
