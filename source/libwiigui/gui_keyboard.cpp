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

static char tmptxt[MAX_KEYBOARD_DISPLAY+1];

// writes Unicode c as UTF-8, returns the number of bytes
static int EncodeUTF8(u16 c, char *out)
{
	if(c < 0x80) { out[0] = c; out[1] = 0; return 1; }
	if(c < 0x800) { out[0] = 0xC0 | (c >> 6); out[1] = 0x80 | (c & 0x3F); out[2] = 0; return 2; }
	out[0] = 0xE0 | (c >> 12); out[1] = 0x80 | ((c >> 6) & 0x3F); out[2] = 0x80 | (c & 0x3F); out[3] = 0;
	return 3;
}

static char * GetDisplayText(char * t)
{
	if(!t)
		return NULL;

	int len = strlen(t);

	if(len < MAX_KEYBOARD_DISPLAY)
		return t;

	int start = len-MAX_KEYBOARD_DISPLAY;
	while(start < len && (t[start] & 0xC0) == 0x80) // not inside a UTF-8 char
		++start;
	strncpy(tmptxt, &t[start], MAX_KEYBOARD_DISPLAY);
	tmptxt[MAX_KEYBOARD_DISPLAY] = 0;
	return &tmptxt[0];
}

/**
 * Constructor for the GuiKeyboard class.
 */

