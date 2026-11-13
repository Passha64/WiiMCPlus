/****************************************************************************
 * WiiMC
 * Tantric 2009-2012
 *
 * menu_dialogs.cpp
 * Split from menu.cpp: the dialog windows (WindowPrompt, ProgressWindow and
 * the progress thread, CancelAction, ShowProgress, ShowAction, the error and
 * information prompts) and SettingWindow
 ***************************************************************************/

#include <gccore.h>
#include <ogcsys.h>
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <wiiuse/wpad.h>

#include "libwiigui/gui.h"
#include "menu.h"
#include "menu_internal.h"
#include "wiimc.h"
#include "settings.h"
#include "player.h"
#include "input.h"
#include "utils/http.h" // http_cancel (fix207)
#include "utils/gettext.h"
#include "filelist.h"

/****************************************************************************
 * WindowPrompt
 *
 * Displays a prompt window to user, with information, an error message, or
 * presenting a user with a choice
 ***************************************************************************/
int
WindowPrompt(const char *title, wchar_t *msg, const char *btn1Label, const char *btn2Label)
{
	if(!mainWindow || ExitRequested)
		return 0;

	int choice = -1;

	GuiText msgTxt(NULL, 20, (GXColor){255, 255, 255, 255});
	msgTxt.SetWText(msg);
	msgTxt.SetWrap(true, 430);

	// a long message (fix204, photo: the 403 error, 5 lines) went over the
	// title and the button: the box has room for about 3 lines. Then the
	// taller box (as the language window), room for about 7. The estimate
	// counts the text as one line cut every 400 px (words do not fill a
	// line to the last pixel)
	int lines = msgTxt.GetTextWidth() / 400 + 1;
	bool tall = (lines > 3);
	int boxH = tall ? 352 : 244;
	if(lines > 7)
		msgTxt.SetFontSize(16); // still too long: smaller letters (about 9 lines)

	GuiWindow promptWindow(556, boxH);
	promptWindow.SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	promptWindow.SetPosition(0, -10);
	GuiImageData btnOutline(button_png);
	GuiImageData btnOutlineOver(button_over_png);

	// the tall box is decoded here (rare); the normal one is shared (fix244)
	GuiImageData *tallBox = tall ? new GuiImageData(dialogue_box_large_png) : NULL;
	GuiImage dialogBoxImg(tall ? tallBox : dialogBoxData);
	dialogBoxImg.SetAlpha(220);
	// no room left for the picture (GUI area full, fix273: error window
	// with no box, user's photo): a plain dark box keeps the text readable
	// 4x4 pixels made as big as the box: a full-size plain picture would ask
	// for the same ~800 KB that are missing
	GuiImage plainBox(4, 4, (GXColor){16, 24, 64, 230});
	plainBox.SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	plainBox.SetScaleX(556 / 4.0f);
	plainBox.SetScaleY(boxH / 4.0f);
	bool boxMissing = !(tall ? (tallBox && tallBox->GetImage()) : (dialogBoxData && dialogBoxData->GetImage()));

	GuiText titleTxt(title, 28, (GXColor){255, 255, 255, 255});
	titleTxt.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	titleTxt.SetPosition(0,18);
	// in the middle of the room between the title (ends ~56) and the
	// buttons (44 px high, 40 from the bottom)
	int roomTop = 56, roomBottom = boxH - 40 - 44 - 8;
	msgTxt.SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	msgTxt.SetPosition(0, (roomTop + roomBottom) / 2 - boxH / 2);

	GuiText btn1Txt(btn1Label, 20, (GXColor){255, 255, 255, 255});
	GuiImage btn1Img(&btnOutline);
	GuiImage btn1ImgOver(&btnOutlineOver);
	GuiButton btn1(btnOutline.GetWidth(), btnOutline.GetHeight());

	if(btn2Label)
	{
		btn1.SetAlignment(ALIGN_LEFT, ALIGN_BOTTOM);
		btn1.SetPosition(20, -40);
	}
	else
	{
		btn1.SetAlignment(ALIGN_CENTRE, ALIGN_BOTTOM);
		btn1.SetPosition(0, -40);
	}

	btn1.SetLabel(&btn1Txt);
	btn1.SetImage(&btn1Img);
	btn1.SetImageOver(&btn1ImgOver);
	btn1.SetTrigger(trigA);
	btn1.SetSelectable(false);
	btn1.SetEffectGrow();

	GuiText btn2Txt(btn2Label, 20, (GXColor){255, 255, 255, 255});
	GuiImage btn2Img(&btnOutline);
	GuiImage btn2ImgOver(&btnOutlineOver);
	GuiButton btn2(btnOutline.GetWidth(), btnOutline.GetHeight());
	btn2.SetAlignment(ALIGN_RIGHT, ALIGN_BOTTOM);
	btn2.SetPosition(-20, -40);
	btn2.SetLabel(&btn2Txt);
	btn2.SetImage(&btn2Img);
	btn2.SetImageOver(&btn2ImgOver);
	btn2.SetTrigger(trigA);
	btn2.SetSelectable(false);
	btn2.SetEffectGrow();

	promptWindow.Append(boxMissing ? &plainBox : &dialogBoxImg);
	promptWindow.Append(&titleTxt);
	promptWindow.Append(&msgTxt);
	promptWindow.Append(&btn1);

	if(btn2Label)
		promptWindow.Append(&btn2);

	promptWindow.SetEffect(EFFECT_FADE, 50);
	CancelAction();

	bool isDisabled = mainWindow->Find(disabled);

	SuspendGui();
	mainWindow->SetState(STATE_DISABLED);
	if(!isDisabled)
		mainWindow->Append(disabled);
	mainWindow->Append(&promptWindow);
	ResumeGui();

	while(choice == -1)
	{
		usleep(THREAD_SLEEP);

		if(btn1.GetState() == STATE_CLICKED || userInput[0].pad.btns_d == PAD_BUTTON_A ||
				userInput[0].cpad.data.down == CTR_BUTTON_A)
			choice = 1;
		else if(btn2.GetState() == STATE_CLICKED || userInput[0].pad.btns_d == PAD_BUTTON_B ||
				userInput[0].cpad.data.down == CTR_BUTTON_B ||
				userInput[0].wpad->btns_d & WPAD_CLASSIC_BUTTON_B) // Because Wii U Pro Controller...
			choice = 0;

		if(guiShutdown)
			choice = 0;
	}

	promptWindow.SetEffect(EFFECT_FADE, -50);
	while(promptWindow.GetEffect() > 0 && !guiShutdown) usleep(THREAD_SLEEP);
	SuspendGui();
	mainWindow->Remove(&promptWindow);
	if(!isDisabled)
		mainWindow->Remove(disabled);
	mainWindow->SetState(STATE_DEFAULT);
	ResumeGui();
	delete tallBox; // off the screen now (the GuiImage does not free its data)
	return choice;
}

