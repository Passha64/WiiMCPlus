/****************************************************************************
 * libwiigui
 *
 * Tantric 2009-2012
 *
 * gui_keyboard.cpp
 *
 * GUI class definitions
 ***************************************************************************/

#include "gui.h"
#include "look/look_images.h" // LookBackground
#include <ogc/lwp_watchdog.h> // gettime: Delete held

#include "look/look.h"

// new look: the keys as the rows (the colour of a row, the chosen one's
// colour with a light ring when pointed), in a panel as the windows'
static GuiImage *LookKey(int w, bool over, int h = 46)
{
	LookBox *b = new LookBox(w, h, over ? look.keyOn : look.key, 8);
	if(over)
		b->SetRing(look.ring, 2);
	return b;
}

static char tmptxt[MAX_KEYBOARD_DISPLAY+1];

// after a click the key stays lit only for the arrows (the pad moves from
// it); with the pointer the light follows the pointer: pressed keys stayed
// lit, several at once (Dolphin photo 21/11)
static int KeyStateAfterClick(GuiTrigger *t)
{
	return (t && t->wpad && t->wpad->ir.valid) ? STATE_DEFAULT : STATE_SELECTED;
}

// writes Unicode c as UTF-8, returns the number of bytes
static int EncodeUTF8(u16 c, char *out)
{
	if(c < 0x80) { out[0] = c; out[1] = 0; return 1; }
	if(c < 0x800) { out[0] = 0xC0 | (c >> 6); out[1] = 0x80 | (c & 0x3F); out[2] = 0; return 2; }
	out[0] = 0xE0 | (c >> 12); out[1] = 0x80 | ((c >> 6) & 0x3F); out[2] = 0x80 | (c & 0x3F); out[3] = 0;
	return 3;
}

// UTF-8: the start of the character at or before byte i
static int CharStart(const char *t, int i)
{
	while(i > 0 && (t[i] & 0xC0) == 0x80)
		--i;
	return i;
}

// UTF-8: the byte after the character starting at i
static int CharNext(const char *t, int i)
{
	if(!t[i])
		return i;
	++i;
	while(t[i] && (t[i] & 0xC0) == 0x80)
		++i;
	return i;
}

// the piece of t shown in the field: at most MAX_KEYBOARD_DISPLAY bytes from start
static char * GetDisplayText(char * t, int start)
{
	if(!t)
		return NULL;
	int len = strlen(t), end = start + MAX_KEYBOARD_DISPLAY;
	if(end >= len)
		end = len;
	else
		end = CharStart(t, end);
	memcpy(tmptxt, &t[start], end - start);
	tmptxt[end - start] = 0;
	return &tmptxt[0];
}

/**
 * Constructor for the GuiKeyboard class.
 */

// the drafts (sec-Tastiera-A): the shape of the Wii's keyboard on the
// whole screen. The text in a field at the top (22,18 596x70); five rows of
// keys 43x46, 4 apart, from y 104: the numbers and "-" then a wide Delete;
// q-p half a key in, then a wide Enter (= OK); Caps and a-l ; '; Shift and
// z-m , . =; accents, € [ ] Space \ / @ #. Cancel and OK under them
// (menu_keyboard.cpp).
#define KB_W     596
#define KB_X     ((screenwidth - KB_W) / 2) // 22 in 4:3; in the middle in 16:9 (user 26/11: it stayed on the left)
#define KB_Y     104
#define KB_KW    43
#define KB_KH    46
#define KB_GAP   4
#define KB_STEP  (KB_KW + KB_GAP)
#define KB_ROW   (KB_KH + KB_GAP)

int GuiKeyboard::KeysLeft() { return KB_X; }
int GuiKeyboard::KeysWidth() { return KB_W; }

