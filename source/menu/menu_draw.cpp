/****************************************************************************
 * WiiMC
 * menu_draw.cpp - the order of a menu frame (docs/DRAWING.md)
 *
 * The graphics chip draws on its own, after the menu thread has sent it the
 * commands. Before, a turn of the menu thread was:
 *   draw  ->  keys and their actions  ->  wait for the chip  ->  show
 * so an action (a new text, a picture taken away) changed things the chip
 * was still reading; and the 16:9 tiled drawing never waited for the chip,
 * so a thread that stopped the menu (SuspendGui) and deleted a cover could
 * do it while the chip was reading it. Both gave lines or garbage for one
 * frame (user's video, 17/11).
 * Now a turn is:
 *   safe point (chip finished)  ->  maybe stop for another thread  ->
 *   keys and their actions  ->  draw  ->  show
 * so every change happens while nothing is being drawn.
 *
 * The depth test (fix351). The menu turned it on before every copy to the
 * screen (GX_SetZMode(GX_TRUE, ...)) and never off, so every picture was
 * drawn only where it was "not farther" than what was already there. All
 * pictures are at the same depth, but a big picture (background, paused
 * video, the menu made bigger by the zoom) is split into two big triangles
 * whose depth is worked out with a tiny error: part of a picture, cut along
 * a diagonal, was not drawn (always in Dolphin, now and then on the Wii:
 * user's video 17/11, half a list row cut on a diagonal). A 2D menu is drawn
 * back to front and needs no depth test: off, as MPlayer has it
 * (gx_supp.c); the depth is still written, so the copy to the screen clears
 * it.
 ***************************************************************************/
#include <gccore.h>
#include <stdio.h>
#include <string.h>
#include <ogc/lwp_watchdog.h>
#include <ogc/machine/processor.h>
#include "menu_draw.h"
extern "C" {
#include "threads.h"
lwp_t GuiThreadId();
}

static volatile unsigned frames = 0;

void DrawSafePoint()
{
	GX_DrawDone(); // returns at once when the chip is already idle
	frames++;
}

extern "C" void DrawSetup2D()
{
	GX_SetZMode(GX_FALSE, GX_ALWAYS, GX_TRUE);
	GX_SetColorUpdate(GX_TRUE);
}

unsigned DrawFrames()
{
	return frames;
}

// Only the menu's thread sends commands to the chip while it runs; another
// thread may when the menu is stopped (SuspendGui) or gone (a video).
// Logged once per place and thread every 10 s (no flood from a frame loop).
extern "C" void DrawCheckThread(const char *what)
{
	lwp_t gui = GuiThreadId();
	if(gui == LWP_THREAD_NULL)
		return;
	lwp_t me = LWP_GetSelf();
	if(me == gui || LWP_ThreadIsSuspended(gui))
		return;
	static const char *lastWhat = NULL;
	static lwp_t lastMe = LWP_THREAD_NULL;
	static u64 lastAt = 0;
	u64 now = gettime();
	if(what == lastWhat && me == lastMe && ticks_to_secs(now - lastAt) < 10)
		return;
	lastWhat = what; lastMe = me; lastAt = now;
	const char *name = ThreadNameOf(me);
	printf("gx: %s from thread %s while the menu draws\n", what, name ? name : "main");
}

// The two screen buffers (fix359). The Wii shows xfb[0] and xfb[1] in turn.
// Before, two parties swapped them: the menu at the end of a frame, and the
// vertical blank interrupt whenever flip_pending was set, which the
// "graphics chip done" callback (Draw_VIDEO) set at EVERY wait for the chip,
// not only when a frame was ready. So the interrupt sometimes showed the
// buffer the menu had not drawn yet, and when the turns slipped one buffer
// stopped being drawn at all and kept an old picture, shown every other
// frame: the "Loading" box (a light frame, dark inside, top left), an icon
// missing, lines (user's videos 17/11; the bench shows the old buffer every
// other frame). The DrawSafePoint wait of fix350 made it happen more.
// Now, while the menu runs, only the menu swaps them, here, with the
// interrupt kept out; Draw_VIDEO sets flip_pending only for MPlayer.
extern "C" {
extern unsigned int *xfb[2];
extern u8 whichfb;
extern bool flip_pending;
}
extern GXRModeObj *vmode;

// Who swaps the two screen buffers: the menu (DrawFlip, at the end of its
// frame) or MPlayer (its "chip done" callback asks the vertical blank
// interrupt, video.cpp). Set at the two hand-overs only, never guessed from
// the state of the menu: fix359 tested guiShutdown, true also while the
// video bar runs, and MPlayer's frames were never shown (videos black, or
// shown only after some pause/resume, by timing). fix370, user's idea
// (18/11): "before the video starts, change the mode"
static volatile int swapOwner = DRAW_OWNER_MENU;

extern "C" int DrawSwapOwner()
{
	return swapOwner;
}

extern "C" void DrawSwapOwnerSet(int owner, const char *why)
{
	u32 level;
	_CPU_ISR_Disable(level);
	// nothing half-done is carried over: no swap pending, and xfb[whichfb]
	// is the buffer not on screen (both DrawFlip and the interrupt flip
	// whichfb after showing it), the one the new owner draws into first
	flip_pending = false;
	swapOwner = owner;
	_CPU_ISR_Restore(level);
	printf("draw: screen buffers swapped by %s (%s)\n", owner == DRAW_OWNER_PLAYER ? "the video" : "the menu", why);
}

extern "C" void DrawFlip()
{
	if(swapOwner != DRAW_OWNER_MENU)
	{
		// a menu frame while the video owns the screen (a helper thread
		// drawing late): not shown, the video's turns stay as they are
		static bool told = false;
		if(!told) { told = true; printf("draw: a menu frame while the video owns the screen, not shown\n"); }
		return;
	}
	u32 level;
	_CPU_ISR_Disable(level);
	flip_pending = false;
	VIDEO_SetNextFramebuffer(xfb[whichfb]);
	VIDEO_Flush();
	whichfb ^= 1;
	_CPU_ISR_Restore(level);
	VIDEO_WaitVSync();
}