GuiKeyboard::GuiKeyboard(char * t, u32 max)
{
	width = 540;
	height = 400;
	shift = 0;
	caps = 0;
	selectable = true;
	focus = 1; // allow focus
	alignmentHor = ALIGN_CENTRE;
	alignmentVert = ALIGN_MIDDLE;
	// kbtextstr holds at most 255 bytes (folders ask for up to MAXPATHLEN)
	if(max > sizeof(kbtextstr)-1)
		max = sizeof(kbtextstr)-1;
	strncpy(kbtextstr, t, max);
	kbtextstr[max] = 0;
	kbtextmaxlen = max;
	layout = 0;

	// layout 0: US letters and symbols; layout 1: accented letters for
	// Italian, Spanish, French, German and Portuguese, and the other symbols
	Key thekeys[2][4][11] = {
	{
	{ {'1','!'},{'2','@'},{'3','#'},{'4','$'},{'5','%'},{'6','^'},{'7','&'},{'8','*'},{'9','('},{'0',')'},{0,0} },
	{ {'q','Q'},{'w','W'},{'e','E'},{'r','R'},{'t','T'},{'y','Y'},{'u','U'},{'i','I'},{'o','O'},{'p','P'},{'-','_'} },
	{ {'a','A'},{'s','S'},{'d','D'},{'f','F'},{'g','G'},{'h','H'},{'j','J'},{'k','K'},{'l','L'},{';',':'},{'\'','"'} },
	{ {'z','Z'},{'x','X'},{'c','C'},{'v','V'},{'b','B'},{'n','N'},{'m','M'},{',','<'},{'.','>'},{'/','?'},{0,0} }
	},
	{ // same places as layout 0 (row 0 and row 3 have 10 keys)
	{ {0xE0,0xC0},{0xE1,0xC1},{0xE2,0xC2},{0xE4,0xC4},{0xE3,0xC3},{0xE5,0xC5},{0xE6,0xC6},{0xE7,0xC7},{0xE8,0xC8},{0xE9,0xC9},{0,0} },
	{ {0xEA,0xCA},{0xEB,0xCB},{0xEC,0xCC},{0xED,0xCD},{0xEE,0xCE},{0xEF,0xCF},{0xF1,0xD1},{0xF2,0xD2},{0xF3,0xD3},{0xF4,0xD4},{0xF6,0xD6} },
	{ {0xF5,0xD5},{0xF8,0xD8},{0x153,0x152},{0xF9,0xD9},{0xFA,0xDA},{0xFB,0xDB},{0xFC,0xDC},{0xFD,0xDD},{0xFF,0x178},{0xDF,0xDF},{0xB0,0xB0} },
	{ {0xA1,0xA1},{0xBF,0xBF},{0x20AC,0xA3},{'=','+'},{'[','{'},{']','}'},{'\\','|'},{'~','`'},{0xAB,0xBB},{0xBA,0xAA},{0,0} }
	}
	};
	memcpy(keys, thekeys, sizeof(thekeys));

	keyTextbox = new GuiImageData(keyboard_textbox_png);
	keyTextboxImg = new GuiImage(keyTextbox);
	keyTextboxImg->SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	keyTextboxImg->SetPosition(0, 0);
	this->Append(keyTextboxImg);

	kbText = new GuiText(GetDisplayText(kbtextstr), 20, (GXColor){255, 255, 255, 0xff});
	kbText->SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	kbText->SetPosition(0, 13);
	this->Append(kbText);

	key = new GuiImageData(keyboard_key_png);
	keyOver = new GuiImageData(keyboard_key_over_png);
	keyMedium = new GuiImageData(keyboard_mediumkey_png);
	keyMediumOver = new GuiImageData(keyboard_mediumkey_over_png);
	keyLarge = new GuiImageData(keyboard_largekey_png);
	keyLargeOver = new GuiImageData(keyboard_largekey_over_png);

	//keySoundOver = new GuiSound(button_over_pcm, button_over_pcm_size, SOUND_PCM);
	//keySoundClick = new GuiSound(button_click_pcm, button_click_pcm_size, SOUND_PCM);
	trigA = new GuiTrigger;
	trigA->SetSimpleTrigger(-1, WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A, PAD_BUTTON_A, CTR_BUTTON_A);

	keyBackImg = new GuiImage(keyMedium);
	keyBackOverImg = new GuiImage(keyMediumOver);
	keyBackText = new GuiText("Back", 20, (GXColor){255, 255, 255, 0xff});
	keyBack = new GuiButton(keyMedium->GetWidth(), keyMedium->GetHeight());
	keyBack->SetImage(keyBackImg);
	keyBack->SetImageOver(keyBackOverImg);
	keyBack->SetLabel(keyBackText);
	//keyBack->SetSoundOver(keySoundOver);
	//keyBack->SetSoundClick(keySoundClick);
	keyBack->SetTrigger(trigA);
	keyBack->SetPosition(10*42+40, 0*42+80);
	keyBack->SetEffectGrow();
	this->Append(keyBack);

	keyCapsImg = new GuiImage(keyMedium);
	keyCapsOverImg = new GuiImage(keyMediumOver);
	keyCapsText = new GuiText("Caps", 20, (GXColor){255, 255, 255, 0xff});
	keyCaps = new GuiButton(keyMedium->GetWidth(), keyMedium->GetHeight());
	keyCaps->SetImage(keyCapsImg);
	keyCaps->SetImageOver(keyCapsOverImg);
	keyCaps->SetLabel(keyCapsText);
	//keyCaps->SetSoundOver(keySoundOver);
	//keyCaps->SetSoundClick(keySoundClick);
	keyCaps->SetTrigger(trigA);
	keyCaps->SetPosition(0, 2*42+80);
	keyCaps->SetEffectGrow();
	this->Append(keyCaps);

	keyShiftImg = new GuiImage(keyMedium);
	keyShiftOverImg = new GuiImage(keyMediumOver);
	keyShiftText = new GuiText("Shift", 20, (GXColor){255, 255, 255, 0xff});
	keyShift = new GuiButton(keyMedium->GetWidth(), keyMedium->GetHeight());
	keyShift->SetImage(keyShiftImg);
	keyShift->SetImageOver(keyShiftOverImg);
	keyShift->SetLabel(keyShiftText);
	//keyShift->SetSoundOver(keySoundOver);
	//keyShift->SetSoundClick(keySoundClick);
	keyShift->SetTrigger(trigA);
	keyShift->SetPosition(21, 3*42+80);
	keyShift->SetEffectGrow();
	this->Append(keyShift);

	keySpaceImg = new GuiImage(keyLarge);
	keySpaceOverImg = new GuiImage(keyLargeOver);
	keySpace = new GuiButton(keyLarge->GetWidth(), keyLarge->GetHeight());
	keySpace->SetImage(keySpaceImg);
	keySpace->SetImageOver(keySpaceOverImg);
	//keySpace->SetSoundOver(keySoundOver);
	//keySpace->SetSoundClick(keySoundClick);
	keySpace->SetTrigger(trigA);
	keySpace->SetPosition(0, 4*42+80);
	keySpace->SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	keySpace->SetEffectGrow();
	this->Append(keySpace);

	keyAccentImg = new GuiImage(keyMedium);
	keyAccentOverImg = new GuiImage(keyMediumOver);
	keyAccentText = new GuiText("\xC3\xA0\xC3\xA9\xC3\xB1", 20, (GXColor){255, 255, 255, 0xff}); // "\u00E0\u00E9\u00F1" in UTF-8: the accented letters
	keyAccent = new GuiButton(keyMedium->GetWidth(), keyMedium->GetHeight());
	keyAccent->SetImage(keyAccentImg);
	keyAccent->SetImageOver(keyAccentOverImg);
	keyAccent->SetLabel(keyAccentText);
	keyAccent->SetTrigger(trigA);
	keyAccent->SetPosition(0, 4*42+80);
	keyAccent->SetEffectGrow();
	this->Append(keyAccent);

	char txt[4];

	for(int i=0; i<4; i++)
	{
		for(int j=0; j<11; j++)
		{
			if(keys[0][i][j].ch != 0)
			{
				EncodeUTF8(keys[0][i][j].ch, txt);
				keyImg[i][j] = new GuiImage(key);
				keyImgOver[i][j] = new GuiImage(keyOver);
				keyTxt[i][j] = new GuiText(txt, 20, (GXColor){255, 255, 255, 0xff});
				keyTxt[i][j]->SetAlignment(ALIGN_CENTRE, ALIGN_BOTTOM);
				keyTxt[i][j]->SetPosition(0, -10);
				keyBtn[i][j] = new GuiButton(key->GetWidth(), key->GetHeight());
				keyBtn[i][j]->SetImage(keyImg[i][j]);
				keyBtn[i][j]->SetImageOver(keyImgOver[i][j]);
				//keyBtn[i][j]->SetSoundOver(keySoundOver);
				//keyBtn[i][j]->SetSoundClick(keySoundClick);
				keyBtn[i][j]->SetTrigger(trigA);
				keyBtn[i][j]->SetLabel(keyTxt[i][j]);
				keyBtn[i][j]->SetPosition(j*42+21*i+40, i*42+80);
				keyBtn[i][j]->SetEffectGrow();
				this->Append(keyBtn[i][j]);
			}
		}
	}
}

