/****************************************************************************
 * libwiigui
 *
 * Tantric 2009-2012
 *
 * gui_image.cpp
 *
 * GUI class definitions
 ***************************************************************************/

#include "gui.h"
#include <stdio.h>
#include <ogc/lwp_watchdog.h> // gettime: Watch

static u64 timeprev;
static u64 now;

/**
 * Constructor for the GuiImage class.
 */
GuiImage::GuiImage()
{
	image = NULL;
	width = 0;
	height = 0;
	imageangle = 0;
	tile = -1;
	tileVertical = -1;
	stripe = 0;
	watchName = NULL; watchImg = NULL; watchW = watchH = watchX = watchY = watchSx = watchSy = -1;
	imgType = IMAGE_DATA;
	format = GX_TF_RGBA8;
	tint = (GXColor){0xff, 0xff, 0xff, 0xff};
	tintRole = -1;
}

GuiImage::GuiImage(GuiImageData * img)
{
	image = NULL;
	width = 0;
	height = 0;
	if(img)
	{
		image = img->GetImage();
		width = img->GetWidth();
		height = img->GetHeight();
		format = img->GetFormat();
	}
	imageangle = 0;
	tile = -1;
	tileVertical = -1;
	stripe = 0;
	watchName = NULL; watchImg = NULL; watchW = watchH = watchX = watchY = watchSx = watchSy = -1;
	tint = (GXColor){0xff, 0xff, 0xff, 0xff};
	tintRole = -1;
	imgType = IMAGE_DATA;
}

GuiImage::GuiImage(u8 * img, int w, int h)
{
	if(img) DCFlushRange(img, w*h*4);
	image = img;
	width = w;
	height = h;
	imageangle = 0;
	tile = -1;
	tileVertical = -1;
	stripe = 0;
	watchName = NULL; watchImg = NULL; watchW = watchH = watchX = watchY = watchSx = watchSy = -1;
	tint = (GXColor){0xff, 0xff, 0xff, 0xff};
	tintRole = -1;
	imgType = IMAGE_TEXTURE;
	format = GX_TF_RGBA8;
}

GuiImage::GuiImage(int w, int h, GXColor c)
{
	// the texture is made of 4x4 blocks (SetPixel): with a size that is not a
	// multiple of 4 the last blocks went past the end of the memory asked
	// for (fix198: a 62 px high bar wrote ~4 KB over the heap at startup,
	// black screen). Room for whole blocks; the width should still be a
	// multiple of 4, or the right edge shows coloured dots (fix187)
	int bw = (w + 3) & ~3, bh = (h + 3) & ~3;
	image = (u8 *)gui_memalign (32, bw * bh << 2);
	width = w;
	height = h;
	imageangle = 0;
	tile = -1;
	tileVertical = -1;
	stripe = 0;
	watchName = NULL; watchImg = NULL; watchW = watchH = watchX = watchY = watchSx = watchSy = -1;
	tint = (GXColor){0xff, 0xff, 0xff, 0xff};
	tintRole = -1;
	imgType = IMAGE_COLOR;
	format = GX_TF_RGBA8;

	if(!image)
		return;

	int x, y;

	for(y=0; y < h; ++y)
	{
		for(x=0; x < w; ++x)
		{
			this->SetPixel(x, y, c);
		}
	}
	int len = bw * bh << 2;
	if(len%32) len += (32-len%32);
	DCFlushRange(image, len);
}

/**
 * Destructor for the GuiImage class.
 */
GuiImage::~GuiImage()
{
	if(imgType == IMAGE_COLOR && image)
		gui_free(image);
}

// overloaded new operator
void *GuiImage::operator new(size_t size)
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
void GuiImage::operator delete(void *p)
{
	gui_free(p);
}

// overloaded new operator for arrays
void *GuiImage::operator new[](size_t size)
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
void GuiImage::operator delete[](void *p)
{
	gui_free(p);
}

u8 * GuiImage::GetImage()
{
	return image;
}

void GuiImage::SetImage(GuiImageData * img)
{
	image = NULL;
	width = 0;
	height = 0;
	if(img)
	{
		image = img->GetImage();
		width = img->GetWidth();
		height = img->GetHeight();
		format = img->GetFormat();
	}
	imgType = IMAGE_DATA;
}

void GuiImage::SetImage(u8 * img, int w, int h)
{
	image = NULL;
	width = 0;
	height = 0;
	if(img)
	{
		DCFlushRange(img, w*h*4);
		image = img;
		width = w;
		height = h;
		imgType = IMAGE_TEXTURE;
		format = GX_TF_RGBA8;
	}
}

void GuiImage::SetAngle(float a)
{
	imageangle = a;
}

void GuiImage::SetTile(int t)
{
	tile = t;
}

void GuiImage::SetTileVertical(int t)
{
	tileVertical = t;
}

