/****************************************************************************
 * WiiMC+ new look: the line under the bar of the areas in the lists (see
 * menu_pathline.h). Moved from menu_browse.cpp unchanged in what it draws.
 ***************************************************************************/

#include <strings.h>
#include <stdio.h>
#include <string.h>

#include "libwiigui/gui.h"
#include "menu_internal.h"
#include "filelist.h"
#include "utils/gettext.h"
#include "video.h"
#include "menu_pathline.h"

#define SEP " \xe2\x80\xba " // " › ", 5 bytes

PathLine::PathLine(int m) :
	menu(m),
	pathTxt(NULL, LOOK_PATH, look.text2),
	pathLast(NULL, LOOK_PATH, look.text),
	pathFirst(NULL, LOOK_PATH, look.text2),
	sourcesImgOver(56, PATHBAR_H, look.sel, PATHBAR_H / 2),
	sourcesTip("Sources"),
	sourcesBtn(56, PATHBAR_H),
	sortAsc(nav_sort_asc_png), sortAscOver(nav_sort_asc_over_png),
	sortDesc(nav_sort_desc_png), sortDescOver(nav_sort_desc_over_png),
	sortImg(&sortAsc), sortImgOver(&sortAscOver),
	sortTip("Sort"),
	sortBox(PILL_W, SORT_H, look.pill, SORT_H / 2),
	sortBoxOver(PILL_W, SORT_H, look.pillOn, SORT_H / 2),
	sortLabel(NULL, 17, look.text),
	sortBtn(PILL_W, SORT_H),
	pageBox(PILL_W, PAGE_H, look.pillAlt, 12),
	pageBoxOver(PILL_W, PAGE_H, look.pillOn, 12),
	pageTxt(NULL, 17, look.text2),
	pageTip("Go to..."),
	pageArrowData(look_icon_dropdown_png),
	pageArrow(&pageArrowData),
	pageBtn(PILL_W, PAGE_H)
{
	pageShown[0] = 0;
	pathShown[0] = 0;
	pathInSource = false;
	pagePillW = 0;

	// the path (the drafts): "SMB prova › Anime › " lighter, the folder
	// where the list is in the text colour after it
	pathTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	pathLast.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	pathTxt.SetPosition(PATHBAR_X, PATHBAR_Y + PATHBAR_H / 2 - 240);
	// no limit of its own: SetPath shortens the folders in the middle so that
	// it fits with the last name (a limit here cut "Meiko Nakahara ›" and left
	// a hole before "Mint", photo of the user 25/11)

	// the Sources button: the name of the source, the first part of the
	// path, lit when pointed at (the drafts have no house; sized in SetPath)
	sourcesImgOver.SetRing(look.ring, 2);
	sourcesImgOver.SetAlpha(110);
	sourcesBtn.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	sourcesBtn.SetPosition(PATHBAR_X, PATHBAR_Y);
	sourcesBtn.SetImageOver(&sourcesImgOver);
	sourcesBtn.SetTooltip(&sourcesTip);
	sourcesBtn.SetTrigger(trigA);
	sourcesBtn.SetSelectable(false);
	sourcesBtn.SetVisible(false);
	sourcesBtn.SetState(STATE_DISABLED);

	// Sort (fix203, menu_sortmenu.cpp): a small icon (its direction) and the
	// order written ("A–Z"), on a pill as wide as it
	sortBox.SetRing(look.pillRing, 2); // the pills: roles of their own (27/11, WiiMC Classic)
	sortBoxOver.SetRing(look.pillRingOn, 2);
	sortImg.SetScale(0.5f);
	sortImgOver.SetScale(0.5f);
	sortImg.SetTint(look.text); // white pictures: in the ink of the theme (white on the Wii theme's white pill, user 25/11)
	sortImgOver.SetTint(look.text);
	sortImg.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	sortImgOver.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	sortImg.SetPosition(10, 0); // its glyph 2 px in: at 12, as the draft's
	sortImgOver.SetPosition(10, 0);
	sortLabel.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	sortLabel.SetPosition(12 + 20 + 6, 0); // after the icon (the drafts: 20 px, 6 apart)
	sortBtn.SetAlignment(ALIGN_RIGHT, ALIGN_TOP);
	sortBtn.SetPosition(-LOOK_MARGIN, PATHBAR_Y + (PATHBAR_H - SORT_H) / 2); // placed by PlacePills
	sortBtn.SetImage(&sortBox);
	sortBtn.SetImageOver(&sortBoxOver);
	sortBtn.SetIcon(&sortImg);
	sortBtn.SetIconOver(&sortImgOver);
	sortBtn.SetLabel(&sortLabel);
	sortBtn.SetTooltip(&sortTip);
	sortBtn.SetTrigger(trigA);
	sortBtn.SetSelectable(false);

	// the page ("2/5 ▾"): a button, it opens "Go to..." (menu_letterjump.cpp)
	pageBox.SetRing(look.pillRing, 2);
	pageBoxOver.SetRing(look.pillRingOn, 2);
	pageBtn.SetAlignment(ALIGN_RIGHT, ALIGN_TOP);
	pageBtn.SetPosition(-LOOK_MARGIN, PATHBAR_Y + (PATHBAR_H - PAGE_H) / 2);
	pageBtn.SetImage(&pageBox);
	pageBtn.SetImageOver(&pageBoxOver);
	pageBtn.SetLabel(&pageTxt);
	pageTxt.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	pageTxt.SetPosition(8, 0);
	// a small triangle down (the drafts' ▾; the font has none)
	pageArrow.SetTint(look.text2);
	pageArrow.SetAlignment(ALIGN_RIGHT, ALIGN_MIDDLE);
	pageArrow.SetPosition(-4, 0);
	pageBtn.SetIcon(&pageArrow);
	pageBtn.SetTooltip(&pageTip);
	pageBtn.SetTrigger(trigA);
	pageBtn.SetSelectable(false);
	pageBtn.SetVisible(false); // shown when the list has more than one page
	pageBtn.SetState(STATE_DISABLED);

	SortChanged();
}

