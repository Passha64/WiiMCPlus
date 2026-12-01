/****************************************************************************
 * libwiigui
 *
 * Tantric 2009-2012
 *
 * gui_filebrowser.cpp
 *
 * GUI class definitions
 ***************************************************************************/

#include "pointer.h"
#include "gui.h"
#include "filebrowser.h"
#include "look/look.h" // the rows are drawn boxes of the theme (new look)
#include <ogc/lwp_watchdog.h> // gettime: FreeOrphanClick

GuiFileBrowser::GuiFileBrowser(int w, int s)
{
	width = w;
	memset(clickedAt, 0, sizeof(clickedAt));
	// s rows of 32 pixels were planned: with a bigger Row Size fewer, taller (fix322)
	// a list keeps the Row Size it was made with (rows and text together)
	rowH = ListRowHeight();
	textSize = ListTextSize();
	size = s * 32 / rowH < 1 ? 1 : s * 32 / rowH;
	height = size*rowH;
	fileBrowserRows = size;
	selectedItem = 0;
	selectable = true;
	listChanged = false;
	focus = 0; // allow focus

	trigA = new GuiTrigger;
	trigA->SetSimpleTrigger(-1, WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A, PAD_BUTTON_A, CTR_BUTTON_A);

	trigHeldA = new GuiTrigger;
	trigHeldA->SetHeldTrigger(-1, WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A, PAD_BUTTON_A, CTR_BUTTON_A);

	bgBrowseEntry = new GuiImageData(bg_entry_png);
	bgBrowseEntryOver = new GuiImageData(bg_entry_over_png);
	iconFolder = new GuiImageData(look_icon_folder_png);
	iconList = new GuiImageData(look_icon_list_png);
	iconStar = new GuiImageData(look_icon_radio_fav_png); // the favourite radios (25/11)
	iconStarTV = new GuiImageData(look_icon_tv_fav_png);
	iconRadio = new GuiImageData(look_icon_radio_png);
	iconTV = new GuiImageData(look_icon_tv_png);
	iconGlobe = new GuiImageData(look_icon_globe_png);
	iconFolderChecked = new GuiImageData(look_icon_folder_checked_png);
	iconFile = new GuiImageData(look_icon_file_png);
	iconVideo = new GuiImageData(look_icon_video_png);
	iconFileChecked = new GuiImageData(look_icon_file_checked_png);
	iconCheck = new GuiImageData(look_icon_check_png);
	iconPlay = new GuiImageData(look_icon_play_png);
	iconSD = new GuiImageData(look_icon_sd_png);
	iconUSB = new GuiImageData(look_icon_usb_png);
	iconDVD = new GuiImageData(look_icon_dvd_png);
	iconSMB = new GuiImageData(look_icon_smb_png);
	iconFTP = new GuiImageData(look_icon_ftp_png);

	// the scroll bar, as the Mac's (gui_scrollbar.cpp): where the arrows,
	// the track and the box were
	scrollbar = new GuiScrollbar(height);
	scrollbar->SetParent(this);
	scrollbar->SetAlignment(ALIGN_RIGHT, ALIGN_TOP);
	scrollbar->SetPosition(-30, 0); // the drafts: right of the rows, its bars at x 587-600

	for(int i=0; i<size; i++)
		MakeEntry(i);
}

GuiFileBrowser::~GuiFileBrowser()
{
	delete scrollbar;

	delete bgBrowseEntry;
	delete bgBrowseEntryOver;
	delete iconFolder;
	delete iconList;
	delete iconStar;
	delete iconStarTV;
	delete iconRadio;
	delete iconTV;
	delete iconGlobe;
	delete iconFolderChecked;
	delete iconFile;
	delete iconVideo;
	delete iconFileChecked;
	delete iconCheck;
	delete iconPlay;
	delete iconSD;
	delete iconUSB;
	delete iconDVD;
	delete iconSMB;
	delete iconFTP;

	delete trigA;
	delete trigHeldA;

	for(int i=0; i<size; i++)
	{
		delete fileListText[i];
		delete fileList[i];
		delete fileListBg[i];
		delete fileListBgOver[i];
		delete fileListIcon[i];
		delete badgeTxt[i];
		delete badgeBox[i];
	}
}

