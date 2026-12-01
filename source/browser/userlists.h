/****************************************************************************
 * WiiMC+ userlists.h
 * The user's own lists (24/11, the favourites of the radio): the .m3u files
 * of the lists folder (MyListsFolder, mylists.h), read and written here and
 * only here. "Favourites" is the first of them, its file is
 * Favourites.m3u; the others are named by the user ("Musica anni 80.m3u").
 * They are plain .m3u files: shown in My Lists, opened as every playlist,
 * and editable from the PC.
 *
 * An entry: its name (#EXTINF ...,Name), its address, its logo (tvg-logo).
 * The lines the user wrote that WiiMC does not know (other #EXTINF
 * attributes, #EXTVLCOPT, comments) are written back as they were.
 * An entry is found by its address and which copy of it it is (nth).
 * Saved with SafeWriteFile (safesave.h).
 *
 * Main thread only (files, maybe on a share).
 * The music will use the same lists later (user 24/11).
 *
 * Radio and TV apart (user 25/11): a list holds radios or TV channels,
 * written in its first line, #EXTM3U wiimc-list="radio" / "tv" (the way the
 * IPTV lists keep their own things there). Two favourites: Favourites.m3u
 * (radios, the file of before) and "Favourite channels.m3u". A list with
 * no kind yet gets one from its text once (UserListKind), never from the
 * network; when the text does not say, it stays UNKNOWN and the user is
 * asked the first time a station is saved from it.
 ***************************************************************************/
#ifndef _USERLISTS_H_
#define _USERLISTS_H_

#define USERLIST_FAVOURITES "Favourites"            // the radios: Favourites.m3u
#define USERLIST_FAV_CHANNELS "Favourite channels"  // the TV channels
#define USERLIST_NAME_LEN 64
#define USERLISTS_MAX 32

enum { USERLIST_ANY = -1, USERLIST_UNKNOWN = 0, USERLIST_RADIO = 1, USERLIST_TV = 2 };

// the lists that can be written (.m3u), by their file name without
// ".m3u", of a kind (USERLIST_ANY: all): the favourites of the kind first
// (also when they have no file yet), then the others in alphabetical order.
// Returns how many.
int UserListsGet(char names[][USERLIST_NAME_LEN], int max, int kind);
// the name to show for a list: the favourites in the menus' language
// ("Favourite radios", "Favourite channels")
const char *UserListShownName(const char *list);

// the kind of a list: its first line, or (once) its text: written into it.
// UNKNOWN when the text does not say or the file cannot be written (then
// not tried again until WiiMC starts again)
int UserListKind(const char *list);
bool UserListSetKind(const char *list, int kind);
const char *UserListFavouritesOf(int kind);

bool UserListHas(const char *list, const char *url);
// the file of a list (its path, as browser.dir has it when the list is open)
void UserListPath(const char *list, char *out, int len);
// the entries of a list in its order, name (as shown) and address (25/11:
// the radio of "Non-stop music" is chosen among the favourites). How many
struct UserListItem { char name[128]; char url[512]; };
int UserListEntries(const char *list, UserListItem *out, int max);
bool UserListsHaveAny(const char *url);          // the star full
// a new entry at the end (nothing when already there); the file is made
// when missing: also "a new list"
bool UserListAdd(const char *list, const char *name, const char *url, const char *logo);
// an entry: its address and which of the entries with that address it is
// (nth, from 0, in the order of the file: a list may have the same radio
// twice, user 25/11: the first one was renamed in place of the second)
bool UserListRemove(const char *list, const char *url, int nth = 0);
bool UserListRename(const char *list, const char *url, const char *name, int nth = 0);
bool UserListMove(const char *list, const char *url, int step, int nth = 0); // -1 up, +1 down
// a whole list (25/11): renamed (its file; false when the name is not good,
// another list has it, or it is Favourites) or deleted (its file and its
// copies of SafeWriteFile)
bool UserListRenameList(const char *list, const char *newName);
bool UserListDelete(const char *list);
bool UserListIsFavourites(const char *list);  // either of the two

// a path (browser.dir) that is one of these lists: its name in list
bool UserListFromPath(const char *path, char *list, int len);
// a name typed for a new list is good (not empty, no / \ : * ? " < > |)
bool UserListNameGood(const char *name);

#endif
