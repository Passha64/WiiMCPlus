/****************************************************************************
 * WiiMC
 * Tantric 2009-2012
 *
 * musicplaylist.h
 *
 * Music playlist
 ****************************************************************************/

#ifndef _MUSICPLAYLIST_H_
#define _MUSICPLAYLIST_H_

// Better move this later
BROWSERENTRY * VideoPlaylistGetNextShuffle();

BROWSERENTRY * MusicPlaylistGetNextShuffle();
int MusicPlaylistLoad();
BROWSERENTRY * MusicPlaylistFindIndex(char *path);
bool MusicPlaylistFind(BROWSERENTRY *index);
bool MusicPlaylistEnqueue(BROWSERENTRY *index);
void MusicPlaylistDequeue(BROWSERENTRY *index);
// every song of the folder shown ("+" held), in the order of the list;
// returns how many were added; songs (if not NULL) gets how many songs the
// folder has. fix172
int MusicPlaylistEnqueueAll(BROWSER *list, int *songs);
// empties the playlist but keeps the song playing (path of the loaded file;
// NULL or not in the playlist: empties it all). fix170
void MusicPlaylistClearExcept(const char *playing);
// the music player's "Remove" and "Move" (fix194): one song out of the
// playlist (the music goes on with the song after it), one song one place up
// (dir < 0) or down; false if it can't move further
void MusicPlaylistRemoveEntry(BROWSERENTRY *e);
bool MusicPlaylistMove(BROWSERENTRY *e, int dir);

// --- the song of the playlist that plays (docs/NAVIGATION.md) ---
// browserMusic.selIndex: the place of the song playing in the playlist,
// NULL when what plays is not a song of the playlist (a radio, a file opened
// by itself) or nothing plays. Read and changed only through these
BROWSERENTRY *MusicPlaylistCurrent();
void MusicPlaylistSetCurrent(BROWSERENTRY *e, const char *why);
void MusicPlaylistForget(const char *why);            // no song of the playlist plays
void MusicPlaylistFollow(char *file, const char *why); // the playlist's place of that file, or none
// after the current song, in this play order: the next one (now current) or
// NULL (none: nothing more to play). PLAY_SINGLE after a song, an empty
// playlist and a file not in the playlist give NULL; PLAY_LOOP the same song
BROWSERENTRY *MusicPlaylistAdvance(int order);

// --- the play order (user 25/11): two switches, as in the music apps ---
// Shuffle (WiiSettings.musicShuffle) and Repeat (WiiSettings.musicRepeat:
// REPEAT_OFF, REPEAT_ALL, REPEAT_ONE), and "Stop after this song" for one
// song of the queue (the old "Single"). MusicPlayOrder: the order for
// MusicPlaylistAdvance after the song playing; skip: ">>" pressed (it goes
// on to the next song even with Repeat one or Stop after)
int MusicPlayOrder(bool skip);
void MusicShuffleSwitch();              // on / off
void MusicRepeatSwitch();               // off -> all -> one -> off
void MusicStopAfter(BROWSERENTRY *e);   // stop when that song ends (NULL: not)
BROWSERENTRY *MusicStopsAfter();        // the song it stops after, or NULL

#endif
