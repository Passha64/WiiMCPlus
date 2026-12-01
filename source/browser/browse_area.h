/****************************************************************************
 * WiiMC+
 *
 * browse_area.h
 * What each browsing area shows (Videos, Music, Online Media): one rule of
 * the navigation. The folder reading (fileop.cpp) and the file filter
 * (filetypes.cpp) ask here instead of looking at menuCurrent themselves
 * ("pezza" 7 of 18/11, docs/WHERE-TO-LOOK.md).
 ***************************************************************************/

#ifndef _BROWSE_AREA_H_
#define _BROWSE_AREA_H_

typedef struct
{
	bool videos;       // video files are listed
	bool audio;        // audio files are listed
	bool subtitles;    // subtitle files are kept with the videos (not listed)
	bool songTags;     // song names and track numbers from the tags
	bool artwork;      // a thumbnail (.jpg next to the file), if the setting is on
	bool watchedMark;  // the "watched" mark on a file with a restore point
	bool playlistMark; // the mark of a song in the music playlist
} AreaShows;

// menu: MENU_BROWSE_VIDEOS, MENU_BROWSE_MUSIC, MENU_BROWSE_ONLINEMEDIA;
// any other: nothing
const AreaShows *AreaWhatItShows(int menu);

#endif