// where each key of the table goes: x of key j in row i (-1: no key)
static int KeyX(int i, int j)
{
	switch(i)
	{
		case 0: return j < 11 ? KB_X + j * KB_STEP : -1;
		case 1: return j < 10 ? KB_X + KB_STEP / 2 + j * KB_STEP : -1;
		case 2: return j < 11 ? KB_X + (int)(KB_STEP * 1.6) + j * KB_STEP : -1;
		case 3: return j < 10 ? KB_X + (int)(KB_STEP * 2.1) + j * KB_STEP : -1;
		case 4: // after the accents key (two keys wide): 3 keys, Space (3 keys), 4 keys
			if(j < 3) return KB_X + KB_STEP / 2 + 2 * KB_STEP + j * KB_STEP;
			if(j < 7) return KB_X + KB_STEP / 2 + 8 * KB_STEP + (j - 3) * KB_STEP;
			return -1;
	}
	return -1;
}

static GuiButton *SpecialKey(int x, int y, int w, GuiImage **img, GuiImage **over, GuiTrigger *trig)
{
	*img = LookKey(w, false);
	*over = LookKey(w, true);
	GuiButton *b = new GuiButton(w, KB_KH);
	b->SetImage(*img);
	b->SetImageOver(*over);
	b->SetTrigger(trig);
	b->SetPosition(x, y);
	b->SetEffectGrow();
	return b;
}

