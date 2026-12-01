/****************************************************************************
 * libwiigui
 *
 * Tantric 2009-2012
 *
 * gui_keypad.cpp
 *
 * GUI class definitions
 ***************************************************************************/

#include "gui.h"

#include "look/look.h"

// new look: the keys as the rows (the colour of a row, the chosen one's
// colour with a light ring when pointed), in a panel as the windows'
static GuiImage *LookKey(int w, bool over)
{
	LookBox *b = new LookBox(w, 40, over ? look.keyOn : look.key, 8);
	if(over)
		b->SetRing(look.ring, 2);
	return b;
}

static char tmptxt[MAX_KEYBOARD_DISPLAY];

static char * GetDisplayText(char * t)
{
	if(!t)
		return NULL;

	int len = strlen(t);

	if(len < MAX_KEYBOARD_DISPLAY)
		return t;

	strncpy(tmptxt, &t[len-MAX_KEYBOARD_DISPLAY], MAX_KEYBOARD_DISPLAY);
	tmptxt[MAX_KEYBOARD_DISPLAY-1] = 0;
	return &tmptxt[0];
}

/**
 * Constructor for the GuiKeypad class.
 */

GuiKeypad::GuiKeypad(char * t, u32 max)
{
	width = 540;
	height = 400;
	selectable = true;
	alignmentHor = ALIGN_CENTRE;
	alignmentVert = ALIGN_MIDDLE;
	strncpy(kptextstr, t, max);
	kptextstr[max] = 0;
	kptextmaxlen = max;

	char thekeys[4][3] = {
		{ '1', '2', '3' },	
		{ '4', '5', '6' },
		{ '7', '8',	'9'	},
		{ '-', '0', '.' }
	};
	memcpy(keys, thekeys, sizeof(thekeys));

	keyTextbox = new GuiImageData(keyboard_textbox_png);
	// the panel, as the windows' (tema-Messaggio): from 16 px above the
	// text to 16 px under OK / Cancel
	panelImg = new LookBox(width + 32, 407, look.popup, 16);
	((LookBox *)panelImg)->SetRing(look.popupLine, 3);
	panelImg->SetPosition(-16, -16);
	this->Append(panelImg);

	// the text: a field as the rows', a ring
	keyTextboxImg = new LookBox(400, 40, look.field, 10);
	((LookBox *)keyTextboxImg)->SetRing(look.popupLine, 2);
	keyTextboxImg->SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	keyTextboxImg->SetPosition(0, 0);
	this->Append(keyTextboxImg);

	kpText = new GuiText(GetDisplayText(kptextstr), 20, look.text);
	kpText->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	kpText->SetPosition(0, 20 - height / 2);
	this->Append(kpText);

	key = new GuiImageData(keyboard_key_png);
	keyOver = new GuiImageData(keyboard_key_over_png);
	keyMedium = new GuiImageData(keyboard_mediumkey_png);
	keyMediumOver = new GuiImageData(keyboard_mediumkey_over_png);

	trigA = new GuiTrigger;
	trigA->SetSimpleTrigger(-1, WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A, PAD_BUTTON_A, CTR_BUTTON_A);
	
	keyBackImg = LookKey(80, false);
	keyBackOverImg = LookKey(80, true);
	keyBackText = new GuiText("Back", 18, look.text);
	keyBack = new GuiButton(keyMedium->GetWidth(), keyMedium->GetHeight());
	keyBack->SetImage(keyBackImg);
	keyBack->SetImageOver(keyBackOverImg);
	keyBack->SetLabel(keyBackText);
	keyBack->SetTrigger(trigA);
	keyBack->SetPosition(3*42+207, 100);
	keyBack->SetEffectGrow();
	this->Append(keyBack);

	char txt[2] = { 0, 0 };

	for(int i=0; i<4; i++)
	{
		for(int j=0; j<3; j++)
		{
			if(keys[i][j] != '\0')
			{
				txt[0] = keys[i][j];
				keyImg[i][j] = LookKey(40, false);
				keyImgOver[i][j] = LookKey(40, true);
				keyTxt[i][j] = new GuiText(txt, 20, look.text);
				keyTxt[i][j]->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
				keyTxt[i][j]->SetPosition(0, -1);
				keyBtn[i][j] = new GuiButton(key->GetWidth(), key->GetHeight());
				keyBtn[i][j]->SetImage(keyImg[i][j]);
				keyBtn[i][j]->SetImageOver(keyImgOver[i][j]);
				keyBtn[i][j]->SetTrigger(trigA);
				keyBtn[i][j]->SetLabel(keyTxt[i][j]);
				keyBtn[i][j]->SetPosition(j*42+207, i*42+100);
				keyBtn[i][j]->SetEffectGrow();
				this->Append(keyBtn[i][j]);
			}
		}
	}
	
	// disable '-' by default
	keyBtn[3][0]->SetState(STATE_DISABLED);
	keyBtn[3][0]->SetVisible(false);
}

