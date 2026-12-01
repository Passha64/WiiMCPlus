/****************************************************************************
 * libwiigui
 *
 * Tantric 2009-2012
 *
 * gui_optionbrowser.cpp
 *
 * GUI class definitions
 ***************************************************************************/

#include "pointer.h"
#include "gui.h"
#include <wctype.h>
#include <stdlib.h>
#include "utils/gettext.h"
#include "filebrowser.h"
#include "look/look.h" // the rows are drawn boxes of the theme (new look)

/**
 * Constructor for the GuiOptionBrowser class.
 */
// the green of an On value (the drafts); fixed: green in every theme
static const GXColor lookToggleOn = { 0x3d, 0x9a, 0x62, 0xff }; // the drafts: #3d9a62

GuiOptionBrowser::GuiOptionBrowser(int w, int s, OptionList * l, int rowHeight)
{
	width = w;
	sectionGap = 0;
	rowsWide = false;
	memset(subText, 0, sizeof(subText));
	memset(sectionTitle, 0, sizeof(sectionTitle));
	listH = 0;
	// s rows of 32 pixels were planned: with a bigger Row Size fewer, taller (fix322)
	// a list keeps the Row Size it was made with: changing the setting
	// resizes text and rows together, when the screen is made again
	// the settings keep the normal rows whatever the Rows of the lists (user
	// 01/12: Compact is for the names of the files; the settings have the name
	// and its value on two lines, the pills and the sections of the drafts)
	rowH = rowHeight > 0 ? rowHeight : 48; // a screen may want its own (Network: 56, two lines)
	// two lines (the name, its value under it) were tight in 48: 56, the
	// rows of the drafts' Network (user 20/11: "the first title can't be read well")
	if(rowHeight <= 0 && rowH == 48)
		rowH = 56;
	textSize = 20; // the normal rows' text (ListTextSize with Rows Normal)
	col1X = 12;
	col2X = 340;
	size = s * 32 / rowH < 1 ? 1 : s * 32 / rowH;
	height = size*rowH;
	options = l;
	selectable = true;
	listOffset = this->FindMenuItem(-1, 1);
	listChanged = false;
	selectedItem = 0;
	focus = 0; // allow focus

	trigA = new GuiTrigger;
	trigA->SetSimpleTrigger(-1, WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A, PAD_BUTTON_A, CTR_BUTTON_A);

	bgOptionsEntry = new GuiImageData(bg_entry_png);
	bgOptionsEntryOver = new GuiImageData(bg_entry_over_png);

	iconSMB = new GuiImageData(look_icon_smb_png);
	iconFTP = new GuiImageData(look_icon_ftp_png);

	// the scroll bar, as the Mac's (gui_scrollbar.cpp): where the arrows
	// and the track were
	scrollbar = new GuiScrollbar(height);
	scrollbar->SetParent(this);
	scrollbar->SetAlignment(ALIGN_RIGHT, ALIGN_TOP);
	scrollbar->SetPosition(-30, 0); // the drafts: right of the rows, its bars at x 587-600

	shownRows = size;
	for(int i=0; i<size; i++)
	{
		// the section title over the row (SetSectionTitle): 15, the accent colour
		titleTxt[i] = new GuiText(NULL, 15, look.accent);
		titleTxt[i]->SetParent(this);
		titleTxt[i]->SetAlignment(ALIGN_LEFT, ALIGN_TOP);
		titleTxt[i]->SetVisible(false);

		optionTxt[i] = new GuiText(NULL, textSize, look.text);
		optionTxt[i]->SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
		optionTxt[i]->SetPosition(12, -LOOK_ROW_GAP / 2);

		optionVal[i] = new GuiText(NULL, textSize, look.text2);
		optionVal[i]->SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
		optionVal[i]->SetPosition(340, -LOOK_ROW_GAP / 2);
		optionVal[i]->SetMaxWidth(screenwidth-340-90);

		// new look (docs/LOOK.md): drawn boxes of the theme, as the file list
		int rowW = w - LOOK_MARGIN - 64; // up to the scroll bar (the drafts: rows to x 576)
		optionBg[i] = new LookBox(rowW, rowH - LOOK_ROW_GAP, (i & 1) ? look.rowAlt : look.row);

		optionBgOver[i] = new LookBox(rowW, rowH - LOOK_ROW_GAP, look.sel);
		((LookBox *)optionBgOver[i])->SetRing(look.ring, LOOK_RING);

		optionIcon[i] = new GuiImage;
		optionIcon[i]->SetTint(look.text); // white icons, as the file list's (new look)
		// as the file list (gui_filebrowser.cpp): about 29 px at text 20, never
		// taller than the box less 4 px above and below, 16 px in the row
		float iconScale = textSize / 22.0f;
		if(32 * iconScale > rowH - LOOK_ROW_GAP - 8)
			iconScale = (rowH - LOOK_ROW_GAP - 8) / 32.0f;
		iconSize = (int)(32 * iconScale);
		optionIcon[i]->SetScale(iconScale);
		optionIcon[i]->SetPosition(16, (rowH - LOOK_ROW_GAP - iconSize) / 2);

		optionBtn[i] = new GuiButton(rowW, rowH - LOOK_ROW_GAP);
		optionBtn[i]->SetParent(this);
		optionBtn[i]->SetLabel(optionTxt[i], 0);
		optionBtn[i]->SetLabel(optionVal[i], 1);
		optionBtn[i]->SetImage(optionBg[i]);
		optionBtn[i]->SetImageOver(optionBgOver[i]);
		optionBtn[i]->SetIcon(optionIcon[i]);
		optionBtn[i]->SetPosition(LOOK_MARGIN, rowH*i);
		optionBtn[i]->SetTrigger(trigA);

		optionBtn[i]->SetVisible(false);
		optionBtn[i]->SetState(STATE_DISABLED);

		// the drafts (viola ImpVideo): "›" on the right of a value to choose,
		// an On/Off value also on a pill (green when on)
		optionMore[i] = new GuiText("\xe2\x80\xba", 26, look.text2);
		optionMore[i]->SetAlignment(ALIGN_RIGHT, ALIGN_MIDDLE);
		optionMore[i]->SetPosition(-16, -4);
		optionBtn[i]->SetLabel(optionMore[i], 2);
		toggleTxt[i] = new GuiText(NULL, 17, look.text);
		toggleBox[i] = new LookBox(60, 26, look.track, 14);
		toggleBox[i]->SetParent(optionBtn[i]);
		toggleBox[i]->SetAlignment(ALIGN_RIGHT, ALIGN_MIDDLE);
		toggleBox[i]->SetPosition(-12, -LOOK_ROW_GAP / 2);
		toggleBox[i]->SetVisible(false);
		toggleTxt[i]->SetParent(toggleBox[i]);
		toggleTxt[i]->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
		toggleTxt[i]->SetPosition(0, -1);
	}
	twoLines = rowH >= 48;
}

