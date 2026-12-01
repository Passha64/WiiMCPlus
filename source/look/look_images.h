/****************************************************************************
 * WiiMC+ new look: the pictures of a theme on the SD (look_images.cpp)
 *
 * A theme replaces one of our pictures (source/images/look_<name>.png) by
 * putting <name>.png in its folder: area_video.png, pl_play.png... (the
 * names: docs/themes/README.md). Only PNGs of the same size as ours: the
 * screens are laid out for that size. What the folder does not have stays
 * ours. A GuiImageData made from one of our pictures takes the theme's one
 * (gui_imagedata.cpp), and is given the new one when the theme changes.
 ***************************************************************************/
#ifndef _LOOK_IMAGES_H_
#define _LOOK_IMAGES_H_

#include <gccore.h>

class GuiImageData;

// the pictures of the folder of a theme (full path), NULL: ours only. Then
// every GuiImageData made from one of ours shows the right one (call with
// the GUI stopped: SuspendGui)
void LookImagesUse(const char *folder);
// png: one of our pictures. True if the theme has its own: *buf, *len
bool LookImageOfTheme(const u8 *png, const u8 **buf, int *len);
// a GuiImageData made from png (one of ours) follows the theme; and stops
bool LookImageFollow(GuiImageData *d, const u8 *png); // false: not one of ours
void LookImageForget(GuiImageData *d);

// the background picture of a theme (a JPEG or PNG file, full path), NULL:
// none (the colour "background" is drawn). The old one is kept until the
// next change (the GUI may still be drawing it)
void LookBackgroundUse(const char *path);
GuiImageData *LookBackground(); // NULL: none

#endif
