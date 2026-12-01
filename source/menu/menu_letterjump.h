/****************************************************************************
 * WiiMC+ new look: "Go to letter" (menu_letterjump.cpp)
 ***************************************************************************/
#ifndef _MENU_LETTERJUMP_H_
#define _MENU_LETTERJUMP_H_

int LetterIndex(const char *name); // 0 "#", 1-26 A-Z
#define LJ_PAGE_BASE 1000 // LetterJumpAsk: a page, LJ_PAGE_BASE + its number from 0

// the window "Go to...": a letter (LetterIndex), LJ_PAGE_BASE + a page,
// -1 closed. rows: rows on the screen (the pages)
int LetterJumpAsk(int rows);
// the first entry with that letter (or the page) at the top of the list and chosen
// (browser.pageIndex, selIndex). With the GUI suspended: the file list
// takes the selection of its rows while it runs. rows: rows on the screen
bool LetterJumpApply(int letter, int rows);

#endif