// a text that must stay inside a button: one point smaller at a time until
// it is not wider than maxWidth (not below 14: still readable on a CRT).
// For translations longer than the English the button was made for (fix202)
void FitTextWidth(GuiText *t, int maxWidth)
{
	int size = t->GetFontSize();
	while(size > 14 && t->GetTextWidth() > maxWidth)
		t->SetFontSize(--size);
}

int WindowPrompt(const char *title, const char *msg, const char *btn1Label, const char *btn2Label)
{
	wchar_t *tempmsg = charToWideChar(gettext(msg));
	int res = WindowPrompt(title, tempmsg, btn1Label, btn2Label);
	delete[] tempmsg;
	return res;
}

/****************************************************************************
 * ProgressWindow
 *
 * Opens a window, which displays progress to the user. Can either display a
 * progress bar showing % completion, or a throbber that only shows that an
 * action is in progress.
 ***************************************************************************/
static int progsleep = 0;
static UpdateCallback progressCancelCallback = NULL;

/****************************************************************************
 * Loading status (fix206)
 *
 * While a stream opens the window said only "Loading..." and the user could
 * not tell whether anything was arriving (a TV channel took so long that the
 * user closed WiiMC). Two small lines under the throbber now say what is
 * happening: "Connecting to <server>", "Waiting for the server", "Received
 * N KB", with the seconds gone by; and, when LoadNewFile() can stop the
 * opening, "Press B to cancel".
 * The MPlayer and cache threads only store a name and numbers here (C
 * functions, player_events.h); the progress thread makes the texts.
 ***************************************************************************/
