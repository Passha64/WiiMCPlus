#include <stdlib.h>
/****************************************************************************
 * WiiMC+ simulator (tools/sim/README.md)
 *
 * sim_player.cpp: the song "playing" in the simulator and the player's
 * functions the screens ask (position, length, paused...). Data only: the
 * screens (menu_player.cpp, menu_audiobar.cpp) are the Wii's own.
 ***************************************************************************/
#include <stdio.h>
#include <string.h>
#include "libwiigui/gui.h"
#include "menu.h"
#include "menu_internal.h"
#include "player.h"
#include "filebrowser.h"
#include "musicplaylist.h"
#include "settings.h" // WiiSettings: Shuffle and Repeat
#include "input.h"
#include "sim.h"

SimSong simSong;

// the menu's globals (menu.cpp, wiimc.cpp, filebrowser.cpp... on the Wii)
int menuCurrent = MENU_PLAYER;
int menuPrevious = MENU_BROWSE_MUSIC;
int menuPlayerFrom = MENU_BROWSE_MUSIC;
bool ssIsActive = false;
volatile bool musicSkipRequested = false;
char loadedFile[1024] = "";
char loadedFileDisplay[128] = "";
BROWSER browserMusic;
volatile double seekPreview = -1;
GuiButton *logoBtn = NULL;
static GuiTrigger simTrigB;
GuiTrigger *trigB = &simTrigB;

// the player
bool Player_IsPlaying() { return true; }
bool Player_IsPaused() { return simSong.paused; }
bool Player_IsAudioOnly() { return true; }
// SIM_LONG=1: every file 2:02:10, at 1:01:15 (the lines with the hours, user 29/11)
static void SimLong() { if(getenv("SIM_LONG") && simSong.length > 0) { simSong.length = 7330; simSong.pos = 3675; } }
double Player_GetDuration() { SimLong(); return simSong.length; }
double Player_GetPosition() { SimLong(); return simSong.pos; }
void Player_TogglePause() {}
void Player_SeekTo(int) {}
void Player_SetVolume(int) {}
void Player_Stop() {}
void Player_WaitStopped() {}
bool Player_NetStatusText(char *buf, int len, bool) { if(len) buf[0] = 0; return false; }
int PlayerRequestPending(int) { return 0; }
extern "C" int wiiRadioKbps(void) { return simSong.kbps; }
const char *simCodec = "";
extern "C" int wiiAudioKbps(void) { return simSong.kbps; }
extern "C" const char *wiiAudioCodec(void) { return simCodec; }
extern "C" int wiiRadioReservePercent(void) { return simSong.kbps ? 100 : -1; } // a radio: full
bool IsWebAddress(const char *f) { return f && strstr(f, "://") != NULL; }
double SeekScrubUpdate(SeekScrub *, int, double, double) { return -1; }
bool FindNextFile(bool) { return false; }
bool StartMusicPlaylist() { return false; }
int LoadNewFile() { return 0; }

// the playlist: the songs of browserMusic, the one playing
BROWSERENTRY *MusicPlaylistCurrent()
{
	for(BROWSERENTRY *e = browserMusic.first; e; e = e->next)
		if(e->pos == simSong.current) return e;
	return NULL;
}
void MusicPlaylistFollow(char *, const char *) {}
bool MusicPlaylistMove(BROWSERENTRY *, int) { return false; }
void MusicPlaylistRemoveEntry(BROWSERENTRY *) {}
// the two switches and "Stop after this song" (musicplaylist.cpp), the
// station change (menu_browse.cpp): as on the Wii, without a playlist
void MusicShuffleSwitch() { WiiSettings.musicShuffle = !WiiSettings.musicShuffle; }
void MusicRepeatSwitch() { WiiSettings.musicRepeat = (WiiSettings.musicRepeat + 1) % 3; }
static BROWSERENTRY *simStopAfter = NULL;
void MusicStopAfter(BROWSERENTRY *e) { simStopAfter = e; }
BROWSERENTRY *MusicStopsAfter() { return simStopAfter; }
bool StationStep(int) { return false; }

// titles, covers (none: the note)
void StartSongTitles() {}
void StopSongTitles() {}
unsigned int SongTitlesVersion() { return 0; }
void SongCoverPoll() {}
u32 SongCoverVersion() { return 0; }
GuiImageData *SongCoverDecode() { return NULL; }

// the rest of the menu
void AudioNowPlayingCallback(void *) {}
void CheckFontLevel() {}
void UndoChangeMenu() {}
bool VideoImgVisible() { return false; }

