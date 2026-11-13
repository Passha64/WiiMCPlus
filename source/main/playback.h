/****************************************************************************
 * WiiMC
 * Tantric 2009-2012
 *
 * playback.h
 * Split from wiimc.cpp: the MPlayer glue and the play order
 ***************************************************************************/

#ifndef _PLAYBACK_H_
#define _PLAYBACK_H_

// playback.cpp holds what used to live in wiimc.cpp:
//   - the MPlayer paths (MPLAYER_DATADIR, MPLAYER_CONFDIR, MPLAYER_LIBDIR,
//     MPLAYER_CSSDIR) and the per-file settings flag (settingsSet);
//   - the read cache buffer (MPLAYER_BUFFER_SIZE, global_buffer) and its MEM2
//     area (AllocMPlayerBuffer);
//   - the MPlayer thread (mplayerthread) and the cache thread (cachestack,
//     StartCacheThread, SuspendCacheThread, ResumeCacheThread,
//     CacheThreadSuspended);
//   - the subtitle fonts loaded at start (font_mem, mono_mem, have_mono);
//   - InitMPlayer, LoadMPlayerFile, ResumeMPlayerFile, StopMPlayerFile;
//   - the wiiSet*() helpers that read WiiSettings (wiiSetVolNorm ...
//     wiiExtraFont) and SetMPlayerSettings;
//   - the play order: what plays when a file ends (shuffleList_vid,
//     VideoPlaylistGetNextShuffle, skipFile/skipDisplay, PlayVideoNext,
//     musicSkipRequested, FindNextFile).
// Their declarations stay where they were (wiimc.h, musicplaylist.h,
// player_events.h): this header only adds what the two new functions need.

void AllocMPlayerBuffer(); // MEM2 area and buffer for MPlayer's read cache (main, before the GUI)
void StartCacheThread();   // starts the cache thread (main, after the fonts)

// Play or >> with no song loaded (music bar, strip, music player): picks the
// first song of the playlist in the play order (shuffle: a random one) into
// loadedFile/loadedFileDisplay, whatever was played before and whatever the
// mode. Then the caller loads it (LoadNewFile). False: empty playlist.
// Main thread (fix286)
bool StartMusicPlaylist();

#endif