static char loadingHost[64] = "";
static volatile int loadingStage = 0; // 0 nothing yet, 1 connecting, 2 connected
static volatile u32 loadingBytes = 0;
static u64 loadingSince = 0;
// what B stops (fix207): 0 nothing, 1 our web requests (the check of a web
// address, menu_browse.cpp), 2 the player opening a file (LoadNewFile).
// The progress thread reads B: the main thread is busy in both cases
static volatile int loadingCancelPhase = 0;
static volatile bool loadingCancelled = false;

extern "C" void LoadingStatusConnecting(const char *host)
{
	u32 level = IRQ_Disable(); // the progress thread copies it: whole or not at all
	snprintf(loadingHost, sizeof(loadingHost), "%s", host ? host : "");
	loadingStage = 1;
	IRQ_Restore(level);
}

extern "C" void LoadingStatusConnected(void) { loadingStage = 2; }
extern "C" void LoadingStatusBytes(unsigned int bytes) { loadingBytes += bytes; }

static void LoadingStatusReset()
{
	u32 level = IRQ_Disable();
	loadingHost[0] = 0;
	loadingStage = 0;
	loadingBytes = 0;
	loadingSince = gettime();
	loadingCancelled = false;
	IRQ_Restore(level);
}

void SetLoadingCancelable(int phase) { loadingCancelPhase = phase; }
bool LoadingCancelled() { return loadingCancelled; }

// B pressed while the window is up: stop what can be stopped now
static void LoadingCancelNow()
{
	if(loadingCancelled || loadingCancelPhase == 0)
		return;
	loadingCancelled = true;
	if(loadingCancelPhase == 1)
		http_cancel = true; // tcp_connect / tcp_readln give up (utils/http.cpp)
	else
		Player_CancelOpening(); // nothing if the player already handed back control
	printf("gui: loading cancelled with B (phase %d)\n", loadingCancelPhase);
}

// the two lines, made again 5 times a second by the progress thread
static void LoadingStatusTexts(char *status, int slen, char *hint, int hlen)
{
	char host[64];
	u32 level = IRQ_Disable();
	memcpy(host, loadingHost, sizeof(host));
	int stage = loadingStage;
	u32 bytes = loadingBytes;
	IRQ_Restore(level);
	host[sizeof(host)-1] = 0;

	int secs = diff_usec(loadingSince, gettime()) / 1000000;
	char what[128] = "";

	if(loadingCancelled)
		snprintf(what, sizeof(what), "%s", gettext("Cancelling..."));
	else if(bytes > 0)
		snprintf(what, sizeof(what), gettext("Received %u KB"), (unsigned)((bytes + 1023) / 1024));
	else if(stage == 2)
		snprintf(what, sizeof(what), "%s", gettext("Waiting for the server"));
	else if(stage == 1 && host[0])
		snprintf(what, sizeof(what), gettext("Connecting to %s"), host);

	// the seconds only when it is slow; nothing at all for a quick local file
	if(secs >= 2 && what[0])
		snprintf(status, slen, "%s  -  %d s", what, secs);
	else if(secs >= 2)
		snprintf(status, slen, "%d s", secs);
	else
		snprintf(status, slen, "%s", what);

	if(loadingCancelPhase && !loadingCancelled && secs >= 3)
		snprintf(hint, hlen, "%s", gettext("Press B to cancel"));
	else
		hint[0] = 0;
}