GuiKeyboard::GuiKeyboard(char * t, u32 max)
{
	width = screenwidth;
	height = screenheight;
	shift = 0;
	caps = 0;
	enter = false;
	selectable = true;
	focus = 1; // allow focus
	alignmentHor = ALIGN_LEFT;
	alignmentVert = ALIGN_TOP;
	// kbtextstr holds at most 255 bytes (folders ask for up to MAXPATHLEN)
	if(max > sizeof(kbtextstr)-1)
		max = sizeof(kbtextstr)-1;
	strncpy(kbtextstr, t, max);
	kbtextstr[max] = 0;
	kbtextmaxlen = max;
	layout = 0;
	caret = strlen(kbtextstr); // at the end, as before
	backHeldAt = backLastAt = 0;
	dispStart = 0;
	blink = 0;

	// layout 0: US letters and symbols; layout 1: accented letters for
	// Italian, Spanish, French, German and Portuguese, and the other symbols
	// (same places)
	Key thekeys[2][5][11] = {
	{
	{ {'1','!'},{'2','@'},{'3','#'},{'4','$'},{'5','%'},{'6','^'},{'7','&'},{'8','*'},{'9','('},{'0',')'},{'-','_'} },
	{ {'q','Q'},{'w','W'},{'e','E'},{'r','R'},{'t','T'},{'y','Y'},{'u','U'},{'i','I'},{'o','O'},{'p','P'},{0,0} },
	{ {'a','A'},{'s','S'},{'d','D'},{'f','F'},{'g','G'},{'h','H'},{'j','J'},{'k','K'},{'l','L'},{';',':'},{'\'','"'} },
	{ {'z','Z'},{'x','X'},{'c','C'},{'v','V'},{'b','B'},{'n','N'},{'m','M'},{',','<'},{'.','>'},{'=','+'},{0,0} },
	{ {0x20AC,0xA3},{'[','{'},{']','}'},{'\\','|'},{'/','?'},{'@','@'},{'#','#'},{0,0},{0,0},{0,0},{0,0} }
	},
	{
	{ {0xE0,0xC0},{0xE1,0xC1},{0xE2,0xC2},{0xE4,0xC4},{0xE3,0xC3},{0xE5,0xC5},{0xE6,0xC6},{0xE7,0xC7},{0xE8,0xC8},{0xE9,0xC9},{0xEA,0xCA} },
	{ {0xEB,0xCB},{0xEC,0xCC},{0xED,0xCD},{0xEE,0xCE},{0xEF,0xCF},{0xF1,0xD1},{0xF2,0xD2},{0xF3,0xD3},{0xF4,0xD4},{0xF6,0xD6},{0,0} },
	{ {0xF5,0xD5},{0xF8,0xD8},{0x153,0x152},{0xF9,0xD9},{0xFA,0xDA},{0xFB,0xDB},{0xFC,0xDC},{0xFD,0xDD},{0xFF,0x178},{0xDF,0xDF},{0xB0,0xB0} },
	{ {0xA1,0xA1},{0xBF,0xBF},{'~','`'},{0xAB,0xBB},{0xBA,0xAA},{'_','_'},{'+','+'},{'{','{'},{'}','}'},{'|','|'},{0,0} },
	{ {0xA3,0xA3},{'<','<'},{'>','>'},{'^','^'},{'&','&'},{'*','*'},{'%','%'},{0,0},{0,0},{0,0},{0,0} }
	}
	};
	memcpy(keys, thekeys, sizeof(thekeys));

	keyTextbox = new GuiImageData(keyboard_textbox_png);
	// the whole screen, the colour of the background
	panelImg = new LookBox(width, height, look.bg, 0);
	this->Append(panelImg);
	// a theme of the SD with a background picture: the keyboard on it too
	// (user 26/11: the flat colour of the keyboard of WiiMC Classic was ugly)
	bgPicImg = NULL;
	if(LookBackground())
	{
		bgPicImg = new GuiImage(LookBackground());
		bgPicImg->SetScaleX(width / (float)LookBackground()->GetWidth());
		bgPicImg->SetScaleY(height / (float)LookBackground()->GetHeight());
		this->Append(bgPicImg);
	}

	// the field: the strip's colour, a ring of the bar's line
	keyTextboxImg = new LookBox(KB_W, 70, look.field, 12);
	((LookBox *)keyTextboxImg)->SetRing(look.popupLine, 3);
	keyTextboxImg->SetPosition(KB_X, 18);
	this->Append(keyTextboxImg);

	kbText = new GuiText("", 26, look.text);
	kbText->SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	kbText->SetPosition(KB_X + 18, 53 - height / 2);
	kbText->SetMaxWidth(KB_W - 40);
	this->Append(kbText);
	measureTxt = new GuiText("", 26, look.text); // not shown

	// the cursor after the text, in the logo's first colour
	caretImg = new LookBox(3, 30, look.logo1, 0);
	this->Append(caretImg);
	ShowText(); // the text and the cursor at its end

	key = new GuiImageData(keyboard_key_png);
	keyOver = new GuiImageData(keyboard_key_over_png);
	keyMedium = new GuiImageData(keyboard_mediumkey_png);
	keyMediumOver = new GuiImageData(keyboard_mediumkey_over_png);
	keyLarge = new GuiImageData(keyboard_largekey_png);
	keyLargeOver = new GuiImageData(keyboard_largekey_over_png);

	trigA = new GuiTrigger;
	trigA->SetSimpleTrigger(-1, WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A, PAD_BUTTON_A, CTR_BUTTON_A);

	// Delete: at the end of the numbers, to the right edge
	int x = KB_X + 11 * KB_STEP;
	keyBack = SpecialKey(x, KB_Y, KB_X + KB_W - x, &keyBackImg, &keyBackOverImg, trigA);
	keyBackText = new GuiText(NULL, 18, look.text);
	keyBackIconData = new GuiImageData(look_key_back_png);
	keyBackIcon = new GuiImage(keyBackIconData);
	keyBackIcon->SetTint(look.text); // 27/11: white on the light themes (user's photo, Wii)
	keyBackIcon->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	keyBack->SetIcon(keyBackIcon);
	this->Append(keyBack);

	// Enter (= OK): after p, to the right edge
	x = KB_X + KB_STEP / 2 + 10 * KB_STEP;
	keyEnter = SpecialKey(x, KB_Y + KB_ROW, KB_X + KB_W - x, &keyEnterImg, &keyEnterOverImg, trigA);
	keyEnterIconData = new GuiImageData(look_key_enter_png);
	keyEnterIcon = new GuiImage(keyEnterIconData);
	keyEnterIcon->SetTint(look.text);
	keyEnterIcon->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	keyEnter->SetIcon(keyEnterIcon);
	this->Append(keyEnter);

	keyCaps = SpecialKey(KB_X, KB_Y + 2 * KB_ROW, (int)(KB_STEP * 1.6) - KB_GAP, &keyCapsImg, &keyCapsOverImg, trigA);
	keyCapsText = new GuiText("Caps", 17, look.text);
	keyCaps->SetLabel(keyCapsText);
	this->Append(keyCaps);

	keyShift = SpecialKey(KB_X, KB_Y + 3 * KB_ROW, (int)(KB_STEP * 2.1) - KB_GAP, &keyShiftImg, &keyShiftOverImg, trigA);
	keyShiftText = new GuiText("Shift", 17, look.text);
	keyShift->SetLabel(keyShiftText);
	this->Append(keyShift);

	keyAccent = SpecialKey(KB_X + KB_STEP / 2, KB_Y + 4 * KB_ROW, 2 * KB_STEP - KB_GAP, &keyAccentImg, &keyAccentOverImg, trigA);
	keyAccentText = new GuiText("\xC3\xA0\xC3\xA9\xC3\xB1", 17, look.text); // the accented letters
	keyAccent->SetLabel(keyAccentText);
	this->Append(keyAccent);

	keySpace = SpecialKey(KB_X + KB_STEP / 2 + 5 * KB_STEP, KB_Y + 4 * KB_ROW, 3 * KB_STEP - KB_GAP, &keySpaceImg, &keySpaceOverImg, trigA);
	keySpaceText = new GuiText("Space", 17, look.text);
	keySpace->SetLabel(keySpaceText);
	this->Append(keySpace);

	char txt[4];

	for(int i=0; i<KB_ROWS; i++)
	{
		for(int j=0; j<11; j++)
		{
			if(keys[0][i][j].ch != 0)
			{
				EncodeUTF8(keys[0][i][j].ch, txt);
				keyImg[i][j] = LookKey(KB_KW, false);
				keyImgOver[i][j] = LookKey(KB_KW, true);
				keyTxt[i][j] = new GuiText(txt, 22, look.text);
				keyTxt[i][j]->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
				keyTxt[i][j]->SetPosition(0, -1);
				keyBtn[i][j] = new GuiButton(KB_KW, KB_KH);
				keyBtn[i][j]->SetImage(keyImg[i][j]);
				keyBtn[i][j]->SetImageOver(keyImgOver[i][j]);
				keyBtn[i][j]->SetTrigger(trigA);
				keyBtn[i][j]->SetLabel(keyTxt[i][j]);
				keyBtn[i][j]->SetPosition(KeyX(i, j), KB_Y + i * KB_ROW);
				keyBtn[i][j]->SetEffectGrow();
				this->Append(keyBtn[i][j]);
			}
		}
	}
}

