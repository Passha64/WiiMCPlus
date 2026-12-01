/****************************************************************************
 * WiiMC
 * menu_draw.h - the order of a menu frame (docs/DRAWING.md)
 ***************************************************************************/
#ifndef _MENU_DRAW_H_
#define _MENU_DRAW_H_

// Between two frames: waits until the graphics chip has finished the last
// frame. After this nothing on screen is still being read, so elements,
// texts and pictures can be changed or deleted. The menu thread calls it at
// the top of every turn, before it may stop for another thread (SuspendGui).
void DrawSafePoint();

// The graphics settings of a 2D menu frame: no depth test (the menu is drawn
// back to front), depth still written so the copy to the screen clears it,
// colours written. Call before drawing and before copying to the screen.
#ifdef __cplusplus
extern "C" {
#endif
void DrawSetup2D();
// Called by everything that sends commands to the graphics chip: logs it
// when a thread other than the menu's does it while the menu is drawing
// (its commands would land in the middle of the menu's, docs/DRAWING.md)
void DrawCheckThread(const char *what);
// Shows the frame just copied (GX_CopyDisp to xfb[whichfb]) at the next
// vertical blank: the one place that swaps the two screen buffers while the
// menu runs (MPlayer's videos: the vertical blank interrupt, video.cpp)
void DrawFlip();

// who swaps the screen buffers (fix370): set only where the screen changes
// hands, ShutdownGui() (to the video) and WiiMenu() (back to the menu)
#define DRAW_OWNER_MENU   0
#define DRAW_OWNER_PLAYER 1
int DrawSwapOwner();
void DrawSwapOwnerSet(int owner, const char *why);
#ifdef __cplusplus
}
#endif

// How many frames the menu has drawn (for the log).
unsigned DrawFrames();

#endif
