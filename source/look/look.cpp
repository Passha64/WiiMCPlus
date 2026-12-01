/****************************************************************************
 * WiiMC+
 *
 * look.cpp
 * The look manager: the colours of the theme, and the drawn bricks
 * (look.h, docs/LOOK.md).
 *
 * A box with round corners is 7 quads drawn with one small texture: a
 * quarter of a disc with a soft edge (32x32, made here in memory, no file),
 * stretched to the radius at each corner; the rest of the box uses the
 * full part of the same texture, so the whole box is one texture and one
 * colour, drawn in one go. The graphics chip has no smoothing of the edges
 * of shapes: the soft corner is what keeps the round corners from looking
 * like steps.
 ***************************************************************************/

#include <gccore.h>
#include <malloc.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <ogc/lwp_watchdog.h>

#include "look.h"

int lookNoteStyle = 0; // a theme can choose (theme.xml noteBox)
int lookNoteAlpha = 255;
#include "look_logo.h"
#include "look_images.h"
#include "menu_draw.h" // DrawCheckThread
#include "video.h"     // screenwidth
#include "filelist.h"  // look_arrow_png
#include "utils/gettext.h"
#include "settings.h" // THEME_*

LookColors look;
LookVolumePopup *volumePopup = NULL; // created in menu.cpp SetupGui

#define CORNER 32
static u8 *corner = NULL; // RGBA8, CORNER x CORNER, white with the alpha of the disc

// the built-in theme "Viola" (the drafts of 19/11)
static void LookThemeViola()
{
	look.bg      = (GXColor){0x1d, 0x1c, 0x48, 0xff};
	look.bar     = (GXColor){0x26, 0x23, 0x58, 0xff};
	look.barLine = (GXColor){0x8a, 0x6a, 0xd8, 0xff};
	look.row     = (GXColor){0x2c, 0x2a, 0x62, 0xff};
	look.rowAlt  = (GXColor){0x25, 0x23, 0x59, 0xff};
	look.sel     = (GXColor){0x5b, 0x3f, 0xa8, 0xff};
	look.ring    = (GXColor){0xe0, 0xc8, 0xff, 0xff};
	look.text    = (GXColor){0xff, 0xff, 0xff, 0xff};
	look.text2   = (GXColor){0xe6, 0xe0, 0xfa, 0xff};
	look.accent  = (GXColor){0xc9, 0xb4, 0xf5, 0xff};
	look.strip   = (GXColor){0x12, 0x11, 0x2e, 0xff};
	look.track   = (GXColor){0x4a, 0x47, 0x80, 0xff};
	look.fill    = (GXColor){0xc9, 0xb4, 0xf5, 0xff};
	look.logo1   = (GXColor){0xff, 0x5a, 0x6a, 0xff};
	look.logo2   = (GXColor){0xff, 0xc8, 0x45, 0xff};
	look.bottom  = (GXColor){0x6b, 0x2f, 0x86, 0xff};
	LookDeriveColours((GXColor *)&look, 0);
}

// RGB <-> HSV (h 0-360, s and v 0-1)
static void ToHsv(GXColor c, float *h, float *s, float *v)
{
	float r = c.r / 255.0f, g = c.g / 255.0f, b = c.b / 255.0f;
	float mx = fmaxf(r, fmaxf(g, b)), mn = fminf(r, fminf(g, b)), d = mx - mn;
	*v = mx;
	*s = mx > 0 ? d / mx : 0;
	if(d <= 0) *h = 0;
	else if(mx == r) *h = 60 * fmodf((g - b) / d + 6, 6);
	else if(mx == g) *h = 60 * ((b - r) / d + 2);
	else *h = 60 * ((r - g) / d + 4);
}

static GXColor FromHsv(float h, float s, float v, u8 a)
{
	h = fmodf(h + 360, 360);
	float c = v * s, x = c * (1 - fabsf(fmodf(h / 60, 2) - 1)), m = v - c;
	float r, g, b;
	if(h < 60) { r = c; g = x; b = 0; }
	else if(h < 120) { r = x; g = c; b = 0; }
	else if(h < 180) { r = 0; g = c; b = x; }
	else if(h < 240) { r = 0; g = x; b = c; }
	else if(h < 300) { r = x; g = 0; b = c; }
	else { r = c; g = 0; b = x; }
	return (GXColor){(u8)((r + m) * 255 + 0.5f), (u8)((g + m) * 255 + 0.5f), (u8)((b + m) * 255 + 0.5f), a};
}

