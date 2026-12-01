/****************************************************************************
 * WiiMC
 * menu_songcover.cpp - the cover of the song that is playing
 *
 * The player hands over the picture found inside the music file once
 * (utils/embedded_pic.c). Several parts of the menu want to show it (the
 * artwork panel, the music player screen, the music bar), each with its own
 * size and at its own time, so the picture's bytes are kept here and every
 * part decodes its own copy. The bytes are forgotten when another file is
 * loaded. A radio has its picture from menu_radiocover.cpp (fix266).
 ***************************************************************************/
#include <gccore.h>
#include <string.h>
#include <stdio.h>
#include <ogc/machine/processor.h>

#include "libwiigui/gui.h"
#include "menu_internal.h"
#include "wiimc.h"
#include "utils/embedded_pic.h"
#include "utils/mem2_manager.h"
#include "player.h"

#define SONG_COVER_MAX_SIDE 256

static mutex_t coverMutex = LWP_MUTEX_NULL;
static u8 *coverData = NULL;
static int coverLen = 0;
static char coverFile[1024];
static u32 coverVersion = 1; // changes with every new cover (or its removal)

// the mutex is created the first time it is needed, by whichever thread
// gets here first
static void CoverLock()
{
	if(coverMutex == LWP_MUTEX_NULL)
	{
		u32 level;
		_CPU_ISR_Disable(level);
		if(coverMutex == LWP_MUTEX_NULL)
			LWP_MutexInit(&coverMutex, false);
		_CPU_ISR_Restore(level);
	}
	LWP_MutexLock(coverMutex);
}

static void CoverUnlock()
{
	LWP_MutexUnlock(coverMutex);
}

void SongCoverPoll()
{
	CoverLock();

	// another file was loaded: its cover (if any) is not this one
	if(coverData && strcmp(coverFile, loadedFile) != 0)
	{
		mem2_free(coverData, MEM2_OTHER);
		coverData = NULL;
		coverLen = 0;
		coverVersion++;
	}

	if(embedded_pic && Player_IsAudioOnly())
	{
		int len = 0;
		u8 *pic = EmbeddedPicTakeFor(loadedFile, &len);
		if(pic)
		{
			if(coverData)
				mem2_free(coverData, MEM2_OTHER);
			coverData = pic;
			coverLen = len;
			snprintf(coverFile, sizeof(coverFile), "%s", loadedFile);
			coverVersion++;
		}
	}

	// a radio: the cover of the song or the station's logo (fix266)
	{
		int len = 0;
		u8 *pic = RadioCoverTakeFor(loadedFile, &len);
		if(pic && coverData && len == coverLen && memcmp(pic, coverData, len) == 0 &&
			strcmp(coverFile, loadedFile) == 0)
		{
			// the same picture again (the station's logo after every song
			// without its own cover, ~3 s on a busy radio): nothing to make
			// or show again (user 21/11: "the right size once, not every time")
			mem2_free(pic, MEM2_OTHER);
			pic = NULL;
		}
		if(pic)
		{
			if(coverData)
				mem2_free(coverData, MEM2_OTHER);
			coverData = pic;
			coverLen = len;
			snprintf(coverFile, sizeof(coverFile), "%s", loadedFile);
			coverVersion++;
		}
	}

	CoverUnlock();
}

u32 SongCoverVersion()
{
	return coverVersion;
}

bool SongCoverAvailable()
{
	return coverData != NULL;
}

GuiImageData *SongCoverDecode()
{
	GuiImageData *img = NULL;

	CoverLock();
	if(coverData)
	{
		// shown at most 240 px (music player 232, music screensaver 240,
		// panel 256): decoded at 256 at most (fix277)
		img = new GuiImageData(coverData, coverLen, GX_TF_RGBA8, SONG_COVER_MAX_SIDE);
		if(!img->GetImage())
		{
			delete img;
			img = NULL;
		}
	}
	CoverUnlock();
	return img;
}