/**
 * Destructor for the GuiKeypad class.
 */
GuiKeypad::~GuiKeypad()
{
	delete kpText;
	delete keyTextbox;
	delete keyTextboxImg;
	delete panelImg;
	delete keyBackText;
	delete keyBackImg;
	delete keyBackOverImg;
	delete keyBack;
	delete key;
	delete keyOver;
	delete keyMedium;
	delete keyMediumOver;
	delete trigA;

	for(int i=0; i<4; i++)
	{
		for(int j=0; j<3; j++)
		{
			if(keys[i][j] != '\0')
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
void *GuiKeypad::operator new(size_t size)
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
void GuiKeypad::operator delete(void *p)
{
	gui_free(p);
}

// overloaded new operator for arrays
void *GuiKeypad::operator new[](size_t size)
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
void GuiKeypad::operator delete[](void *p)
{
	gui_free(p);
}

void GuiKeypad::EnableNegative()
{
	keyBtn[3][0]->SetState(STATE_DEFAULT);
	keyBtn[3][0]->SetVisible(true);
}

void GuiKeypad::Update(GuiTrigger * t)
{
	if(_elements.size() == 0 || (state == STATE_DISABLED && parentElement))
		return;

	for (u8 i = 0; i < _elements.size(); i++)
	{
		try	{ _elements.at(i)->Update(t); }
		catch (const std::exception& e) { }
	}
	
	if(keyBack->GetState() == STATE_CLICKED)
	{
		if(strlen(kptextstr) > 0)
		{
			kptextstr[strlen(kptextstr)-1] = 0;
			kpText->SetText(GetDisplayText(kptextstr));
		}
		keyBack->SetState(STATE_SELECTED, t->chan);
		
		//don't reset pos
		//if(focus)
		//{
			int selected = this->GetSelected();
			_elements.at(selected)->SetState(STATE_SELECTED);
		//}
	}

	for(int i=0; i<4; i++)
	{
		for(int j=0; j<3; j++)
		{
			if(keys[i][j] != '\0')
			{
				if(keyBtn[i][j]->GetState() == STATE_CLICKED)
				{
					if(strlen(kptextstr) < kptextmaxlen)
						kptextstr[strlen(kptextstr)] = keys[i][j];

					kpText->SetText(GetDisplayText(kptextstr));
					keyBtn[i][j]->SetState(STATE_SELECTED, t->chan);
					
					//don't reset pos
					//if(focus)
					//{
						int selected = this->GetSelected();
						_elements.at(selected)->SetState(STATE_SELECTED);
					//}
				}
			}
		}
	}
	
	//dpad/stick movement
	if(t->Right())
		this->MoveSelectionHor(1);
	else if(t->Left())
		this->MoveSelectionHor(-1);
	else if(t->Down())
		this->MoveSelectionVert(1);
	else if(t->Up())
		this->MoveSelectionVert(-1);
}
