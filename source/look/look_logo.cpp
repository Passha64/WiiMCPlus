/****************************************************************************
 * WiiMC+ new look: the logo, ONE picture (look_logo.h)
 ***************************************************************************/

#include <gccore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "look_logo.h"
#include "video.h"
#include "look_logo_png.h"
#include "look_logo_wii_png.h"
#include "look_logo_mcplus_png.h"
#include "look.h" // look.text: WII of the built-in logo

#define LOGO_FILE_MAX (512 * 1024) // a logo is small; bigger: not read
#define LOGO_BUILTIN_TEXT 64       // tools/look/logo.py draws it at 64 px

static GuiImageData *builtIn = NULL;
// the built-in logo is drawn in its two parts: WII in the ink of the theme
// (white on white on the Wii theme without its own logo: only "MC+" was
// seen, user 25/11), MC and + as they are. Same size and place as builtIn
static GuiImageData *builtInWii = NULL, *builtInMcPlus = NULL;
static GuiImageData *fromTheme = NULL;
// the one replaced: kept until the next change, the GUI may be drawing it
static GuiImageData *retired = NULL;

static GuiImageData *Picture()
{
	if(fromTheme)
		return fromTheme;
	if(!builtIn)
		builtIn = new GuiImageData(look_logo_png);
	return builtIn;
}

bool LookLogoUse(const char *path)
{
	GuiImageData *next = NULL;
	if(path && path[0])
	{
		FILE *f = fopen(path, "rb");
		if(!f)
			printf("logo: %s: not found, the built-in one\n", path);
		else
		{
			u8 *buf = (u8 *)malloc(LOGO_FILE_MAX + 1);
			int len = buf ? (int)fread(buf, 1, LOGO_FILE_MAX + 1, f) : 0;
			fclose(f);
			if(len > 0 && len <= LOGO_FILE_MAX)
			{
				next = new GuiImageData(buf, len, GX_TF_RGBA8);
				if(!next->GetImage() || next->GetWidth() > 640 || next->GetHeight() > 480)
				{
					printf("logo: %s: not a PNG up to 640x480, the built-in one\n", path);
					delete next;
					next = NULL;
				}
			}
			else
				printf("logo: %s: %s, the built-in one\n", path, len <= 0 ? "empty" : "too big (more than 512 KB)");
			free(buf);
		}
	}
	if(next == fromTheme)
		return false; // both NULL: the built-in one, as already
	delete retired;
	retired = fromTheme;
	fromTheme = next;
	if(next)
		printf("logo: %s, %dx%d\n", path, next->GetWidth(), next->GetHeight());
	else
		printf("logo: the built-in one\n");
	return next != NULL;
}

GuiImageData *LookLogoThemePicture()
{
	return fromTheme;
}

LookLogo::LookLogo(int s)
{
	size = s;
	fitParent = false;
}

static int themeSize = 100; // LookLogoSize

void LookLogoSize(int percent)
{
	themeSize = percent < 50 ? 50 : (percent > 200 ? 200 : percent);
}

// the scale: the built-in one as the text it was; a theme's as tall as the
// built-in one (times LookLogoSize), at most as wide as 8 letters (never
// bigger than it is)
static float Scale(GuiImageData *p, int size)
{
	if(p != fromTheme)
		return (float)size / LOGO_BUILTIN_TEXT;
	if(!builtIn)
		builtIn = new GuiImageData(look_logo_png);
	float boxW = size * 8.0f * themeSize / 100, boxH = builtIn->GetHeight() * (float)size / LOGO_BUILTIN_TEXT * themeSize / 100;
	float s = boxW / p->GetWidth();
	if(boxH / p->GetHeight() < s)
		s = boxH / p->GetHeight();
	return s > 1 ? 1 : s;
}

int LookLogo::Width()
{
	GuiImageData *p = Picture();
	return (int)(p->GetWidth() * Scale(p, size) + 0.5f);
}

int LookLogo::Height()
{
	GuiImageData *p = Picture();
	return (int)(p->GetHeight() * Scale(p, size) + 0.5f);
}

void LookLogo::Draw()
{
	if(!this->IsVisible())
		return;
	GuiImageData *p = Picture();
	if(!p->GetImage())
		return;
	float s = Scale(p, size);
	int w = p->GetWidth(), h = p->GetHeight();
	int dw = (int)(w * s + 0.5f), dh = (int)(h * s + 0.5f);
	// as big as it is drawn: the button around it too (the pointer, and the
	// right end of the bar stays where it was)
	width = dw;
	height = dh;
	if(fitParent && parentElement && (parentElement->GetWidth() != dw || parentElement->GetHeight() < dh))
		parentElement->SetSize(dw, parentElement->GetHeight() < dh ? dh : parentElement->GetHeight());
	int left = this->GetLeft(), top = this->GetTop();
	// Menu_DrawImgColor scales around the middle of the picture
	f32 x = left - (w - dw) / 2.0f, y = top - (h - dh) / 2.0f;
	GXColor c = (GXColor){0xff, 0xff, 0xff, (u8)this->GetAlpha()};
	if(p == builtIn)
	{
		if(!builtInWii)
		{
			builtInWii = new GuiImageData(look_logo_wii_png);
			builtInMcPlus = new GuiImageData(look_logo_mcplus_png);
		}
		if(builtInWii->GetImage() && builtInMcPlus->GetImage())
		{
			GXColor ink = look.text;
			ink.a = c.a;
			Menu_DrawImgColor(x, y, w, h, builtInWii->GetImage(), 0, s, s, ink, GX_TF_RGBA8);
			Menu_DrawImgColor(x, y, w, h, builtInMcPlus->GetImage(), 0, s, s, c, GX_TF_RGBA8);
			return;
		}
	}
	Menu_DrawImgColor(x, y, w, h, p->GetImage(), 0, s, s, c, GX_TF_RGBA8);
}
