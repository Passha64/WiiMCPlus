/****************************************************************************
 * WiiMC
 *
 * mylists.h
 * "My Lists" in Online Media: the playlist files of a folder (fix205)
 ***************************************************************************/

#ifndef _MYLISTS_H_
#define _MYLISTS_H_

// the folder of the lists: Settings - Online Media and Radio - Lists
// Folder, or <the folder of WiiMC>/lists
void MyListsFolder(char *out, int len);

// reads the folder again and puts its .m3u/.pls files in the folder
// "My Lists" of Online Media (nothing shown when it has none). Main thread,
// when Online Media shows its first level
void RefreshMyLists();

#endif