/****************************************************************************
 * LookSetTheme
 *
 * The themes of Settings > Theme (Default, Purple, Green, Red, Orange, Grey)
 * are colours of this look (the user, 19/11): Viola turned to another hue,
 * or almost without colour for Grey. Text and the logo stay as they are.
 * Every element keeps its colours by role (look_roles.h): the new colours
 * show at the next frame.
 ***************************************************************************/
// The themes with colours of their own, in the order of struct LookColors
// (look_roles.h). 26/11: the Black Wii (the default) and the Wii (white),
// each with three variants that keep its greys and change the colour; the
// graphites and Night (THEME_GRAPHITE_CORAL..THEME_NIGHT) left the program
// (user 26/11) and fall on the default
struct ThemePalette { int theme; u32 c[LOOK_COLOR_COUNT]; };
static const ThemePalette lookPalettes[] = {
	// bg, bar, barLine, row, rowAlt, sel, ring, text, text2, accent, strip, track, fill, logo1, logo2, bottom
	{ THEME_DEFAULT,      { 0x1e2024, 0x2a2d32, 0x34bdef, 0x33373d, 0x2c2f35, 0x1f6f93, 0x8fdcfa, 0xffffff,    // Black Wii: the blue of the disc light
	                        0xe4e8ee, 0x7fd3f7, 0x15171a, 0x50555d, 0x34bdef, 0xff5a6a, 0xffc845, 0x1f6f93 } },
	{ THEME_BLACK_RED,    { 0x1e2024, 0x2a2d32, 0xef4a5a, 0x33373d, 0x2c2f35, 0x93303b, 0xffa3ab, 0xffffff,
	                        0xe4e8ee, 0xffa3ab, 0x15171a, 0x50555d, 0xef4a5a, 0xff5a6a, 0xffc845, 0x93303b } },
	{ THEME_BLACK_PURPLE, { 0x1e2024, 0x2a2d32, 0x9b7bf0, 0x33373d, 0x2c2f35, 0x5a46a0, 0xcbbcff, 0xffffff,
	                        0xe4e8ee, 0xcbbcff, 0x15171a, 0x50555d, 0x9b7bf0, 0xff5a6a, 0xffc845, 0x5a46a0 } },
	{ THEME_BLACK_GOLD,   { 0x1e2024, 0x2a2d32, 0xe8b830, 0x33373d, 0x2c2f35, 0x7a5e14, 0xffe08a, 0xffffff,
	                        0xe4e8ee, 0xffe08a, 0x15171a, 0x50555d, 0xe8b830, 0xff5a6a, 0xffc845, 0x7a5e14 } },
	{ THEME_WII,          { 0xe6ebf0, 0xffffff, 0x34bdef, 0xffffff, 0xf2f5f8, 0x9fdcf5, 0x0a7fb0, 0x16202b,    // Wii (white): the Wii Menu
	                        0x2f3c4b, 0x086a94, 0xd3dce5, 0xc2ccd6, 0x0a7fb0, 0xd8283a, 0xc98a00, 0x34bdef } },
	{ THEME_WII_RED,      { 0xe6ebf0, 0xffffff, 0xef4a5a, 0xffffff, 0xf2f5f8, 0xfbc7cc, 0xb81d2e, 0x16202b,
	                        0x2f3c4b, 0xb81d2e, 0xd3dce5, 0xc2ccd6, 0xb81d2e, 0xd8283a, 0xc98a00, 0xf26b78 } },
	{ THEME_WII_PURPLE,   { 0xe6ebf0, 0xffffff, 0x8f6ff0, 0xffffff, 0xf2f5f8, 0xddd2fa, 0x5b3fc4, 0x16202b,
	                        0x2f3c4b, 0x5b3fc4, 0xd3dce5, 0xc2ccd6, 0x5b3fc4, 0xd8283a, 0xc98a00, 0xab95f5 } },
	{ THEME_WII_GOLD,     { 0xe6ebf0, 0xffffff, 0xe8b830, 0xffffff, 0xf2f5f8, 0xf7e3a6, 0x8a6400, 0x16202b,
	                        0x2f3c4b, 0x8a6400, 0xd3dce5, 0xc2ccd6, 0x8a6400, 0xd8283a, 0xc98a00, 0xe8b830 } },
	{ THEME_PAPER,        { 0xf2ede4, 0xffffff, 0xe0794f, 0xffffff, 0xf8f5ef, 0xf6d5c2, 0xa34724, 0x241c16,    // Paper: cream and terracotta (27/11)
	                        0x4a3d33, 0xa34724, 0xe3dbcf, 0xd3c8b9, 0xa34724, 0xd8283a, 0xc98a00, 0xc2603a } },
};

static const u32 *PaletteOf(int theme)
{
	for(unsigned i = 0; i < sizeof(lookPalettes) / sizeof(lookPalettes[0]); i++)
		if(lookPalettes[i].theme == theme)
			return lookPalettes[i].c;
	return NULL;
}

