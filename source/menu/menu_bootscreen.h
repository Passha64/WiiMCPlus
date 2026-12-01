/****************************************************************************
 * WiiMC+ menu_bootscreen.h
 * The start-up screen (bozza cal-Avvio, user 25/11): black, the logo, a
 * bar, the theme being loaded and "Screen unreadable? Hold B to start with
 * the basic look". Neutral (white on black) whatever the theme, as the
 * channel's loading screen before it.
 *
 * Drawn by the main thread in WiiMenu, the first time only, while the GUI
 * thread is still stopped (it starts at ResumeGui, when the menu is ready).
 ***************************************************************************/
#ifndef _MENU_BOOTSCREEN_H_
#define _MENU_BOOTSCREEN_H_

void BootScreenStart();                  // the screen on, empty bar
void BootScreenProgress(float done);     // 0..1, drawn again
void BootScreenTheme(const char *name);  // "Theme: name" under the bar
// a theme that is not the basic one: the screen stays up to BOOT_HOLD_MS
// from its start, so B can be held (the remote needs a moment to connect);
// true if B (Wii Remote, Classic, GameCube) was held: the basic look this time
bool BootScreenWantsBase();
void BootScreenEnd();                    // the menu takes the screen

#endif
