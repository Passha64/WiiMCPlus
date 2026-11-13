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

#endif