// the colours of a theme into `look` (no logo: LookSetTheme)
static void ThemeColours(int theme)
{
	// hue turn from Viola and how much colour is kept, by THEME_* (settings.h)
	static const struct { float turn, sat; } tones[] = {
		{  -35, 1.0f },  // Default: blue since 26/11 (it was Blue)
		{    0, 1.0f },  // Purple: Viola as it is (the default until 26/11)
		{  -95, 0.85f }, // Green
		{   85, 0.9f },  // Red: more bordeaux and pink, less orange (user 26/11; was 105)
		{  140, 0.95f }, // Orange
		{    0, 0.08f }, // Grey
	};
	LookThemeViola();
	const u32 *p = PaletteOf(theme);
	if(p)
	{
		GXColor *c = (GXColor *)&look;
		for(int i = 0; i < LOOK_BASE_COLORS; i++)
			c[i] = (GXColor){(u8)(p[i] >> 16), (u8)(p[i] >> 8), (u8)p[i], 0xff};
		// the others: the palette's own if it has them (not 0), else derived
		unsigned long long given = 0;
		for(int i = LOOK_BASE_COLORS; i < LOOK_COLOR_COUNT; i++)
			if(p[i])
			{
				c[i] = (GXColor){(u8)(p[i] >> 16), (u8)(p[i] >> 8), (u8)p[i], 0xff};
				given |= 1ull << i;
			}
		LookDeriveColours(c, given);
		return;
	}
	if(theme < 0 || theme >= (int)(sizeof(tones) / sizeof(tones[0])) ||
	   (tones[theme].turn == 0 && tones[theme].sat == 1.0f))
		return;
	GXColor *c = (GXColor *)&look;
	for(int i = 0; i < LOOK_COLOR_COUNT; i++)
	{
		if(&c[i] == &look.text || &c[i] == &look.logo1 || &c[i] == &look.logo2)
			continue;
		float h, s, v;
		ToHsv(c[i], &h, &s, &v);
		GXColor n = FromHsv(h + tones[theme].turn, s * tones[theme].sat, v, c[i].a);
		// as bright as Viola's colour to the eye (green and orange look much
		// lighter than violet at the same value: white text on them was hard
		// to read)
		float y0 = 0.299f * c[i].r + 0.587f * c[i].g + 0.114f * c[i].b;
		float y1 = 0.299f * n.r + 0.587f * n.g + 0.114f * n.b;
		if(y1 > 1)
		{
			float k = y0 / y1;
			n.r = (u8)fminf(255, n.r * k + 0.5f);
			n.g = (u8)fminf(255, n.g * k + 0.5f);
			n.b = (u8)fminf(255, n.b * k + 0.5f);
		}
		c[i] = n;
	}

	// The bar at the bottom: a hue next to the theme's, on the side of
	// violet, as Blue has it (indigo next to blue). Turned with the rest it
	// came out brown on Red and olive on Orange (user 26/11: "the brown button
	// is not good"); Blue looked less flat than Green and Red because of it
	float sh, ss, sv, bh, bs, bv;
	ToHsv(look.sel, &sh, &ss, &sv);
	ToHsv(look.bottom, &bh, &bs, &bv);
	float toViolet = fmodf(290 - sh + 540, 360) - 180; // -180..180: the short way to violet
	float h2 = sh + (toViolet >= 0 ? 30 : -30);
	look.bottom = FromHsv(h2, bs, bv, look.bottom.a);
	LookDeriveColours((GXColor *)&look, 0);
}

int lookRowRadius = -1;
bool lookTopBarHidden = false;

// each colour past the first 16 and the one it came from (look_roles.h)
static const struct { GXColor LookColors::*own, LookColors::*from; } derived[] = {
	{ &LookColors::popup, &LookColors::bar },       { &LookColors::popupLine, &LookColors::barLine },
	{ &LookColors::button, &LookColors::sel },      { &LookColors::buttonRing, &LookColors::ring },
	{ &LookColors::areaOn, &LookColors::sel },      { &LookColors::roundButton, &LookColors::track },
	{ &LookColors::key, &LookColors::track },       { &LookColors::keyOn, &LookColors::sel },
	{ &LookColors::field, &LookColors::strip },
	{ &LookColors::pill, &LookColors::row },        { &LookColors::pillAlt, &LookColors::bg },
	{ &LookColors::pillRing, &LookColors::track },  { &LookColors::pillOn, &LookColors::sel },
	{ &LookColors::pillRingOn, &LookColors::ring },
	{ &LookColors::roundOn, &LookColors::roundButton }, { &LookColors::mainRingOn, &LookColors::ring },
	{ &LookColors::panelRing, &LookColors::track },  { &LookColors::buttonAlt, &LookColors::button },
	{ &LookColors::roundBg, &LookColors::roundButton }, { &LookColors::nextStrip, &LookColors::row },
	{ &LookColors::stripHover, &LookColors::row },
};
// colours that were not drawn at all before them: none when not given
static GXColor LookColors::*const noneByDefault[] = { &LookColors::mainRing, &LookColors::capsule, &LookColors::nextRing };

