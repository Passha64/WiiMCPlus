/****************************************************************************
 * WiiMC+ new look: the pictures of a theme on the SD (look_images.h)
 *
 * The theme's PNGs are read once, when the theme is chosen, and kept as
 * files (a few KB each); a GuiImageData decodes the one it needs. The
 * GuiImageData made from our pictures are listed (a few hundred at most)
 * so that a new theme reaches the ones already on the screen: same size,
 * decoded into the same buffer (GuiImageData::SetImage), the GuiImage
 * showing it sees the change.
 ***************************************************************************/

#include <gccore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "look_images.h"
#include "libwiigui/gui.h"
#include "look_image_table.h"

#define THEME_PNG_MAX (256 * 1024) // one picture of a theme, at most

static u8 *themeBuf[LOOK_IMAGE_COUNT];   // the theme's file for each of our pictures, or NULL
static int themeLen[LOOK_IMAGE_COUNT];

// the GuiImageData that follow the theme, and which picture of ours each is
#define FOLLOW_MAX 1024
static GuiImageData *followData[FOLLOW_MAX];
static short followIdx[FOLLOW_MAX];
static int followCount = 0;
static mutex_t followMutex = LWP_MUTEX_NULL;

static void Lock()
{
	if(followMutex == LWP_MUTEX_NULL)
		LWP_MutexInit(&followMutex, false);
	LWP_MutexLock(followMutex);
}

static int Index(const u8 *png)
{
	for(int i = 0; i < LOOK_IMAGE_COUNT; i++)
		if(lookImageTable[i].png == png)
			return i;
	return -1;
}

// width and height of a PNG (its IHDR), or false
static bool PngSize(const u8 *p, int len, int *w, int *h)
{
	if(len < 24 || p[0] != 0x89 || p[1] != 'P' || p[2] != 'N' || p[3] != 'G')
		return false;
	*w = (p[16] << 24) | (p[17] << 16) | (p[18] << 8) | p[19];
	*h = (p[20] << 24) | (p[21] << 16) | (p[22] << 8) | p[23];
	return true;
}

static bool anyFromTheme = false; // a theme gave pictures: going back to ours redraws them

void LookImagesUse(const char *folder)
{
	if(!folder && !anyFromTheme)
		return; // ours already
	anyFromTheme = folder != NULL;
	for(int i = 0; i < LOOK_IMAGE_COUNT; i++)
	{
		free(themeBuf[i]);
		themeBuf[i] = NULL;
		themeLen[i] = 0;
	}

	int found = 0, wrong = 0;
	u8 *buf = folder ? (u8 *)malloc(THEME_PNG_MAX + 1) : NULL; // one file at a time; kept at its size
	for(int i = 0; buf && i < LOOK_IMAGE_COUNT; i++)
	{
		// the logo has its own line in theme.xml (<images logo>): its file is
		// often logo.png, not one of these
		if(strncmp(lookImageTable[i].name, "logo", 4) == 0)
			continue;
		char path[1200];
		snprintf(path, sizeof(path), "%s/%s.png", folder, lookImageTable[i].name);
		FILE *f = fopen(path, "rb");
		if(!f)
			continue;
		int len = (int)fread(buf, 1, THEME_PNG_MAX + 1, f);
		fclose(f);
		int w = 0, h = 0;
		if(len <= 0 || len > THEME_PNG_MAX || !PngSize(buf, len, &w, &h))
		{
			printf("theme: %s.png: not a PNG up to 256 KB, ours is used\n", lookImageTable[i].name);
			wrong++;
			continue;
		}
		if(w != lookImageTable[i].w || h != lookImageTable[i].h)
		{
			printf("theme: %s.png is %dx%d, it must be %dx%d as ours: ours is used\n",
				lookImageTable[i].name, w, h, lookImageTable[i].w, lookImageTable[i].h);
			wrong++;
			continue;
		}
		themeBuf[i] = (u8 *)malloc(len);
		if(!themeBuf[i])
		{
			printf("theme: %s.png: no memory, ours is used\n", lookImageTable[i].name);
			wrong++;
			continue;
		}
		memcpy(themeBuf[i], buf, len);
		themeLen[i] = len;
		found++;
	}
	free(buf);
	if(folder)
		printf("theme: %d pictures of the theme%s\n", found, wrong ? " (some not used, see above)" : "");

	// the pictures already made: the theme's one or ours again
	Lock();
	for(int k = 0; k < followCount; k++)
	{
		int i = followIdx[k];
		GuiImageData *d = followData[k];
		if(d->GetWidth() != lookImageTable[i].w || d->GetHeight() != lookImageTable[i].h)
			continue; // resized after (ResizeTo): the screen that made it shows the new one next time
		if(themeBuf[i])
			d->SetImage(themeBuf[i], themeLen[i]);
		else
			d->SetImage(lookImageTable[i].png, lookImageTable[i].size);
	}
	LWP_MutexUnlock(followMutex);
}

bool LookImageOfTheme(const u8 *png, const u8 **buf, int *len)
{
	int i = Index(png);
	if(i < 0 || !themeBuf[i])
		return false;
	*buf = themeBuf[i];
	*len = themeLen[i];
	return true;
}

bool LookImageFollow(GuiImageData *d, const u8 *png)
{
	int i = Index(png);
	if(i < 0)
		return false;
	Lock();
	if(followCount < FOLLOW_MAX)
	{
		followData[followCount] = d;
		followIdx[followCount] = i;
		followCount++;
	}
	else
		printf("theme: more than %d pictures on the screens: one will not change with the theme\n", FOLLOW_MAX);
	LWP_MutexUnlock(followMutex);
	return true;
}

void LookImageForget(GuiImageData *d)
{
	Lock();
	for(int k = 0; k < followCount; k++)
		if(followData[k] == d)
		{
			followData[k] = followData[followCount - 1];
			followIdx[k] = followIdx[followCount - 1];
			followCount--;
			break;
		}
	LWP_MutexUnlock(followMutex);
}

/****************************************************************************
 * The background picture (<images background="..."> of theme.xml)
 ***************************************************************************/
#define BACKGROUND_MAX (1024 * 1024) // the file, at most
static GuiImageData *background = NULL, *retiredBackground = NULL;

void LookBackgroundUse(const char *path)
{
	delete retiredBackground;   // the one before the last: surely not drawn any more
	retiredBackground = background;
	background = NULL;
	if(!path)
		return;
	FILE *f = fopen(path, "rb");
	if(!f)
	{
		printf("theme: background %s: not found\n", path);
		return;
	}
	u8 *buf = (u8 *)malloc(BACKGROUND_MAX + 1);
	int len = buf ? (int)fread(buf, 1, BACKGROUND_MAX + 1, f) : 0;
	fclose(f);
	if(len > 0 && len <= BACKGROUND_MAX)
	{
		background = new GuiImageData(buf, len, GX_TF_RGBA8, 1024);
		if(!background->GetImage())
		{
			printf("theme: background %s: not a JPEG or PNG\n", path);
			delete background;
			background = NULL;
		}
		else
			printf("theme: background %s, %dx%d\n", path, background->GetWidth(), background->GetHeight());
	}
	else
		printf("theme: background %s: %s\n", path, len > BACKGROUND_MAX ? "more than 1 MB" : "not read");
	free(buf);
}

GuiImageData *LookBackground()
{
	return background;
}
