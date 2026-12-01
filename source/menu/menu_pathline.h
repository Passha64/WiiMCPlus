/****************************************************************************
 * WiiMC+ new look: the line under the bar of the areas in the lists
 * (menu_pathline.cpp): the path "SMB prova › Anime › Golden Boy" (its first
 * part goes back to the Sources), the Sort pill ("A–Z") and the page pill
 * ("1/5", Go to...). Built here so the Wii (menu_browse.cpp) and the
 * simulator (tools/sim) put the same line on the screen.
 ***************************************************************************/
#ifndef _MENU_PATHLINE_H_
#define _MENU_PATHLINE_H_

#include "libwiigui/gui.h"
#include "look/look.h"

#define PATHBAR_H   36          // the line (fix321; new look: under the bar of the areas)
#define PILL_W      64          // the Sort and page pills (their first width)
#define SORT_H      32          // the drafts: Sort 32 px high, the page 28
#define PAGE_H      28
#define PATHBAR_Y   LOOK_NAV_Y  // its top: under the bar of the areas
#define PATHBAR_X   LOOK_MARGIN // its left edge (CRT overscan)

// The folders in the middle of a path, shortened (user 25/11: the name at
// the end is what one wants to read, "Meiko N" without "Mint", "On" without
// the station). middle: "a › b › c"; keep: how many folders of its end stay,
// the others become "…" ("… › c"); keep >= their number: middle as it is.
// Returns how many folders middle has.
int PathMiddle(char *out, int len, const char *middle, int keep);

struct PathLine
{
	int menu;
	// the path
	GuiText pathTxt;            // "SMB prova › Anime › ", lighter
	GuiText pathLast;           // "Golden Boy", in the text colour
	GuiText pathFirst;          // only to measure the first part
	LookBox sourcesImgOver;
	GuiTooltip sourcesTip;
	GuiButton sourcesBtn;       // over the first part: back to the Sources
	// Sort
	GuiImageData sortAsc, sortAscOver, sortDesc, sortDescOver;
	GuiImage sortImg, sortImgOver;
	GuiTooltip sortTip;
	LookBox sortBox, sortBoxOver;
	GuiText sortLabel;
	GuiButton sortBtn;
	// the page
	LookBox pageBox, pageBoxOver;
	GuiText pageTxt;
	GuiTooltip pageTip;
	GuiImageData pageArrowData;
	GuiImage pageArrow;
	GuiButton pageBtn;
	char pageShown[16];
	char pathShown[400];        // the path as given (SetPath): fitted again when the pills change
	bool pathInSource;
	int pagePillW;              // the page pill's width (0: hidden)

	PathLine(int menu);
	// the path as BrowserPathLabel makes it ("" or NULL: the list of sources)
	void SetPath(const char *whole, bool inSource);
	// "2/5", or "" (one page: the pill hides)
	void SetPage(const char *p);
	// the order changed: icon, tooltip and text of the Sort pill
	void SortChanged();
	void PlacePills(); // the page pill on the right, Sort left of it (and the path fitted again)
	void FitPath();    // the path in the room left of the pills (the folders in the middle shortened)
	void AppendTo(GuiWindow *w, bool showSort);
	void RemoveFrom(GuiWindow *w);
};

#endif