// overloaded new operator
void *GuiFileBrowser::operator new(size_t size)
{
	void *p = gui_malloc(size);

	if (!p)
	{
		bad_alloc ba;
		throw ba;
	}
	return p;
}

// overloaded delete operator
void GuiFileBrowser::operator delete(void *p)
{
	gui_free(p);
}

// overloaded new operator for arrays
void *GuiFileBrowser::operator new[](size_t size)
{
	void *p = gui_malloc(size);

	if (!p)
	{
		bad_alloc ba;
		throw ba;
	}
	return p;
}

// overloaded delete operator for arrays
void GuiFileBrowser::operator delete[](void *p)
{
	gui_free(p);
}

void GuiFileBrowser::MakeEntry(int i)
{
	fileListText[i] = new GuiText(NULL, textSize, look.text);
	fileListText[i]->SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	// fix322: the icons (32 pixels) grow with the text, the name moves right
	// the drafts: the icons about 22 px at text 20; the Compact text went from
	// 18 to 16 (user 01/12), the icons stay as at 18
	float iconScale = (textSize < 18 ? 18 : textSize) / 22.0f;
	// new look: never taller than the row box less 4 px above and below (at
	// textSize 20 the icon was 35 px in a 32 px box and touched its edges;
	// the user, 20/11: icons not aligned)
	int boxH = rowH - LOOK_ROW_GAP;
	if(32 * iconScale > boxH - 8)
		iconScale = (boxH - 8) / 32.0f;
	int iconSize = (int)(32 * iconScale);
	fileListText[i]->SetPosition(iconSize,-2);
	fileListText[i]->SetMaxWidth(width-150);

	// new look (docs/LOOK.md): each row a box of the theme, every other one
	// a little different; the chosen one lighter with a ring. The rows go
	// from the margin to the scroll bar, 4 px apart
	int rowW = RowWidth();
	fileListBg[i] = new LookBox(rowW, rowH - LOOK_ROW_GAP, (i & 1) ? look.rowAlt : look.row);
	fileListBgOver[i] = new LookBox(rowW, rowH - LOOK_ROW_GAP, look.sel);
	// Compact rows (28 px boxes, user 01/12): a thinner ring, the normal one
	// was too thick for them
	bool compact = rowH <= 32;
	bool medium = !compact && rowH <= 40; // Medium rows (36 px boxes, user 01/12): between the two
	((LookBox *)fileListBgOver[i])->SetRing(look.ring, compact || medium ? 2 : LOOK_RING);
	if(compact || medium) // and smaller round corners (user 01/12): 10 is for the 44 px boxes
	{
		((LookBox *)fileListBg[i])->SetRadius(compact ? 6 : 8);
		((LookBox *)fileListBgOver[i])->SetRadius(compact ? 6 : 8);
	}

	fileListIcon[i] = new GuiImage;
	fileListIcon[i]->SetScale(iconScale); // GetLeft/GetTop keep its corner in place
	// Compact rows (user 01/12, compared with WiiMC-SS): the icon nearer the
	// edge and the name nearer the icon, more room for the name
	int iconX = compact ? 10 : medium ? 13 : 16, nameGap = compact ? 8 : medium ? 12 : 17;
	fileListIcon[i]->SetPosition(iconX, (rowH - LOOK_ROW_GAP - iconSize) / 2);
	// the drafts: the name at 62 px in the row, 2 px up in the normal rows;
	// in the Compact ones on the middle of the icon (user 01/12: "icon and
	// title at different heights")
	fileListText[i]->SetPosition(iconX + iconSize + nameGap, compact || medium ? 0 : -LOOK_ROW_GAP / 2);
	fileListText[i]->SetMaxWidth(rowW - iconX - iconSize - nameGap - 12);

	// the drafts: "watched" on a small pill at the right of the row (a
	// video with a restore point; before: a check in place of the icon)
	badgeTxt[i] = new GuiText("watched", LOOK_TEXT2, look.text); // the drafts: white on the pills' colour
	int bw = badgeTxt[i]->GetTextWidth() + 16;
	badgeBox[i] = new LookBox(bw, compact ? 20 : medium ? 22 : 24, look.track, 6);
	badgeBox[i]->SetAlignment(ALIGN_RIGHT, ALIGN_MIDDLE);
	badgeBox[i]->SetPosition(-10, 0);
	badgeBox[i]->SetVisible(false);
	badgeTxt[i]->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	badgeTxt[i]->SetPosition(0, -1);
	badgeTxt[i]->SetVisible(false);
	textMaxW = rowW - iconX - iconSize - nameGap - 12;
	rowsWide = false; // the rows are made narrow (FitRows)
	textMaxWBadge = textMaxW - bw - 10;

	fileList[i] = new GuiButton(rowW, rowH - LOOK_ROW_GAP);
	fileList[i]->SetParent(this);
	fileList[i]->SetLabel(fileListText[i]);
	fileList[i]->SetImage(fileListBg[i]);
	fileList[i]->SetImageOver(fileListBgOver[i]);
	fileList[i]->SetIcon(fileListIcon[i]);
	fileList[i]->SetPosition(LOOK_MARGIN, rowH*i);
	badgeBox[i]->SetParent(fileList[i]);
	badgeTxt[i]->SetParent(badgeBox[i]);
	fileList[i]->SetTrigger(trigA);
	fileList[i]->SetVisible(false);
	fileList[i]->SetState(STATE_DISABLED);
}