/**
 * Destructor for the GuiOptionBrowser class.
 */
GuiOptionBrowser::~GuiOptionBrowser()
{
	delete bgOptionsEntry;
	delete bgOptionsEntryOver;

	delete scrollbar;

	delete iconSMB;
	delete iconFTP;

	delete trigA;

	for(int i=0; i<size; i++)
	{
		delete optionTxt[i];
		delete titleTxt[i];
		delete optionVal[i];
		delete optionBg[i];
		delete optionBgOver[i];
		delete optionIcon[i];
		delete optionMore[i];
		delete toggleBox[i];
		delete toggleTxt[i];
		delete optionBtn[i];
	}
}

// overloaded new operator
void *GuiOptionBrowser::operator new(size_t size)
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
void GuiOptionBrowser::operator delete(void *p)
{
	gui_free(p);
}

// overloaded new operator for arrays
void *GuiOptionBrowser::operator new[](size_t size)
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
void GuiOptionBrowser::operator delete[](void *p)
{
	gui_free(p);
}

// the drafts (tema-Sorgenti, sec-Rete-B): a list that fits in the page has
// no scroll bar, its rows go to the right margin (as the file list's)
void GuiOptionBrowser::FitRows()
{
	int ys[PAGESIZE], ts[PAGESIZE];
	int first = FindMenuItem(-1, 1);
	bool wide = first < 0 || Layout(first, ys, ts) >= ShownCount();
	if(wide == rowsWide)
		return;
	rowsWide = wide;
	int w = wide ? width - 2 * LOOK_MARGIN : width - LOOK_MARGIN - 64;
	int h = rowH - LOOK_ROW_GAP;
	for(int i = 0; i < size; i++)
	{
		((LookBox *)optionBg[i])->SetSize(w, h);
		((LookBox *)optionBgOver[i])->SetSize(w, h);
		optionBtn[i]->SetSize(w, h);
	}
	listChanged = true; // the widths of the words follow
}