// the width of the shown text up to byte "bytes" of kbtextstr
int GuiKeyboard::PrefixWidth(int bytes)
{
	char piece[MAX_KEYBOARD_DISPLAY + 1];
	int n = bytes - dispStart;
	if(n <= 0)
		return 0;
	if(n > MAX_KEYBOARD_DISPLAY)
		n = MAX_KEYBOARD_DISPLAY;
	memcpy(piece, &kbtextstr[dispStart], n);
	piece[n] = 0;
	measureTxt->SetText(piece);
	int w = measureTxt->GetTextWidth();
	return w > KB_W - 40 ? KB_W - 40 : w;
}

// the cursor where the next letter goes, lit again (it blinks from now)
void GuiKeyboard::PlaceCaret()
{
	caretImg->SetPosition(KB_X + 18 + PrefixWidth(caret) + 1, 38);
	caretImg->SetVisible(true);
	blink = 0;
}

// the text shown in the field, a piece around the cursor when it is long,
// and the cursor
void GuiKeyboard::ShowText()
{
	int len = strlen(kbtextstr);
	if(caret > len)
		caret = len;
	// the end shown whole when it fits (as before: the last letters)
	if(len - dispStart < MAX_KEYBOARD_DISPLAY)
		dispStart = len > MAX_KEYBOARD_DISPLAY ? len - MAX_KEYBOARD_DISPLAY : 0;
	if(caret < dispStart)
		dispStart = caret;
	else if(caret > dispStart + MAX_KEYBOARD_DISPLAY)
		dispStart = caret - MAX_KEYBOARD_DISPLAY;
	dispStart = CharStart(kbtextstr, dispStart);
	if(dispStart > 0 && kbtextstr[dispStart] && (kbtextstr[dispStart] & 0xC0) == 0x80)
		dispStart = CharNext(kbtextstr, dispStart);
	kbText->SetText(GetDisplayText(kbtextstr, dispStart)); // (it called itself: crash at the first key, 21/11)
	PlaceCaret();
}

