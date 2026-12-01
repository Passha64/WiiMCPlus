/****************************************************************************
 * WiiMC
 * menu_keyboard.cpp: the on-screen keyboard and keypad windows (they were in
 * menu.cpp; their own file so the simulator draws them, tools/sim)
 ***************************************************************************/

#include <gccore.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <wiiuse/wpad.h>
#include "libwiigui/gui.h"
#include "menu.h"
#include "menu_internal.h"
#include "input.h"
#include "look/look.h"

/****************************************************************************
 * OnScreenKeyboard
 *
 * Opens an on-screen keyboard window, with the data entered being stored
 * into the specified variable.
 ***************************************************************************/
bool OnScreenKeyboard(char *var, u32 maxlen, const char *caption)
{
	int save = -1;

	GuiKeyboard keyboard(var, maxlen);

	// the drafts (sec-Tastiera-A): Cancel on the left and OK on the right,
	// as on the Wii, 210x54, under the keys; "B = Cancel" between them
	GuiText okBtnTxt("OK", 21, look.text);
	LookBox okBtnImg(210, 54, look.button, 27); okBtnImg.SetRing(look.buttonRing, 2);
	LookBox okBtnImgOver(210, 54, look.button, 27); okBtnImgOver.SetRing(look.buttonRing, 4); // pointed at: a thicker ring
	GuiButton okBtn(210, 54);
	int kbL = GuiKeyboard::KeysLeft(), kbR = kbL + GuiKeyboard::KeysWidth(); // 22-618 in 4:3
	okBtn.SetPosition(kbR - 210, 404);
	okBtn.SetLabel(&okBtnTxt);
	okBtn.SetImage(&okBtnImg);
	okBtn.SetImageOver(&okBtnImgOver);
	okBtn.SetTrigger(trigA);
	okBtn.SetEffectGrow();

	GuiText cancelBtnTxt("Cancel", 21, look.text);
	LookBox cancelBtnImg(210, 54, look.buttonAlt, 27); cancelBtnImg.SetRing(look.buttonRing, 2); // buttonAlt: smoke in WiiMC Classic (27/11)
	LookBox cancelBtnImgOver(210, 54, look.buttonAlt, 27); cancelBtnImgOver.SetRing(look.buttonRing, 4);
	GuiButton cancelBtn(210, 54);
	cancelBtn.SetPosition(kbL, 404);
	cancelBtn.SetLabel(&cancelBtnTxt);
	cancelBtn.SetImage(&cancelBtnImg);
	cancelBtn.SetImageOver(&cancelBtnImgOver);
	cancelBtn.SetTrigger(trigA);
	cancelBtn.SetEffectGrow();

	GuiText hintTxt("B = Cancel", 15, look.text2);
	hintTxt.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	hintTxt.SetPosition(0, 422);

	// what is typed, over the buttons (24/11, bozze r5/r6: "List name",
	// "New name in "Favourites" · was: ...")
	GuiText captionTxt(NULL, 16, look.text);
	captionTxt.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	captionTxt.SetPosition(0, 366);
	captionTxt.SetMaxWidth(600);
	captionTxt.SetEllipsis(true);
	if(caption)
	{
		captionTxt.SetText(caption);
		keyboard.Append(&captionTxt);
	}

	keyboard.Append(&cancelBtn);
	keyboard.Append(&okBtn);
	keyboard.Append(&hintTxt);

	SuspendGui();
	mainWindow->SetState(STATE_DISABLED);
	mainWindow->Append(disabled);
	mainWindow->Append(&keyboard);
	ResumeGui();

	while(save == -1)
	{
		usleep(THREAD_SLEEP);
		SIM_FRAME();

		if(okBtn.GetState() == STATE_CLICKED || keyboard.enter) // Enter: as OK
			save = 1;
		else if(cancelBtn.GetState() == STATE_CLICKED || userInput[0].pad.btns_d == PAD_BUTTON_B ||
				userInput[0].cpad.data.down & CTR_BUTTON_B ||
				userInput[0].wpad->btns_d & (WPAD_BUTTON_B | WPAD_CLASSIC_BUTTON_B)) // the remote's B too (user 20/11), Wii U Pro Controller
			save = 0;
	}

	if(save)
		snprintf(var, maxlen+1, "%s", keyboard.kbtextstr);

	SuspendGui();
	mainWindow->Remove(&keyboard);
	mainWindow->Remove(disabled);
	mainWindow->SetState(STATE_DEFAULT);
	ResumeGui();

	return save;
}

