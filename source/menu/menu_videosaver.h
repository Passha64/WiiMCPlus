/****************************************************************************
 * WiiMC+ menu_videosaver.h
 * The bouncing logo (menu_videosaver.cpp): a video paused, or nothing plays.
 * Behind the menu: LogoSaverWanted / RunLogoSaver (menu_internal.h).
 * Inside the player, drawn by the MPlayer thread (video.cpp):
 ***************************************************************************/
#ifndef _MENU_VIDEOSAVER_H_
#define _MENU_VIDEOSAVER_H_

void VideoSaverPlayerPrepare(); // its pictures, made in the menu thread before a file opens (fix550)
void VideoSaverPlayerStart(); // the screensaver delay passed: the logo starts
void VideoSaverPlayerStop();  // a key: the paused picture again
bool VideoSaverPlayerOn();
void VideoSaverPlayerDraw();  // one frame, in the menu's units (after ResetVideo_Menu)

#endif
