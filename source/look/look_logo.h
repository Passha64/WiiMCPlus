/****************************************************************************
 * WiiMC+ new look: the logo, ONE picture (user 25/11)
 *
 * Not written with the font any more: a new font would change it, and a
 * theme wants its own. The built-in picture (source/images/look_logo.png,
 * made by tools/look/logo.py) is used by every theme and variant (Default,
 * Blue, ...) unless it brings another: a theme on the SD with
 * <images logo="logo.png" /> in its theme.xml (a picture with other colours,
 * or another logo). The bar and the credits show it, fitted to their size.
 ***************************************************************************/

#ifndef _LOOK_LOGO_H_
#define _LOOK_LOGO_H_

#include "libwiigui/gui.h"

// the picture of the logo from now on: a PNG on the SD (a theme), NULL for
// the built-in one. False (and the built-in one) if it cannot be read
bool LookLogoUse(const char *path);
// how big a theme's logo is, in % of the room of ours (100; theme.xml
// <images logoSize>, 50-200: the old WiiMC logo has the equalizer over its
// letters, at 125 its MC is as tall as ours, user 26/11)
void LookLogoSize(int percent);
// the picture of a theme's own logo, or NULL (the built-in one): the video
// screensaver bounces it as it is (no colour of its own to change)
GuiImageData *LookLogoThemePicture();

// the logo as a picture of a window: "size" is the size of the text it
// stands for (the bar 21, the credits 30). FitParent: the parent (the
// button of the bar) made as big as the logo, so a logo of another width
// still ends at the same place and the pointer finds it
class LookLogo : public GuiImage
{
	public:
		LookLogo(int size);
		void FitParent(bool f) { fitParent = f; }
		int Width();
		int Height();
		void Draw();
	protected:
		int size;
		bool fitParent;
};

#endif
