/****************************************************************************
 * WiiMC
 *
 * songtitles.h
 * Song titles read from the tags, for "Settings - Music - Song Names"
 ***************************************************************************/

#ifndef _SONGTITLES_H_
#define _SONGTITLES_H_

// The title thread fills BROWSERENTRY.title and .track for the songs of the
// folder shown in the Music area, one song at a time, after the folder has
// been read. MenuBrowse() starts it with the Music list and MenuPlayer() with
// the player (it works only when SongTagsNeeded()); each stops it before
// tearing its screen down. The playlist entries get titles too.
void StartSongTitles();
void StopSongTitles();

// the tags are needed: Song Names is Song Title, or Music is sorted by track
bool SongTagsNeeded();

// title (UTF-8) and track number of an audio file from its ID3v2 or ID3v1
// tag. out = "" / track = 0 for what it has not; false if it has neither.
bool ReadSongTags(const char *path, char *out, int outlen, int *track);

// Tags already read, by full path (fix167): a folder read again (coming
// back from the player) gets its titles and tracks at once, without reading
// the tags again. true if the song was read before (out may be "" and
// track 0: it has none).
bool SongTagsLookup(const char *path, char *out, int outlen, int *track);

// true once after the thread has stored the tags of the whole folder shown:
// the Music list sorts it again (fix189)
bool SongTagsTakeResort();

// grows by one every time a title is stored (the player redraws its list)
unsigned int SongTitlesVersion();

#endif
