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

/**
 * Constructor for the GuiImageData class.
 */
GuiImageData::GuiImageData(const u8 * i)
{
	data = NULL;
	width = 0;
	height = 0;
	format = GX_TF_RGBA8;

	if(i)
		LoadPNG(i);
}

GuiImageData::GuiImageData(const u8 * i, int s, u8 f)
{
	data = NULL;
	width = 0;
	height = 0;
	format = f;

	if(!i || s < 8)
		return;

	if (i[0] == 0xFF && i[1] == 0xD8)
		LoadJPEG(i, s);
	else if (i[0] == 0x89 && i[1] == 'P' && i[2] == 'N' && i[3] == 'G')
		LoadPNG(i, s);
}

GuiImageData::GuiImageData(const u8 * i, int s, u8 f, int maxSide)
{
	data = NULL;
	width = 0;
	height = 0;
	format = f;

	if(!i || s < 8)
		return;

	if (i[0] == 0xFF && i[1] == 0xD8)
		LoadJPEG(i, s, maxSide);
	else if (i[0] == 0x89 && i[1] == 'P' && i[2] == 'N' && i[3] == 'G')
		LoadPNG(i, s, maxSide);
}

/**
 * Destructor for the GuiImageData class.
 */
GuiImageData::~GuiImageData()
{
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