GXColor lookGrad[LOOK_COLOR_COUNT];
u8 lookGradDir[LOOK_COLOR_COUNT];

static bool OneColour(const char *s, int len, GXColor *c)
{
	if(len != 7 && len != 9)
		return false;
	if(s[0] != '#')
		return false;
	unsigned long v = 0;
	for(int i = 1; i < len; i++)
	{
		char h = s[i];
		int d = (h >= '0' && h <= '9') ? h - '0' : (h >= 'a' && h <= 'f') ? h - 'a' + 10 : (h >= 'A' && h <= 'F') ? h - 'A' + 10 : -1;
		if(d < 0)
			return false;
		v = v * 16 + d;
	}
	if(len == 9)
		*c = (GXColor){(u8)(v >> 24), (u8)(v >> 16), (u8)(v >> 8), (u8)v};
	else
		*c = (GXColor){(u8)(v >> 16), (u8)(v >> 8), (u8)v, 0xff};
	return true;
}

bool LookParseColour(const char *s, GXColor *c, GXColor *c2, u8 *dir)
{
	if(!s)
		return false;
	while(*s == ' ') s++;
	int n = 0;
	while(s[n] && s[n] != ' ' && s[n] != '>') n++;
	if(!OneColour(s, n, c))
		return false;
	*dir = 0;
	const char *t = s + n;
	while(*t == ' ') t++;
	if(!*t)
		return true;
	u8 d = LOOK_GRAD_DOWN;
	if(*t == '>')
	{
		d = LOOK_GRAD_RIGHT;
		t++;
		while(*t == ' ') t++;
	}
	int m = 0;
	while(t[m] && t[m] != ' ') m++;
	if(!OneColour(t, m, c2))
		return false;
	const char *e = t + m;
	while(*e == ' ') e++;
	if(*e)
		return false;
	*dir = d;
	return true;
}

void LookDeriveColours(GXColor *c, unsigned long long given)
{
	LookColors *l = (LookColors *)c;
	for(unsigned i = 0; i < sizeof(derived) / sizeof(derived[0]); i++)
	{
		int idx = (int)(&(l->*derived[i].own) - c);
		if(!(given & (1ull << idx)))
		{
			l->*derived[i].own = l->*derived[i].from;
			if(c == (GXColor *)&look) // its fading too (the colours in use)
			{
				int from = (int)(&(l->*derived[i].from) - c);
				lookGrad[idx] = lookGrad[from];
				lookGradDir[idx] = lookGradDir[from];
			}
		}
	}
	for(unsigned i = 0; i < sizeof(noneByDefault) / sizeof(noneByDefault[0]); i++)
	{
		int idx = (int)(&(l->*noneByDefault[i]) - c);
		if(!(given & (1ull << idx)))
		{
			l->*noneByDefault[i] = (GXColor){0, 0, 0, 0};
			if(c == (GXColor *)&look)
				lookGradDir[idx] = 0;
		}
	}
}

void LookSetTheme(int theme)
{
	// the logo, the pictures, the background, the corners: ours for every
	// theme; a theme on the SD may change them after (look_sdthemes.cpp)
	LookLogoUse(NULL);
	LookLogoSize(100);
	LookImagesUse(NULL);
	LookBackgroundUse(NULL);
	lookRowRadius = -1;
	lookTopBarHidden = false;
	lookNoteStyle = 0; // the boxes of the notes as they were (a theme of the SD can choose)
	lookNoteAlpha = 255;
	memset(lookGradDir, 0, sizeof(lookGradDir)); // no fading (a theme of the SD may give some)
	ThemeColours(theme);
}

// the colours a theme of Settings would have, the screen untouched (the
// list of the themes shows them, user 26/11). Call with the GUI stopped
void LookThemeColours(int theme, GXColor out[LOOK_COLOR_COUNT])
{
	LookColors saved = look;
	ThemeColours(theme);
	memcpy(out, &look, sizeof(look));
	look = saved;
}

