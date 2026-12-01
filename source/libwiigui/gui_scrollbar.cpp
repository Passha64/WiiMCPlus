/****************************************************************************
 * WiiMC+
 * gui_scrollbar.cpp - the scroll bar of every list (docs/SCROLLBAR.md)
 *
 * One bar for the file lists (GuiFileBrowser) and the settings lists
 * (GuiOptionBrowser): before, each had its own (arrows, a track and a box
 * that had to be taken with the pointer). Works as the Mac's:
 *  - the cursor is as long as the part of the list on screen;
 *  - A anywhere on the track: the list goes there ("Jump to the spot") or
 *    one page towards it, again while A is held ("Jump to the next page");
 *  - the cursor taken anywhere stays where it was taken while dragged;
 *  - shown always, while scrolling, or while scrolling / pointed at.
 * Its shapes (capsules, dots, bars) are made here, in memory, smoothed at
 * the edges: no picture files. The styles were chosen by the user from
 * drawings (17/11): dots on a dark track, on a light track, on a soft
 * shadow; equaliser bars as the logo (the default, user 17/11); glass.
 ***************************************************************************/
#include "gui.h"
#include <stdio.h>
#include "settings/settings.h"
#include "look/look.h" // the ink of the theme: look.text

// what the list sees of the settings (settings_table.cpp)
// the "with track" variants show the track also when the bar is thin (not
// pointed at), fainter than pointed (the user, 18/11)
enum { SB_DOTS_DARK, SB_DOTS_LIGHT, SB_DOTS_SOFT, SB_EQUALIZER, SB_GLASS,
	SB_EQUALIZER_TRACK, SB_GLASS_TRACK, SB_STYLES };
enum { SB_CLICK_SPOT, SB_CLICK_PAGE };
enum { SB_SHOW_ALWAYS, SB_SHOW_SCROLLING, SB_SHOW_POINTED };

#define SB_HIT_W      32      // where the pointer takes the bar (width)
#define SB_SHOW_MS    1200    // shown that long after the list moved, then...
#define SB_FADE_MS    300     // ...it fades
#define SB_PAGE_FIRST 350     // "next page": the first repeat while A is held
#define SB_PAGE_NEXT  120     // and the next ones

// ---------------------------------------------------------------------------
// shapes: RGBA8 textures (4x4 blocks), as GuiImage::SetPixel
// ---------------------------------------------------------------------------
struct SbTex { u8 *data; int w, h; };

static void TexFree(SbTex *t)
{
	if(t->data)
		gui_free(t->data);
	t->data = NULL;
	t->w = t->h = 0;
}

static bool TexNew(SbTex *t, int w, int h)
{
	TexFree(t);
	w = (w + 3) & ~3;
	h = (h + 3) & ~3;
	t->data = (u8 *)gui_memalign(32, w * h * 4);
	if(!t->data)
		return false;
	memset(t->data, 0, w * h * 4);
	t->w = w;
	t->h = h;
	return true;
}

static void TexPut(SbTex *t, int x, int y, u8 r, u8 g, u8 b, u8 a)
{
	u32 o = (((y >> 2) << 4) * t->w) + ((x >> 2) << 6) + ((((y & 3) << 2) + (x & 3)) << 1);
	t->data[o] = a; t->data[o + 1] = r; t->data[o + 32] = g; t->data[o + 33] = b;
}

static void TexDone(SbTex *t)
{
	DCFlushRange(t->data, t->w * t->h * 4);
}

static float Clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