void GuiFileBrowser::ResetState()
{
	for(int i=0; i<size; i++)
		fileList[i]->ResetState();

	// the first row, as before for the arrows; with the pointer in use the
	// row under it at once: the first one lit for a moment and then the
	// pointer's was a jump (user 25/11)
	int first = 0;
	WPADData *wp = userInput[0].wpad;
	if(wp && wp->ir.valid && !PointerHoverPaused(wp))
	{
		BrowserLock();
		int shown = browser.numEntries - browser.pageIndex;
		BrowserUnlock();
		for(int i = 0; i < size && i < shown; i++)
			if(fileList[i]->IsInside((int)wp->ir.x, (int)wp->ir.y))
				first = i;
		if(first)
		{
			// the menu reads the chosen entry: the same row
			BrowserLock();
			BROWSERENTRY *e = PositionToEntry(&browser, browser.pageIndex + first);
			if(e)
				browser.selIndex = e;
			else
				first = 0;
			BrowserUnlock();
		}
	}
	fileList[first]->SetState(STATE_SELECTED);
	selectedItem = first;
	if(first)
		printf("browser: the row under the pointer chosen: %d\n", first);
	stateChan = -1;
	state = STATE_DEFAULT;
	listChanged = true;
}

void GuiFileBrowser::TriggerUpdate()
{
	BrowserLock(); // selIndex can be freed by another thread
	if(browser.selIndex)
	{
		int pos = browser.selIndex->pos - browser.pageIndex;

		if(pos >= 0 && pos < size)
			selectedItem = pos;
	}
	BrowserUnlock();

	listChanged = true;
}

void GuiFileBrowser::SetRightCutoff()
{
	// the list is already as wide as the room left by the pictures panel:
	// nothing to cut from the drawn rows (new look)
}

// the rows: from the margin to the scroll bar (new look)
int GuiFileBrowser::RowWidth()
{
	return width - LOOK_MARGIN - 64; // up to the scroll bar, 12 px before it (the drafts: rows to x 576)
}

// the drafts (tema-Sorgenti): a list that fits in the page has no scroll
// bar, its rows go to the right margin (x 604)
void GuiFileBrowser::FitRows()
{
	bool wide = browser.numEntries <= size;
	if(wide == rowsWide)
		return;
	rowsWide = wide;
	int w = wide ? width - 2 * LOOK_MARGIN : RowWidth();
	int d = wide ? w - RowWidth() : RowWidth() - (width - 2 * LOOK_MARGIN);
	int h = rowH - LOOK_ROW_GAP;
	for(int i = 0; i < size; i++)
	{
		((LookBox *)fileListBg[i])->SetSize(w, h);
		((LookBox *)fileListBgOver[i])->SetSize(w, h);
		fileList[i]->SetSize(w, h);
	}
	textMaxW += d;
	textMaxWBadge += d;
}