/**
 * Destructor for the GuiKeyboard class.
 */
GuiKeyboard::~GuiKeyboard()
{
	delete kbText;
	delete keyTextbox;
	delete keyTextboxImg;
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

	for(int i=0; i<4; i++)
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

	memcpy(&kbtextstr[len], utf8, n+1);
	kbText->SetText(GetDisplayText(kbtextstr));
}

// key labels for the current layout and shift/caps
void GuiKeyboard::UpdateLabels()
{
	char txt[4];

	for(int i=0; i<4; i++)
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
		keySpace->SetState(STATE_SELECTED, t->chan);
		
		//don't reset pos
		if(focus)
		{
			int selected = this->GetSelected();
			_elements.at(selected)->SetState(STATE_SELECTED);
		}
	}
	else if(keyBack->GetState() == STATE_CLICKED)
	{
		int len = strlen(kbtextstr);
		if(len > 0)
		{
			// remove the whole last character (UTF-8 may use several bytes)
			--len;
			while(len > 0 && (kbtextstr[len] & 0xC0) == 0x80)
				--len;
			kbtextstr[len] = 0;
			kbText->SetText(GetDisplayText(kbtextstr));
		}
		keyBack->SetState(STATE_SELECTED, t->chan);
		
		//don't reset pos
		if(focus)
		{
			int selected = this->GetSelected();
			_elements.at(selected)->SetState(STATE_SELECTED);
		}
	}
	else if(keyShift->GetState() == STATE_CLICKED)
	{
		shift ^= 1;
		keyShift->SetState(STATE_SELECTED, t->chan);
		update = true;
	}
	else if(keyCaps->GetState() == STATE_CLICKED)
	{
		caps ^= 1;
		keyCaps->SetState(STATE_SELECTED, t->chan);
		update = true;
	}
	else if(keyAccent->GetState() == STATE_CLICKED)
	{
		layout ^= 1;
		keyAccentText->SetText(layout ? "abc" : "\xC3\xA0\xC3\xA9\xC3\xB1");
		keyAccent->SetState(STATE_SELECTED, t->chan);
		update = true;
	}

	if(update)
		UpdateLabels();

	for(int i=0; i<4; i++)
	{
		for(int j=0; j<11; j++)
		{
			if(keys[0][i][j].ch != 0 && keyBtn[i][j]->GetState() == STATE_CLICKED)
			{
				AddChar((shift || caps) ? keys[layout][i][j].chShift : keys[layout][i][j].ch);
				keyBtn[i][j]->SetState(STATE_SELECTED, t->chan);

				//don't reset pos
				if(focus)
				{
					int selected = this->GetSelected();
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