// the video (menu_videobar.cpp): times as the player writes them, the path
const char *simPath = "";
unsigned guiDelay = 0;
void Player_GetTimeDisplay(char *buf)
{
	SimLong();
	int p = (int)simSong.pos, l = (int)simSong.length;
	sprintf(buf, "%02d:%02d:%02d / %02d:%02d:%02d", p/3600, (p/60)%60, p%60, l/3600, (l/60)%60, l%60);
}
void Player_GetDroppedFrames(char *buf) { buf[0] = 0; }
void Player_GetMemory(char *buf) { buf[0] = 0; }
void Player_GetFPS(char *buf) { buf[0] = 0; }
void Player_FastForward() {}
void Player_Rewind() {}
void ShutoffRumble() {}
void UpdateDebugPanel(const char *, const char *, const char *) {}
void BrowserPathLabel(char *out, int len) { snprintf(out, len, "%s", simPath); }
void BrowserPathLabelOnline(char *out, int len) { snprintf(out, len, "%s", simPath); }
void GetFullPath(BROWSERENTRY *e, char *path) { strcpy(path, e && e->file ? e->file : ""); }
void GetExt(char *file, char *ext)
{
	const char *d = file ? strrchr(file, '.') : NULL;
	strcpy(ext, d ? d + 1 : "");
}
bool IsAllowedExt(char *) { return true; }
void PlayVideoNext(const char *, const char *) {}

// the window of Down / Up (look_infopopup.cpp) and the panel "Audio and
// subtitles" (menu_trackpanel.cpp): a file with two languages and two
// subtitles, as the draft bv-2
static int simFit = 0;
void Player_GetTrackLine(int kind, char *buf, int len)
{
	if(kind == PLAYER_INFO_FIT)
		snprintf(buf, len, "%s \xc2\xb7 %d di 3", Player_FitName(simFit), simFit == 0 ? 1 : simFit == 1 ? 2 : 3);
	else
		snprintf(buf, len, kind == PLAYER_TRACK_AUDIO ? "2 di 2 \xc2\xb7 Giapponese" : "1 \xc2\xb7 Italiano");
}
int Player_GetTracks(int kind, PlayerTracks *t)
{
	// SIM_TRACKS=8: eight languages (the column that scrolls, 24/11)
	static const char *audio[8] = { "Italiano", "Giapponese", "Inglese", "Francese", "Tedesco", "Spagnolo", "Coreano", "Cinese" };
	static const char *subs[2] = { "Italiano", "Italiano (canzoni)" };
	int n = kind == PLAYER_TRACK_AUDIO && getenv("SIM_TRACKS") ? atoi(getenv("SIM_TRACKS")) : 2;
	if(n < 1) n = 1;
	if(n > 8) n = 8;
	t->count = n;
	t->cur = kind == PLAYER_TRACK_AUDIO ? 1 : 0;
	for(int i = 0; i < n; i++)
	{
		snprintf(t->name[i], sizeof(t->name[i]), "%s", kind == PLAYER_TRACK_AUDIO ? audio[i] : subs[i]);
		t->known[i] = true;
	}
	return n;
}
void Player_SelectTrack(int, int) {}
void Player_NextTrack(int) {}
int Player_AudioTracks() { return 2; }
double Player_GetDownloadedEnd() { return -1; } // no web file in the simulator
bool Player_IsLive() { return false; } // no web file in the simulator
double Player_ShareOf(double at, double total) { return total <= 0 || at <= 0 ? 0 : at >= total ? 1.0 : at / total; } // as player.cpp
int Player_GetFit() { return simFit; }
// as a 4:3 video on a 16:9 screen: no "no top and bottom bands"
void Player_NextFit() { simFit = simFit == 0 ? 1 : simFit == 1 ? 3 : 0; }
const char *Player_FitName(int fit) { return fit == 1 ? "Senza bande ai lati" : fit == 2 ? "Senza bande sopra e sotto" : fit == 3 ? "Deforma" : "Originale"; }
// Non-stop music (menu_nonstop.cpp): off in the simulator
void NonStopPoll() {}
// SIM_NONSTOP=<radio name>: the radio of Non-stop music after the queue
bool NonStopNext(char *name, int len)
{
	const char *n = getenv("SIM_NONSTOP");
	if(!n || !n[0])
		return false;
	snprintf(name, len, "%s", n);
	return true;
}
void NonStopSwitch() {}
void NonStopChooseRadio() {}