bool OnScreenKeypad(char *var, u32 maxlen, bool enableNegative)
{
	int save = -1;

	GuiKeypad keypad(var, maxlen);
	
	if(enableNegative)
		keypad.EnableNegative();


	GuiText okBtnTxt("OK", 20, look.text);
	LookBox okBtnImg(LOOK_BTN_W, LOOK_BTN_H, look.button, LOOK_BTN_H / 2); okBtnImg.SetRing(look.buttonRing, 2); // the drafts: the colour of the chosen row, a light ring
	LookBox okBtnImgOver(LOOK_BTN_W, LOOK_BTN_H, look.button, LOOK_BTN_H / 2); okBtnImgOver.SetRing(look.buttonRing, 4); // pointed at: a thicker ring
	GuiButton okBtn(LOOK_BTN_W, LOOK_BTN_H);

	okBtn.SetAlignment(ALIGN_LEFT, ALIGN_BOTTOM);
	okBtn.SetPosition(25, -25);

	okBtn.SetLabel(&okBtnTxt);
	okBtn.SetImage(&okBtnImg);
	okBtn.SetImageOver(&okBtnImgOver);
	okBtn.SetTrigger(trigA);
	okBtn.SetEffectGrow();

	GuiText cancelBtnTxt("Cancel", 20, look.text);
	LookBox cancelBtnImg(LOOK_BTN_W, LOOK_BTN_H, look.button, LOOK_BTN_H / 2); cancelBtnImg.SetRing(look.buttonRing, 2); // the drafts: the colour of the chosen row, a light ring
	LookBox cancelBtnImgOver(LOOK_BTN_W, LOOK_BTN_H, look.button, LOOK_BTN_H / 2); cancelBtnImgOver.SetRing(look.buttonRing, 4); // pointed at: a thicker ring
	GuiButton cancelBtn(LOOK_BTN_W, LOOK_BTN_H);
	cancelBtn.SetAlignment(ALIGN_RIGHT, ALIGN_BOTTOM);
	cancelBtn.SetPosition(-25, -25);
	cancelBtn.SetLabel(&cancelBtnTxt);
	cancelBtn.SetImage(&cancelBtnImg);
	cancelBtn.SetImageOver(&cancelBtnImgOver);
	cancelBtn.SetTrigger(trigA);
	cancelBtn.SetEffectGrow();

	keypad.Append(&okBtn);
	keypad.Append(&cancelBtn);

	SuspendGui();
	mainWindow->SetState(STATE_DISABLED);
	mainWindow->Append(disabled);
	mainWindow->Append(&keypad);
	ResumeGui();

	while(save == -1)
	{
		usleep(THREAD_SLEEP);
		SIM_FRAME();

		if(okBtn.GetState() == STATE_CLICKED)
			save = 1;
		else if(cancelBtn.GetState() == STATE_CLICKED || userInput[0].pad.btns_d == PAD_BUTTON_B ||
				userInput[0].cpad.data.down & CTR_BUTTON_B ||
				userInput[0].wpad->btns_d & (WPAD_BUTTON_B | WPAD_CLASSIC_BUTTON_B)) // B closes as Cancel, as the keyboard (user 20/11)
			save = 0;
	}

	if(save)
		snprintf(var, maxlen+1, "%s", keypad.kptextstr);

	SuspendGui();
	mainWindow->Remove(&keypad);
	mainWindow->Remove(disabled);
	mainWindow->SetState(STATE_DEFAULT);
	ResumeGui();

	return save;
}
