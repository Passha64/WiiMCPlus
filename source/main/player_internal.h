/****************************************************************************
 * WiiMC
 * player_internal.h - who has control: the menu or MPlayer
 *
 * Only for the two sides of the player interface: player.cpp and the MPlayer
 * glue in playback.cpp (LoadMPlayerFile, StopMPlayerFile, mplayerthread...).
 * The menu asks through player.h instead (Player_HasGuiControl() & co.).
 *
 * controlledbygui is defined in mplayer/mplayer.c, which (with gx_supp.c,
 * cache2.c and http.c) still uses the plain numbers below.
 ***************************************************************************/
#ifndef _PLAYER_INTERNAL_H_
#define _PLAYER_INTERNAL_H_

#define CONTROL_PLAYER 0 // MPlayer has control: a file plays
#define CONTROL_GUI    1 // the menu has control (music may play in the background)
#define CONTROL_STOP   2 // the menu asked MPlayer to end the current file

extern "C" int controlledbygui;

#endif
