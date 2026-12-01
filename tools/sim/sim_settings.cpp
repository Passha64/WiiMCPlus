#include <stdlib.h>
/****************************************************************************
 * WiiMC+ simulator (tools/sim/README.md)
 *
 * sim_settings.cpp: what the settings screens call (menu_settings*.cpp).
 * Data only: the screens are the Wii's own; nothing changes, nothing is
 * saved, no window opens
 ***************************************************************************/
#include "utils/gettext.h"
#include <stdio.h>
#include <string.h>
#include "libwiigui/gui.h"
#include "menu.h"
#include "menu_internal.h"
#include "settings.h"
#include "wiimc.h"
#include "messages.h"
#include "look/look_sdthemes.h"

LANG languages[LANGUAGE_SIZE] = { { "Italian", "it", "ita" } };
CP codepages[CODEPAGE_SIZE];
GuiButton *dvdBtn = NULL;
bool hide240p = false, hide576p = false, hide_onlinemediafolder = false;
int tls_check_certs = 1;

extern "C" int AppFilePath(const char *, char *out, size_t len) { if(len) out[0] = 0; return 0; }
void ApplyThemeIfChanged() {}
void ChangeLanguage() {}
void ChangeMenu(int) {}
void ChangeMenuNoHistory(int) {}
void CleanupPath(char *) {}
void CodepageWindow() {}
int GetCodepageIndex() { return 0; }
int GetLangIndex(char *) { return 0; }
bool IsOnlineMediaPath(char *) { return false; }
void LanguageWindow(char *) {}
int LookSdThemeList(char names[][LOOK_SDTHEME_NAME], int) { return 0; }
void MessageShow(MessageCause, const char *, const char *) {}
void MyListsFolder(char *out, int len) { if(len) out[0] = 0; }
void PlaceTopIcons() {}
void Player_ApplyFullScreen() {}
void Player_ApplyVolumeNorm() {}
void Player_SetTiledAuto() {}
void Player_SetTiledOff() {}
void Player_SetTiledRender() {}
void Player_UseMonoFont(bool) {}
void Player_VolumeNormOff() {}
void ResetSleepTimer() {}
bool SaveSettings(bool) { return true; }
void ScreenPositionWindow() {}
void ScreenZoomWindow() {}
void ScrollClickChange() {}
void ScrollClickValue(char *out, int len) { snprintf(out, len, "%s", "Page"); }
void ScrollRepeatChange() {}
void ScrollRepeatValue(char *out, int len) { snprintf(out, len, "%s", "Progressive"); }
void ScrollShowChange() {}
void ScrollShowValue(char *out, int len) { snprintf(out, len, "%s", "Always"); }
void ScrollStyleChange() {}
void ScrollStyleValue(char *out, int len) { snprintf(out, len, "%s", gettext("Equaliser")); }
void SetSleepTimer() {}
void SettingNext(const char *) {}
const char *ThemeName(int) { return "Default"; }
s32 CONF_GetAspectRatio(void) { return CONF_ASPECT_4_3; }
// SIM_PROG=1: a Wii in 480p with the component cable
s32 CONF_GetProgressiveScan(void) { return getenv("SIM_PROG") ? 1 : 0; }
u32 VIDEO_HaveComponentCable(void) { return getenv("SIM_PROG") ? 1 : 0; }
s32 CONF_GetEuRGB60(void) { return 0; }
s32 CONF_GetVideo(void) { return 1; }
s32 CONF_GetSoundMode(void) { return 1; }
extern "C" {
void Set576p() {}
void Set576pOff() {}
bool Video576pOn() { return false; }
void Video576pApply(bool on) {}
void SetDf() {}
void SetDfOff() {}
void SetDoubleStrike() {}
void SetDoubleStrikeOff() {}
void SetVIscale() {}
void SetVIscaleback() {}
void nightfade_cb() {}
void nofade_cb() {}
}

extern "C" { int mplayerwidth = 640, mplayerheight = 480; void GX_SetScreenPos(int, int, float, float) {} }