static void
ProgressWindow(char *title, char *msg)
{
	GuiWindow promptWindow(556,244);
	promptWindow.SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	promptWindow.SetPosition(0, -10);
	GuiImageData btnOutline(button_png);
	GuiImageData btnOutlineOver(button_over_png);

	GuiImage dialogBoxImg(dialogBoxData); // shared, decoded once (fix244)
	dialogBoxImg.SetAlpha(220);
	
	int baroffset = 556/2 - progressEmpty->GetWidth()/2;

	GuiImage progressEmptyImg(progressEmpty);
	progressEmptyImg.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	progressEmptyImg.SetPosition(baroffset, 40);
	
	GuiImage progressLeftImg(progressLeft);
	progressLeftImg.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	progressLeftImg.SetPosition(baroffset, 40);
	progressLeftImg.SetVisible(false);
	
	GuiImage progressMidImg(progressMid);
	progressMidImg.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	progressMidImg.SetPosition(baroffset+8, 40);
	progressMidImg.SetTile(0);

	GuiImage progressLineImg(progressLine);
	progressLineImg.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	progressLineImg.SetPosition(baroffset+8, 40);
	progressLineImg.SetVisible(false);

	GuiImage progressRightImg(progressRight);
	progressRightImg.SetAlignment(ALIGN_RIGHT, ALIGN_MIDDLE);
	progressRightImg.SetPosition(-baroffset, 40);
	progressRightImg.SetVisible(false);

	GuiImage throbberImg(throbber);
	throbberImg.SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	throbberImg.SetPosition(0, 40);

	GuiText titleTxt(title, 28, (GXColor){255, 255, 255, 255});
	titleTxt.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	titleTxt.SetPosition(0,18);
	GuiText msgTxt(msg, 20, (GXColor){255, 255, 255, 255});
	msgTxt.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	msgTxt.SetPosition(0, 80);

	// the loading status (fix206), only with the throbber and no Cancel button
	// (fix207, photo: the status line was squeezed under the throbber with
	// a big gap above it, and the list showed through the box): message,
	// throbber, status and hint evenly spaced; box nearly opaque
	GuiText statusTxt(NULL, 18, (GXColor){210, 210, 210, 255});
	statusTxt.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	statusTxt.SetPosition(0, 164);
	statusTxt.SetMaxWidth(500);
	GuiText hintTxt(NULL, 18, (GXColor){255, 255, 255, 255});
	hintTxt.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	hintTxt.SetPosition(0, 196);
	bool showStatus = (showProgress == 2 && !progressCancelCallback);
	if(showStatus)
	{
		dialogBoxImg.SetAlpha(245);
		msgTxt.SetPosition(0, 64);
		throbberImg.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
		throbberImg.SetPosition(0, 104); // 104-152
	}

	GuiText cancelBtnTxt("Cancel", 20, (GXColor){255, 255, 255, 255});
	GuiImage cancelBtnImg(&btnOutline);
	GuiImage cancelBtnImgOver(&btnOutlineOver);
	GuiButton cancelBtn(btnOutline.GetWidth(), btnOutline.GetHeight());

	cancelBtn.SetAlignment(ALIGN_CENTRE, ALIGN_BOTTOM);
	cancelBtn.SetPosition(0, -20);
	cancelBtn.SetLabel(&cancelBtnTxt);
	cancelBtn.SetImage(&cancelBtnImg);
	cancelBtn.SetImageOver(&cancelBtnImgOver);
	cancelBtn.SetTrigger(trigA);
	cancelBtn.SetSelectable(false);
	cancelBtn.SetEffectGrow();
	cancelBtn.SetUpdateCallback(progressCancelCallback);
	
	promptWindow.Append(&dialogBoxImg);
	promptWindow.Append(&titleTxt);
	promptWindow.Append(&msgTxt);
	
	if(progressCancelCallback)
	{
		msgTxt.SetPosition(0, 60);
		throbberImg.SetPosition(0, 10);
		promptWindow.Append(&cancelBtn);
	}

	if(showProgress == 1)
	{
		promptWindow.Append(&progressEmptyImg);
		promptWindow.Append(&progressLeftImg);
		promptWindow.Append(&progressMidImg);
		promptWindow.Append(&progressLineImg);
		promptWindow.Append(&progressRightImg);
	}
	else
	{
		promptWindow.Append(&throbberImg);
	}

	if(showStatus)
	{
		promptWindow.Append(&statusTxt);
		promptWindow.Append(&hintTxt);
	}
	
	// wait to see if progress flag changes soon
	progsleep = 400000;

	while(progsleep > 0)
	{
		if(!showProgress)
			break;
		usleep(THREAD_SLEEP);
		progsleep -= THREAD_SLEEP;
	}

	if(!showProgress || progressThreadHalt > 0)
		return;

	// the texts were made 0.4 s ago: if the language was loaded meanwhile
	// (start-up: LoadSettings) they would stay in English, because the
	// window was not on the screen yet when every text was translated again
	// (fix174)
	titleTxt.ResetText();
	msgTxt.ResetText();
	cancelBtnTxt.ResetText();

	SuspendGui();
	int oldState = mainWindow->GetState();
	bool isDisabled = mainWindow->Find(disabled);
	mainWindow->SetState(STATE_DISABLED);
	if(!isDisabled)
		mainWindow->Append(disabled);
	mainWindow->Append(&promptWindow);
	ResumeGui();

	float angle = 0;
	u32 count = 0;
	bool bWasDown = true; // B may still be down from the choice: only a new press counts
	float done = 0;
	int tile = 0;
	int maxtile = (progressEmpty->GetWidth()-16)/4;

	while(showProgress && progressThreadHalt == 0)
	{
		progsleep = 20000;

		while(progsleep > 0)
		{
			if(!showProgress)
				break;
			usleep(THREAD_SLEEP);
			progsleep -= THREAD_SLEEP;
		}
		
		if(ssTimer != 0) //avoind the screensaver, it causes weird glitches
		{
			ssTimer = 0;
			screensaverThreadHalt = 1;
		}

		if(showProgress == 1)
		{
			done = progressDone/(float)progressTotal;

			if(done > 0.02)
			{
				progressLeftImg.SetVisible(true);
				tile = (maxtile+2)*(done-0.02);
				if(tile > maxtile) tile = maxtile;
				progressMidImg.SetTile(tile);
				progressLineImg.SetPosition(baroffset+8 + tile*4, 40);
				progressLineImg.SetVisible(true);
			}
			
			if(tile == maxtile)
			{
				progressLineImg.SetVisible(false);
				progressRightImg.SetVisible(true);
			}
		}
		else if(showProgress == 2)
		{
			if(count % 5 == 0)
			{
				angle+=45.0f;
				if(angle >= 360.0f)
					angle = 0;
				throbberImg.SetAngle(angle);
			}
			if(showStatus)
			{
				bool bDown = (remoteHeld & (WPAD_BUTTON_B | WPAD_CLASSIC_BUTTON_B)) ||
					(PAD_ButtonsHeld(0) & PAD_BUTTON_B);
				if(bDown && !bWasDown)
					LoadingCancelNow();
				bWasDown = bDown;
			}
			if(showStatus && count % 10 == 0)
			{
				char status[200], hint[100];
				LoadingStatusTexts(status, sizeof(status), hint, sizeof(hint));
				statusTxt.SetText(status); // GuiText has its own lock
				hintTxt.SetText(hint);
			}
			++count;
		}
	}

	SuspendGui();
	mainWindow->Remove(&promptWindow);
	if(!isDisabled)
		mainWindow->Remove(disabled);
	mainWindow->SetState(oldState);
	ResumeGui();
}