// one texel of an RGBA8 texture (the chip's 4x4 tiles: AR then GB)
static void PutTexel(u8 *tex, int w, int x, int y, u8 a)
{
	u32 offset = (((y >> 2) << 4) * w) + ((x >> 2) << 6) + ((((y & 3) << 2) + (x & 3)) << 1);
	tex[offset] = a;
	tex[offset + 1] = 0xff;
	tex[offset + 32] = 0xff;
	tex[offset + 33] = 0xff;
}

void LookInit()
{
	LookThemeViola();

	if(corner)
		return;
	corner = (u8 *)memalign(32, CORNER * CORNER * 4);
	if(!corner)
		return;
	// the disc's centre is the inner corner (CORNER, CORNER): texel (0, 0)
	// is the outside, the last one fully inside
	for(int y = 0; y < CORNER; y++)
		for(int x = 0; x < CORNER; x++)
		{
			float dx = CORNER - (x + 0.5f), dy = CORNER - (y + 0.5f);
			float a = (CORNER - sqrtf(dx * dx + dy * dy)) + 0.5f;
			if(a < 0) a = 0;
			if(a > 1) a = 1;
			PutTexel(corner, CORNER, x, y, (u8)(a * 255));
		}
	DCFlushRange(corner, CORNER * CORNER * 4);
}

// the fill being drawn fades (LookDrawBoxGrad): the colour of a vertex by
// where it is in the box
static struct { int dir; GXColor a, b; f32 x, y, w, h; } grad;

static inline void LookVtx(f32 x, f32 y, GXColor c, f32 u, f32 v)
{
	if(grad.dir)
	{
		f32 t = grad.dir == LOOK_GRAD_DOWN ? (y - grad.y) / grad.h : (x - grad.x) / grad.w;
		if(t < 0) t = 0;
		if(t > 1) t = 1;
		c.r = (u8)(grad.a.r + (grad.b.r - grad.a.r) * t);
		c.g = (u8)(grad.a.g + (grad.b.g - grad.a.g) * t);
		c.b = (u8)(grad.a.b + (grad.b.b - grad.a.b) * t);
		c.a = (u8)(grad.a.a + (grad.b.a - grad.a.a) * t);
	}
	GX_Position3f32(x, y, 0);
	GX_Color4u8(c.r, c.g, c.b, c.a);
	GX_TexCoord2f32(u, v);
}

// a quad: texture coordinates from (u0, v0) at the top left to (u1, v1)
static inline void Quad(f32 x, f32 y, f32 w, f32 h, GXColor c, f32 u0, f32 v0, f32 u1, f32 v1)
{
	LookVtx(x, y, c, u0, v0);
	LookVtx(x + w, y, c, u1, v0);
	LookVtx(x + w, y + h, c, u1, v1);
	LookVtx(x, y + h, c, u0, v1);
}

// the corners drawn round (LOOK_CORNER_*; the others square): all, but a
// LookBox may ask for some only (SetCorners)
static u8 roundCorners = LOOK_CORNERS_ALL;

static void Box(f32 x, f32 y, f32 w, f32 h, f32 r, GXColor c)
{
	if(w <= 0 || h <= 0 || (c.a == 0 && !(grad.dir && grad.b.a)))
		return;
	if(r > w / 2) r = w / 2;
	if(r > h / 2) r = h / 2;
	if(r < 1)
	{
		GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
		Quad(x, y, w, h, c, 1, 1, 1, 1);
		GX_End();
		return;
	}
	GX_Begin(GX_QUADS, GX_VTXFMT0, 28);
	// the corners (a square one: the full part of the texture)
	u8 m = roundCorners;
	if(m & LOOK_CORNER_TL) Quad(x, y, r, r, c, 0, 0, 1, 1); else Quad(x, y, r, r, c, 1, 1, 1, 1);
	if(m & LOOK_CORNER_TR) Quad(x + w - r, y, r, r, c, 1, 0, 0, 1); else Quad(x + w - r, y, r, r, c, 1, 1, 1, 1);
	if(m & LOOK_CORNER_BL) Quad(x, y + h - r, r, r, c, 0, 1, 1, 0); else Quad(x, y + h - r, r, r, c, 1, 1, 1, 1);
	if(m & LOOK_CORNER_BR) Quad(x + w - r, y + h - r, r, r, c, 1, 1, 0, 0); else Quad(x + w - r, y + h - r, r, r, c, 1, 1, 1, 1);
	// the rest: the full part of the texture
	Quad(x + r, y, w - 2 * r, r, c, 1, 1, 1, 1);
	Quad(x, y + r, w, h - 2 * r, c, 1, 1, 1, 1);
	Quad(x + r, y + h - r, w - 2 * r, r, c, 1, 1, 1, 1);
	GX_End();
}

