/****************************************************************************
 * WiiMC+ channel (forwarder)
 * Tantric 2009-2010, WiiMC+ 2026
 *
 * Finds apps/wiimcplus/boot.dol on SD or USB and starts it.
 *
 * Order matters (see docs/FORWARDER.md): IOS is reloaded first (a reload
 * may use MEM2, where the file is kept), then the file is read into MEM2,
 * everything else is finished, and the copy of WiiMC to its place is the
 * very last thing before the jump. The 2013
 * channel copied WiiMC first and then faded out, reloaded IOS and shut
 * down, leaving the power/reset request (STM event hook) of its own
 * libogc registered in IOS: when WiiMC released it at start-up, IOS wrote
 * the answer (4 zero bytes) into the old channel's buffer, by then inside
 * WiiMC (fix233). Here the hook is released by SYS_ResetSystem(SYS_SHUTDOWN)
 * while the channel's buffers are still its own.
 ***************************************************************************/

#include <malloc.h>
#include <stdlib.h>
#include <stdarg.h>
#include <errno.h>
#include <fat.h>
#include <string.h>
#include <ogc/machine/processor.h>
#include <sys/iosupport.h>

#include "pngu.h"
#include "dol.h"

extern void __exception_closeall();
typedef void (*entrypoint) (void);

extern const u8		background_png[];
extern const u32	background_png_size;
extern const u8		background_wide_png[];
extern const u32	background_wide_png_size;

void InitVideo();
void StopGX();
void Menu_Render();
void ShowText(const char *text, int seconds);
void Menu_DrawImg(f32 xpos, f32 ypos, u16 width, u16 height, u8 data[], f32 degrees, f32 scaleX, f32 scaleY, u8 alphaF );

#define WIIMC_IOS 58

static ssize_t __out_write(struct _reent *r, void *fd, const char *ptr, size_t len)
{
	return -1;
}

static const devoptab_t phony_out =
{ "stdout",0,NULL,NULL,__out_write,
  NULL,NULL,NULL,NULL,NULL,NULL,NULL,NULL, NULL,0,NULL,NULL,NULL,NULL,NULL };

static u8 *bg = NULL;
static int bgWidth, bgHeight;

static void Fade(int from, int to, int step)
{
	for(int a = from; step > 0 ? a <= to : a >= to; a += step)
	{
		Menu_DrawImg(0, 0, bgWidth, bgHeight, bg, 0, 1, 1, a);
		Menu_Render();
	}
}

// what the channel did, shown on the screen if it cannot start WiiMC
static char trace[2048];

static void Step(const char *fmt, ...)
{
	size_t used = strlen(trace);
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(trace + used, sizeof(trace) - used, fmt, ap);
	va_end(ap);
	used = strlen(trace);
	if(used < sizeof(trace) - 1)
		strcat(trace, "\n");
}

// back to the Wii Menu (WiiMC not found, or not a valid program), after
// showing on the screen what happened
static void GiveUp()
{
	Step("WiiMC not started: back to the Wii Menu in 30 s");
	ShowText(trace, 30);
	SYS_ResetSystem(SYS_RETURNTOMENU, 0, 0);
}

// finds apps/wiimcplus/boot.dol and opens it, with libogc2's own mounting
// (libdvm: FAT and exFAT, sd:/ and usb:/). The partition code of the 2013
// channel (also NTFS and ext) is gone: with libogc2 every file read gave
// "I/O error" (fix237-239), and without it the program fits in the place of
// the old one inside Tantric's installer (fix242).
static FILE *FindWiiMC(char *path, size_t size)
{
	if(fatInitDefault())
	{
		const char *paths[] = { "sd:/apps/wiimcplus/boot.dol", "usb:/apps/wiimcplus/boot.dol" };
		for(int k = 0; k < 2; k++)
		{
			FILE *fp = fopen(paths[k], "rb");
			Step("%s: %s", paths[k], fp ? "found" : strerror(errno));
			if(fp)
			{
				snprintf(path, size, "%s", paths[k]);
				return fp;
			}
		}
		fatDeinit();
	}
	else
		Step("SD/USB (FAT, exFAT): nothing mounted");

	return NULL;
}

// simple sum of the file, to check it is still intact in MEM2 before the copy
static u32 Checksum(const u8 *p, u32 len)
{
	u32 sum = 0;
	for(u32 i = 0; i < len; i++)
		sum = (sum << 1 | sum >> 31) ^ p[i];
	return sum;
}