// a gap of px under the first item while it is on top of the list (the
// drafts, sec-Rete-B: a section title goes there)
void GuiOptionBrowser::SetSectionGap(int px)
{
	sectionGap = px;
	height = size * rowH + px;
	listChanged = true;
}

// the line under an item's name in place of its value (the value still
// decides the pill: On / Off)
void GuiOptionBrowser::SetSubText(int item, const char *t)
{
	if(item >= 0 && item < MAX_OPTIONS)
		subText[item] = t;
	listChanged = true;
}

// a section title over an item; its letters in capitals (the drafts)
void GuiOptionBrowser::SetSectionTitle(int item, const char *t)
{
	if(item >= 0 && item < MAX_OPTIONS)
		sectionTitle[item] = t;
	listChanged = true;
}

void GuiOptionBrowser::SetListHeight(int px)
{
	listH = px;
	height = px > 0 ? px : size * rowH;
	listChanged = true;
}

#define SECTION_TITLE_H 24 // a title over a row (the drafts: 24 px)

// the rows from item offset, one under the other with their titles: ys the
// top of each row, ts its title's top (-1 none). Without a height
// (SetListHeight) every slot is used, as before
int GuiOptionBrowser::Layout(int offset, int *ys, int *ts)
{
	int y = 0, n = 0;
	int next = offset;
	for(int i = 0; i < size && next >= 0; i++)
	{
		bool title = sectionTitle[next] != NULL;
		int t = title ? SECTION_TITLE_H : 0;
		if(sectionGap && offset == 0 && i == 1)
			t += sectionGap; // the old single gap (SetSectionGap)
		if(listH > 0 && i > 0 && y + t + rowH - LOOK_ROW_GAP > listH)
			break;
		ts[i] = title ? y : -1;
		ys[i] = y + t;
		y += t + rowH;
		n++;
		next = FindMenuItem(next, 1);
	}
	return n;
}

int GuiOptionBrowser::GetListOffset()
{
	return listOffset;
}

// where the names go after the icons: 17 px after them (the file list's)
int GuiOptionBrowser::IconTextX()
{
	return 16 + iconSize + 17;
}

void GuiOptionBrowser::SetCol1Position(int x)
{
	for(int i=0; i<size; i++)
		optionTxt[i]->SetPosition(x,-2);
	col1X = x;
}

void GuiOptionBrowser::SetCol2Position(int x)
{
	for(int i=0; i<size; i++)
	{
		optionVal[i]->SetPosition(x,-2);
		optionVal[i]->SetMaxWidth(screenwidth-x-90);
	}
	col2X = x;
}

void GuiOptionBrowser::ResetState()
{
	if(state != STATE_DISABLED)
	{
		state = STATE_DEFAULT;
		stateChan = -1;
	}

	for(int i=0; i<size; i++)
	{
		optionBtn[i]->ResetState();
	}
}

int GuiOptionBrowser::GetClickedOption()
{
	int found = -1;
	for(int i=0; i<size; i++)
	{
		if(optionBtn[i]->GetState() == STATE_CLICKED)
		{
			optionBtn[i]->SetState(STATE_SELECTED);
			found = optionIndex[i];
			break;
		}
	}
	return found;
}

void GuiOptionBrowser::GetListPlace(int *offset, int *chosen)
{
	*offset = listOffset;
	*chosen = listOffset + selectedItem;
}

// the first line shown and the line chosen, kept inside the list as it is
// now (it may be shorter: Advanced Settings off, a share removed)
void GuiOptionBrowser::SetListPlace(int offset, int chosen)
{
	int len = options->length;
	if(len <= 0)
		return;
	if(chosen < 0) chosen = 0;
	if(chosen > len - 1) chosen = len - 1;
	int maxOffset = len > size ? len - size : 0;
	if(offset > maxOffset) offset = maxOffset;
	if(offset > chosen) offset = chosen;
	if(chosen - offset >= size) offset = chosen - size + 1;
	if(offset < 0) offset = 0;
	listOffset = offset;
	selectedItem = chosen - offset;
	listChanged = true;
}