// a capsule as wide as the texture's width w (sw: drawn width, centred),
// as high as h: fill colour and an edge line (edgeA 0: none); soft > 0
// makes the edges a shadow that fades over that many pixels
static void Capsule(SbTex *t, int h, float sw, GXColor fill, GXColor edge, float soft)
{
	float r = sw / 2.0f, cx = t->w / 2.0f;
	for(int y = 0; y < t->h; y++)
	{
		for(int x = 0; x < t->w; x++)
		{
			float px = x + 0.5f, py = y + 0.5f;
			float sy = py < r ? r : (py > h - r ? h - r : py); // nearest point on the middle line
			float dx = px - cx, dy = py - sy;
			float d = sqrtf(dx*dx + dy*dy) - r;    // < 0 inside
			float in = soft > 0 ? Clamp01(-d / soft) : Clamp01(0.5f - d);
			if(y >= h) in = 0;
			float a = fill.a * in;
			float er = 0, eg = 0, eb = 0, ea = 0;
			if(edge.a && soft <= 0)
			{
				float ring = Clamp01(1.0f - fabsf(d + 0.6f) / 0.9f);
				ea = edge.a * ring; er = edge.r; eg = edge.g; eb = edge.b;
			}
			// the edge over the fill
			float oa = ea + a * (1 - ea / 255.0f);
			if(oa <= 0) continue;
			float rr = (er * ea + fill.r * a * (1 - ea / 255.0f)) / oa;
			float gg = (eg * ea + fill.g * a * (1 - ea / 255.0f)) / oa;
			float bb = (eb * ea + fill.b * a * (1 - ea / 255.0f)) / oa;
			TexPut(t, x, y, (u8)rr, (u8)gg, (u8)bb, (u8)(oa > 255 ? 255 : oa));
		}
	}
}

static void Dot(SbTex *t, float rad, GXColor c)
{
	float cx = t->w / 2.0f, cy = t->h / 2.0f;
	for(int y = 0; y < t->h; y++)
		for(int x = 0; x < t->w; x++)
		{
			float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
			float in = Clamp01(rad + 0.5f - sqrtf(dx*dx + dy*dy));
			if(in > 0)
				TexPut(t, x, y, c.r, c.g, c.b, (u8)(c.a * in));
		}
}

// a short bar of the equaliser: rounded ends, w x h (the drafts: 14 x 4, solid)
static void Bar(SbTex *t, float bw, int bh, GXColor c)
{
	float cx = t->w / 2.0f, r = 1.5f;
	float half = bw / 2.0f - r, top = r, bot = bh - r;
	for(int y = 0; y < bh; y++) // the texture is taller (rows of 4): the rest stays clear
		for(int x = 0; x < t->w; x++)
		{
			float px = x + 0.5f, py = y + 0.5f;
			float sx = px < cx - half ? cx - half : (px > cx + half ? cx + half : px);
			float sy = py < top ? top : (py > bot ? bot : py);
			float dx = px - sx, dy = py - sy;
			float in = Clamp01(r + 0.5f - sqrtf(dx*dx + dy*dy));
			if(in > 0)
				TexPut(t, x, y, c.r, c.g, c.b, (u8)(c.a * in));
		}
}

#define SB_BAR_H 5 // the bars of the equaliser: taller than 4, the user (20/11)

static const GXColor WHITE = { 255, 255, 255, 255 };
static const GXColor NONE = { 0, 0, 0, 0 };

// ---------------------------------------------------------------------------

GuiScrollbar::GuiScrollbar(int h)
{
	width = SB_HIT_W;
	height = h;
	total = visible = first = 0;
	dragging = false;
	grab = 0;
	paging = 0;
	KeyRepeat r = KEY_REPEAT(SB_PAGE_FIRST, SB_PAGE_NEXT);
	pageRepeat = r;
	wantFirst = -1;
	holdChan = 0;
	movedAt = 0;
	hover = false;
	madeStyle = -1;
	madeHover = false;
	madeH = 0;
	madeThumbH = 0;
	madePages = 0;
	memset(tex, 0, sizeof(tex));
}

GuiScrollbar::~GuiScrollbar()
{
	for(int i = 0; i < SB_TEX; i++)
		TexFree((SbTex *)&tex[i]);
}

void GuiScrollbar::SetHeight(int h)
{
	height = h;
}

void GuiScrollbar::SetList(int t, int v, int f)
{
	if(f != first || t != total || v != visible)
		movedAt = gettime();
	total = t;
	visible = v;
	first = f;
}

int GuiScrollbar::TakeFirst()
{
	int f = wantFirst;
	wantFirst = -1;
	return f;
}