// 26/11: only the ring, as a frame: under a fill that is not opaque the box
// of the ring showed through it (the boxes of the Classic theme came out grey).
// Quarter rings of 8 pieces at the corners, a soft pixel on both edges.
static void Frame(f32 x, f32 y, f32 w, f32 h, f32 r, f32 ringW, GXColor c)
{
	if(w <= 0 || h <= 0 || c.a == 0)
		return;
	if(r > w / 2) r = w / 2;
	if(r > h / 2) r = h / 2;
	if(ringW > w / 2) ringW = w / 2;
	if(ringW > h / 2) ringW = h / 2;
	if(r < 1)
	{
		GX_Begin(GX_QUADS, GX_VTXFMT0, 16);
		Quad(x, y, w, ringW, c, 1, 1, 1, 1);
		Quad(x, y + h - ringW, w, ringW, c, 1, 1, 1, 1);
		Quad(x, y + ringW, ringW, h - 2 * ringW, c, 1, 1, 1, 1);
		Quad(x + w - ringW, y + ringW, ringW, h - 2 * ringW, c, 1, 1, 1, 1);
		GX_End();
		return;
	}
	if(r < ringW) r = ringW;
	GX_Begin(GX_QUADS, GX_VTXFMT0, 16);
	Quad(x + r, y, w - 2 * r, ringW, c, 1, 1, 1, 1);
	Quad(x + r, y + h - ringW, w - 2 * r, ringW, c, 1, 1, 1, 1);
	Quad(x, y + r, ringW, h - 2 * r, c, 1, 1, 1, 1);
	Quad(x + w - ringW, y + r, ringW, h - 2 * r, c, 1, 1, 1, 1);
	GX_End();

	const int N = 8;
	GXColor clear = c;
	clear.a = 0;
	f32 rin = r - ringW;
	// from the inside out: soft edge, full ring, soft edge
	f32 rad[4] = { rin > 0.5f ? rin - 0.5f : 0, rin + 0.5f, r - 0.5f, r + 0.5f };
	if(rad[2] < rad[1]) rad[1] = rad[2] = (rin + r) / 2;
	GXColor col[4] = { clear, c, c, clear };
	f32 cx[4] = { x + r, x + w - r, x + r, x + w - r };
	f32 cy[4] = { y + r, y + r, y + h - r, y + h - r };
	f32 sx[4] = { -1, 1, -1, 1 }, sy[4] = { -1, -1, 1, 1 };
	GX_Begin(GX_QUADS, GX_VTXFMT0, 4 * N * 3 * 4);
	for(int k = 0; k < 4; k++)
		for(int i = 0; i < N; i++)
		{
			f32 a0 = (M_PI / 2) * i / N, a1 = (M_PI / 2) * (i + 1) / N;
			f32 c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
			for(int b = 0; b < 3; b++)
			{
				f32 ri = rad[b], ro = rad[b + 1];
				LookVtx(cx[k] + sx[k] * c0 * ri, cy[k] + sy[k] * s0 * ri, col[b], 1, 1);
				LookVtx(cx[k] + sx[k] * c0 * ro, cy[k] + sy[k] * s0 * ro, col[b + 1], 1, 1);
				LookVtx(cx[k] + sx[k] * c1 * ro, cy[k] + sy[k] * s1 * ro, col[b + 1], 1, 1);
				LookVtx(cx[k] + sx[k] * c1 * ri, cy[k] + sy[k] * s1 * ri, col[b], 1, 1);
			}
		}
	GX_End();
}

static void FillBox(f32 x, f32 y, f32 w, f32 h, f32 r, GXColor a, GXColor b, int dir)
{
	if(dir && (a.r != b.r || a.g != b.g || a.b != b.b || a.a != b.a))
	{
		grad.dir = dir; grad.a = a; grad.b = b;
		grad.x = x; grad.y = y; grad.w = w > 0 ? w : 1; grad.h = h > 0 ? h : 1;
	}
	Box(x, y, w, h, r, a);
	grad.dir = 0;
}

void LookDrawBox(f32 x, f32 y, f32 w, f32 h, f32 r, GXColor fill, GXColor ring, f32 ringW)
{
	LookDrawBoxGrad(x, y, w, h, r, fill, fill, 0, ring, ringW);
}

