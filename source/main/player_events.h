/****************************************************************************
 * WiiMC
 * player_events.h - what MPlayer calls in WiiMC's menu and glue
 *
 * player.h is the way in (menu -> MPlayer). This file is the way back: the
 * functions and flags of our code that MPlayer's own files use, with the
 * thread each call comes from. MPlayer is not changed (its files keep their
 * own extern declarations), so this header is the one place on our side
 * that says what it can ask of us. Our definitions include it, so the
 * compiler checks that they match these declarations.
 *
 * Not listed: system services MPlayer also uses (video output in video.cpp,
 * network, memory, FTP/DVD/USB devices, fonts, embedded pictures, subtitles
 * list). tools/player_surface.sh prints the full list from the built objects:
 * run it after a change and update this file and docs/ARCHITECTURE.md if
 * something new appears.
 *
 * Threads: "MPlayer" = mplayerthread (playback.cpp), "anim" = the loading
 * animation wii_anim_proc (mplayer.c), "cache" = mplayercachethread
 * (stream/cache2.c), "main" = the menu loops (menu.cpp).
 ***************************************************************************/
#ifndef _PLAYER_EVENTS_H_
#define _PLAYER_EVENTS_H_

#ifdef __cplusplus
extern "C" {
#endif

// --- screen: who draws, what is drawn ---------------------------------------

// Draws the video bar and popups over the video, reads the remote and runs
// MPlayerInput(). Returns the draw mode. Called by DrawMPlayer() (gx_supp.c)
// from TWO threads: MPlayer and anim (the pad reads inside are serialized
// since fix113). Defined in video.cpp.
int DrawMPlayerGui();

// MPlayer is about to draw the video: the menu stops drawing (no matching
// resume, see ARCHITECTURE.md "SuspendGui"). MPlayer thread, reinit_video()
// in vo_gekko.c. Defined in menu.cpp.
void ShutdownGui();

// Hides the picture shown while a video loads; true if there was one.
// MPlayer thread (mplayer.c, which ignores the value). Defined in menu.cpp.
// (Until fix127 our definition returned void: mplayer.c, which includes this
// header through video.h, now checks the type.)
bool DisableVideoImg();

// --- loading and buffering messages ------------------------------------------

// "Loading..." window while the stream cache prefills, and its end. MPlayer
// thread, stream_enable_cache() in cache2.c. Defined in menu.cpp.
void ShowLoadingAction(const char *msg);
void HideLoadingAction(void);

// What the "Please wait" window says under the throbber while a stream
// opens: the server it connects to, then the data received (fix206).
// MPlayer and cache threads: connect2Server_with_af() in tcp.c, cache_fill()
// in cache2.c. Defined in menu_dialogs.cpp; only store numbers and a name,
// the progress thread writes the text.
void LoadingStatusConnecting(const char *host);
void LoadingStatusConnected(void);
void LoadingStatusBytes(unsigned int bytes);
void LoadingStatusDiscKeys(int part, int parts); // a DVD's keys being read (libdvdread)

// State of the network file while it plays (after the opening), for the
// music player and the strip: with music the GUI draws, so MPlayer must not
// show its own popup (fix284) and tells the GUI instead (fix285).
// MPlayer thread: wii_resume_network() and low_cache_loop() in mplayer.c.
// Defined in player.cpp; only stores numbers, the GUI thread writes the text
// (Player_NetStatusText in player.h).
#define PLAYER_NET_OK            0 // playing normally: nothing to show
#define PLAYER_NET_RECONNECTING  1 // reopening the connection after a pause
#define PLAYER_NET_BUFFERING     2 // waiting for data, percent of the target
#define PLAYER_NET_NO_DATA       3 // waiting, but nothing arrives for 10 s
#define PLAYER_NET_WAITING_NETWORK 4 // connection lost: waiting for the network or the internet (netretry.cpp)
void PlayerNetState(int state, int percent);

// Popup over the video (title NULL hides it; the throbber spins on each
// call). Called from anim (wii_anim_proc) and MPlayer (resume after a pause,
// network reconnection). Defined in menu.cpp.
void ShowStatusPopup(const char *title, const char *msg);

// Buffering state for the music bar. MPlayer thread, low_cache_loop().
// Defined in menu.cpp.
void SetBufferingStatus(int s);

// --- files: what plays next, settings for each file ------------------------

// End of a file: picks and loads the next one by the play mode (true =
// load it). MPlayer thread (mplayer.c, end of play_file); walks the browser
// lists. Defined in playback.cpp.
bool FindNextFile(bool load);

// Passes WiiMC's settings into MPlayer before a file. MPlayer thread
// (mplayer.c, reinit_video() in vo_gekko.c). Defined in playback.cpp.
void SetMPlayerSettings();

// --- the stream cache thread ------------------------------------------------

// The cache thread stops itself (cache thread); MPlayer wakes it and waits
// for it to stop (MPlayer thread, cache2.c and mplayer.c). Defined in
// playback.cpp.
void SuspendCacheThread();
void ResumeCacheThread();
bool CacheThreadSuspended();

// Brings the network back if it was lost. Cache thread, cache_fill().
// Defined in networkop.cpp.
void CheckMplayerNetwork();

// --- diagnostics ------------------------------------------------------------

int WiiDebugLevel(void); // WiiSettings.debug (4 = Full). MPlayer thread.
void SaveDebugLog(const char *reason, const char *file); // last messages -> wiimc_error_log.txt

#ifdef __cplusplus
}
#endif

// --- flags shared with MPlayer ------------------------------------------------
// Plain variables, no lock and not volatile: written and read by several
// threads. Defined in menu.cpp.

// 0 = the menu is on screen, 1 = a video is (MPlayer draws, the bars go
// over it). Written by main, read by MPlayer and anim.
extern bool menuMode;

// Stream reconnection after a stall (cache2.c, with the menu's radio reload
// in menu.cpp): getMESS asks the readers to give up, getWeird counts empty
// reads, waitReload asks the menu to reload the stream later, cntReconnect
// counts reconnections. Written by MPlayer, cache and main threads.
// getMESS = 1 makes every cache read return nothing (MPlayer then sees the
// end of the file); since fix131 stream_enable_cache() resets getMESS and
// getWeird for each file (left at 1, the next episode froze and restarted).
#ifdef __cplusplus
extern "C" {
#endif
extern int getMESS;
extern int getWeird;
extern int waitReload;
extern int cntReconnect;
#ifdef __cplusplus
}
#endif

#endif
