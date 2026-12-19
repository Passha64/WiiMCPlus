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
#include <ctype.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <wiiuse/wpad.h>

#include "libwiigui/gui.h"
#include "messages.h" // MessageWaitBegin: the texts of the waits
#include "menu.h"
#include "look/look.h" // new look (docs/LOOK.md)
#include "menu_internal.h"
#include "wiimc.h"
#include "settings.h"
#include "player.h"
#include "input.h"
#include "utils/http.h" // http_cancel (fix207)
#include "devices/netcancel.h" // NetCancel_* (fix299)
#include "devices/networkop.h" // CancelNetworkInit (fix311)
#include "utils/gettext.h"
#include "filelist.h"

// action sessions (fix311): see ActionSessionBegin below
static int actionSession = 0;
static volatile bool progressMsgChanged = false;
static void CloseActionWindow();
static bool ActionWindowUp();

/****************************************************************************
 * WindowPrompt
 *
 * Displays a prompt window to user, with information, an error message, or
 * presenting a user with a choice
 ***************************************************************************/

/****************************************************************************
 * MessageIconFor: the icon on top of a message, after its kind (the user,
 * 20/11: "coherent with the kind of error"): the network (wifi) when it is
 * about a connection, a server or a share; a warning for the other errors;
 * an "i" for the rest. Read from the title (as written in the code) and the
 * text (translated: the Italian words too)
 ***************************************************************************/
static const u8 *MessageIconFor(const char *title, const wchar_t *msg)
{
	static const char *net[] = { "connection", "network", "server", "smb", "ftp", "dlna", "upnp",
		"http", "wifi", "internet", "share", "connessione", "rete", "condivisione", NULL };
	char low[512] = "";
	int n = 0;
	for(int i = 0; title && title[i] && n < 200; i++)
		low[n++] = tolower((unsigned char)title[i]);
	low[n++] = ' ';
	for(int i = 0; msg && msg[i] && n < (int)sizeof(low) - 1; i++)
		low[n++] = msg[i] < 128 ? tolower((int)msg[i]) : ' ';
	low[n] = 0;
	for(int i = 0; net[i]; i++)
		if(strstr(low, net[i]))
			return look_msg_wifi_png; // the wifi waves (the drafts: 46 px)
	if(strstr(low, "error") || strstr(low, "errore") || strstr(low, "fail") || strstr(low, "cannot") ||
		strstr(low, "not found") || strstr(low, "impossibile"))
		return look_msg_warning_png;
	return look_msg_info_png;
}

// the buttons of the message on screen (the bench: punta-pulsante)
static GuiButton *promptBtn[2] = { NULL, NULL };

// a message that answers itself (WindowPromptTimed): the seconds left, the
// line of the countdown under the text ("%d" for the seconds)
static int promptSecs = 0;
static const char *promptBase = NULL, *promptCount = NULL;

bool PromptButtonCentre(int n, int *x, int *y)
{
	GuiButton *b = (n == 0 || n == 1) ? promptBtn[n] : NULL;
	if(!b || !b->IsVisible())
		return false;
	*x = b->GetLeft() + b->GetWidth() / 2;
	*y = b->GetTop() + b->GetHeight() / 2;
	return true;
}