void GuiFileBrowser::ChangeSize(int newsize)
{
	newsize = newsize * 32 / rowH; // given in rows of 32 pixels (fix322), with the height of this list
	if(newsize < 1)
		newsize = 1;
	if(newsize == size)
		return;
	
	if(newsize < size)
	{
		for(int i=newsize; i<size; i++)
		{
			delete fileListText[i];
			delete fileList[i];
			delete fileListBg[i];
			delete fileListBgOver[i];
			delete fileListIcon[i];
			delete badgeTxt[i];
			delete badgeBox[i];
		}
	}
	else
	{
		for(int i=size; i<newsize; i++)
			MakeEntry(i);
	}
	size = newsize;
	fileBrowserRows = size;
	height = size*rowH;
	scrollbar->SetHeight(height);
	listChanged = true;
}

void GuiFileBrowser::Draw()
{
	if(!this->IsVisible())
		return;
	if(listChanged && state == STATE_DISABLED)
		RefreshDisabled();

	for(int i=0; i<size; ++i)
	{
		fileList[i]->Draw();
		if(fileList[i]->IsVisible() && badgeBox[i]->IsVisible())
		{
			badgeBox[i]->Draw();
			badgeTxt[i]->Draw();
		}
	}

	bool pointed = userInput[0].wpad->ir.valid && this->IsInside(userInput[0].wpad->ir.x, userInput[0].wpad->ir.y);
	scrollbar->DrawShown(scrollbar->Shown(pointed));
	this->UpdateEffects();
}

// the text and the icon of row i for entry (NULL: the row is hidden).
// From Update, and from Draw while the list is disabled under a panel
// (RefreshDisabled)
void GuiFileBrowser::FillRow(int i, struct _bentry *entry)
{
	char disp[255];
	if(entry)
	{
		if(fileList[i]->GetState() == STATE_DISABLED)
			fileList[i]->SetState(STATE_DEFAULT);

		fileList[i]->SetVisible(true);

		GetDisplay(entry, disp, 255);
		fileListText[i]->SetText(disp);

		// white icons in the colours of the theme (new look): what
		// plays in the accent colour, the rest as the small text
		fileListIcon[i]->SetTint(entry->icon == ICON_PLAY || entry->icon == ICON_STAR || entry->icon == ICON_STAR_TV ? look.accent : look.text); // the drafts: white icons
		{
			bool watched = (entry->icon == ICON_CHECK);
			badgeBox[i]->SetVisible(watched);
			badgeTxt[i]->SetVisible(watched);
			fileListText[i]->SetMaxWidth(watched ? textMaxWBadge : textMaxW);
		}
		switch(entry->icon)
		{
			case ICON_FOLDER:
				fileListIcon[i]->SetImage(iconFolder);
				break;
			case ICON_FOLDER_CHECKED:
				fileListIcon[i]->SetImage(iconFolderChecked);
				break;
			case ICON_FILE:
				fileListIcon[i]->SetImage(iconFile);
				break;
			case ICON_FILE_CHECKED:
				fileListIcon[i]->SetImage(iconFileChecked);
				break;
			case ICON_CHECK: // new look: a video, with "watched" (below)
				fileListIcon[i]->SetImage(iconVideo);
				break;
			case ICON_PLAY:
				fileListIcon[i]->SetImage(iconPlay);
				break;
			case ICON_VIDEO:
				fileListIcon[i]->SetImage(iconVideo);
				break;
			case ICON_SD:
				fileListIcon[i]->SetImage(iconSD);
				break;
			case ICON_USB:
				fileListIcon[i]->SetImage(iconUSB);
				break;
			case ICON_DVD:
				fileListIcon[i]->SetImage(iconDVD);
				break;
			case ICON_SMB:
				fileListIcon[i]->SetImage(iconSMB);
				break;
			case ICON_FTP:
				fileListIcon[i]->SetImage(iconFTP);
				break;
			case ICON_STAR:
				fileListIcon[i]->SetImage(iconStar);
				break;
			case ICON_STAR_TV:
				fileListIcon[i]->SetImage(iconStarTV);
				break;
			case ICON_RADIO:
				fileListIcon[i]->SetImage(iconRadio);
				break;
			case ICON_TV:
				fileListIcon[i]->SetImage(iconTV);
				break;
			default:
				// the drafts (pref-Online, home-Elenco): a list (.m3u,
				// .pls) its icon, an address the globe of Online Media
				if(entry->type == TYPE_PLAYLIST)
					fileListIcon[i]->SetImage(iconList);
				else if((entry->file && strstr(entry->file, "://")) || (entry->url && strstr(entry->url, "://")))
					fileListIcon[i]->SetImage(iconGlobe);
				else
					fileListIcon[i]->SetImage(NULL);
				break;
		}
	}
	else
	{
		fileList[i]->SetVisible(false);
		fileList[i]->SetState(STATE_DISABLED);
	}
}