bool GuiScrollbar::Busy()
{
	return dragging || paging != 0;
}

bool GuiScrollbar::Needed()
{
	return total > visible && visible > 0;
}

// the track: where the cursor can go (a little inside the bar's ends)
void GuiScrollbar::Track(int *top, int *len)
{
	*top = this->GetTop() + 2;
	*len = height - 4;
}

int GuiScrollbar::ThumbLen()
{
	int top, len;
	Track(&top, &len);
	int l = Needed() ? len * visible / total : len;
	if(l < 24) l = 24; // something to take
	if(l > len) l = len;
	return l;
}

int GuiScrollbar::ThumbTop()
{
	int top, len;
	Track(&top, &len);
	int range = len - ThumbLen();
	if(!Needed() || range <= 0)
		return top;
	int maxFirst = total - visible;
	int f = first > maxFirst ? maxFirst : first;
	return top + range * f / maxFirst;
}

// the first line for a cursor whose top is at y
int GuiScrollbar::FirstFor(int y)
{
	int top, len;
	Track(&top, &len);
	int range = len - ThumbLen();
	if(range <= 0)
		return 0;
	int at = y - top;
	if(at < 0) at = 0;
	if(at > range) at = range;
	int maxFirst = total - visible;
	return (maxFirst * at + range / 2) / range;
}

void GuiScrollbar::Update(GuiTrigger *t)
{
	if(!t || !Needed() || state == STATE_DISABLED)
	{
		dragging = false;
		paging = 0;
		hover = false;
		return;
	}

	// every remote's trigger comes here, one after the other, each frame:
	// once taken, only the remote that took it counts (the others, with no
	// pointer and no A, let it go at once: no drag, user 17/11); a remote
	// with no pointer says nothing
	if(dragging || paging)
	{
		if(t->chan != holdChan)
			return;
	}
	else if(!t->wpad->ir.valid)
	{
		if(t->chan == 0)
			hover = false;
		return;
	}

	bool valid = t->wpad->ir.valid;
	int px = (int)t->wpad->ir.x, py = (int)t->wpad->ir.y;
	int left = this->GetLeft(), top = this->GetTop();
	bool inside = valid && px >= left && px < left + width && py >= top && py < top + height;
	bool aDown = (t->wpad->btns_d & (WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A)) != 0;
	bool aHeld = (t->wpad->btns_h & (WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A)) != 0;

	hover = inside || dragging;

	if(!aHeld || !valid)
	{
		if(dragging || paging)
			printf("scrollbar: let go at line %d of %d\n", first, total);
		dragging = false;
		paging = 0;
	}

	if(aDown && inside && !dragging && !paging)
	{
		holdChan = t->chan;
		int tt = ThumbTop(), tl = ThumbLen();
		if(py >= tt && py < tt + tl)
		{
			dragging = true; // taken where it is: it stays under the same point
			grab = py - tt;
			printf("scrollbar: cursor taken (line %d of %d)\n", first, total);
		}
		else if(WiiSettings.scrollClick == SB_CLICK_PAGE)
		{
			paging = py < tt ? -1 : 1;
			int f = first + paging * visible;
			if(f < 0) f = 0;
			if(f > total - visible) f = total - visible;
			wantFirst = f;
			KeyRepeatReset(&pageRepeat);
			KeyRepeatUpdate(&pageRepeat, paging); // the first page, now
		}
		else
		{
			// the spot: the cursor's middle there, then dragged as if taken there
			dragging = true;
			grab = tl / 2;
			wantFirst = FirstFor(py - grab);
		}
	}

	if(dragging && aHeld && valid)
	{
		int f = FirstFor(py - grab);
		if(f != first)
			wantFirst = f;
		movedAt = gettime();
	}
	else if(paging && aHeld && valid && KeyRepeatUpdate(&pageRepeat, paging))
	{
		// one more page while the cursor has not reached the pointer
		int tt = ThumbTop(), tl = ThumbLen();
		bool more = paging < 0 ? py < tt : py >= tt + tl;
		if(more)
		{
			int f = first + paging * visible;
			if(f < 0) f = 0;
			if(f > total - visible) f = total - visible;
			wantFirst = f;
		}
	}
}