int PathMiddle(char *out, int len, const char *middle, int keep)
{
	int n = 0;
	if(!middle || !middle[0])
	{
		if(out && len > 0) out[0] = 0;
		return 0;
	}
	n = 1;
	for(const char *q = strstr(middle, SEP); q; q = strstr(q + 1, SEP))
		n++;
	if(!out || len <= 0)
		return n;
	if(keep >= n)
	{
		snprintf(out, len, "%s", middle);
		return n;
	}
	// the start of the last "keep" folders
	const char *from = middle;
	for(int skip = n - keep; skip > 0; skip--)
		from = strstr(from, SEP) + 5;
	if(keep > 0)
		snprintf(out, len, "\xe2\x80\xa6%s%s", SEP, from);
	else
		snprintf(out, len, "\xe2\x80\xa6");
	return n;
}

void PathLine::SetPath(const char *whole, bool inSource)
{
	snprintf(pathShown, sizeof(pathShown), "%s", whole ? whole : "");
	pathInSource = inSource;
	FitPath();
}

// the room is what the pills leave, measured (user 25/11: "MOODS" ended
// under the "Track" pill, wider than the fixed room kept for two small ones)
void PathLine::FitPath()
{
	const char *whole = pathShown;
	bool inSource = pathInSource;
	// the last part after the last " › ": in the text colour
	char head[400];
	snprintf(head, sizeof(head), "%s", whole);
	const char *last = whole;
	char *sep = NULL;
	for(char *q = strstr(head, SEP); q; q = strstr(q + 1, SEP))
		sep = q;
	if(sep)
	{
		last = whole + (sep - head) + 5;
		sep[5] = 0; // the head keeps " › "
	}
	else
		head[0] = 0;
	int px = PATHBAR_X;
	// the Sources button over the name of the source
	{
		char first[400];
		snprintf(first, sizeof(first), "%s", whole);
		char *cut = strstr(first, SEP);
		if(cut) *cut = 0;
		pathFirst.SetText(first);
		int fw = pathFirst.GetTextWidth() + 16;
		sourcesBtn.SetSize(fw, PATHBAR_H);
		sourcesImgOver.SetSize(fw, PATHBAR_H);
		sourcesBtn.SetPosition(PATHBAR_X - 8, PATHBAR_Y);
	}
	// too long with the pills: the folders between the source and the last
	// name become "…", from the left (PathMiddle)
	char lastPlain[300];
	snprintf(lastPlain, sizeof(lastPlain), "%s", last);
	pathLast.SetMaxWidth(0);
	pathLast.SetText(lastPlain);
	int pills = sortBtn.GetWidth() + 10 + (pagePillW ? pagePillW + 10 : 0);
	int room = screenwidth - LOOK_MARGIN - pills - px;
	pathTxt.SetText(head[0] ? head : NULL);
	char *firstSep = head[0] ? strstr(head, SEP) : NULL;
	if(firstSep && pathTxt.GetTextWidth() + pathLast.GetTextWidth() > room)
	{
		// head = "source › middle › ": the middle without its last " › "
		char middle[400], src[400], shortMid[400], h[400];
		snprintf(src, sizeof(src), "%.*s", (int)(firstSep - head), head);
		snprintf(middle, sizeof(middle), "%s", firstSep + 5);
		int ml = strlen(middle);
		if(ml >= 5 && strcmp(middle + ml - 5, SEP) == 0)
			middle[ml - 5] = 0;
		int n = PathMiddle(NULL, 0, middle, 0);
		for(int keep = n - 1; keep >= 0; keep--)
		{
			PathMiddle(shortMid, sizeof(shortMid), middle, keep);
			snprintf(h, sizeof(h), "%s%s%s%s", src, SEP, shortMid, SEP);
			pathTxt.SetText(h);
			if(pathTxt.GetTextWidth() + pathLast.GetTextWidth() <= room)
				break;
		}
		if(middle[0])
			snprintf(head, sizeof(head), "%s", h);
		else
			pathTxt.SetText(head);
	}
	pathTxt.SetPosition(px, PATHBAR_Y + PATHBAR_H / 2 - 240);
	int hw = head[0] ? pathTxt.GetTextWidth() : 0;
	pathLast.SetPosition(px + hw, PATHBAR_Y + PATHBAR_H / 2 - 240);
	int lastMax = room - hw;
	pathLast.SetMaxWidth(lastMax);
	// the last name: a playlist without ".m3u", and one too long ends with
	// "..." (it was cut in the middle of a letter: "radio.m3", photo 21/11)
	char lastBuf[300];
	snprintf(lastBuf, sizeof(lastBuf), "%s", last);
	char *ext = strrchr(lastBuf, '.');
	if(ext && (!strcasecmp(ext, ".m3u") || !strcasecmp(ext, ".m3u8") || !strcasecmp(ext, ".pls")))
		*ext = 0;
	pathLast.SetText(lastBuf);
	int n = strlen(lastBuf);
	while(n > 0 && pathLast.GetTextWidth() > lastMax)
	{
		do n--; while(n > 0 && (lastBuf[n] & 0xC0) == 0x80); // whole UTF-8 letters
		while(n > 0 && lastBuf[n - 1] == ' ') n--;
		snprintf(lastBuf + n, sizeof(lastBuf) - n, "...");
		pathLast.SetText(lastBuf);
	}
	sourcesBtn.SetVisible(inSource);
	sourcesBtn.SetState(inSource ? STATE_DEFAULT : STATE_DISABLED);
}