int
WindowPrompt(const char *title, wchar_t *msg, const char *btn1Label, const char *btn2Label)
{
	// every message the user sees is also in the log (docs/WAITS.md): the
	// text as shown, in UTF-8, cut at 300 bytes
	{
		char line[300];
		int n = 0;
		for(int i = 0; msg && msg[i] && n < (int)sizeof(line) - 4; i++)
		{
			unsigned c = (unsigned)msg[i];
			if(c == '\n') c = ' ';
			if(c < 0x80) line[n++] = (char)c;
			else if(c < 0x800) { line[n++] = 0xC0 | (c >> 6); line[n++] = 0x80 | (c & 0x3F); }
			else { line[n++] = 0xE0 | ((c >> 12) & 0x0F); line[n++] = 0x80 | ((c >> 6) & 0x3F); line[n++] = 0x80 | (c & 0x3F); }
		}
		line[n] = 0;
		printf("gui: message \"%s\": %s%s\n", title ? title : "", line, (!mainWindow || ExitRequested) ? " (not shown: closing)" : "");
	}
	if(!mainWindow || ExitRequested)
		return 0;

	// a session's "Please wait" window would stay over the prompt (fix311)
	if(actionSession > 0 && ActionWindowUp())
		CloseActionWindow();

	int choice = -1;

	// the drafts (tema-Messaggio): a box 500 wide, padding 18 / 22; the
	// icon (46), the title (24), the text (18, lighter, its lines centred),
	// the button (19, 40 high, as wide as its word); 10 px between them
	// (16 before the button). As tall as its text: in the middle, 8 px low
	GuiText msgTxt(NULL, 18, look.text2);
	msgTxt.SetWText(msg);
	msgTxt.SetWrap(true, 456);
	int lines = msgTxt.GetLineCount();
	if(lines > 9)
	{
		msgTxt.SetFontSize(16); // a long text: smaller letters
		lines = msgTxt.GetLineCount();
	}
	if(lines < 1) lines = 1;
	int lineH = (lines > 9 ? 16 : 18) + 6;
	int boxH = 18 + 46 + 10 + 30 + 10 + lines * lineH + 16 + 40 + 18;
	if(boxH > 440) boxH = 440;
	bool tall = boxH > 300; // (kept for the log: a long message)
	(void)tall;

	GuiWindow promptWindow(500, boxH);
	promptWindow.SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	promptWindow.SetPosition(0, 8);

	// the box is drawn (docs/LOOK.md)
	GuiImageData *tallBox = NULL;
	LookBox dialogBoxImg(500, boxH, look.popup, 14);
	dialogBoxImg.SetRing(look.popupLine, 3);
	dialogBoxImg.SetAlpha(245); // nearly opaque, the list behind does not show through the text
	// no room left for the picture (GUI area full, fix273): a plain dark box
	GuiImage plainBox(4, 4, (GXColor){16, 24, 64, 230});
	plainBox.SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	plainBox.SetScaleX(500 / 4.0f);
	plainBox.SetScaleY(boxH / 4.0f);
	bool boxMissing = false; // drawn: nothing to miss

	// the icon after the kind of message (MessageIconFor)
	GuiImageData msgIconData(MessageIconFor(title, msg));
	GuiImage msgIcon(&msgIconData);
	msgIcon.SetTint(look.accent);
	msgIcon.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	msgIcon.SetPosition(0, 17);
	GuiText titleTxt(title, 24, look.text);
	titleTxt.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	titleTxt.SetPosition(0, 18 + 46 + 10 - 1);
	titleTxt.SetMaxWidth(456);
	msgTxt.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	msgTxt.SetPosition(0, 18 + 46 + 10 + 30 + 9);

	GuiText btn1Txt(btn1Label, 19, look.text);
	LookBox btn1Img(LOOK_BTN_W, 40, look.button, 20); btn1Img.SetRing(look.buttonRing, 3); // the drafts: the colour of the chosen row, a light ring
	LookBox btn1ImgOver(LOOK_BTN_W, 40, look.button, 20); btn1ImgOver.SetRing(look.text, 3); // pointed at: a white ring
	GuiButton btn1(LOOK_BTN_W, 40);
	btn1.SetLabel(&btn1Txt);
	btn1.SetImage(&btn1Img);
	btn1.SetImageOver(&btn1ImgOver);
	btn1.SetTrigger(trigA);
	btn1.SetSelectable(false);
	btn1.SetEffectGrow();

	GuiText btn2Txt(btn2Label, 19, look.text);
	LookBox btn2Img(LOOK_BTN_W, 40, look.roundButton, 20); btn2Img.SetRing(look.buttonRing, 3); // the second: the colour of the round buttons
	LookBox btn2ImgOver(LOOK_BTN_W, 40, look.roundButton, 20); btn2ImgOver.SetRing(look.text, 3);
	GuiButton btn2(LOOK_BTN_W, 40);
	btn2.SetLabel(&btn2Txt);
	btn2.SetImage(&btn2Img);
	btn2.SetImageOver(&btn2ImgOver);
	btn2.SetTrigger(trigA);
	btn2.SetSelectable(false);
	btn2.SetEffectGrow();

	// buttons as wide as their word (padding 26), side by side in the middle
	{
		int w1 = btn1Txt.GetTextWidth() + 52, w2 = btn2Label ? btn2Txt.GetTextWidth() + 52 : 0;
		if(w1 < 100) w1 = 100;
		if(btn2Label && w2 < 100) w2 = 100;
		btn1.SetSize(w1, 40); btn1Img.SetSize(w1, 40); btn1ImgOver.SetSize(w1, 40);
		btn1.SetAlignment(ALIGN_CENTRE, ALIGN_BOTTOM);
		btn2.SetAlignment(ALIGN_CENTRE, ALIGN_BOTTOM);
		if(btn2Label)
		{
			int total = w1 + 16 + w2;
			btn2.SetSize(w2, 40); btn2Img.SetSize(w2, 40); btn2ImgOver.SetSize(w2, 40);
			btn1.SetPosition(-total / 2 + w1 / 2, -18);
			btn2.SetPosition(total / 2 - w2 / 2, -18);
		}
		else
			btn1.SetPosition(0, -18);
	}

	promptWindow.Append(boxMissing ? &plainBox : &dialogBoxImg);
	promptWindow.Append(&msgIcon);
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

	promptBtn[0] = &btn1;
	promptBtn[1] = btn2Label ? &btn2 : NULL;
	u64 promptFrom = gettime();
	int secsShown = promptSecs;
	while(choice == -1)
	{
		usleep(THREAD_SLEEP);
		SIM_FRAME(); // the simulator draws the screen here (nothing on the Wii)

		if(promptSecs > 0)
		{
			int left = promptSecs - (int)(diff_msec(promptFrom, gettime()) / 1000);
			if(left <= 0)
			{
				printf("gui: message answered by itself after %d s\n", promptSecs);
				choice = 0; // no answer: the second button (go back)
				break;
			}
			if(left != secsShown)
			{
				secsShown = left;
				char line[400], count[100];
				snprintf(count, sizeof(count), promptCount, left);
				snprintf(line, sizeof(line), "%s\n\n%s", promptBase, count);
				wchar_t *w = charToWideChar(line);
				msgTxt.SetWText(w);
				delete[] w;
			}
		}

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

	promptBtn[0] = promptBtn[1] = NULL;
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

// a question that answers itself after secs seconds (the test of the 576p:
// a TV that cannot show it leaves the screen black, no button can be seen).
// countdown: the line under the text, "%d" for the seconds. 1: the first
// button, 0: the second, or nobody answered
int WindowPromptTimed(const char *title, const char *msg, const char *btn1Label,
	const char *btn2Label, int secs, const char *countdown)
{
	char line[400], count[100];
	snprintf(count, sizeof(count), countdown, secs);
	snprintf(line, sizeof(line), "%s\n\n%s", msg, count);
	promptSecs = secs;
	promptBase = msg;
	promptCount = countdown;
	wchar_t *w = charToWideChar(line);
	int res = WindowPrompt(title, w, btn1Label, btn2Label);
	delete[] w;
	promptSecs = 0;
	promptBase = promptCount = NULL;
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
// address, menu_browse.cpp), 2 the player opening a file (LoadNewFile),
// 3 the reading of a network folder (ShowNetWait, fix299), 4 the start of
// the network (InitializeNetwork, fix311).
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
// a DVD's keys (user 08/12: the screen stood still 5-22 s while the disc
// opened): which part of the disc, of how many (libdvdread)
static volatile int loadingKeysPart = 0, loadingKeysParts = 0;
extern "C" void LoadingStatusDiscKeys(int part, int parts)
{
	static u64 since;
	if(parts > 0 && part > 0)
		printf("dvd: keys, part %d of %d (%u ms after the last)\n", part, parts, since ? (unsigned)(diff_usec(since, gettime()) / 1000) : 0);
	since = gettime();
	loadingKeysParts = parts;
	loadingKeysPart = part;
}
extern "C" void LoadingStatusBytes(unsigned int bytes) { loadingBytes += bytes; }

static void LoadingStatusReset()
{
	u32 level = IRQ_Disable();
	loadingHost[0] = 0;
	loadingStage = 0;
	loadingBytes = 0;
	loadingKeysPart = 0; loadingKeysParts = 0;
	loadingSince = gettime();
	loadingCancelled = false;
	IRQ_Restore(level);
}

void SetLoadingCancelable(int phase)
{
	if(phase != 0)
		loadingCancelled = false; // a window kept on screen: a B pressed before does not count
	loadingCancelPhase = phase;
}
bool LoadingCancelled() { return loadingCancelled; }

// B pressed while the window is up: stop what can be stopped now
static void LoadingCancelNow()
{
	if(loadingCancelled || loadingCancelPhase == 0)
		return;
	loadingCancelled = true;
	if(loadingCancelPhase == 1)
		http_cancel = true; // tcp_connect / tcp_readln give up (utils/http.cpp)
	else if(loadingCancelPhase == 3)
		NetCancel_Request(); // the DLNA / FTP waits of that thread give up (devices/netcancel.c)
	else if(loadingCancelPhase == 4)
		CancelNetworkInit(); // InitializeNetwork stops waiting (fix311)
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
	int keysPart = loadingKeysPart, keysParts = loadingKeysParts;
	IRQ_Restore(level);
	host[sizeof(host)-1] = 0;

	int secs = diff_usec(loadingSince, gettime()) / 1000000;
	char what[128] = "";

	if(loadingCancelled)
		snprintf(what, sizeof(what), "%s", gettext("Cancelling..."));
	else if(keysParts > 0)
		snprintf(what, sizeof(what), gettext("Reading the disc's keys (%d of %d)"), keysPart, keysParts);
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
	// the drafts (tema-Messaggio, "Connection lost / Waiting for it to come
	// back / Cancel"): as the messages, 500 wide; the icon, the title (24),
	// the text (18, lighter); the throbber or the bar under it; the button
	bool showStatus = (showProgress == 2 && !progressCancelCallback);
	int boxH = showStatus ? 268 : 236;
	GuiWindow promptWindow(500, boxH);
	promptWindow.SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	promptWindow.SetPosition(0, 8);

	LookBox dialogBoxImg(500, boxH, look.popup, 14); // drawn, new look (docs/LOOK.md)
	dialogBoxImg.SetRing(look.popupLine, 3);
	dialogBoxImg.SetAlpha(245); // nearly opaque, the list behind does not show through the text

	// the icon after the kind of wait (MessageIconFor: the network...)
	wchar_t wmsg[256];
	{
		char both[300];
		snprintf(both, sizeof(both), "%s %s", msg ? msg : "", progressMsg);
		int n = mbstowcs(wmsg, both, 255);
		wmsg[n > 0 ? n : 0] = 0;
	}
	GuiImageData msgIconData(MessageIconFor(title, wmsg));
	GuiImage msgIcon(&msgIconData);
	msgIcon.SetTint(look.accent);
	msgIcon.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	msgIcon.SetPosition(0, 17);

	int bar = 160; // the middle of the throbber or of the bar
	int baroffset = 500/2 - progressEmpty->GetWidth()/2;

	GuiImage progressEmptyImg(progressEmpty);
	progressEmptyImg.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	progressEmptyImg.SetPosition(baroffset, bar - boxH / 2);

	GuiImage progressLeftImg(progressLeft);
	progressLeftImg.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	progressLeftImg.SetPosition(baroffset, bar - boxH / 2);
	progressLeftImg.SetVisible(false);

	GuiImage progressMidImg(progressMid);
	progressMidImg.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	progressMidImg.SetPosition(baroffset+8, bar - boxH / 2);
	progressMidImg.SetTile(0);

	GuiImage progressLineImg(progressLine);
	progressLineImg.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	progressLineImg.SetPosition(baroffset+8, bar - boxH / 2);
	progressLineImg.SetVisible(false);

	GuiImage progressRightImg(progressRight);
	progressRightImg.SetAlignment(ALIGN_RIGHT, ALIGN_MIDDLE);
	progressRightImg.SetPosition(-baroffset, bar - boxH / 2);
	progressRightImg.SetVisible(false);

	// a quarter in the accent colour turning on a ring of the track's colour
	GuiImage throbberRingImg(throbberRing);
	throbberRingImg.SetTint(look.track);
	throbberRingImg.SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	GuiImage throbberImg(throbber);
	throbberImg.SetTint(look.accent);
	throbberImg.SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
	throbberImg.SetPosition(0, bar - boxH / 2);

	GuiText titleTxt(title, 24, look.text);
	titleTxt.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	titleTxt.SetPosition(0, 18 + 46 + 10 - 1);
	titleTxt.SetMaxWidth(456);
	GuiText msgTxt(msg, 18, look.text2);
	msgTxt.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	msgTxt.SetPosition(0, 18 + 46 + 10 + 30 + 9);
	msgTxt.SetMaxWidth(456);

	// the loading status (fix206), only with the throbber and no Cancel
	// button: under the throbber, then the hint
	GuiText statusTxt(NULL, 17, look.text2);
	statusTxt.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	statusTxt.SetPosition(0, bar + 26);
	statusTxt.SetMaxWidth(456);
	GuiText hintTxt(NULL, 17, look.text);
	hintTxt.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	hintTxt.SetPosition(0, bar + 52);
	if(showStatus)
		bar = 168;
	throbberImg.SetPosition(0, bar - boxH / 2);
	throbberRingImg.SetPosition(0, bar - boxH / 2);
	statusTxt.SetPosition(0, bar + 26);
	hintTxt.SetPosition(0, bar + 52);

	GuiText cancelBtnTxt("Cancel", 19, look.text);
	LookBox cancelBtnImg(LOOK_BTN_W, 40, look.button, 20); cancelBtnImg.SetRing(look.buttonRing, 3); // the drafts: the colour of the chosen row, a light ring
	LookBox cancelBtnImgOver(LOOK_BTN_W, 40, look.button, 20); cancelBtnImgOver.SetRing(look.text, 3); // pointed at: a white ring
	GuiButton cancelBtn(LOOK_BTN_W, 40);
	{
		int cw = cancelBtnTxt.GetTextWidth() + 52;
		if(cw < 100) cw = 100;
		cancelBtn.SetSize(cw, 40); cancelBtnImg.SetSize(cw, 40); cancelBtnImgOver.SetSize(cw, 40);
	}

	cancelBtn.SetAlignment(ALIGN_CENTRE, ALIGN_BOTTOM);
	cancelBtn.SetPosition(0, -18);
	cancelBtn.SetLabel(&cancelBtnTxt);
	cancelBtn.SetImage(&cancelBtnImg);
	cancelBtn.SetImageOver(&cancelBtnImgOver);
	cancelBtn.SetTrigger(trigA);
	cancelBtn.SetSelectable(false);
	cancelBtn.SetEffectGrow();
	cancelBtn.SetUpdateCallback(progressCancelCallback);

	promptWindow.Append(&dialogBoxImg);
	promptWindow.Append(&msgIcon);
	promptWindow.Append(&titleTxt);
	promptWindow.Append(&msgTxt);

	bool showThrobber = true;
	if(progressCancelCallback)
	{
		// the drafts: the text and the button (no throbber: the button
		// takes its place)
		showThrobber = false;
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
	else if(showThrobber)
	{
		promptWindow.Append(&throbberRingImg);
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

	printf("gui: wait window shown (%s)\n", progressMsg); // the tests count them (fix311)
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

	u64 lastTurn = gettime(); // diagnostics (user 08/12): the window stood still
	int shownKeys = -1;
	while(showProgress && progressThreadHalt == 0)
	{
		{
			u64 now = gettime();
			u32 gap = diff_usec(lastTurn, now) / 1000;
			if(gap >= 300)
				printf("gui: the wait window was not moved for %u ms\n", (unsigned)gap);
			lastTurn = now;
		}
		progsleep = 20000;
		SIM_FRAME(); // the simulator draws the screen here (nothing on the Wii)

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
				progressLineImg.SetPosition(baroffset+8 + tile*4, bar - boxH / 2);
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
			if(progressMsgChanged)
			{
				progressMsgChanged = false;
				msgTxt.SetText(progressMsg); // already translated by ShowAction
			}
			if(showStatus && count % 10 == 0)
			{
				char status[200], hint[100];
				LoadingStatusTexts(status, sizeof(status), hint, sizeof(hint));
				statusTxt.SetText(status); // GuiText has its own lock
				hintTxt.SetText(hint);
				if(loadingKeysPart != shownKeys)
				{
					shownKeys = loadingKeysPart;
					printf("gui: wait window: \"%s\" (keys %d of %d)\n", status, shownKeys, loadingKeysParts);
				}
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

#ifdef WIIMC_SIM
// the simulator draws the wait window (tools/sim, bozza-attesa)
void SimProgressWindow(char *title, char *msg) { ProgressWindow(title, msg); }
#endif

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
/****************************************************************************
 * Action sessions (fix311)
 *
 * Opening a network folder used to show a window for every step: "Initializing
 * network...", "Connecting to network share...", "Loading...", each closed
 * and the next opened, with the list enabled again for a moment in between
 * (a row the pointer was on could then be taken: fix308). Inside a session
 * (ActionSessionBegin/End, around BrowserChangeFolder) there is one window:
 * a new step only changes its text, CancelAction() leaves it up, and it
 * closes when the session ends. A prompt (an error, Retry) closes it first.
 * Main thread only.
 ***************************************************************************/
void ActionSessionBegin()
{
	actionSession++;
}

void ActionSessionEnd()
{
	if(actionSession > 0 && --actionSession == 0)
		CloseActionWindow();
}

// the window of ShowAction is up (or about to be)
static bool ActionWindowUp()
{
	return showProgress == 2 && progressThreadHalt == 0;
}

void
CancelAction()
{
	if(actionSession > 0 && ActionWindowUp() && !progressCancelCallback)
	{
		SetLoadingCancelable(0); // the step is over: B stops nothing now
		return; // stays up for the next step; closed by ActionSessionEnd
	}
	CloseActionWindow();
}

static void CloseActionWindow()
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

	// a session with its window up: the new step only changes the text
	if(actionSession > 0 && ActionWindowUp() && !cancelCallback && !progressCancelCallback)
	{
		snprintf(progressMsg, 200, "%s", gettext(msg));
		LoadingStatusReset();
		progressMsgChanged = true;
		printf("gui: wait window now says %s\n", msg);
		return;
	}

	if(showProgress != 2)
		CloseActionWindow(); // wait for previous progress window to finish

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
 * WaitWindowPush / WaitWindowPop: the one way a wait uses the "Please wait"
 * window (18/11 "pezza" 8: before, ShowNetWait and ActionTextPush were two
 * look-alike mechanisms). Used by the messages manager (MessageWaitBegin,
 * docs/ERRORS.md), which owns the texts.
 *
 * WAIT_SAY  (a wait inside another: the network starting while "Saving..."
 *           is up): the window up says msg for a while, then its own text
 *           again; with no window up, one opens and closes afterwards.
 * WAIT_KEEP (the reading of a network folder, fix299): a window already up
 *           keeps its text ("Searching for media servers..." stays); with no
 *           window up - or in a session whose window has no Cancel of its
 *           own, which then says msg (fix311) - msg is shown.
 ***************************************************************************/

void WaitWindowPush(WaitWindow *w, const char *msg, WaitWindowMode mode)
{
	w->how = WAIT_DID_NOTHING;
	if(mode == WAIT_KEEP)
	{
		if(showProgress != 2 || (actionSession > 0 && !progressCancelCallback))
		{
			ShowAction(msg);
			w->how = WAIT_DID_OPEN;
		}
		return;
	}
	if(showProgress == 2 && progressThreadHalt == 0)
	{
		snprintf(w->saved, sizeof(w->saved), "%s", progressMsg);
		snprintf(progressMsg, 200, "%s", gettext(msg));
		progressMsgChanged = true;
		printf("gui: wait window now says %s\n", msg);
		w->how = WAIT_DID_SAY;
	}
	else
	{
		ShowAction(msg);
		w->how = WAIT_DID_OPEN;
	}
}

void WaitWindowPop(WaitWindow *w)
{
	if(w->how == WAIT_DID_SAY && showProgress == 2)
	{
		snprintf(progressMsg, 200, "%s", w->saved);
		progressMsgChanged = true;
	}
	else if(w->how == WAIT_DID_OPEN)
		CancelAction();
	w->how = WAIT_DID_NOTHING;
}

/****************************************************************************
 * ShowNetWait / EndNetWait (fix299)
 *
 * Around a read of a network folder (opendir on dlna:, ftp, smb), in the
 * thread that reads it. B sets a request that only that thread's DLNA and
 * FTP waits see (devices/netcancel.c); SMB stops at its own 10 s timeout.
 * The window appears only if the read lasts more than 0.4 s (ProgressWindow).
 * Its text: the messages manager's (MSG_WAIT_NET_FOLDER, "Loading...")
 ***************************************************************************/
void ShowNetWait()
{
	MessageWaitBegin(MSG_WAIT_NET_FOLDER);
	SetLoadingCancelable(3);
	NetCancel_Begin();
}

bool EndNetWait()
{
	SetLoadingCancelable(0);
	bool cancelled = LoadingCancelled();
	NetCancel_End();
	MessageWaitEnd(MSG_WAIT_NET_FOLDER);
	return cancelled;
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

	noticeTxt = new GuiText(msg, 20, look.text); // translated by GuiText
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

	LookBox dialogBoxImg(556, 244, look.popup, 16); // drawn, new look (docs/LOOK.md)
	dialogBoxImg.SetRing(look.popupLine, LOOK_RING);
	dialogBoxImg.SetAlpha(245); // new look: nearly opaque, the list behind does not show through the text

	GuiText titleTxt(title, 28, look.text);
	titleTxt.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	titleTxt.SetPosition(0,18);

	GuiText okBtnTxt("OK", 20, look.text);
	LookBox okBtnImg(LOOK_BTN_W, LOOK_BTN_H, look.button, LOOK_BTN_H / 2); okBtnImg.SetRing(look.buttonRing, 2); // the drafts: the colour of the chosen row, a light ring
	LookBox okBtnImgOver(LOOK_BTN_W, LOOK_BTN_H, look.button, LOOK_BTN_H / 2); okBtnImgOver.SetRing(look.buttonRing, 4); // pointed at: a thicker ring
	GuiButton okBtn(LOOK_BTN_W, LOOK_BTN_H);

	okBtn.SetAlignment(ALIGN_LEFT, ALIGN_BOTTOM);
	okBtn.SetPosition(20, -25);

	okBtn.SetLabel(&okBtnTxt);
	okBtn.SetImage(&okBtnImg);
	okBtn.SetImageOver(&okBtnImgOver);
	okBtn.SetTrigger(trigA);
	okBtn.SetSelectable(false);
	okBtn.SetEffectGrow();

	GuiText cancelBtnTxt("Cancel", 20, look.text);
	LookBox cancelBtnImg(LOOK_BTN_W, LOOK_BTN_H, look.button, LOOK_BTN_H / 2); cancelBtnImg.SetRing(look.buttonRing, 2); // the drafts: the colour of the chosen row, a light ring
	LookBox cancelBtnImgOver(LOOK_BTN_W, LOOK_BTN_H, look.button, LOOK_BTN_H / 2); cancelBtnImgOver.SetRing(look.buttonRing, 4); // pointed at: a thicker ring
	GuiButton cancelBtn(LOOK_BTN_W, LOOK_BTN_H);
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
		SIM_FRAME(); // the simulator: the window drawn (win-zoom, win-pos)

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