// how much of the bar is seen now (0..255), from Show Scroll Bar
int GuiScrollbar::Shown(bool pointedList)
{
	if(!Needed())
		return 0;
	if(WiiSettings.scrollShow == SB_SHOW_ALWAYS || hover || Busy())
		return 255;
	if(WiiSettings.scrollShow == SB_SHOW_POINTED && pointedList)
		return 255;
	u32 ms = movedAt ? diff_usec(movedAt, gettime()) / 1000 : 0xFFFFFFFF;
	if(ms < SB_SHOW_MS)
		return 255;
	if(ms < SB_SHOW_MS + SB_FADE_MS)
		return 255 * (SB_SHOW_MS + SB_FADE_MS - ms) / SB_FADE_MS;
	return 0;
}

// the shapes for the style, the bar's height and the pointer (made again
// only when one of them changes; this runs in the GUI thread, between frames)
void GuiScrollbar::Make()
{
	int style = WiiSettings.scrollStyle;
	if(style < 0 || style >= SB_STYLES) style = SB_EQUALIZER;
	int tl = ThumbLen();
	// a dot for each page while they stay apart (12 px at least); a long
	// list (300 files, 38 pages) would pile them up: then no dots, the track
	// and the cursor only (the user, 17/11)
	int pages = Needed() ? (total + visible - 1) / visible : 1;
	if(pages < 2) pages = 2;
	int maxDots = (height - 18) / 12 + 1;
	if(pages > maxDots) pages = 0;
	if(style == madeStyle && hover == madeHover && height == madeH && tl == madeThumbH && pages == madePages)
		return;
	madeStyle = style; madeHover = hover; madeH = height; madeThumbH = tl; madePages = pages;

	SbTex *track = (SbTex *)&tex[0], *thumb = (SbTex *)&tex[1], *dot = (SbTex *)&tex[2], *red = (SbTex *)&tex[3];
	for(int i = 0; i < SB_TEX; i++)
		TexFree((SbTex *)&tex[i]);

	bool trackAlways = style == SB_EQUALIZER_TRACK || style == SB_GLASS_TRACK;
	if(style == SB_EQUALIZER_TRACK) style = SB_EQUALIZER;
	if(style == SB_GLASS_TRACK) style = SB_GLASS;

	if(style == SB_EQUALIZER)
	{
		int bw = hover ? 16 : 14; // the drafts: wide bars, 14 px
		if(hover && TexNew(track, 20, height)) // a light shadow behind the bars
		{
			Capsule(track, height, 18, (GXColor){255, 255, 255, 30}, NONE, 0);
			TexDone(track);
		}
		if(TexNew(dot, 16, SB_BAR_H)) { Bar(dot, bw, SB_BAR_H, WHITE); TexDone(dot); }
		if(TexNew(red, 16, SB_BAR_H)) { Bar(red, bw, SB_BAR_H, (GXColor){230, 70, 90, 255}); TexDone(red); }
		return;
	}

	if(style == SB_GLASS)
	{
		if(hover && TexNew(track, 20, height))
		{
			Capsule(track, height, 16, (GXColor){0, 0, 0, 60}, (GXColor){255, 255, 255, 50}, 0);
			TexDone(track);
		}
		else if(trackAlways && TexNew(track, 20, height)) // thin: a narrower, light see-through track
		{
			// light, not dark: the lower part of the list is darker and a
			// dark track vanished there (the user, 18/11)
			Capsule(track, height, 10, (GXColor){255, 255, 255, 22}, (GXColor){255, 255, 255, 55}, 0);
			TexDone(track);
		}
		if(TexNew(thumb, 16, tl))
		{
			Capsule(thumb, tl, hover ? 12 : 7, (GXColor){255, 255, 255, (u8)(hover ? 140 : 70)}, (GXColor){255, 255, 255, 230}, 0);
			TexDone(thumb);
		}
		return;
	}

	// the dots: a track of their own, a dot for each page, a white capsule
	int tw = hover ? 18 : 14;
	if(TexNew(track, 24, height))
	{
		if(style == SB_DOTS_DARK)
			Capsule(track, height, tw, (GXColor){0, 0, 0, (u8)(hover ? 100 : 70)}, (GXColor){255, 255, 255, (u8)(hover ? 60 : 35)}, 0);
		else if(style == SB_DOTS_LIGHT)
			Capsule(track, height, tw, (GXColor){255, 255, 255, (u8)(hover ? 38 : 22)}, (GXColor){255, 255, 255, (u8)(hover ? 70 : 45)}, 0);
		else
			Capsule(track, height, tw, (GXColor){0, 0, 0, (u8)(hover ? 140 : 110)}, NONE, 2.0f);
		TexDone(track);
	}
	if(TexNew(dot, 8, 8))
	{
		Dot(dot, hover ? 2.8f : 2.2f, (GXColor){255, 255, 255, (u8)(hover ? 110 : 85)});
		TexDone(dot);
	}
	if(TexNew(thumb, 16, tl))
	{
		Capsule(thumb, tl, hover ? 11 : 7, (GXColor){255, 255, 255, (u8)(hover ? 245 : 215)}, NONE, 0);
		TexDone(thumb);
	}
}

