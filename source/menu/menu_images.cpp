/****************************************************************************
 * WiiMC
 * menu_images.cpp - the images shared by the screens and bars
 *
 * Progress and volume bars, the buttons of the music bar and the action bar.
 * Loaded once by SetupGui (menu.cpp); the simulator (tools/sim) loads them
 * the same way.
 ***************************************************************************/
#include <gccore.h>
#include "libwiigui/gui.h"
#include "menu.h"
#include "filelist.h"
#include "menu_internal.h"

GuiImageData *bg = NULL;
GuiImageData *navDivider = NULL;
GuiImageData *btnBottom = NULL;
GuiImageData *btnBottomOver = NULL;
GuiImageData *arrowRightSmall = NULL;
GuiImageData *throbber = NULL;
GuiImageData *throbberRing = NULL; // new look: the ring under the turning quarter
GuiImageData *progressLeft = NULL;
GuiImageData *progressMid = NULL;
GuiImageData *progressRight = NULL;
GuiImageData *progressEmpty = NULL;
static GuiImageData *progressShortEmpty = NULL;
GuiImageData *progressLongEmpty = NULL;
GuiImageData *progressLine = NULL;
GuiImageData *volumeTop = NULL;
GuiImageData *volumeMid = NULL;
GuiImageData *volumeBottom = NULL;
GuiImageData *volumeEmpty = NULL;
GuiImageData *volumeLine = NULL;
GuiImage *disabled = NULL;

GuiImageData *actionbarLeft = NULL;
GuiImageData *actionbarMid = NULL;
GuiImageData *actionbarRight = NULL;
GuiImageData *actionbarBackward = NULL;
GuiImageData *actionbarPause = NULL;
GuiImageData *actionbarPlay = NULL;
GuiImageData *actionbarForward = NULL;
GuiImageData *actionbarPrev = NULL;
GuiImageData *actionbarNext = NULL;
static GuiImageData *actionbarRotate = NULL;
GuiImageData *actionbarSingle = NULL;
GuiImageData *actionbarContinuous = NULL;
GuiImageData *actionbarShuffle = NULL;
GuiImageData *actionbarLoop = NULL;
GuiImageData *actionbarPlaylist = NULL;
GuiImageData *actionbarClose = NULL; // also the paused video strip (menu_internal.h)
GuiImageData *actionbarVolume = NULL;
GuiImageData *actionbarThrough = NULL;

// SetupGui(): images shared by the screens and bars (progress, volume, buttons, action bar)
void SetupImages()
{
	// images
	throbber = new GuiImageData(look_throb_arc_png); // new look: a quarter of a ring, tinted, turning
	throbberRing = new GuiImageData(look_throb_ring_png);
	progressLeft = new GuiImageData(progressbar_left_png);
	progressMid = new GuiImageData(progressbar_mid_png);
	progressRight = new GuiImageData(progressbar_right_png);
	progressEmpty = new GuiImageData(progressbar_empty_png);
	progressShortEmpty = new GuiImageData(progressbar_short_empty_png);
	progressLongEmpty = new GuiImageData(progressbar_long_empty_png);
	progressLine = new GuiImageData(progressbar_line_png);
	volumeTop = new GuiImageData(volume_top_png);
	volumeMid = new GuiImageData(volume_mid_png);
	volumeBottom = new GuiImageData(volume_bottom_png);
	volumeEmpty = new GuiImageData(volume_empty_png);
	volumeLine = new GuiImageData(volume_line_png);
	
	// new look: the background is drawn (bgImg, a LookBox), the picture of
	// the old themes is no longer decoded (640x480 RGBA8, 1.2 MB of memory)
	bg = NULL;
	navDivider = new GuiImageData(nav_divider_png);
	btnBottom = new GuiImageData(button_bottom_png);
	btnBottomOver = new GuiImageData(button_bottom_over_png);
	arrowRightSmall = new GuiImageData(arrow_right_small_png);
	
	// When using 854x screenwidth, this becomes garbled.
	disabled = new GuiImage(768,screenheight,(GXColor){0, 0, 0, 100});
	if(screenwidth > 640)
		disabled->SetScaleX(1.112f);
	actionbarLeft = new GuiImageData(actionbar_left_png);	
	actionbarMid = new GuiImageData(actionbar_mid_png);
	actionbarRight = new GuiImageData(actionbar_right_png);
	actionbarBackward = new GuiImageData(actionbar_backward_png);
	actionbarPause = new GuiImageData(actionbar_pause_png);
	actionbarPlay = new GuiImageData(actionbar_play_png);
	actionbarForward = new GuiImageData(actionbar_forward_png);
	actionbarPrev = new GuiImageData(actionbar_prev_png);
	actionbarNext = new GuiImageData(actionbar_next_png);
	actionbarRotate = new  GuiImageData(actionbar_continuous_png);
	actionbarSingle = new GuiImageData(actionbar_single_png);
	actionbarContinuous = new GuiImageData(actionbar_continuous_png);
	actionbarShuffle = new GuiImageData(actionbar_shuffle_png);
	actionbarLoop = new GuiImageData(actionbar_loop_png);	
	actionbarClose = new GuiImageData(actionbar_close_png);
	actionbarPlaylist = new GuiImageData(actionbar_playlist_png);
	actionbarVolume = new GuiImageData(actionbar_volume_png);
	actionbarThrough = new GuiImageData(actionbar_through_png);
}