void *ProgressThread (void *arg)
{
	while(1)
	{
		if(progressThreadHalt == 1)
			LWP_SuspendThread (progressthread);
		if(progressThreadHalt == 2)
			return NULL;

		ProgressWindow(progressTitle, progressMsg);
		usleep(THREAD_SLEEP);
	}
	return NULL;
}

/****************************************************************************
 * CancelAction
 *
 * Signals the GUI progress window thread to halt, and waits for it to
 * finish. Prevents multiple progress window events from interfering /
 * overriding each other.
 ***************************************************************************/
void
CancelAction()
{
	progressThreadHalt = 1;
	showProgress = 0;
	progressCancelCallback = NULL;

	if(progressthread == LWP_THREAD_NULL)
		return;

	// wait for thread to finish
	while(!LWP_ThreadIsSuspended(progressthread))
		usleep(THREAD_SLEEP);
}

/****************************************************************************
 * ShowProgress
 *
 * Updates the variables used by the progress window for drawing a progress
 * bar. Also resumes the progress window thread if it is suspended.
 ***************************************************************************/
extern "C" {
void
ShowProgress (const char *msg, int done, int total)
{
	if(progressthread == LWP_THREAD_NULL || guiShutdown)
		return;

	if(!mainWindow || ExitRequested)
		return;

	if(total <= 0 || done < 0) // invalid values
		return;

	if(done > total) // this shouldn't happen
		done = total;

	if(showProgress != 1)
		CancelAction(); // wait for previous progress window to finish

	snprintf(progressMsg, 200, "%s", gettext(msg));
	snprintf(progressTitle, sizeof(progressTitle), "Please Wait");
	progressThreadHalt = 0;
	showProgress = 1;
	progressTotal = total;
	progressDone = done;

	LWP_ResumeThread (progressthread);
}
}
/****************************************************************************
 * ShowAction
 *
 * Shows that an action is underway. Also resumes the progress window thread
 * if it is suspended.
 ***************************************************************************/
