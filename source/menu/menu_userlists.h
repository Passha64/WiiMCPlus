/****************************************************************************
 * WiiMC+ the user's lists on the screen (24/11, bozze r1-r6): what the star
 * of the radio and A held on a station of a list open. The lists are read
 * and written by browser/userlists (the only one that touches the files);
 * the panels are ChoicePanel (menu_choicepanel.h); the names are typed on
 * the keyboard (OnScreenKeyboard).
 *
 *  - the star: "Save to a list": Favourites, the user's lists (a box ticked
 *    where the station is already; A puts it in or takes it out, the panel
 *    stays open), "New list..." (a name on the keyboard: the list is made
 *    with the station in it);
 *  - A held on a station of a list (My Lists): "Options": Rename (only in
 *    that list), Remove from the list, Move up, Move down (the panel stays
 *    open while it moves).
 * Menu thread.
 ***************************************************************************/
#ifndef _MENU_USERLISTS_H_
#define _MENU_USERLISTS_H_

// the star: the panel with its right edge at right and its top at top; kind
// USERLIST_RADIO or USERLIST_TV (userlists.h): only the lists of that kind
void SaveToListPanel(const char *url, const char *name, const char *logo, int right, int top, int kind);

// the star of the TV bar: the channel playing (loadedFile) into the lists of
// channels, the panel over the video (menu thread: MPlayerMenu)
void SaveChannelPanel();

// A just pressed on the chosen entry (browser.selIndex, its row's top at top;
// rows: how many the list shows): held long on a station of a list of My
// Lists, its options (Save to a list..., Rename, Remove, Move up/down); on a
// list of My Lists, the list's (Rename list, Delete list). True when it was
// held and the options are done: the press does not open the entry
bool UserListsHoldA(int top, int rows);

#endif
