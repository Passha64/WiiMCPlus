/****************************************************************************
 * libwiigui
 *
 * Tantric 2009-2012
 *
 * gui_imagedata.cpp
 *
 * GUI class definitions
 ***************************************************************************/

#include "external/pngu.h"
#include "external/jmemsrc.h"
#include "gui.h"
#include "look/look_images.h"
#include <stdio.h>

/**
 * Constructor for the GuiImageData class.
 */
// one of our pictures (look_*.png) is replaced by the theme's one, if the
// theme of the SD has it, and follows the theme from then on (look_images.h)
void GuiImageData::FromBuiltIn(const u8 *i, int s)
{
	const u8 *tb; int tl;
	if(LookImageOfTheme(i, &tb, &tl))
		LoadPNG(tb, tl);
	if(!data)
		LoadPNG(i, s);
	followsTheme = LookImageFollow(this, i);
}

GuiImageData::GuiImageData(const u8 * i)
{
	data = NULL;
	width = 0;
	height = 0;
	format = GX_TF_RGBA8;
	followsTheme = false;

	if(i)
		FromBuiltIn(i, 0);
}

GuiImageData::GuiImageData(const u8 * i, int s, u8 f)
{
	data = NULL;
	width = 0;
	height = 0;
	format = f;
	followsTheme = false;

	if(!i || s < 8)
		return;
	if(f == GX_TF_RGBA8 && i[0] == 0x89)
	{
		FromBuiltIn(i, s); // ours: the theme's one if it has it; another picture: as before
		if(data)
			return;
	}

	if (i[0] == 0xFF && i[1] == 0xD8)
		LoadJPEG(i, s);
	else if (i[0] == 0x89 && i[1] == 'P' && i[2] == 'N' && i[3] == 'G')
		LoadPNG(i, s);
	if(!data)
		printf("img: a picture of %d bytes not decoded (no memory or bad data)\n", s); // the flashes (21/11)
}

GuiImageData::GuiImageData(const u8 * i, int s, u8 f, int maxSide)
{
	data = NULL;
	width = 0;
	height = 0;
	format = f;
	followsTheme = false;

	if(!i || s < 8)
		return;

	if (i[0] == 0xFF && i[1] == 0xD8)
		LoadJPEG(i, s, maxSide);
	else if (i[0] == 0x89 && i[1] == 'P' && i[2] == 'N' && i[3] == 'G')
		LoadPNG(i, s, maxSide);
	if(!data)
		printf("img: a picture of %d bytes not decoded (no memory or bad data)\n", s); // the flashes (21/11)
}

/**
 * Destructor for the GuiImageData class.
 */
GuiImageData::~GuiImageData()
{
	if(followsTheme)
		LookImageForget(this);
	if(data)
	{
		gui_free(data);
		data = NULL;
	}
}

// overloaded new operator
void *GuiImageData::operator new(size_t size)
{
	void *p = gui_malloc(size);

	if (!p)
	{
		bad_alloc ba;
		throw ba;
	}
	return p;
}

// overloaded delete operator
void GuiImageData::operator delete(void *p)
{
	gui_free(p);
}

// overloaded new operator for arrays
void *GuiImageData::operator new[](size_t size)
{
	void *p = gui_malloc(size);

	if (!p)
	{
		bad_alloc ba;
		throw ba;
	}
	return p;
}

// overloaded delete operator for arrays
void GuiImageData::operator delete[](void *p)
{
	gui_free(p);
}

void GuiImageData::SetData(u8 * i)
{
	data = i;
}

void GuiImageData::SetImage(const u8 * i, int s)
{
	if(!i)
		return;

	// decoded into a new buffer first (fix267): the decoders wrote into the
	// old one whatever its size
	u8 *old = data;
	int oldW = width, oldH = height;
	data = NULL;
	width = 0;
	height = 0;

	if (i[0] == 0xFF && i[1] == 0xD8)
		LoadJPEG(i, s);
	else if (i[0] == 0x89 && i[1] == 'P' && i[2] == 'N' && i[3] == 'G')
		LoadPNG(i, s);

	if(!data) // not decoded: the old picture stays
	{
		data = old;
		width = oldW;
		height = oldH;
		return;
	}
	if(old && width == oldW && height == oldH)
	{
		// same size: into the old buffer, which a GuiImage may be showing
		memcpy(old, data, width * height * 4);
		DCFlushRange(old, width * height * 4);
		gui_free(data);
		data = old;
	}
	else if(old)
		gui_free(old);
}

void GuiImageData::LoadPNG(const u8 *i, int s, int maxSide)
{
	data = DecodePNGMax(i, s, maxSide, &width, &height, data);
}

void GuiImageData::LoadJPEG(const u8 *i, int s, int maxSide)
{
	data = DecodeJPEGMax(i, s, maxSide, &width, &height, data);
}

u8 * GuiImageData::GetImage()
{
	return data;
}

int GuiImageData::GetWidth()
{
	return width;
}

int GuiImageData::GetHeight()
{
	return height;
}

u8 GuiImageData::GetFormat()
{
	return format;
}

// a pixel of an RGBA8 texture (4x4 tiles: 32 bytes A,R then 32 bytes G,B);
// w4 = the width rounded up to 4
static inline void TexGet(const u8 *t, int w4, int x, int y, int *rgba)
{
	int block = ((y >> 2) * (w4 >> 2) + (x >> 2)) * 64;
	int i = ((y & 3) * 4 + (x & 3)) * 2;
	rgba[3] += t[block + i];
	rgba[0] += t[block + i + 1];
	rgba[1] += t[block + 32 + i];
	rgba[2] += t[block + 32 + i + 1];
}

static inline void TexSet(u8 *t, int w4, int x, int y, const int *rgba)
{
	int block = ((y >> 2) * (w4 >> 2) + (x >> 2)) * 64;
	int i = ((y & 3) * 4 + (x & 3)) * 2;
	t[block + i] = rgba[3];
	t[block + i + 1] = rgba[0];
	t[block + 32 + i] = rgba[1];
	t[block + 32 + i + 1] = rgba[2];
}

bool GuiImageData::ResizeTo(int w, int h)
{
	if(!data || format != GX_TF_RGBA8 || w <= 0 || h <= 0 || (w & 3) || (h & 3) || width <= 0 || height <= 0)
		return false;
	if(w == width && h == height)
		return true;
	u8 *out = (u8 *)gui_malloc(w * h * 4);
	if(!out)
	{
		printf("img: no memory to make a picture %dx%d\n", w, h);
		return false;
	}
	int sw4 = (width + 3) & ~3;
	// each new pixel: the average of the old ones under it (smaller), or the
	// nearest one (bigger)
	for(int y = 0; y < h; y++)
	{
		int y0 = y * height / h, y1 = (y + 1) * height / h;
		if(y1 <= y0) y1 = y0 + 1;
		for(int x = 0; x < w; x++)
		{
			int x0 = x * width / w, x1 = (x + 1) * width / w;
			if(x1 <= x0) x1 = x0 + 1;
			int sum[4] = { 0, 0, 0, 0 }, n = 0;
			for(int sy = y0; sy < y1; sy++)
				for(int sx = x0; sx < x1; sx++, n++)
					TexGet(data, sw4, sx, sy, sum);
			for(int k = 0; k < 4; k++)
				sum[k] /= n;
			TexSet(out, w, x, y, sum);
		}
	}
	DCFlushRange(out, w * h * 4);
	gui_free(data);
	data = out;
	width = w;
	height = h;
	return true;
}
