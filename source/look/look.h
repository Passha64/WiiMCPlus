/****************************************************************************
 * WiiMC+
 *
 * look.h
 * The look manager (docs/LOOK.md): the one place where the colours and the
 * sizes of the menu are, and the drawn bricks every screen uses. A screen
 * never has colours or sizes of its own: it asks here.
 *
 * - Colours: the values of the theme (look). Today only the built-in theme
 *   "Viola"; later a theme folder on the SD card (themes/<name>/theme.xml) gives
 *   the same values by the same names, and what it leaves out stays as the
 *   built-in one.
 * - Sizes: fixed, for every theme, so that every theme stays readable on a
 *   CRT (the user, 19/11): text 20, small text 16, title 22, margin 36...
 * - Bricks: drawn by the graphics chip, not pictures (the user, 19/11: "as
 *   few images as possible"): a box with round corners and a ring, made of
 *   one small corner made in memory at startup and reused for everything.
 *   Light drawing: nothing is computed again every frame.
 ***************************************************************************/

#ifndef _LOOK_H_
#define _LOOK_H_

#include <gccore.h>
#include "libwiigui/gui.h"

// the colours of a theme; the names are the ones of theme.xml
// struct LookColors and `look`: look_roles.h

// the fixed sizes (640x480 units, inside the visible area)
enum
{
	LOOK_MARGIN = 36,     // left and right of the content
	LOOK_TITLE = 22,      // titles
	LOOK_TEXT = 20,       // the text of the rows
	LOOK_TEXT2 = 16,      // small text: never below this (CRT)
	LOOK_PATH = 21,       // the path under the bar of the areas (the drafts)
	LOOK_ROW = 44,        // a row of a list
	LOOK_ROW_GAP = 4,     // between rows
	LOOK_RADIUS = 10,     // round corners of rows and panels
	LOOK_RING = 3,        // the ring of the chosen row
	LOOK_BG_OVER = 32,    // the background drawn past every edge of the screen (27/11)
	LOOK_TOPBAR = 63,     // the bar of the areas (the drafts: its line at 63-65)
	LOOK_NAVROW = 46,     // the row of the path under it
	LOOK_NAV_Y = 74,      // the top of that row (the drafts)
	LOOK_LIST_TOP = 116,  // lists under that row
	LOOK_BTN_W = 232,     // the buttons of the windows (where the pictures were)
	LOOK_BTN_H = 44
};

// once, at startup, after the video is set up
void LookInit();
void LookSetTheme(int theme);
void LookThemeColours(int theme, GXColor out[]); // a theme's colours, the screen untouched (GUI stopped)
// a round button of the players (the drafts): disc + white icon in the middle
void LookRoundButton(GuiButton *b, GuiImage *icon, int size, bool main = false);
// another size for a round button made by LookRoundButton (the icon stays)
void LookRoundButtonSize(GuiButton *b, int size); // THEME_* of Settings > Theme: colours of this look

// a box with round corners (r 0 = square), filled; with ringW > 0 a ring of
// the colour ring around it (drawn inside the box)
void LookDrawBox(f32 x, f32 y, f32 w, f32 h, f32 r, GXColor fill,
	GXColor ring = (GXColor){0, 0, 0, 0}, f32 ringW = 0);
// the same, the fill fading from fill to fill2 (dir: LOOK_GRAD_DOWN,
// LOOK_GRAD_RIGHT; 0 none, look_roles.h)
void LookDrawBoxGrad(f32 x, f32 y, f32 w, f32 h, f32 r, GXColor fill, GXColor fill2, int dir,
	GXColor ring, f32 ringW);

// a colour with another alpha
static inline GXColor LookAlpha(GXColor c, u8 a) { c.a = a; return c; }

/****************************************************************************
 * LookBox: the box as an element, to give to a button as its picture (normal
 * and pointed). Its size is the button's: SetSize
 ***************************************************************************/