int GuiOptionBrowser::GetSelectedOption()
{
	int found = -1;
	for(int i=0; i<size; i++)
	{
		if(optionBtn[i]->GetState() == STATE_SELECTED)
		{
			found = optionIndex[i];
			break;
		}
	}
	return found;
}

/****************************************************************************
 * FindMenuItem
 *
 * Help function to find the next visible menu item on the list
 ***************************************************************************/

// lines with a name (the others are not shown), the ones before item i,
// and the item of the n-th line with a name: for the scroll bar
int GuiOptionBrowser::ShownCount()
{
	int n = 0;
	for(int i = 0; i < options->length; i++)
		if(options->name[i][0]) n++;
	return n;
}

int GuiOptionBrowser::ShownBefore(int item)
{
	int n = 0;
	for(int i = 0; i < item && i < options->length; i++)
		if(options->name[i][0]) n++;
	return n;
}

int GuiOptionBrowser::ShownAt(int n)
{
	for(int i = 0; i < options->length; i++)
		if(options->name[i][0] && n-- == 0)
			return i;
	return -1;
}

int GuiOptionBrowser::FindMenuItem(int currentItem, int direction)
{
	int nextItem = currentItem + direction;

	if(nextItem < 0 || nextItem >= options->length)
		return -1;

	if(strlen(options->name[nextItem]) > 0)
		return nextItem;
	else
		return FindMenuItem(nextItem, direction);
}

/**
 * Draw the button on screen
 */
void GuiOptionBrowser::Draw()
{
	if(!this->IsVisible())
		return;

	int next = listOffset;

	for(int i=0; i<shownRows; i++)
	{
		if(next >= 0)
		{
			if(titleTxt[i]->IsVisible())
				titleTxt[i]->Draw();
			optionBtn[i]->Draw();
			if(toggleBox[i]->IsVisible())
			{
				toggleBox[i]->Draw();
				toggleTxt[i]->Draw();
			}
			next = this->FindMenuItem(next, 1);
		}
		else
			break;
	}

	bool pointed = userInput[0].wpad->ir.valid && this->IsInside(userInput[0].wpad->ir.x, userInput[0].wpad->ir.y);
	scrollbar->DrawShown(scrollbar->Shown(pointed));

	this->UpdateEffects();
}

void GuiOptionBrowser::TriggerUpdate()
{
	listChanged = true;
}

void GuiOptionBrowser::ResetText()
{
	int next = listOffset;

	for(int i=0; i<size; i++)
	{
		if(next >= 0)
		{
			optionBtn[i]->ResetText();
			next = this->FindMenuItem(next, 1);
		}
		else
			break;
	}
}

