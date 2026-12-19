/****************************************************************************
 * WiiMC+
 * A DVD copied as a folder (VIDEO_TS) in a folder list
 ***************************************************************************/

#ifndef _DVDFOLDER_H_
#define _DVDFOLDER_H_

/* The folder "name" in "dir" (dir ends with '/') holds a DVD: the movie's
   folder with VIDEO_TS in it, or VIDEO_TS itself. rel: what to open,
   relative to dir ("name/VIDEO_TS/VIDEO_TS.IFO"); shown: its name in the
   list (the movie's folder; for VIDEO_TS the folder it is in, "DVD" at the
   top of a device). false: an ordinary folder, or a place where looking
   would be slow (DLNA, FTP, the web) */
bool DvdFolderFind(const char *dir, const char *name, char *rel, int rellen,
                   char *shown, int shownlen);

#endif
