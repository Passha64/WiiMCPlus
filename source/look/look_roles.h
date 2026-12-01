/****************************************************************************
 * WiiMC+ new look: colour roles
 *
 * An element given a colour of the theme (look.row, look.text...) keeps
 * which one it was, not its value: LookColor gives the colour of the theme
 * now, so a new theme (Settings > Theme, LookSetTheme) shows at once
 * without building the screens again. A colour that is not a field of
 * `look` (a fixed one, a copy) has the role -1 and stays as it is.
 * Used by libwiigui (GuiText, GuiImage tint) and by LookBox. See docs/LOOK.md.
 ***************************************************************************/
#ifndef _LOOK_ROLES_H_
#define _LOOK_ROLES_H_

#include <gccore.h>

struct LookColors
{
	GXColor bg;       // the background of the screens
	GXColor bar;      // the bar of the areas at the top
	GXColor barLine;  // the line under it
	GXColor row;      // a row of a list
	GXColor rowAlt;   // every other row
	GXColor sel;      // the chosen row, the area shown
	GXColor ring;     // the ring around the chosen row
	GXColor text;     // text
	GXColor text2;    // small text, values, the path
	GXColor accent;   // labels (IN CODA, DOPO...)
	GXColor strip;    // panels, the help strip
	GXColor track;    // tracks of bars, pills' edges
	GXColor fill;     // the done part of a bar
	GXColor logo1;    // the logo: MC
	GXColor logo2;    // the logo: +
	GXColor bottom;   // the bar of "Go back" at the bottom (the drafts)
	// 26/11 (user: "many things depend on the same colours, separate them"):
	// one job each. A theme that does not give one: the colour it came from
	// (LookDeriveColours), so the themes made before look the same
	GXColor popup;      // messages, loading, the windows (was bar)
	GXColor popupLine;  // their ring (was barLine)
	GXColor button;     // the buttons of the windows, OK/Cancel (was sel)
	GXColor buttonRing; // their ring (was ring)
	GXColor areaOn;     // the area shown, in the bar at the top (was sel)
	GXColor roundButton;// the round buttons of the players, the second button of a window (was track)
	GXColor key;        // a key of the keyboards (was track)
	GXColor keyOn;      // the key pointed at (was sel)
	GXColor field;      // the text field of the keyboards (was strip)
	// 27/11 (WiiMC Classic): the pills (A-Z, the page, the queue)
	GXColor pill;       // a pill (was row)
	GXColor pillAlt;    // the page pill "1/2" (was background)
	GXColor pillRing;   // their ring (was track)
	GXColor pillOn;     // a pill pointed at (was sel)
	GXColor pillRingOn; // its ring (was ring)
	GXColor roundOn;    // a round button of a player pointed at (was roundButton)
	GXColor mainRing;   // the ring of the main round button, Pause (was none)
	GXColor mainRingOn; // the same pointed at (was ring)
	GXColor capsule;    // one box under the buttons of the music player (was none)
	GXColor panelRing;  // the ring of the mini player (was track)
	GXColor buttonAlt;  // the second button of the keyboard, Cancel (was button)
	GXColor roundBg;    // the round buttons of the bars of the players (was roundButton)
	GXColor nextStrip;  // the strip of the next song in the music player (was row)
	GXColor nextRing;   // its ring (was none)
	GXColor stripHover; // cover and title of a mini player pointed at (was row)
};
#define LOOK_BASE_COLORS 16 // bg .. bottom: the ones every theme gives

// the colours in use (LookInit: the built-in theme)
extern LookColors look;
// the colours past the first 16 the theme did not give (bit i: colour i
// given) take the one they came from (look.cpp)
void LookDeriveColours(GXColor *c, unsigned long long given);

#define LOOK_COLOR_COUNT ((int)(sizeof(LookColors) / sizeof(GXColor)))

// 27/11: a colour of a theme of the SD may fade into a second one, top to
// bottom ("#aaaaaa #bbbbbb") or left to right ("#aaaaaa>#bbbbbb"): the
// second colour and the way (0 none, 1 down, 2 right), by role. The
// built-in themes have none
#define LOOK_GRAD_DOWN  1
#define LOOK_GRAD_RIGHT 2
extern GXColor lookGrad[LOOK_COLOR_COUNT];
extern u8 lookGradDir[LOOK_COLOR_COUNT];
// "#rrggbb[aa]", "#.. #.." or "#..>#..": the colour, the second and the way
bool LookParseColour(const char *s, GXColor *c, GXColor *c2, u8 *dir);
// the way of the role's gradient (0 none) and its second colour, with the
// alpha of `fixed` as LookColor
static inline int LookGradOf(int role, GXColor fixed, GXColor *out)
{
	if(role < 0 || !lookGradDir[role])
		return 0;
	*out = lookGrad[role];
	out->a = (u8)(fixed.a * out->a / 255);
	return lookGradDir[role];
}

// the index of c in the colours of the theme, or -1
static inline int LookRole(const GXColor &c)
{
	int i = (int)(&c - (const GXColor *)&look);
	return (i >= 0 && i < LOOK_COLOR_COUNT) ? i : -1;
}

// the colour of the role now, or `fixed` (role -1); the alpha of `fixed`
// is kept (an element may be see-through), times the theme's one (a theme
// of the SD may give "#rrggbbaa": rows as a veil on its picture, 26/11;
// the built-in themes are opaque: no change)
static inline GXColor LookColor(int role, GXColor fixed)
{
	if(role < 0)
		return fixed;
	GXColor c = ((const GXColor *)&look)[role];
	c.a = (u8)(fixed.a * c.a / 255);
	return c;
}
// the corners of rows, tiles and the chosen row (roles row, rowAlt, sel;
// boxes more than twice as wide as tall):
// -1 as drawn, else at most this (theme of the SD, <sizes radius>)
extern int lookRowRadius;
// the background of the bar of the areas not drawn (theme of the SD,
// <structure topBar="none">: its picture under the areas, as the old WiiMC;
// the colour "bar" stays for the popups, 26/11)
extern bool lookTopBarHidden;

#endif