void GuiOptionBrowser::Update(GuiTrigger * t)
{
	if(state == STATE_DISABLED || !t)
		return;

	int next, prev;

	{
		// for the test scenarios ("punta-riga"): the middle of each row shown
		// (with section titles the rows are not evenly spaced)
		int mid[PAGESIZE];
		for(int i = 0; i < shownRows; i++)
			mid[i] = optionBtn[i]->GetTop() + (rowH - LOOK_ROW_GAP) / 2;
		ListSeenRows(mid, shownRows);
	}

	// the scroll bar: a click, a drag, a page (gui_scrollbar.cpp). It counts
	// the lines that are shown (names that are empty are skipped)
	scrollbar->SetList(ShownCount(), shownRows > 0 ? shownRows : size, ShownBefore(listOffset));
	FitRows();
	scrollbar->Update(t);
	{
		int want = scrollbar->TakeFirst();
		if(want >= 0)
		{
			int off = ShownAt(want);
			if(off >= 0 && off != listOffset)
			{
				listOffset = off;
				listChanged = true;
			}
		}
	}

	next = listOffset;

	if(listChanged)
	{
		listChanged = false;
		int ys[PAGESIZE], ts[PAGESIZE];
		shownRows = Layout(listOffset, ys, ts);
		// the row chosen (SetListPlace, back to the screen) under the rows that
		// fit: the list goes down until it is shown
		while(shownRows > 0 && selectedItem >= shownRows)
		{
			int off = FindMenuItem(listOffset, 1);
			if(off < 0)
				break;
			listOffset = off;
			selectedItem--;
			shownRows = Layout(listOffset, ys, ts);
		}
		next = listOffset;
		for(int i=0; i<size; i++)
		{
			if(i < shownRows)
			{
				optionBtn[i]->SetPosition(LOOK_MARGIN, ys[i]);
				titleTxt[i]->SetVisible(ts[i] >= 0);
				if(ts[i] >= 0)
				{
					// the title in capitals, as the drafts (and Network)
					const char *src = gettext(sectionTitle[next]);
					wchar_t wt[64];
					int wn = mbstowcs(wt, src, 63);
					if(wn < 0) wn = 0;
					wt[wn] = 0;
					for(int k = 0; k < wn; k++)
						wt[k] = towupper(wt[k]);
					titleTxt[i]->SetWText(wt);
					titleTxt[i]->SetPosition(LOOK_MARGIN + 14, ts[i] + 3);
				}
			}
			else
				titleTxt[i]->SetVisible(false);

			if(next >= 0 && i < shownRows)
			{
				if(optionBtn[i]->GetState() == STATE_DISABLED || !optionBtn[i]->IsVisible())
				{
					optionBtn[i]->SetVisible(true);
					optionBtn[i]->SetState(STATE_DEFAULT);
				}

				optionTxt[i]->SetText(options->name[next]);
				optionVal[i]->SetText(options->value[next]);
				{
					// the drafts: an On/Off setting says "Yes" / "No" under its name
					const char *v = options->value[next];
					if(subText[next])
						optionVal[i]->SetText(subText[next]); // the screen's own line (SetSubText)
					else if(v && strcmp(v, gettext("On")) == 0)
						optionVal[i]->SetText("Yes");
					else if(v && strcmp(v, gettext("Off")) == 0)
						optionVal[i]->SetText("No");
				}

				// the drafts: the value under the name, "›" or an On/Off pill
				{
					const char *v = options->value[next];
					bool hasValue = v && v[0];
					bool on = hasValue && (strcmp(v, gettext("On")) == 0 || strcmp(v, gettext("Yes")) == 0);
					bool off = hasValue && (strcmp(v, gettext("Off")) == 0 || strcmp(v, gettext("No")) == 0);
					// a row without an icon in a list with icons: its words at the
					// left, as the drafts' (sec-Rete-B, the DLNA row)
					int cx = (col1X > 30 && options->icon[next] == 0) ? 16 : col1X;
					if(twoLines && hasValue)
					{
						optionTxt[i]->SetPosition(cx, -LOOK_ROW_GAP / 2 - 10);
						optionVal[i]->SetPosition(cx, -LOOK_ROW_GAP / 2 + 12);
						optionVal[i]->SetMaxWidth(optionBtn[i]->GetWidth() - cx - 90);
					}
					else
					{
						optionTxt[i]->SetPosition(cx, -LOOK_ROW_GAP / 2);
						optionVal[i]->SetPosition(col2X, -LOOK_ROW_GAP / 2);
					}
					optionMore[i]->SetVisible(twoLines && hasValue && !on && !off);
					toggleBox[i]->SetVisible(twoLines && (on || off));
					if(on || off)
					{
						// "S\xc3\x8c" / "NO" on the pill (the drafts): the word in capitals
						const char *word = gettext(on ? "Yes" : "No");
						wchar_t wt[32];
						int wn = mbstowcs(wt, word, 31);
						if(wn < 0) wn = 0;
						wt[wn] = 0;
						for(int k = 0; k < wn; k++)
							wt[k] = towupper(wt[k]);
						toggleTxt[i]->SetWText(wt);
						((LookBox *)toggleBox[i])->SetSize(toggleTxt[i]->GetTextWidth() + 24, 26);
						((LookBox *)toggleBox[i])->SetFill(on ? lookToggleOn : look.track);
					}
				}

				// fix322: with bigger text a long name ran into its value
				// ("Tasto accensione telecomando" over "Chiude WiiMC"): the
				// name, and the value, get smaller letters until they fit
				{
					int fs = textSize;
					int valSize = twoLines ? LOOK_TEXT2 : textSize; // two lines: the value small, under
					optionTxt[i]->SetFontSize(fs);
					optionVal[i]->SetFontSize(valSize);
					if(options->value[next][0])
					{
						int room = twoLines ? optionBtn[i]->GetWidth() - col1X - 100 : col2X - col1X - 24;
						while(fs > 14 && optionTxt[i]->GetTextWidth() > room)
							optionTxt[i]->SetFontSize(--fs);
						fs = valSize;
						room = twoLines ? optionBtn[i]->GetWidth() - col1X - 100 : screenwidth - col2X - 90;
						while(fs > 14 && optionVal[i]->GetTextWidth() > room)
							optionVal[i]->SetFontSize(--fs);
					}
				}

				if(options->icon[next] > 0)
				{
					switch(options->icon[next])
					{
						case ICON_SMB:
							optionIcon[i]->SetImage(iconSMB);
							break;
						case ICON_FTP:
							optionIcon[i]->SetImage(iconFTP);
							break;
						default:
							optionIcon[i]->SetImage(NULL);
					}
				}
				else // a row with no icon took the place of one that had it while
					optionIcon[i]->SetImage(NULL); // scrolling: it kept it (user 28/11, Network page)
				optionIndex[i] = next;
				next = this->FindMenuItem(next, 1);
			}
			else
			{
				optionBtn[i]->SetVisible(false);
				optionBtn[i]->SetState(STATE_DISABLED);
			}
		}
	}

	// Sticky Rows: the pointer just past the selected row still counts as on
	// it (pointer.h); the rows read rowT
	GuiTrigger stickT;
	GuiTrigger *rowT = t;
	if(selectedItem >= 0 && selectedItem < size &&
		optionBtn[selectedItem]->GetState() == STATE_SELECTED &&
		PointerStickToRow(t, optionBtn[selectedItem], &stickT))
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

	for(int i=0; i<size; i++)
	{
		if(i != selectedItem && optionBtn[i]->GetState() == STATE_SELECTED)
			optionBtn[i]->ResetState();
		else if(focus && i == selectedItem && optionBtn[i]->GetState() == STATE_DEFAULT)
			optionBtn[selectedItem]->SetState(STATE_SELECTED, -1);

		if(!(t->wpad->btns_h & WPAD_BUTTON_DOWN) && !(t->wpad->btns_h & WPAD_BUTTON_UP))		
		{
			int currChan = rowT->chan;

			if(rowT->wpad->ir.valid && !optionBtn[i]->IsInside(rowT->wpad->ir.x, rowT->wpad->ir.y))
				rowT->chan = -1;

			optionBtn[i]->Update(rowT);
			rowT->chan = currChan;
			
			// override state chan
			if(optionBtn[i]->GetStateChan() != -1)
				optionBtn[i]->SetStateChan(-1);
		}

		if(optionBtn[i]->GetState() == STATE_SELECTED)
			selectedItem = i;
	}

	if(t->Down())
	{
		if(t->Down())
			PointerKeyNav(t->wpad); // fix321: the resting pointer does not take the row back
		next = this->FindMenuItem(optionIndex[selectedItem], 1);

		if(next >= 0)
		{
			if(selectedItem >= shownRows-1)
			{
				// move list down until the next item is shown (section titles
				// may take the room of a row), the cursor on it
				int ys[PAGESIZE], ts[PAGESIZE];
				int off = listOffset, rows = 0, slot = -1;
				do
				{
					off = this->FindMenuItem(off, 1);
					if(off < 0)
						break;
					rows = Layout(off, ys, ts);
					int it = off;
					for(int k = 0; k < rows && it >= 0; k++, it = FindMenuItem(it, 1))
						if(it == next) { slot = k; break; }
				} while(slot < 0);
				if(off >= 0 && slot >= 0)
				{
					listOffset = off;
					optionBtn[selectedItem]->ResetState();
					selectedItem = slot;
					optionBtn[selectedItem]->SetState(STATE_SELECTED, -1);
					listChanged = true;
				}
			}
			else if(optionBtn[selectedItem+1]->IsVisible())
			{
				optionBtn[selectedItem]->ResetState();
				optionBtn[selectedItem+1]->SetState(STATE_SELECTED, -1);
				selectedItem++;
			}
		}
	}
	else if(t->Up())
	{
		if(t->Up())
			PointerKeyNav(t->wpad);
		prev = this->FindMenuItem(optionIndex[selectedItem], -1);

		if(prev >= 0)
		{
			if(selectedItem == 0)
			{
				// move list up by 1
				listOffset = prev;
				listChanged = true;
			}
			else
			{
				optionBtn[selectedItem]->ResetState();
				optionBtn[selectedItem-1]->SetState(STATE_SELECTED, -1);
				selectedItem--;
			}
		}
	}

	if(updateCB)
		updateCB(this);
}
