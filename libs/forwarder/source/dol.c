/****************************************************************************
 * WiiMC+ channel (forwarder)
 *
 * dol.c - checking and loading a .dol program
 * (loading code contributed by shagkur)
 ***************************************************************************/

#include <string.h>
#include <gccore.h>
#include <ogcsys.h>

#include "dol.h"

typedef struct _dolheader {
	u32 text_pos[7];
	u32 data_pos[11];
	u32 text_start[7];
	u32 data_start[11];
	u32 text_size[7];
	u32 data_size[11];
	u32 bss_start;
	u32 bss_size;
	u32 entry_point;
} dolheader;

extern u8 __forwarder_start[]; // start of this loader (linker script, see Makefile)

#define MEM1_LO 0x80000100
#define MEM1_HI 0x81800000

static bool SectionIsSafe(u32 pos, u32 start, u32 size, u32 len)
{
	if(!size)
		return true;
	if(pos > len || size > len - pos)
		return false; // section beyond the end of the file
	if(start < MEM1_LO || start + size > (u32)__forwarder_start || start + size < start)
		return false; // outside MEM1, or over this loader
	return true;
}

bool DolIsSafe(const u8 *dol, u32 len)
{
	if(len < sizeof(dolheader))
		return false;

	const dolheader *h = (const dolheader *)dol;
	int i;

	for(i = 0; i < 7; i++)
		if(!SectionIsSafe(h->text_pos[i], h->text_start[i], h->text_size[i], len))
			return false;
	for(i = 0; i < 11; i++)
		if(!SectionIsSafe(h->data_pos[i], h->data_start[i], h->data_size[i], len))
			return false;

	return h->entry_point >= MEM1_LO && h->entry_point < (u32)__forwarder_start;
}

u32 LoadDol(const u8 *dol, struct __argv *argv)
{
	const dolheader *h = (const dolheader *)dol;
	int i;

	for(i = 0; i < 7; i++)
	{
		if(!h->text_size[i])
			continue;
		memcpy((void *)h->text_start[i], dol + h->text_pos[i], h->text_size[i]);
		DCFlushRange((void *)h->text_start[i], h->text_size[i]);
		ICInvalidateRange((void *)h->text_start[i], h->text_size[i]);
	}

	for(i = 0; i < 11; i++)
	{
		if(!h->data_size[i])
			continue;
		memcpy((void *)h->data_start[i], dol + h->data_pos[i], h->data_size[i]);
		DCFlushRange((void *)h->data_start[i], h->data_size[i]);
	}

	if (argv && argv->argvMagic == ARGV_MAGIC)
	{
		void *new_argv = (void *)(h->entry_point + 8);
		memcpy(new_argv, argv, sizeof(*argv));
		DCFlushRange(new_argv, sizeof(*argv));
	}
	return h->entry_point;
}