// the fill fades from `fill` to `fill2` (dir: LOOK_GRAD_DOWN, _RIGHT; 0 none)
void LookDrawBoxGrad(f32 x, f32 y, f32 w, f32 h, f32 r, GXColor fill, GXColor fill2, int dir, GXColor ring, f32 ringW)
{
	DrawCheckThread("LookDrawBox");
	if(!corner)
		return;

	GXTexObj texObj;
	GX_InitTexObj(&texObj, corner, CORNER, CORNER, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
	GX_LoadTexObj(&texObj, GX_TEXMAP0);
	GX_SetTevOp(GX_TEVSTAGE0, GX_MODULATE);
	GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);

	if(ringW > 0 && ring.a > 0 && fill.a < 255)
	{
		// a fill one can see through: the inside, then the ring as a frame
		FillBox(x + ringW, y + ringW, w - 2 * ringW, h - 2 * ringW, r > ringW ? r - ringW : 0, fill, fill2, dir);
		Frame(x, y, w, h, r, ringW, ring);
	}
	else if(ringW > 0 && ring.a > 0)
	{
		Box(x, y, w, h, r, ring);
		FillBox(x + ringW, y + ringW, w - 2 * ringW, h - 2 * ringW, r > ringW ? r - ringW : 0, fill, fill2, dir);
	}
	else
		FillBox(x, y, w, h, r, fill, fill2, dir);

	GX_SetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
	GX_SetVtxDesc(GX_VA_TEX0, GX_NONE);
}

/****************************************************************************
 * LookBox
 ***************************************************************************/
LookBox::LookBox(int w, int h, const GXColor &f, f32 r)
{
	width = w;
	height = h;
	fill = f;
	fillRole = LookRole(f);
	if(fillRole >= 0)
		fill.a = 255; // the theme's alpha when drawn (look.h)
	flat = false;
	ring = (GXColor){0, 0, 0, 0};
	ringRole = -1;
	ringW = 0;
	radius = r;
	corners = LOOK_CORNERS_ALL;
}

void LookBox::Draw()
{
	if(!this->IsVisible())
		return;
	int a = this->GetAlpha();
	GXColor f = LookColor(fillRole, fill), rc = LookColor(ringRole, ring); // the theme now
	f.a = f.a * a / 255;
	rc.a = rc.a * a / 255;
	f32 r = radius;
	// a theme's corners for rows, tiles and the chosen row (roles row, rowAlt,
	// sel: look_roles.h): wide boxes only, the round buttons of the players
	// and the pills stay round (26/11: the pause button became a square)
	if(lookRowRadius >= 0 && r > lookRowRadius && fillRole >= 3 && fillRole <= 5 && width > 2 * height)
		r = lookRowRadius;
	GXColor f2;
	int dir = LookGradOf(fillRole, fill, &f2);
	f2.a = f2.a * a / 255;
	if(flat && dir) // SetFlat: the middle of the two colours, no gradient
	{
		f.r = (f.r + f2.r) / 2; f.g = (f.g + f2.g) / 2; f.b = (f.b + f2.b) / 2; f.a = (f.a + f2.a) / 2;
		dir = 0;
	}
	roundCorners = corners;
	LookDrawBoxGrad(this->GetLeft(), this->GetTop(), width, height, r, f, dir ? f2 : f, dir, rc, ringW);
	roundCorners = LOOK_CORNERS_ALL;
	this->UpdateEffects();
}

/****************************************************************************
 * LookBackBar
 ***************************************************************************/
LookBackBar::LookBackBar(const char *label, bool rightAligned) :
	GuiButton(screenwidth, LOOK_BACKBAR_H),
	txt(NULL, 20, look.text), // the drafts: "Back âº", 20 px, white
	arrowData(look_arrow_png),
	arrow(&arrowData),
	img(screenwidth + 8, 2 * LOOK_BACKBAR_H, look.bottom, 0), // the drafts: a full bar of its own colour
	imgOver(screenwidth + 8, 2 * LOOK_BACKBAR_H, look.sel, 0)
{
	char t[100];
	snprintf(t, sizeof(t), "%s \xe2\x80\xba", gettext(label));
	txt.SetText(t);
	// the box a little wider than the screen: its ring shows only on top
	img.SetPosition(-4, 0);
	imgOver.SetPosition(-4, 0);
	img.SetRing(look.bottom, 0);
	imgOver.SetRing(look.ring, LOOK_RING);
	if(rightAligned)
	{
		txt.SetAlignment(ALIGN_RIGHT, ALIGN_TOP);
		txt.SetPosition(-54, 12);
	}
	else
	{
		txt.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
		txt.SetPosition(0, 12); // the drafts: 8 px of padding over the text
	}
	arrow.SetVisible(false); // the "âº" is in the text (the drafts)
	SetAlignment(ALIGN_LEFT, ALIGN_BOTTOM);
	SetPosition(0, 0);
	SetLabel(&txt, 0);
	SetIcon(&arrow);
	SetImage(&img);
	SetImageOver(&imgOver);
}

/****************************************************************************
 * LookVolumePopup
 ***************************************************************************/