GXColor GuiImage::GetPixel(int x, int y)
{
	if(!image || this->GetWidth() <= 0 || x < 0 || y < 0)
		return (GXColor){0, 0, 0, 0};

	u32 offset = (((y >> 2)<<4)*this->GetWidth()) + ((x >> 2)<<6) + (((y%4 << 2) + x%4 ) << 1);
	GXColor color;
	color.a = *(image+offset);
	color.r = *(image+offset+1);
	color.g = *(image+offset+32);
	color.b = *(image+offset+33);
	return color;
}

void GuiImage::SetPixel(int x, int y, GXColor color)
{
	if(!image || this->GetWidth() <= 0 || x < 0 || y < 0)
		return;

	u32 offset = (((y >> 2)<<4)*this->GetWidth()) + ((x >> 2)<<6) + (((y%4 << 2) + x%4 ) << 1);
	*(image+offset) = color.a;
	*(image+offset+1) = color.r;
	*(image+offset+32) = color.g;
	*(image+offset+33) = color.b;
}

void GuiImage::SetStripe(int s)
{
	stripe = s;
}

void GuiImage::ColorStripe(int shift)
{
	GXColor color;
	int x, y=0;
	int alt = 0;
	
	int thisHeight =  this->GetHeight();
	int thisWidth =  this->GetWidth();

	for(; y < thisHeight; ++y)
	{
		if(y % 3 == 0)
			alt ^= 1;

		if(alt)
		{
			for(x=0; x < thisWidth; ++x)
			{
				color = GetPixel(x, y);

				if(color.r < 255-shift)
					color.r += shift;
				else
					color.r = 255;
				if(color.g < 255-shift)
					color.g += shift;
				else
					color.g = 255;
				if(color.b < 255-shift)
					color.b += shift;
				else
					color.b = 255;

				color.a = 255;
				SetPixel(x, y, color);
			}
		}
		else
		{
			for(x=0; x < thisWidth; ++x)
			{
				color = GetPixel(x, y);

				if(color.r > shift)
					color.r -= shift;
				else
					color.r = 0;
				if(color.g > shift)
					color.g -= shift;
				else
					color.g = 0;
				if(color.b > shift)
					color.b -= shift;
				else
					color.b = 0;

				color.a = 255;
				SetPixel(x, y, color);
			}
		}
	}
}

/**
 * Draw the button on screen
 */
// the tint as drawn: its theme colour now, with the alpha of the picture
static inline GXColor TintNow(GXColor tint, int role, int alpha)
{
	GXColor t = LookColor(role, tint);
	t.a = (u8)(alpha * tint.a / 255);
	return t;
}

void GuiImage::Draw()
{
	if(!image || width == 0 || height == 0 || !this->IsVisible() || tile == 0)
		return;

	float currScaleX = this->GetScaleX();
	float currScaleY = this->GetScaleY();
	int currLeft = this->GetLeft();
	int currTop = this->GetTop();
	int alpha = this->GetAlpha();

	if(watchName)
	{
		int sx = (int)(currScaleX * 100 + 0.5f), sy = (int)(currScaleY * 100 + 0.5f);
		if(image != watchImg || width != watchW || height != watchH || currLeft != watchX ||
			currTop != watchY || sx != watchSx || sy != watchSy)
		{
			// the time in ms, to match a video of the TV
			printf("img %s: %p %dx%d at %d,%d scale %d,%d%% alpha %d tile %d (%u ms)\n", watchName,
				image, width, height, currLeft, currTop, sx, sy, alpha, tile,
				(unsigned)ticks_to_millisecs(gettime()));
			fflush(stdout); // the GUI thread keeps its own buffer
			watchImg = image; watchW = width; watchH = height; watchX = currLeft;
			watchY = currTop; watchSx = sx; watchSy = sy;
		}
	}

	if(tile >= 0)
	{
		for(int i=0; i<tile; ++i)
		{
			Menu_DrawImgColor(currLeft+width*i, currTop, width, height, image, imageangle, currScaleX, currScaleY, TintNow(tint, tintRole, alpha), format);
		}
	}
	else if(tileVertical >= 0)
	{
		for(int i=0; i<tileVertical; ++i)
		{
			Menu_DrawImgColor(currLeft, currTop+height*i, width, height, image, imageangle, currScaleX, currScaleY, TintNow(tint, tintRole, alpha), format);
		}
	}
	else
	{
		Menu_DrawImgColor(currLeft, currTop, width, height, image, imageangle, currScaleX, currScaleY, TintNow(tint, tintRole, alpha), format);
	}

	if(stripe > 0)
	{
		int thisHeight = this->GetHeight();
		int thisWidth = this->GetWidth();
		for(int y=0; y < thisHeight; y+=6)
			Menu_DrawRectangle(currLeft,currTop+y,thisWidth,3,(GXColor){0, 0, 0, stripe},1);
	}
	this->UpdateEffects();

	if(effects & EFFECT_ROTATE)
	{
		if(effectAmount == 0)
		{
			effects = 0;
			imageangle = 0;
			return;
		}

		now = gettime();

		if(diff_usec(timeprev, now) > (u32)(effectAmount*1000))
		{
			timeprev = now;

			imageangle+=45.0f;
			if(imageangle >= 360.0f)
				imageangle = 0;
		}
	}
}