// one letter left (-1) or right (1)
void GuiKeyboard::MoveCaret(int dir)
{
	int len = strlen(kbtextstr);
	if(dir < 0 && caret > 0)
		caret = CharStart(kbtextstr, caret - 1);
	else if(dir > 0 && caret < len)
		caret = CharNext(kbtextstr, caret);
	ShowText();
}

// the pointer on the field: the cursor between the two letters nearest to x
void GuiKeyboard::CaretAtX(int x)
{
	int len = strlen(kbtextstr), best = dispStart, bestD = 100000;
	for(int i = dispStart; ; i = CharNext(kbtextstr, i))
	{
		if(i - dispStart > MAX_KEYBOARD_DISPLAY)
			break;
		int d = abs(KB_X + 18 + PrefixWidth(i) - x);
		if(d < bestD) { bestD = d; best = i; }
		if(i >= len)
			break;
	}
	caret = best;
	ShowText();
}

// what is before the cursor: one character (UTF-8 may use several bytes),
// or a word with the spaces after it. False: nothing before the cursor
bool GuiKeyboard::DeleteBack(bool word)
{
	if(caret <= 0)
		return false;
	int from = CharStart(kbtextstr, caret - 1);
	if(word)
	{
		from = caret;
		while(from > 0 && kbtextstr[from - 1] == ' ')
			from--;
		while(from > 0 && kbtextstr[from - 1] != ' ')
			from = CharStart(kbtextstr, from - 1);
	}
	memmove(&kbtextstr[from], &kbtextstr[caret], strlen(kbtextstr) - caret + 1);
	caret = from;
	ShowText();
	return true;
}

// Delete held down (user 25/11, "come sul cellulare"): after half a second
// it takes away a character at a time, faster and faster; after two seconds
// a word at a time. Over as soon as A is let go or the key is left
void GuiKeyboard::BackHeld(GuiTrigger *t)
{
	if(!backHeldAt || t->chan != 0)
		return;
	bool aDown = (t->wpad && (t->wpad->btns_h & (WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A))) ||
		(t->pad.btns_h & PAD_BUTTON_A);
	bool onKey = (t->wpad && t->wpad->ir.valid) ?
		keyBack->IsInside((int)t->wpad->ir.x, (int)t->wpad->ir.y) :
		keyBack->GetState() == STATE_SELECTED || keyBack->GetState() == STATE_CLICKED;
	if(!aDown || !onKey)
	{
		backHeldAt = backLastAt = 0;
		return;
	}
	u64 now = gettime();
	u32 held = diff_msec(backHeldAt, now);
	u32 since = diff_msec(backLastAt, now);
	if(held < 500)
		return;
	u32 every = held < 1200 ? 120 : 60; // faster after a while
	if(held >= 2000)
		every = 250; // whole words: slower, one can still stop in time
	if(since < every)
		return;
	backLastAt = now;
	if(!DeleteBack(held >= 2000))
		backHeldAt = backLastAt = 0; // nothing more before the cursor
}

/**
 * Destructor for the GuiKeyboard class.
 */