// the drafts (vol-Finestra): 340 wide (150-490) from y 190, padding 16 /
// 20; the icon (32) and "60%" (30) in the middle, the 20 blocks (14 high,
// 3 apart), "+ / - to change" (15, lighter)
#define VP_W 340
#define VP_H 124

LookVolumePopup::LookVolumePopup() :
	GuiWindow(VP_W, VP_H),
	panel(VP_W, VP_H, look.popup, 16),
	iconData(look_vol_icon_png),
	icon(&iconData),
	pct(NULL, 30, look.text),
	hint("+ / - to change", 15, look.text2),
	mutedData(look_vol_muted_png),
	shownAt(0)
{
	panel.SetRing(look.popupLine, 3);
	Append(&panel);
	icon.SetTint(look.accent);
	icon.SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	icon.SetPosition(VP_W / 2 - 64, 19);
	Append(&icon);
	pct.SetAlignment(ALIGN_LEFT, ALIGN_MIDDLE);
	pct.SetPosition(VP_W / 2 - 22, 35 - VP_H / 2);
	Append(&pct);
	int bw = 12, gap = 3, x0 = (VP_W - LOOK_VOLUME_BLOCKS * (bw + gap) + gap) / 2;
	for(int i = 0; i < LOOK_VOLUME_BLOCKS; i++)
	{
		blocks[i] = new LookBox(bw, 14, look.track, 2);
		blocks[i]->SetPosition(x0 + i * (bw + gap), 64);
		Append(blocks[i]);
	}
	hint.SetAlignment(ALIGN_CENTRE, ALIGN_TOP);
	hint.SetPosition(0, 86);
	Append(&hint);
	SetVisible(false);
}

void LookVolumePopup::Show(int volume)
{
	// at 0 the sound is off: said as TVs and phones do (user 24/11; the mute
	// button of the video bar is gone, its icon is used here)
	bool muted = volume <= 0;
	char t[8];
	snprintf(t, sizeof(t), "%d%%", volume);
	pct.SetText(muted ? gettext("Muted") : t);
	icon.SetImage(muted ? &mutedData : &iconData);
	// the icon and the number together in the middle
	int w = 32 + 10 + pct.GetTextWidth(), x = (VP_W - w) / 2;
	icon.SetPosition(x, 19);
	pct.SetPosition(x + 42, 35 - VP_H / 2);
	int on = (volume * LOOK_VOLUME_BLOCKS + 50) / 100;
	for(int i = 0; i < LOOK_VOLUME_BLOCKS; i++)
		blocks[i]->SetFill(i < on && !muted ? look.fill : look.track); // muted: all off
	// no parent window: placed by hand, in the middle of the screen
	SetAlignment(ALIGN_LEFT, ALIGN_TOP);
	SetPosition((screenwidth - VP_W) / 2, 190);
	shownAt = gettime();
	SetVisible(true);
}

void LookVolumePopup::Draw()
{
	if(!IsVisible())
		return;
	if(diff_usec(shownAt, gettime()) > 2000000)
	{
		SetVisible(false); // 2 s after the last change
		return;
	}
	GuiWindow::Draw();
}

/****************************************************************************
 * LookRoundButton: a button of the players as in the drafts, a disc of the
 * theme with its white icon in the middle; the main one (play / pause) in
 * the colour of the chosen row. Pointed at: a ring. Made once (the bars
 * live as long as WiiMC), so the boxes are not freed.
 ***************************************************************************/
void LookRoundButtonSize(GuiButton *b, int size)
{
	LookBox *boxes[2] = { (LookBox *)b->GetImage(), (LookBox *)b->GetImageOver() };
	for(int i = 0; i < 2; i++)
		if(boxes[i])
		{
			boxes[i]->SetSize(size, size);
			boxes[i]->SetRadius(size / 2.0f);
		}
	b->SetSize(size, size);
}

void LookRoundButton(GuiButton *b, GuiImage *icon, int size, bool main)
{
	LookBox *bg = new LookBox(size, size, main ? look.button : look.roundBg, size / 2.0f); // the drafts: track (roundButton, 26/11)
	LookBox *over = new LookBox(size, size, main ? look.button : look.roundOn, size / 2.0f);
	over->SetRing(main ? look.mainRingOn : look.ring, 2);
	if(main)
		bg->SetRing(look.mainRing, 3); // none in the built-in themes
	b->SetSize(size, size);
	b->SetImage(bg);
	b->SetImageOver(over);
	if(icon)
	{
		icon->SetAlignment(ALIGN_CENTRE, ALIGN_MIDDLE);
		icon->SetScale(size >= 48 ? 0.75f : 0.6f);
		b->SetIcon(icon);
	}
}
