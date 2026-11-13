/****************************************************************************
 * embedded_pic.c - cover art found inside a music file, handed from the
 * player (MPlayer thread) to the menu (cover thread)
 *
 * Before, both threads used a global pointer: the menu freed it without
 * clearing it and a new song could write into the buffer the menu was
 * decoding or had just freed. Now the pointer is swapped with interrupts off
 * (single core: no thread switch) and only one side owns a buffer at a time.
 ***************************************************************************/
#include <gccore.h>
#include <string.h>
#include <ogc/machine/processor.h>

#include "embedded_pic.h"
#include "mem2_manager.h"

volatile int embedded_pic = 0;
static u8 *pic = NULL;
static int pic_len = 0;
static char pic_file[1024]; // the file being played when the picture came

extern char loadedFile[]; // wiimc.cpp

u8 *EmbeddedPicAlloc(int len)
{
	u8 *buf;
	if(len <= 0 || len > EMBEDDED_PIC_MAX)
		return NULL;
	// decoders may read a little past the end: keep some zeroes after it
	buf = (u8 *)mem2_memalign(32, len + 64, MEM2_OTHER);
	if(buf)
		memset(buf + len, 0, 64);
	return buf;
}

void EmbeddedPicGive(u8 *buf, int len)
{
	u8 *old;
	u32 level;

	if(!buf)
		return;
	if(len <= 0) {
		mem2_free(buf, MEM2_OTHER);
		return;
	}

	_CPU_ISR_Disable(level);
	old = pic;
	pic = buf;
	pic_len = len;
	strncpy(pic_file, loadedFile, sizeof(pic_file) - 1);
	pic_file[sizeof(pic_file) - 1] = 0;
	embedded_pic = 1;
	_CPU_ISR_Restore(level);

	if(old)
		mem2_free(old, MEM2_OTHER);
}

void EmbeddedPicSet(const u8 *data, int len)
{
	u8 *buf;
	if(!data || len <= 0)
		return;
	if(len > EMBEDDED_PIC_MAX)
		len = EMBEDDED_PIC_MAX;
	buf = EmbeddedPicAlloc(len);
	if(!buf)
		return;
	memcpy(buf, data, len);
	EmbeddedPicGive(buf, len);
}

u8 *EmbeddedPicTake(int *len)
{
	u8 *p;
	u32 level;

	_CPU_ISR_Disable(level);
	p = pic;
	if(len)
		*len = pic_len;
	pic = NULL;
	pic_len = 0;
	embedded_pic = 0;
	_CPU_ISR_Restore(level);
	return p;
}

u8 *EmbeddedPicTakeFor(const char *file, int *len)
{
	u8 *p;
	u32 level;
	int same;

	_CPU_ISR_Disable(level);
	p = pic;
	same = (strcmp(pic_file, file) == 0);
	if(len)
		*len = same ? pic_len : 0;
	pic = NULL;
	pic_len = 0;
	embedded_pic = 0;
	_CPU_ISR_Restore(level);

	if(p && !same) {
		mem2_free(p, MEM2_OTHER); // left over from an earlier file (a video, say)
		p = NULL;
	}
	return p;
}

void EmbeddedPicDrop(void)
{
	u8 *p = EmbeddedPicTake(NULL);
	if(p)
		mem2_free(p, MEM2_OTHER);
}