// the list changed while it is disabled (a panel over it: the options of a
// station moved it, 24/11): Update does not run for a disabled window, so
// the rows are filled here, on the GUI thread, without the keys and the
// pointer; the chosen row shows as chosen
void GuiFileBrowser::RefreshDisabled()
{
	BrowserLock();
	BROWSERENTRY *entry = PositionToEntry(&browser, browser.pageIndex);
	for(int i = 0; i < size; ++i)
	{
		FillRow(i, entry);
		if(entry)
			fileList[i]->SetState(i == selectedItem ? STATE_SELECTED : STATE_DISABLED);
		if(entry) entry = entry->next;
	}
	BrowserUnlock();
	scrollbar->SetList(browser.numEntries, size, browser.pageIndex);
	listChanged = false;
}

// A row pressed stays CLICKED until the menu (menu_browse.cpp) takes the
// press, at once in its loop. One left CLICKED (the press came while the
// menu was elsewhere) kept the selection on itself every frame: the pointer
// chose no row until an arrow reset it (user 25/11, video of DLNA > Musica).
// After ORPHAN_MS untaken it goes back to SELECTED, logged
#define ORPHAN_MS 2000

void GuiFileBrowser::FreeOrphanClick(int i)
{
	if(fileList[i]->GetState() != STATE_CLICKED)
	{
		clickedAt[i] = 0;
		return;
	}
	u64 now = gettime();
	if(clickedAt[i] == 0)
	{
		clickedAt[i] = now;
		return;
	}
	if(diff_msec(clickedAt[i], now) < ORPHAN_MS)
		return;
	clickedAt[i] = 0;
	fileList[i]->ResetState();
	fileList[i]->SetState(STATE_SELECTED, -1);
	printf("browser: row %d was pressed but the menu never took it: freed\n", i);
}

