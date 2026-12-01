/****************************************************************************
 * WiiMC
 * Tantric 2009-2012
 *
 * menu.h
 * Menu flow routines - handles all menu logic
 ***************************************************************************/

#ifndef _MENU_H_
#define _MENU_H_

#include <ogcsys.h>
#include "player_events.h" // what MPlayer calls in the menu

void WiiMenu();
void MPlayerMenu();
void DisableMainWindow();
void ErrorPrompt(const char * msg);
int ErrorPromptRetry(const char * msg);
void ErrorPrompt(wchar_t * msg);
int ErrorPromptRetry(wchar_t * msg);
void InfoPrompt(const char * msg);
void InfoPrompt(const char *title, const char *msg);
void InfoPrompt(wchar_t * msg);
void InfoPrompt(const char *title, wchar_t *msg);
bool OnScreenKeyboard(char * var, u32 maxlen, const char *caption = NULL); // caption: a line over the buttons
void ShowAction (const char *msg);
void CancelAction();
// one "Please wait" window for all the steps in between (fix311, see
// menu_dialogs.cpp); ActionSession is the same, for a block of C++ code
void ActionSessionBegin();
void ActionSessionEnd();
struct ActionSession { ActionSession() { ActionSessionBegin(); } ~ActionSession() { ActionSessionEnd(); } };
// a network folder (DLNA, FTP, SMB) being read by this thread (fix299): the
// "Please wait" window ("Press B to cancel" after 3 s; a window already up
// keeps its text). EndNetWait() closes what ShowNetWait() opened and says
// whether B stopped the wait
void ShowNetWait();
bool EndNetWait();
// the one way a wait uses the "Please wait" window (menu_dialogs.cpp; the
// texts are the messages manager's, MessageWaitBegin). WAIT_SAY: the window
// up says msg for a while (or one opens); WAIT_KEEP: a window up keeps its
// text (or one opens with msg). Pop undoes what the matching Push did
typedef enum { WAIT_SAY, WAIT_KEEP } WaitWindowMode;
typedef struct { int how; char saved[200]; } WaitWindow;
#define WAIT_DID_NOTHING 0
#define WAIT_DID_SAY     1
#define WAIT_DID_OPEN    2
void WaitWindowPush(WaitWindow *w, const char *msg, WaitWindowMode mode);
void WaitWindowPop(WaitWindow *w);
int WindowPrompt(const char *title, const char *msg, const char *btn1Label, const char *btn2Label);
bool PromptButtonCentre(int n, int *x, int *y); // the bench (punta-pulsante): button n of the message shown
int WindowPrompt(const char *title, wchar_t *msg, const char *btn1Label, const char *btn2Label);
// answers itself after secs (0: the second button); countdown has "%d" for the seconds
int WindowPromptTimed(const char *title, const char *msg, const char *btn1Label,
	const char *btn2Label, int secs, const char *countdown);
void ChangeLanguage();
void ApplyTheme(); // menu_themes.cpp: puts the theme of the settings on the screen
void ApplyThemeIfChanged(); // the same, only if the setting changed since
void PlayAdjacentVideo(int dir); // next (1) / previous (-1) video of the folder; MPlayer thread
void UndoChangeMenu();
// a device was taken out (the device thread tells): the DVD menu showing
// the file that was dropped goes back to where the user was
void MenuDeviceGone(int device, bool fileDropped);
void UpdateBrowser();

void EnableVideoImg();
bool VideoImgVisible();
bool WiiMenuSuspended();

#ifdef __cplusplus
extern "C" {
#endif
void DoMPlayerGuiDraw();
void ShowProgress (const char *msg, int done, int total);
bool BufferingStatusSet();
#ifdef __cplusplus
}
#endif


extern int menuCurrent;
extern int menuPlayerFrom; // the file list the music player was opened from (menu.cpp)
extern bool nowPlayingSet;

enum
{
	MENU_BROWSE_VIDEOS,
	MENU_BROWSE_MUSIC,
	MENU_DVD,
	MENU_BROWSE_ONLINEMEDIA,
	MENU_PLAYER,            // the music player screen (before the settings: they are all > MENU_SETTINGS)
	MENU_SETTINGS,
	MENU_SETTINGS_GLOBAL,
	MENU_SETTINGS_VIDEOS,
	MENU_SETTINGS_MUSIC,
	MENU_SETTINGS_DVD,
	MENU_SETTINGS_ONLINEMEDIA,
	MENU_SETTINGS_NETWORK,
	MENU_SETTINGS_NETWORK_SMB,
	MENU_SETTINGS_NETWORK_FTP,
	MENU_SETTINGS_SUBTITLES,
	MENU_SETTINGS_SCREEN,       // fix200: zoom, position, video modes, screensaver delay
	MENU_SETTINGS_ARTWORK,      // fix200: covers, screensaver pictures and banners
	MENU_SETTINGS_POINTER,      // fix320: how the pointer behaves
	MENU_SETTINGS_LOOK,         // user 27/11: theme, zoom, how the lists look
	MENU_SETTINGS_FOLDERS       // user 27/11: all the folders
};

#endif