int main(int argc, char **argv)
{
	devoptab_list[STD_OUT] = &phony_out; // to keep libntfs happy
	devoptab_list[STD_ERR] = &phony_out;

	InitVideo();

	if (CONF_GetAspectRatio() == CONF_ASPECT_16_9)
		bg = DecodePNG(background_wide_png, &bgWidth, &bgHeight);
	else
		bg = DecodePNG(background_png, &bgWidth, &bgHeight);

	Fade(0, 255, 15);

	// 1. the IOS for WiiMC. The Wii Menu starts the channel with a fresh
	// IOS 58 (from the TMD) and, thanks to the TMD's access rights, with the
	// Hollywood registers open to the program (AHBPROT off): WiiMC needs them
	// for the screen dimming of the screensaver (HW_VIDIM) and the DVD drive.
	// A reload of the IOS closes them again (fix247), so it is done only if
	// the IOS is not 58 already. First, because a reload may use MEM2, where
	// the file will be kept
	Step("WiiMC+ channel: IOS %d, Hollywood registers %s", IOS_GetVersion(),
		read32(0xCD800064) == 0xFFFFFFFF ? "open" : "closed");
	if(IOS_GetVersion() != WIIMC_IOS)
	{
		int r = IOS_ReloadIOS(WIIMC_IOS);
		Step("IOS_ReloadIOS(%d) = %d, now IOS %d", WIIMC_IOS, r, IOS_GetVersion());
	}

	// 2. read the whole file into MEM2, away from where WiiMC will go
	char path[256] = { 0 };
	FILE *fp = FindWiiMC(path, sizeof(path));

	if(!fp)
		GiveUp();

	fseek(fp, 0, SEEK_END);
	u32 len = ftell(fp);
	fseek(fp, 0, SEEK_SET);

	u8 *dol = (u8 *)(((u32)SYS_GetArena2Lo() + 31) & ~31);
	SYS_SetArena2Lo(dol + len + 32);
	u32 got = fread(dol, 1, len, fp);
	fclose(fp);

	bool safe = (got == len) && DolIsSafe(dol, len);
	u32 sum = Checksum(dol, len);
	// (fix274: the canale_log.txt written at every start for the tests is
	// gone; the same line is on the screen when the channel cannot start)

	fatDeinit();
	USB_Deinitialize();

	Step("%s: %u bytes, read %u, %s", path, len, got, safe ? "valid" : "NOT VALID");
	if(!safe)
		GiveUp();

	// argv for WiiMC: kept in MEM2 next to the file, WiiMC reads it at start.
	// argv[1] "channel=WMCP" tells WiiMC it was started by this channel and
	// not by the 2013 one, which damages it (fix257, docs/FORWARDER.md)
	static const char channelArg[] = "channel=WMCP";
	u32 pathLen = strlen(path) + 1;
	struct __argv args;
	memset(&args, 0, sizeof(args));
	args.argvMagic = ARGV_MAGIC;
	args.length = pathLen + sizeof(channelArg) + 1;
	args.commandLine = (char *)(((u32)dol + len + 31) & ~31);
	SYS_SetArena2Lo(args.commandLine + args.length + 32);
	strcpy(args.commandLine, path);
	strcpy(args.commandLine + pathLen, channelArg);
	args.commandLine[args.length - 1] = '\0';
	DCFlushRange(args.commandLine, args.length);
	args.argc = 2;
	args.argv = &args.commandLine;
	args.endARGV = args.argv + 1;

	// 3. finish everything else: picture, subsystems
	Fade(255, 0, -15);
	StopGX();
	VIDEO_WaitVSync();
	VIDEO_WaitVSync();

	if(Checksum(dol, len) != sum)
	{
		// the copy in MEM2 changed: not started, the reason is on the screen
		Step("the file changed in memory before the copy");
		GiveUp();
	}

	u32 level;
	SYS_ResetSystem(SYS_SHUTDOWN, 0, 0); // also releases the power/reset request (STM)
	_CPU_ISR_Disable(level);
	__exception_closeall();

	// 4. last: copy WiiMC to its place and jump
	entrypoint start = (entrypoint)LoadDol(dol, &args);
	start();

	_CPU_ISR_Restore(level);
	return 0;
}