// the pictures are made white (and black shadows): drawn in the theme's
// ink, the colour of its text. White on a dark theme as before; dark on a
// light one, where white bars and cursor vanished on the white rows (the
// Wii theme, user 25/11). `own`: as made (the red bar of the top)
static void DrawTex(SbTex *t, int x, int y, int alpha, bool own = false)
{
	if(!t->data || alpha <= 0)
		return;
	GXColor c = own ? (GXColor){255, 255, 255, 255} : look.text;
	c.a = (u8)alpha;
	Menu_DrawImgColor(x, y, t->w, t->h, t->data, 0, 1, 1, c, GX_TF_RGBA8);
}

void GuiScrollbar::Draw()
{
	if(!this->IsVisible()) // hidden (the player with the queue off): it was drawn anyway
		return;
	DrawShown(255);
}

void GuiScrollbar::DrawShown(int shown)
{
	if(!Needed() || shown <= 0)
		return;
	Make();
	int alpha = this->GetAlpha() * shown / 255;
	int left = this->GetLeft(), top = this->GetTop();
	int cx = left + width / 2;
	SbTex *track = (SbTex *)&tex[0], *thumb = (SbTex *)&tex[1], *dot = (SbTex *)&tex[2], *red = (SbTex *)&tex[3];
	int tt = ThumbTop(), tl = ThumbLen();

	if(madeStyle == SB_EQUALIZER || madeStyle == SB_EQUALIZER_TRACK)
	{
		// the unlit bars: pointed at, or always in the "with track" variant
		int unlit = madeStyle == SB_EQUALIZER_TRACK ? (hover ? 55 : 40) : (hover ? 45 : 0);
		DrawTex(track, cx - track->w / 2, top, alpha);
		bool redDone = false;
		for(int y = top + 2; y + SB_BAR_H <= top + height - 2; y += SB_BAR_H + 3)
		{
			bool lit = y >= tt && y + SB_BAR_H <= tt + tl;
			if(lit && !redDone)
			{
				DrawTex(red, cx - red->w / 2, y, alpha, true); // the top bar red, as the logo
				redDone = true;
			}
			else if(lit)
				DrawTex(dot, cx - dot->w / 2, y, alpha * 235 / 255);
			else if(unlit)
				DrawTex(dot, cx - dot->w / 2, y, alpha * unlit / 255);
		}
		return;
	}

	DrawTex(track, cx - track->w / 2, top, alpha);
	if(madeStyle != SB_GLASS && madeStyle != SB_GLASS_TRACK && madePages >= 2)
	{
		for(int i = 0; i < madePages; i++)
		{
			int cy = top + 9 + (height - 18) * i / (madePages - 1);
			DrawTex(dot, cx - dot->w / 2, cy - dot->h / 2, alpha);
		}
	}
	DrawTex(thumb, cx - thumb->w / 2, tt, alpha);
}