void
ShowAction (const char *msg, UpdateCallback cancelCallback)
{
	if(!mainWindow || ExitRequested)
		return;

	if(progressthread == LWP_THREAD_NULL || guiShutdown)
		return;

	if(showProgress != 2)
		CancelAction(); // wait for previous progress window to finish

	// Reduce the loop times for ADX/BRSTM/etc to 0 so that other files load freely
	Player_SetSpecialLoops(0);
	//loop_ed_point = 0;
	
	snprintf(progressMsg, 200, "%s", gettext(msg));
	snprintf(progressTitle, sizeof(progressTitle), "Please Wait");
	LoadingStatusReset(); // a new wait: its own seconds and data (fix206)
	progressThreadHalt = 0;
	showProgress = 2;
	progressDone = 0;
	progressTotal = 0;
	progressCancelCallback = cancelCallback;
		
	LWP_ResumeThread (progressthread);
}

void
ShowAction (const char *msg)
{
	ShowAction (msg, NULL);
}

/****************************************************************************
 * Notice (fix173)
 *
 * A short line of text on a dark box, above the audio bar, that goes away by
 * itself after NOTICE_MS: for news that needs no answer ("12 songs added to
 * the playlist"). Unlike ShowAction it neither waits nor blocks the screen.
 * Main thread only (see menu_internal.h).
 ***************************************************************************/
#define NOTICE_MS 1500

static GuiWindow *noticeWindow = NULL;
static GuiImage *noticeBox = NULL;
static GuiText *noticeTxt = NULL;
static u64 noticeSince = 0;

void HideNotice()
{
	if(!noticeWindow)
		return;
	SuspendGui();
	mainWindow->Remove(noticeWindow);
	ResumeGui();
	delete noticeWindow;
	delete noticeBox;
	delete noticeTxt;
	noticeWindow = NULL;
	noticeBox = NULL;
	noticeTxt = NULL;
}

void ShowNotice(const char *msg)
{
	HideNotice(); // one at a time: the newest wins

	noticeTxt = new GuiText(msg, 20, (GXColor){255, 255, 255, 255}); // translated by GuiText
	noticeTxt->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	int w = noticeTxt->GetTextWidth() + 40;
	if(w > screenwidth - 80)
	{
		w = screenwidth - 80;
		noticeTxt->SetMaxWidth(w - 20);
	}
	// a colour picture is written in 4x4 blocks (GX texture): with a width
	// that is not a multiple of 4 the right edge came out as coloured dots
	// and the box was broken (fix187, photo of the screen)
	w = (w + 3) & ~3;
	noticeBox = new GuiImage(w, 40, (GXColor){0, 0, 0, 200});
	noticeWindow = new GuiWindow(w, 40);
	noticeWindow->SetAlignment(ALIGN_CENTRE, ALIGN_BOTTOM);
	noticeWindow->SetPosition(0, -120); // just above the audio bar (80 px high, 30 from the bottom)
	noticeWindow->Append(noticeBox);
	noticeWindow->Append(noticeTxt);

	SuspendGui();
	mainWindow->Append(noticeWindow);
	ResumeGui();
	noticeSince = gettime();
}

void UpdateNotice()
{
	if(noticeWindow && diff_usec(noticeSince, gettime()) >= NOTICE_MS*1000)
		HideNotice();
}

// hides the window shown by ShowLoadingAction (MPlayer, after filling the
// cache). Nobody closed it when the player opened the next song by itself or
// when the menu had already closed its own window: it stayed on screen

extern "C" void HideLoadingAction (void)
{
	if(showProgress == 2 && progressCancelCallback == NULL)
		CancelAction();
}

// activity indicator (spinning) for C code, e.g. while MPlayer opens a stream
extern "C" void ShowLoadingAction (const char *msg)
{
	if(showProgress == 2) // already showing: don't restart the window
		return;
	ShowAction(msg, NULL);
}

void ErrorPrompt(const char *msg)
{
	WindowPrompt("Error", gettext(msg), "OK", NULL);
}

int ErrorPromptRetry(const char *msg)
{
	return WindowPrompt("Error", gettext(msg), "Retry", "Cancel");
}

void ErrorPrompt(wchar_t *msg)
{
	WindowPrompt("Error", msg, "OK", NULL);
}

