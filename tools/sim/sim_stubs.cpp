/****************************************************************************
 * WiiMC+ simulator (tools/sim/README.md)
 *
 * sim_stubs.cpp: what the drawing code calls but does not draw: the
 * browser's lock, memory areas of the Wii, the remote, the screen size.
 * Data only: nothing here decides how anything looks.
 ***************************************************************************/
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include "libwiigui/gui.h"
#include "filebrowser.h"
#include "settings.h"

Mtx GXmodelView2D = { {1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0} };
int screenwidth = 640, screenheight = 480;
u32 FrameTimer = 0;
struct SWiiSettings WiiSettings;
BROWSER browser;
GuiTrigger userInput[4];

extern "C" void DrawCheckThread(const char *) {}
void RequestRumble(int) {}
extern "C" void NoteTextForFont(const wchar_t *) {}
void BrowserLock() {}
void BrowserUnlock() {}
u8 *DecodeJPEGMax(const u8 *, u32, int, int *, int *, u8 *) { return NULL; }

extern "C" {
s32 LWP_MutexInit(mutex_t *m, bool) { *m = 1; return 0; }
s32 LWP_MutexLock(mutex_t) { return 0; }
s32 LWP_MutexTryLock(mutex_t) { return 0; }
s32 LWP_MutexUnlock(mutex_t) { return 0; }
s32 LWP_MutexDestroy(mutex_t) { return 0; }
u16 PAD_ButtonsDown(int) { return 0; }
u16 PAD_ButtonsHeld(int) { return 0; }
u16 PAD_ButtonsUp(int) { return 0; }
s8 PAD_StickX(int) { return 0; } s8 PAD_StickY(int) { return 0; }
s8 PAD_SubStickX(int) { return 0; } s8 PAD_SubStickY(int) { return 0; }
u8 PAD_TriggerL(int) { return 0; } u8 PAD_TriggerR(int) { return 0; }
void *_mem2_memalign(u8 align, u32 size, const int, const char *, int) { return memalign(align < 32 ? 32 : align, size); }
void *_mem2_malloc(u32 size, const int, const char *, int) { return memalign(32, size); }
void _mem2_free(void *p, const int, const char *, int) { free(p); }
char *_mem2_strdup(const char *s, const int, const char *, int) { return strdup(s); }
u32 mem2_size(const int) { return 64 * 1024 * 1024; }
}

// the list's entries: the name shown (filebrowser.cpp does more: song titles, extensions)
void GetDisplay(BROWSERENTRY *e, char *buf, int len) { snprintf(buf, len, "%s", e && e->display ? e->display : ""); }
BROWSERENTRY *PositionToEntry(BROWSER *info, int pos)
{
	for(BROWSERENTRY *e = info->first; e; e = e->next)
		if(e->pos == pos) return e;
	return NULL;
}

// the menu's globals the shared screen parts use (menu.cpp on the Wii)
static GuiTrigger simTrigA;
GuiTrigger *trigA = &simTrigA;
GuiWindow *mainWindow = NULL;
volatile u32 remoteHeld = 0;
void SuspendGui() {}
bool GuiChangeBegin() { return false; } // one thread: nothing to stop
void GuiChangeEnd(bool) {}
void ResumeGui() {}
bool guiShutdown = false;

// the messages (menu_dialogs.cpp): the progress window's thread, the waits,
// the network's cancel. Data only: nothing runs in the simulator
#include "messages.h"
#include "netcancel.h"
lwp_t progressthread = LWP_THREAD_NULL;
int progressThreadHalt = 0, screensaverThreadHalt = 0, showProgress = 0;
char progressTitle[100], progressMsg[200];
int progressDone = 0, progressTotal = 0;
u64 ssTimer = 0;
bool ExitRequested = false;
volatile bool http_cancel = false;
s32 LWP_SuspendThread(lwp_t) { return 0; }
s32 LWP_ResumeThread(lwp_t) { return 0; }
int LWP_ThreadIsSuspended(lwp_t) { return 1; }
void MessageWaitBegin(MessageCause) {}
void MessageWaitEnd(MessageCause) {}
void CancelNetworkInit() {}
bool Player_CancelOpening() { return false; }
void Player_SetSpecialLoops(int) {}
void NetCancel_Begin(void) {}
void NetCancel_End(void) {}
void NetCancel_Request(void) {}

// the credits (menu_credits.cpp): the background and the logo of the theme
GuiImage *bgImg = NULL;
GuiImage *bgPic = NULL; // the picture of a theme of the SD (menu.cpp)
const char *ThemeSdTitle() { return ""; } // the name of the theme of the SD (menu_themes.cpp, not in the simulator)
GuiImageData *logo = NULL;
int creditsThreadHalt = 0;
bool isDynamic = false;
void ApplyTheme() {}

// Settings > Network (menu_settings_network.cpp): nothing on the network
char wiiIP[16] = "192.168.1.20";
u32 getipbyname(char *) { return 0; }
void CloseShare(int) {}
void CloseFTP(int) {}

// the lists of radios and channels (userlists.cpp, menu_userlists.cpp,
// menu_radiocover.cpp, fileop.cpp: not in the simulator): none
bool UserListsHaveAny(const char *) { return false; }
void SaveToListPanel(const char *, const char *, const char *, int, int, int) {}
void RadioCoverLogo(char *out, int len) { if(out && len > 0) out[0] = 0; }
bool IsPlaylistExt(char *ext)
{
	return ext && (strcasecmp(ext, "m3u") == 0 || strcasecmp(ext, "m3u8") == 0 || strcasecmp(ext, "pls") == 0);
}
bool ThemeOffered(int t) { return t == 0 || t >= 10; }
void ThemeChoose() {}