// the corners of a LookBox drawn round (SetCorners)
#define LOOK_CORNER_TL 1
#define LOOK_CORNER_TR 2
#define LOOK_CORNER_BL 4
#define LOOK_CORNER_BR 8
#define LOOK_CORNERS_ALL 15
#define LOOK_CORNERS_LEFT (LOOK_CORNER_TL | LOOK_CORNER_BL)

// The boxes that hold a note (the help of a setting, the radio of Non-stop
// music under the queue): 0 a ring of 2 px on a see-through fill (it almost
// vanished on a CRT, user 28/11), 1 full as the card of the player, 2 the
// same with a stripe of the accent on the left. Drafts: SIM_NOTE_STYLE
extern int lookNoteStyle;
extern int lookNoteAlpha; // style 1-2: how opaque the box is (255 = as the card of the player)

class LookBox : public GuiImage
{
	public:
		LookBox(int w, int h, const GXColor &fill, f32 radius = LOOK_RADIUS);
		void SetSize(int w, int h) { width = w; height = h; }
		void SetRadius(f32 r) { radius = r; }
		void SetCorners(u8 c) { corners = c; } // LOOK_CORNER_*: the round ones (27/11)
		void SetFlat(bool on) { flat = on; } // one colour: the middle of the theme's gradient (28/11)
		// a colour of the theme is kept by role: a new theme shows at once (look_roles.h)
		// a colour of the theme: its alpha is the theme's, when drawn (27/11: the
		// alpha it had now stayed, so a colour none in the theme at the start
		// (mainRing) never showed after choosing WiiMC Classic)
		void SetFill(const GXColor &c) { fill = c; fillRole = LookRole(c); if(fillRole >= 0) fill.a = 255; }
		void SetRing(const GXColor &c, f32 w) { ring = c; ringRole = LookRole(c); if(ringRole >= 0) ring.a = 255; ringW = w; }
		void Draw();
	protected:
		GXColor fill;
		GXColor ring;
		int fillRole, ringRole;
		bool flat;
		f32 ringW;
		f32 radius;
		u8 corners;
};

/****************************************************************************
 * LookBackBar: the bar at the bottom of a screen ("Go back", "Resume"),
 * drawn, where the picture of the old one was (the bottom 72 points: the
 * pointer finds it there). Drawn twice as tall downwards, so no strip of the
 * screen shows under it when the visible area is a few points short. The
 * caller sets the triggers (A, B) and appends it
 ***************************************************************************/
#define LOOK_BACKBAR_H 52 // the drafts: 428-480
// where a window or a pop-up must stay (user 28/11): the part of the menu
// seen on the TV even with the Interface Zoom at 120%
#define LOOK_SAFE_LEFT   64
#define LOOK_SAFE_RIGHT  576
#define LOOK_SAFE_TOP    48
#define LOOK_SAFE_BOTTOM 432
class LookBackBar : public GuiButton
{
	public:
		LookBackBar(const char *label, bool rightAligned = false);
	protected:
		GuiText txt;
		GuiImageData arrowData;
		GuiImage arrow;
		LookBox img;
		LookBox imgOver;
};

/****************************************************************************
 * LookVolumePopup: the volume in a window in the middle of the screen, the
 * same everywhere (the user's choice, 19/11: "volume 2"). Show() after the
 * volume changed with + or -; it goes away by itself 2 s after the last
 * change. Appended once over everything (SetupGui)
 ***************************************************************************/
#define LOOK_VOLUME_BLOCKS 20
class LookVolumePopup : public GuiWindow
{
	public:
		LookVolumePopup();
		void Show(int volume); // at 0 it says "Muted" with the speaker crossed (user 24/11)
		void Draw();
	protected:
		LookBox panel;
		GuiImageData iconData;
		GuiImage icon;
		GuiText pct;
		GuiText hint; // "+ / - to change"
		GuiImageData mutedData; // the speaker crossed
		LookBox *blocks[LOOK_VOLUME_BLOCKS];
		u64 shownAt;
};
extern LookVolumePopup *volumePopup; // menu.cpp, SetupGui

#endif