int ErrorPromptRetry(wchar_t *msg)
{
	return WindowPrompt("Error", msg, "Retry", "Cancel");
}

void InfoPrompt(const char *msg)
{
	WindowPrompt("Information", gettext(msg), "OK", NULL);
}

void InfoPrompt(const char *title, const char *msg)
{
	WindowPrompt(title, gettext(msg), "OK", NULL);
}

void InfoPrompt(wchar_t *msg)
{
	WindowPrompt("Information", msg, "OK", NULL);
}

void InfoPrompt(const char *title, wchar_t *msg)
{
	WindowPrompt(title, msg, "OK", NULL);
}

/****************************************************************************
 * SettingWindow
 *
 * Opens a new window, with the specified window element appended. Allows
 * for a customizable prompted setting.
 ***************************************************************************/
int
SettingWindow(const char *title, GuiWindow *w)
{
	int save = -1;

	GuiWindow promptWindow(556,244);
	promptWindow.SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	GuiImageData btnOutline(button_png);
	GuiImageData btnOutlineOver(button_over_png);

	GuiImage dialogBoxImg(dialogBoxData); // shared, decoded once (fix244)
	dialogBoxImg.SetAlpha(220);

	GuiText titleTxt(title, 28, (GXColor){255, 255, 255, 255});
	titleTxt.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	titleTxt.SetPosition(0,18);

	GuiText okBtnTxt("OK", 20, (GXColor){255, 255, 255, 255});
	GuiImage okBtnImg(&btnOutline);
	GuiImage okBtnImgOver(&btnOutlineOver);
	GuiButton okBtn(btnOutline.GetWidth(), btnOutline.GetHeight());

	okBtn.SetAlignment(ALIGN_LEFT, ALIGN_BOTTOM);
	okBtn.SetPosition(20, -25);

	okBtn.SetLabel(&okBtnTxt);
	okBtn.SetImage(&okBtnImg);
	okBtn.SetImageOver(&okBtnImgOver);
	okBtn.SetTrigger(trigA);
	okBtn.SetSelectable(false);
	okBtn.SetEffectGrow();

	GuiText cancelBtnTxt("Cancel", 20, (GXColor){255, 255, 255, 255});
	GuiImage cancelBtnImg(&btnOutline);
	GuiImage cancelBtnImgOver(&btnOutlineOver);
	GuiButton cancelBtn(btnOutline.GetWidth(), btnOutline.GetHeight());
	cancelBtn.SetAlignment(ALIGN_RIGHT, ALIGN_BOTTOM);
	cancelBtn.SetPosition(-20, -25);
	cancelBtn.SetLabel(&cancelBtnTxt);
	cancelBtn.SetImage(&cancelBtnImg);
	cancelBtn.SetImageOver(&cancelBtnImgOver);
	cancelBtn.SetTrigger(trigA);
	cancelBtn.SetSelectable(false);
	cancelBtn.SetEffectGrow();

	promptWindow.Append(&dialogBoxImg);
	promptWindow.Append(&titleTxt);
	promptWindow.Append(&okBtn);
	promptWindow.Append(&cancelBtn);

	SuspendGui();
	mainWindow->SetState(STATE_DISABLED);
	mainWindow->Append(disabled);
	mainWindow->Append(&promptWindow);
	mainWindow->Append(w);
	ResumeGui();

	while(save == -1)
	{
		usleep(THREAD_SLEEP);

		if(okBtn.GetState() == STATE_CLICKED)
			save = 1;
		else if(cancelBtn.GetState() == STATE_CLICKED)
			save = 0;
		
		else if(userInput[0].pad.btns_d == PAD_BUTTON_A ||
				userInput[0].cpad.data.down == CTR_BUTTON_A)
			save = 1;
		else if(userInput[0].pad.btns_d == PAD_BUTTON_B ||
				userInput[0].cpad.data.down == CTR_BUTTON_B ||
				userInput[0].wpad->btns_d & WPAD_CLASSIC_BUTTON_B)
			save = 0;
	}
	SuspendGui();
	mainWindow->Remove(&promptWindow);
	mainWindow->Remove(w);
	mainWindow->Remove(disabled);
	mainWindow->SetState(STATE_DEFAULT);
	ResumeGui();
	return save;
}