void GuiFileBrowser::Update(GuiTrigger * t)
{
	if(state == STATE_DISABLED || !t)
		return;

	int newIndex;

	ListSeen(fileList[0]->GetTop(), rowH, size); // for the test scenarios ("punta-riga")

	// the scroll bar: a click, a drag, a page (gui_scrollbar.cpp)
	scrollbar->SetList(browser.numEntries, size, browser.pageIndex);
	FitRows();
	scrollbar->Update(t);
	newIndex = scrollbar->TakeFirst();
	if(newIndex >= 0 && newIndex != browser.pageIndex)
	{
		browser.pageIndex = newIndex;
		listChanged = true;
		focus = false;
	}

	if(t->Right())
	{
		if(browser.pageIndex < browser.numEntries && browser.numEntries > size)
		{
			newIndex = browser.pageIndex + size;
			if(newIndex+size >= browser.numEntries)
				newIndex = browser.numEntries-size;

			if(newIndex < 0)
				newIndex = 0;

			browser.pageIndex = newIndex;
			listChanged = true;
		}
	}
	else if(t->Left())
	{
		if(browser.pageIndex > 0)
		{
			newIndex = browser.pageIndex - size;

			if(newIndex < 0)
				newIndex = 0;

			browser.pageIndex = newIndex;
			listChanged = true;
		}
	}
	else if(t->Down())
	{
		PointerKeyNav(t->wpad); // fix321: the resting pointer does not take the row back
		if(browser.pageIndex + selectedItem + 1 < browser.numEntries)
		{
			if(selectedItem == size-1)
			{
				// move list down by 1
				++browser.pageIndex;
				listChanged = true;
			}
			else if(fileList[selectedItem+1]->IsVisible())
			{
				fileList[selectedItem]->ResetState();
				fileList[++selectedItem]->SetState(STATE_SELECTED, -1);
			}
		}
	}
	else if(t->Up())
	{
		PointerKeyNav(t->wpad);
		if(selectedItem == 0 &&	browser.pageIndex + selectedItem > 0)
		{
			// move list up by 1
			--browser.pageIndex;
			listChanged = true;
		}
		else if(selectedItem > 0)
		{
			fileList[selectedItem]->ResetState();
			fileList[--selectedItem]->SetState(STATE_SELECTED, -1);
		}
	}

	// the list can be emptied or sorted by another thread while it is drawn
	BrowserLock();
	BROWSERENTRY *entry = PositionToEntry(&browser, browser.pageIndex);

	// Sticky Rows: the pointer just past the selected row still counts as on
	// it (pointer.h); the rows read rowT, the rest of the list reads t
	GuiTrigger stickT;
	GuiTrigger *rowT = t;
	if(!listChanged && selectedItem >= 0 && selectedItem < size &&
		PointerStickToRow(t, fileList[selectedItem], &stickT))
		rowT = &stickT;
	// after the arrow buttons, the resting pointer selects nothing (fix321)
	GuiTrigger pausedT; // the rows see the pointer as off the screen: the arrows' row stays,
	if(PointerHoverPaused(t->wpad)) // and A presses it
	{
		pausedT = *rowT;
		pausedT.wpaddata = *rowT->wpad;
		pausedT.wpad = &pausedT.wpaddata;
		pausedT.wpaddata.ir.valid = 0;
		rowT = &pausedT;
	}

	for(int i=0; i<size ; ++i)
	{
		if(listChanged)
			FillRow(i, entry);

		if(i != selectedItem && fileList[i]->GetState() == STATE_SELECTED)
			fileList[i]->ResetState();
		else if(i == selectedItem && fileList[i]->GetState() == STATE_DEFAULT)
			fileList[selectedItem]->SetState(STATE_SELECTED, -1);
		
		if(!(t->wpad->btns_h & WPAD_BUTTON_DOWN) && !(t->wpad->btns_h & WPAD_BUTTON_UP))
		{
			int currChan = rowT->chan;
			if(rowT->wpad->ir.valid && !fileList[i]->IsInside(rowT->wpad->ir.x, rowT->wpad->ir.y))
				rowT->chan = -1;
			fileList[i]->Update(rowT);
			rowT->chan = currChan;

			// override state chan
			if(fileList[i]->GetStateChan() != -1)
				fileList[i]->SetStateChan(-1);
		}

		FreeOrphanClick(i);

		// a row pointed at and pressed in the same frame goes straight to
		// CLICKED: it must become the selection too, or the menu opens the
		// row selected before (fix291: DLNA clicked, the SMB share next to
		// it opened; the second try worked)
		if(fileList[i]->GetState() == STATE_SELECTED || fileList[i]->GetState() == STATE_CLICKED)
		{
			selectedItem = i;
			if(entry) browser.selIndex = entry;
		}

		if(selectedItem == i)
			fileListText[i]->SetScroll(SCROLL_HORIZONTAL);
		else
			fileListText[i]->SetScroll(SCROLL_NONE);
		if(entry) entry = entry->next;
	}
	BrowserUnlock();

	scrollbar->SetList(browser.numEntries, size, browser.pageIndex); // where the cursor is

	listChanged = false;

	if(updateCB)
		updateCB(this);
}