GuiKeyboard::~GuiKeyboard()
{
	delete kbText;
	delete measureTxt;
	delete keyTextbox;
	delete keyTextboxImg;
	delete panelImg;
	delete bgPicImg;
	delete caretImg;
	delete keyEnterImg;
	delete keyEnterOverImg;
	delete keyEnterIcon;
	delete keyEnterIconData;
	delete keyEnter;
	delete keyBackIcon;
	delete keyBackIconData;
	delete keySpaceText;
	delete keyCapsText;
	delete keyCapsImg;
	delete keyCapsOverImg;
	delete keyCaps;
	delete keyShiftText;
	delete keyShiftImg;
	delete keyShiftOverImg;
	delete keyShift;
	delete keyBackText;
	delete keyBackImg;
	delete keyBackOverImg;
	delete keyBack;
	delete keySpaceImg;
	delete keySpaceOverImg;
	delete keySpace;
	delete keyAccentText;
	delete keyAccentImg;
	delete keyAccentOverImg;
	delete keyAccent;
	delete key;
	delete keyOver;
	delete keyMedium;
	delete keyMediumOver;
	delete keyLarge;
	delete keyLargeOver;
	//delete keySoundOver;
	//delete keySoundClick;
	delete trigA;

	for(int i=0; i<KB_ROWS; i++)
	{
		for(int j=0; j<11; j++)
		{
			if(keys[0][i][j].ch != 0)
			{
				delete keyImg[i][j];
				delete keyImgOver[i][j];
				delete keyTxt[i][j];
				delete keyBtn[i][j];
			}
		}
	}
}

// overloaded new operator
void *GuiKeyboard::operator new(size_t size)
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
void GuiKeyboard::operator delete(void *p)
{
	gui_free(p);
}

// overloaded new operator for arrays
void *GuiKeyboard::operator new[](size_t size)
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
void GuiKeyboard::operator delete[](void *p)
{
	gui_free(p);
}

// adds c at the end of the text, if it fits
void GuiKeyboard::AddChar(u16 c)
{
	char utf8[4];
	int n = EncodeUTF8(c, utf8);
	int len = strlen(kbtextstr);

	if(len + n > (int)kbtextmaxlen)
		return;

	// at the cursor (user 25/11), the rest moved on
	memmove(&kbtextstr[caret + n], &kbtextstr[caret], len - caret + 1);
	memcpy(&kbtextstr[caret], utf8, n);
	caret += n;
	ShowText();
}

// key labels for the current layout and shift/caps
void GuiKeyboard::UpdateLabels()
{
	char txt[4];

	for(int i=0; i<KB_ROWS; i++)
		for(int j=0; j<11; j++)
			if(keys[0][i][j].ch != 0)
			{
				EncodeUTF8((shift || caps) ? keys[layout][i][j].chShift : keys[layout][i][j].ch, txt);
				keyTxt[i][j]->SetText(txt);
			}
}