void PathLine::SetPage(const char *p)
{
	if(!p)
		p = "";
	if(strcmp(p, pageShown) == 0)
		return;
	snprintf(pageShown, sizeof(pageShown), "%s", p);
	pageTxt.SetText(p[0] ? p : NULL);
	PlacePills();
	pageBtn.SetVisible(p[0] != 0);
	pageBtn.SetState(p[0] ? STATE_DEFAULT : STATE_DISABLED);
}

void PathLine::SortChanged()
{
	UpdateSortButton(menu, &sortImg, &sortImgOver, &sortTip, &sortAsc, &sortAscOver, &sortDesc, &sortDescOver);
	char t[32];
	SortPillLabel(menu, t, sizeof(t));
	sortLabel.SetText(t);
	int w = 12 + 20 + 6 + sortLabel.GetTextWidth() + 12;
	sortBtn.SetSize(w, SORT_H);
	sortBox.SetSize(w, SORT_H);
	sortBoxOver.SetSize(w, SORT_H);
	if(pathShown[0])
		FitPath(); // the pill got wider or narrower ("A–Z", "Track")
}

// the drafts: "1/5 ▾" on the right (28 px high, a ring, no fill), Sort
// (32 px, filled) 10 px left of it; without pages Sort is on the right
void PathLine::PlacePills()
{
	int pw = 0;
	if(pageShown[0])
	{
		pw = 8 + pageTxt.GetTextWidth() + pageArrow.GetWidth() + 2; // the drafts: "1/5 ▾" 52 px
		pageBtn.SetSize(pw, PAGE_H);
		pageBox.SetSize(pw, PAGE_H);
		pageBoxOver.SetSize(pw, PAGE_H);
	}
	sortBtn.SetPosition(-(LOOK_MARGIN + (pw ? pw + 10 : 0)), PATHBAR_Y + (PATHBAR_H - SORT_H) / 2);
	if(pw != pagePillW)
	{
		pagePillW = pw;
		FitPath(); // less or more room for the path
	}
}

void PathLine::AppendTo(GuiWindow *w, bool showSort)
{
	w->Append(&pathTxt);
	w->Append(&pathLast);
	w->Append(&sourcesBtn);
	w->Append(&pageBtn);
	if(showSort)
		w->Append(&sortBtn);
}

void PathLine::RemoveFrom(GuiWindow *w)
{
	w->Remove(&pathTxt);
	w->Remove(&pathLast);
	w->Remove(&sourcesBtn);
	w->Remove(&pageBtn);
	w->Remove(&sortBtn);
}
