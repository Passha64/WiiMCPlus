/****************************************************************************
 * WiiMC+
 *
 * browse_area.cpp
 * What each browsing area shows: see browse_area.h
 ***************************************************************************/

#include "browse_area.h"
#include "menu.h" // MENU_BROWSE_*

//                                        videos audio  subs   tags   art    watched playlist
static const AreaShows videosArea      = { true,  false, true,  false, true,  true,  false };
static const AreaShows musicArea       = { false, true,  false, true,  true,  false, true  };
static const AreaShows onlineMediaArea = { true,  true,  false, false, false, false, false };
static const AreaShows nothing         = { false, false, false, false, false, false, false };

const AreaShows *AreaWhatItShows(int menu)
{
	switch(menu)
	{
		case MENU_BROWSE_VIDEOS:      return &videosArea;
		case MENU_BROWSE_MUSIC:       return &musicArea;
		case MENU_BROWSE_ONLINEMEDIA: return &onlineMediaArea;
		default:                      return &nothing;
	}
}