void GuiKeyboard::Update(GuiTrigger * t)
{
	if(_elements.size() == 0 || (state == STATE_DISABLED && parentElement))
		return;

	for (u8 i = 0; i < _elements.size(); i++)
	{
		try	{ _elements.at(i)->Update(t); }
		catch (const std::exception& e) { }
	}

	bool update = false;

	if(keySpace->GetState() == STATE_CLICKED)
	{
		AddChar(' ');
		keySpace->SetState(KeyStateAfterClick(t), t->chan);
		
		//don't reset pos (the arrows only: GetSelected is -1 with the pointer)
		if(focus && KeyStateAfterClick(t) == STATE_SELECTED)
		{
			int selected = this->GetSelected();
			if(selected >= 0)
				_elements.at(selected)->SetState(STATE_SELECTED);
		}
	}
	else if(keyBack->GetState() == STATE_CLICKED)
	{
		DeleteBack(false);
		backHeldAt = backLastAt = gettime(); // held on: it goes on (BackHeld)
		keyBack->SetState(KeyStateAfterClick(t), t->chan);
		
		//don't reset pos (the arrows only: GetSelected is -1 with the pointer)
		if(focus && KeyStateAfterClick(t) == STATE_SELECTED)
		{
			int selected = this->GetSelected();
			if(selected >= 0)
				_elements.at(selected)->SetState(STATE_SELECTED);
		}
	}
	else if(keyEnter->GetState() == STATE_CLICKED)
	{
		enter = true; // as OK (menu_keyboard.cpp)
		keyEnter->SetState(KeyStateAfterClick(t), t->chan);
	}
	else if(keyShift->GetState() == STATE_CLICKED)
	{
		shift ^= 1;
		keyShift->SetState(KeyStateAfterClick(t), t->chan);
		update = true;
	}
	else if(keyCaps->GetState() == STATE_CLICKED)
	{
		caps ^= 1;
		keyCaps->SetState(KeyStateAfterClick(t), t->chan);
		update = true;
	}
	else if(keyAccent->GetState() == STATE_CLICKED)
	{
		layout ^= 1;
		keyAccentText->SetText(layout ? "abc" : "\xC3\xA0\xC3\xA9\xC3\xB1");
		keyAccent->SetState(KeyStateAfterClick(t), t->chan);
		update = true;
	}

	if(update)
		UpdateLabels();

	for(int i=0; i<KB_ROWS; i++)
	{
		for(int j=0; j<11; j++)
		{
			if(keys[0][i][j].ch != 0 && keyBtn[i][j]->GetState() == STATE_CLICKED)
			{
				AddChar((shift || caps) ? keys[layout][i][j].chShift : keys[layout][i][j].ch);
				keyBtn[i][j]->SetState(KeyStateAfterClick(t), t->chan);

				//don't reset pos (the arrows only: GetSelected is -1 with the pointer)
				if(focus && KeyStateAfterClick(t) == STATE_SELECTED)
				{
					int selected = this->GetSelected();
					if(selected >= 0)
						_elements.at(selected)->SetState(STATE_SELECTED);
				}

				if(shift)
				{
					shift = 0;
					UpdateLabels();
				}
			}
		}
	}

	// the cursor (user 25/11): - and + of the remote (L and R of the
	// classic controller and of the GameCube one) move it a letter; A with
	// the pointer on the field puts it between the letters pointed at
	u32 wd = t->wpad ? t->wpad->btns_d : 0;
	if(wd & (WPAD_BUTTON_MINUS | WPAD_CLASSIC_BUTTON_MINUS | WPAD_CLASSIC_BUTTON_FULL_L) || t->pad.btns_d & PAD_TRIGGER_L)
		MoveCaret(-1);
	else if(wd & (WPAD_BUTTON_PLUS | WPAD_CLASSIC_BUTTON_PLUS | WPAD_CLASSIC_BUTTON_FULL_R) || t->pad.btns_d & PAD_TRIGGER_R)
		MoveCaret(1);
	else if(wd & WPAD_BUTTON_A && t->wpad->ir.valid)
	{
		int x = (int)t->wpad->ir.x, y = (int)t->wpad->ir.y;
		if(x >= KB_X && x < KB_X + KB_W && y >= 18 && y < 88)
			CaretAtX(x);
	}
	BackHeld(t);

	// it blinks: half a second on, half off (counted once a frame: Update
	// comes for every controller)
	if(t->chan == 0)
	{
		if(++blink >= 60)
			blink = 0;
		caretImg->SetVisible(blink < 30);
	}

	this->ToggleFocus(t);

	if(focus) // only send actions to this window if it's in focus
	{
		// pad/joystick navigation
		if(t->Right())
			this->MoveSelectionHor(1);
		else if(t->Left())
			this->MoveSelectionHor(-1);
		else if(t->Down())
			this->MoveSelectionVert(1);
		else if(t->Up())
			this->MoveSelectionVert(-1);
	}
}
