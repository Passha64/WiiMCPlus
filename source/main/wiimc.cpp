/****************************************************************************
 * WiiMC
 * Tantric 2009-2012
 *
 * wiimc.cpp
 ***************************************************************************/

#include <gccore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ogcsys.h>
#include <unistd.h>
#include <dirent.h>
#include <wiiuse/wpad.h>
#include <sys/iosupport.h>
#include <di/di.h>
#include <fat.h>
#include <sdcard/wiisd_io.h>
#include <time.h>

#include "external/FreeTypeGX.h"
#include "utils/mem2_manager.h"
#include "video.h"
#include "look/look.h"
#include "networkop.h"
#include "menu.h"
#include "libwiigui/gui.h"
#include "input.h"
#include "filelist.h"
#include "fileop.h"
#include "player_internal.h"
#include "filebrowser.h"
#include "bootlog.h"
#include "testmode.h"
#include "wiimc.h"
#include "settings.h"
#include "playback.h"
#include "player_state.h"

#include "mplayer/osdep/gx_supp.h" // GX_AllocTextureMemory
#include "threads.h" // ThreadStart, ThreadJoin (docs/THREADS.md)
#include "appfiles.h" // AppFilePath: the files in the app folder

bool want3DS = false;
bool isReload = false;
u8 iosVal = 58;

extern "C" {
extern void __exception_setreload(int t);
}

bool ExitRequested = false;
bool ShutdownRequested = false;
int subtitleFontFound = 0;
char appPath[1024] = { 0 };
char loadedFile[1024] = { 0 };
char loadedDevice[16] = { 0 };
char loadedFileDisplay[128] = { 0 };
bool AutobootExit = false;
bool isDynamic = false;

#define EXIT_STACKSIZE (8*1024)
static lwp_t ethread = LWP_THREAD_NULL;
static u8 exitstack[EXIT_STACKSIZE] ATTRIBUTE_ALIGN (32);

static void SaveLogToSD();

/****************************************************************************
 * Shutdown / Reboot / Exit
 ***************************************************************************/

static u64 sleepStart = 0;

void SetSleepTimer()
{
	if(WiiSettings.sleepTimer == 0)
		sleepStart = 0;
	else
		sleepStart = gettime();
}

void ResetSleepTimer()
{
	sleepStart = 0;
}

void CheckSleepTimer()
{
	if(WiiSettings.sleepTimer == 0 || sleepStart == 0)
		return;

	if(diff_sec(sleepStart, gettime()) > (u32)(WiiSettings.sleepTimer*60))
	{
		ExitRequested = true;
		ShutdownRequested = true;
		controlledbygui = CONTROL_STOP;
	}
}

/****************************************************************************
 * ExitLog (diagnostics)
 * Appends a timestamped step to exit_log.txt in the app folder, so we can see
 * how far the exit gets. Only works while the app device is mounted.
 ***************************************************************************/
static bool exitLogUnmounted = false;
static u64 exitLogStart = 0;

extern "C" void ExitLog(const char *step)
{
	char path[1100];
	FILE *f;

	// diagnostics only: build with -DWIIMC_EXIT_LOG to enable it, so normally
	// nothing is written to the SD while exiting
#ifndef WIIMC_EXIT_LOG
	return;
#endif
	if(exitLogUnmounted || !AppFolderKnown())
		return;
	if(exitLogStart == 0)
		exitLogStart = gettime();

	AppFilePath(APPFILE_EXIT_LOG, path, sizeof(path));
	f = fopen(path, "a");
	if(!f)
		return;
	fprintf(f, "%6u ms  %s\n", (unsigned)ticks_to_millisecs(diff_ticks(exitLogStart, gettime())), step);
	fclose(f);
}

void *exitthread(void *arg)
{
	sleep(6);
	ExitLog("WATCHDOG: the normal exit took more than 6 s, forcing it");
	exitLogUnmounted = true; // the main thread may be unmounting: stop writing
	StopGX();
	AUDIO_StopDMA();
	AUDIO_RegisterDMACallback(NULL);

	SaveLogToSD();

	if(ShutdownRequested || WiiSettings.exitAction == EXIT_POWEROFF)
		SYS_ResetSystem(SYS_POWEROFF, 0, 0);
	else if(WiiSettings.exitAction == EXIT_WIIMENU)
		SYS_ResetSystem(SYS_RETURNTOMENU, 0, 0);

	exit(0);
	return NULL;
}

void ActivateExitThread()
{
	if(ethread == LWP_THREAD_NULL)
		// high priority: at 40 it could be starved by the player/cache threads
		ThreadStart(&ethread, "exitthread", exitthread, NULL, exitstack, EXIT_STACKSIZE, 100);
}

static void ShutdownCB()
{
	// the Wii Remote's power button held down: WiiMC closes (as it always did)
	static bool said = false; // the callback comes many times while held
	if(!said)
		printf("power button of the remote: exit\n");
	said = true;
	ExitRequested = true;
	//ShutdownRequested = true; // Power button is more responsive when a crash occurs
	ActivateExitThread();
}

// the power button of the Wii Remote (fix188): closes WiiMC, or with the
// setting "Remote Power Button" only turns off the remote (UpdatePads does it:
// this runs in the Bluetooth callback). The power button of the console
// still closes WiiMC (ShutdownCB)
static void RemotePowerCB(s32 chan)
{
	if(WiiSettings.remotePower == REMOTE_POWER_REMOTE)
	{
		remotePowerOff = true;
		return;
	}
	ShutdownCB();
}

static void ResetCB()
{
	ExitRequested = true;
	ActivateExitThread();
}

/****************************************************************************
 * USB Gecko Debugging
 ***************************************************************************/

static bool gecko = false;
static mutex_t gecko_mutex = 0;

#define GECKO_BUFFER_SIZE (32*1024) // two of them: the last 32-64 KB of messages

static char *gecko_buf[2] = { NULL, NULL };
static char *gecko_buf_ptr = NULL;
static int gecko_buf_size = 0;
static bool logLineStart = true; // the next character starts a line: the time goes before it

/****************************************************************************
 * SaveDebugLog
 * Writes the last messages of WiiMC/MPlayer (kept in memory when the debug
 * setting is on) to wiimc_error_log.txt in the app folder, overwriting it.
 ***************************************************************************/
extern "C" int WiiDebugLevel(void)
{
	return WiiSettings.debug;
}

extern "C" void SaveDebugLog(const char *reason, const char *file)
{
	char path[1100];
	FILE *fp;
	char *older;

	HeapLogBadFrees(); // refused free() calls: also into this log (fix148)

	if(WiiSettings.debug < 1 || !AppFolderKnown() || !gecko_buf_ptr)
		return;

	AppErrorLogPath(0, path, sizeof(path));
	// append (one error after the other); when it gets big it is not
	// overwritten any more but kept with another name (fix298): the last 3
	// full logs stay as wiimc_error_log_1.txt (the newest) to _3.txt
	{
		struct stat st;
		if(stat(path, &st) == 0 && st.st_size > 512*1024)
		{
			char from[1100], to[1100];
			int i;
			AppErrorLogPath(3, to, sizeof(to));
			remove(to);
			for(i = 2; i >= 1; i--)
			{
				AppErrorLogPath(i, from, sizeof(from));
				AppErrorLogPath(i + 1, to, sizeof(to));
				rename(from, to); // fails quietly if there is none
			}
			AppErrorLogPath(1, to, sizeof(to));
			if(rename(path, to) != 0)
				remove(path); // could not keep it: start again, as before
		}
		fp = fopen(path, "ab");
	}
	if(!fp)
		return;

	LWP_MutexLock(gecko_mutex);
	older = (gecko_buf_ptr == gecko_buf[0]) ? gecko_buf[1] : gecko_buf[0];
	fprintf(fp, "\r\n=================== WiiMC error ===================\r\nerror: %s\r\nfile: %s\r\n\r\n--- last messages ---\r\n",
		reason ? reason : "", file ? file : "");
	fwrite(older, 1, strnlen(older, GECKO_BUFFER_SIZE), fp);
	fwrite(gecko_buf_ptr, 1, strnlen(gecko_buf_ptr, GECKO_BUFFER_SIZE), fp);
	LWP_MutexUnlock(gecko_mutex);
	fclose(fp);
}

static void SaveLogToSD()
{
	char _file[128];
	FILE *fp;
	DISC_INTERFACE* sd = &__io_wiisd;

	// only with a USB Gecko: without it nothing is captured and this wrote an
	// empty 8 KB log to the SD root (remounting it after the unmount) on every exit
	if(WiiSettings.debug != 1 || !gecko) return;

	sd->startup(sd);
	
	if(!fatMount("sdlog",sd,0,2,64)) return;

	char s[50];
	struct tm tim;
	time_t now;
	now = time(NULL);
	tim = *(localtime(&now));
	strftime(s,49,"%Y%m%d_%k%M%S",&tim);

	snprintf(_file, sizeof(_file), "sdlog:/wiimc_log_%s.txt", s);
	fp=fopen(_file,"wb");
	
	if(fp)
	{
		fprintf(fp,"buffer1:\n");
			
		if(gecko_buf_ptr == gecko_buf[0])
			fwrite(gecko_buf[1], 1, GECKO_BUFFER_SIZE, fp);
		else
			fwrite(gecko_buf[0], 1, GECKO_BUFFER_SIZE, fp);

		fprintf(fp,"\n\n========================================================\nbuffer2:\n");
		fwrite(gecko_buf_ptr, 1, GECKO_BUFFER_SIZE, fp);
		fclose(fp);
	}
	fatUnmount("sdlog");
}

static ssize_t __out_write(struct _reent *r, void* fd, const char *ptr, size_t len)
{
	if (len == 0)
		return len;
	
	if(!ptr)
		return -1;

	TestModeSawOutput(ptr, len); // test build only: the scenario may wait for this line
	BootTailLine(ptr, (int)len); // diagnostic build only: the minute after the start

	// without a USB Gecko the messages were thrown away: with the debug
	// setting on, keep the last ones in memory (saved to the SD when a video
	// fails to open, see SaveDebugLog)
	if(!gecko && (WiiSettings.debug < 1 || !gecko_buf_ptr))
		return len;

	u32 level;
	LWP_MutexLock(gecko_mutex);
	if(gecko)
	{
		level = IRQ_Disable();
		usb_sendbuffer(1, ptr, len);
		IRQ_Restore(level);
	}

	if(WiiSettings.debug >= 1 && gecko_buf_ptr)
	{
		// every line starts with the time of the Wii's clock, "21:53:07 ":
		// a glitch seen on screen can be found in the log by its time (17/11)
		char stamp[12] = "";
		{
			time_t tt = time(NULL);
			struct tm tmv;
			localtime_r(&tt, &tmv);
			snprintf(stamp, sizeof(stamp), "%02d:%02d:%02d ", tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
		}
		size_t done = 0;
		while(done < len)
		{
			// the piece up to the end of the line (or of what was written)
			const char *nl = (const char *)memchr(ptr + done, '\n', len - done);
			size_t piece = nl ? (size_t)(nl - (ptr + done)) + 1 : len - done;
			if(piece >= GECKO_BUFFER_SIZE - 16) piece = GECKO_BUFFER_SIZE - 16;
			size_t need = piece + (logLineStart ? 9 : 0);
			if(gecko_buf_size + need >= GECKO_BUFFER_SIZE)
			{
				if(gecko_buf_ptr == gecko_buf[0]) gecko_buf_ptr = gecko_buf[1];
				else gecko_buf_ptr = gecko_buf[0];
				gecko_buf_size = 0;
				memset(gecko_buf_ptr, 0, GECKO_BUFFER_SIZE);
			}
			if(logLineStart)
			{
				memcpy(gecko_buf_ptr + gecko_buf_size, stamp, 9);
				gecko_buf_size += 9;
			}
			memcpy(gecko_buf_ptr + gecko_buf_size, ptr + done, piece); // was gecko_buf (the pointer array): wrote over other memory
			gecko_buf_size += piece;
			logLineStart = (ptr[done + piece - 1] == '\n');
			done += piece;
		}
	}
	
	LWP_MutexUnlock(gecko_mutex);
	return len;
}

const devoptab_t gecko_out = {
	"stdout",	// device name
	0,			// size of file structure
	NULL,		// device open
	NULL,		// device close
	__out_write,// device write
	NULL,		// device read
	NULL,		// device seek
	NULL,		// device fstat
	NULL,		// device stat
	NULL,		// device link
	NULL,		// device unlink
	NULL,		// device chdir
	NULL,		// device rename
	NULL,		// device mkdir
	0,			// dirStateSize
	NULL,		// device diropen_r
	NULL,		// device dirreset_r
	NULL,		// device dirnext_r
	NULL,		// device dirclose_r
	NULL		// device statvfs_r
};

static void USBGeckoOutput()
{
	gecko = usb_isgeckoalive(1); // uncomment to enable USB Gecko output

	LWP_MutexInit(&gecko_mutex, false);

	gecko_buf[0] = (char*) calloc(GECKO_BUFFER_SIZE, 1);
	gecko_buf[1] = (char*) calloc(GECKO_BUFFER_SIZE, 1);
	gecko_buf_ptr = gecko_buf[0];

	devoptab_list[STD_OUT] = &gecko_out;
	devoptab_list[STD_ERR] = &gecko_out;
}

/****************************************************************************
 * IOS Check
 ***************************************************************************/
bool SupportedIOS(u32 ios)
{
	if(ios == 58 || ios == 61 || ios == 202 || ios == 249)
		return true;

	return false;
}

// Started from the 2013 WiiMC channel (title 00010001-WIMC, by Tantric)?
// Seen in main() when the power/reset request is released; only written
// to the log (fix258: the message that asked to remove that channel came
// also from the WiiMC+ channel, cause not found, removed by the user's
// choice; the 32 bytes put back are enough to keep WiiMC safe).

bool SaneIOS(u32 ios)
{
	bool res = false;
	u32 num_titles=0;
	u32 tmd_size;
	
	if(ios > 200)
		return false;

	if (ES_GetNumTitles(&num_titles) < 0)
		return false;

	if(num_titles < 1) 
		return false;

	u64 *titles = (u64 *)memalign(32, num_titles * sizeof(u64) + 32);
	
	if(!titles)
		return false;

	if (ES_GetTitles(titles, num_titles) < 0)
	{
		free(titles);
		return false;
	}
	
	u32 *tmdbuffer = (u32 *)memalign(32, MAX_SIGNED_TMD_SIZE);

	if(!tmdbuffer)
	{
		free(titles);
		return false;
	}

	for(u32 n=0; n < num_titles; n++)
	{
		if((titles[n] & 0xFFFFFFFF) != ios) 
			continue;

		if (ES_GetStoredTMDSize(titles[n], &tmd_size) < 0)
			break;

		if (tmd_size > 4096)
			break;

		if(ES_GetStoredTMD(titles[n], (signed_blob *)tmdbuffer, tmd_size) < 0)
			break;

		if (tmdbuffer[1] || tmdbuffer[2])
		{
			res = true;
			break;
		}
	}
	free(tmdbuffer);
    free(titles);
	return res;
}

#include <ogc/machine/processor.h>
#define CheckAHBPROT()	(read32(0x0D800064) == 0xFFFFFFFF)
#define MEM2_PROT		0x0D8B420A
#define ES_MODULE_START	((u16 *)0x939F0000)
#define ES_MODULE_END	(ES_MODULE_START + 0x4000)
#define ES_HACK_OFFSET	4

void cIOS_access(void)
{
	/* I just need this for the screen dimmer. */
	if (CheckAHBPROT())
	{

		static const u16 ticket_check[] = {
			0x685B,			// ldr  r3, [r3, #4] ; Get TMD pointer
			0x22EC, 0x0052,	// movs r2, 0x1D8	; Set offset of access rights field in TMD
			0x189B,			// adds r3, r3, r2   ; Add offset to TMD pointer
			0x681B,			// ldr  r3, [r3]	 ; Load access rights. We'll hack it with full access rights!!!
			0x4698,			// mov  r8, r3	   ; Store it for the DVD video bitcheck later
			0x07DB			// lsls r3, r3, 0x1F ; check AHBPROT bit
		};

		/* Disable MEM 2 protection. */
		write16(MEM2_PROT, 2);

		for (u16 *patchme = ES_MODULE_START; patchme < ES_MODULE_END; patchme++)
		{
			if (!memcmp(patchme, ticket_check, sizeof(ticket_check)))
			{
				/* Apply patch */
				patchme[ES_HACK_OFFSET] = 0x23FF; // li r3, 0xFF ; Set full access rights

				/* Flush cache */
				DCFlushRange(patchme+ES_HACK_OFFSET, 2);
				break;
			}
		}
	}
}

bool use32kHz = false;
bool useDumbRP = true;
bool hide240p = false;
bool hide576p = false;
char curTheme[8] = {0};
int cover_fade = 0;
int forceArtVal = 0;
char onlinePLS[256] = {0};
char onlineBNR[256] = {0};

void setOption(char* key, char* valuePointer){
	bool isString = valuePointer[0] == '"';
	
	if(isString) {
		char* p = valuePointer++;
		while(*++p != '"');
		*p = 0;
	}
	
	unsigned int i = 0;
	for(i=0; i<12; i++){
		if(!strcmp("path", key)) {
			snprintf(loadedFile, sizeof(loadedFile), "%s", valuePointer);
			AutobootExit = true;
		} else if(!strcmp("theme", key)) {
			snprintf(curTheme, sizeof(curTheme), "%s", valuePointer);
			if(strcmp(curTheme, "dynamic") == 0)
				isDynamic = true;
		} else if(!strcmp("ios", key)) {
			isReload = true;
			iosVal = atoi(valuePointer);
		} else if(!strcmp("32khz", key)) {
			if(atoi(valuePointer) == 1)
				use32kHz = true;
		} else if(!strcmp("dumbRestorePoints", key)) {
			if(atoi(valuePointer) == 0)
				useDumbRP = false;
		} else if(!strcmp("3ds", key)) {
			if(atoi(valuePointer) == 1)
				want3DS = true;
		} else if(!strcmp("fadeArtwork", key)) {
			if(atoi(valuePointer) > 1)
				cover_fade = atoi(valuePointer);
		} else if(!strcmp("artForceVal", key)) {
			if(atoi(valuePointer) > 0)
				forceArtVal = atoi(valuePointer);
		} else if(!strcmp("onlinePlaylist", key)) {
			snprintf(onlinePLS, sizeof(onlinePLS), "%s", valuePointer);
		} else if(!strcmp("onlineBanners", key)) {
			snprintf(onlineBNR, sizeof(onlineBNR), "%s", valuePointer);
		} else if(!strcmp("hide240p", key)) {
			if(atoi(valuePointer) == 1)
				hide240p = true;
		} else if(!strcmp("hide576p", key)) {
			if(atoi(valuePointer) == 1)
				hide576p = true;
		}
		//break;
	}
}

void handleConfigPair(char* kv){
	char* vs = kv;
	while(*vs != ' ' && *vs != '\t' && *vs != ':' && *vs != '=')
			++vs;
	*(vs++) = 0;
	while(*vs == ' ' || *vs == '\t' || *vs == ':' || *vs == '=')
			++vs;

	setOption(kv, vs);
}

void handleIOSreload(void)
{
	if(!isReload)
		return;
	
	// module loading needed to be outside the arg loop to detect hdd.
	bool ehci = false;
	
	// Regain access, this allows burn-in reduction dimmer to work.
	cIOS_access();
	IOS_ReloadIOS(iosVal);
}

/****************************************************************************
 * Main
 ***************************************************************************/
extern "C" { 
	s32 __STM_Close();
	s32 __STM_Init();
	//u32 __di_check_ahbprot(void);
}
int main(int argc, char *argv[])
{
	L2Enhance();
	USBGeckoOutput(); // don't disable - we need the stdout/stderr devoptab!
	BootStep("program started"); // start-up diary (bootlog.h, fix318)
	AUDIO_Init(NULL);
	DSP_Init();
	AUDIO_StopDMA();
	InitVideo();
	LookInit(); // the look manager: theme colours, the drawn corner (docs/LOOK.md)

	// Wii Power/Reset buttons.
	// Started from a channel of the Wii Menu (the WiiMC+ channel too, log of
	// fix257), a power/reset request is left in IOS with the answer buffer
	// at physical 0x0082b1e0: releasing it here makes IOS write 4 zero bytes
	// there, inside WiiMC (which part depends on the build: an icon, a text,
	// or the start itself). The 32 bytes there get a test value first (in
	// memory only: the cache keeps the real ones, nobody reads them
	// meanwhile); afterwards the real bytes go back in any case. The
	// Homebrew Channel closes everything first: nothing is written then.
	// (fix289: the old WiiMC channel no longer matters, it opens apps/wiimc,
	// not WiiMC+ in apps/wiimcplus; its detection is gone, this stays.)
	u32 *oldLine = (u32 *)0x8082b1e0;                    // with cache
	vu32 *oldLineMem = (vu32 *)(0x8082b1e0 + 0x40000000); // the memory itself
	const u32 oldLineTest = 0x57494d43;                  // "WIMC"
	u32 oldLineSaved[8];
	DCFlushRange(oldLine, 32);
	for(int i = 0; i < 8; i++)
	{
		oldLineSaved[i] = oldLineMem[i];
		oldLineMem[i] = oldLineTest;
	}

	__STM_Close();
	__STM_Init();
	__STM_Close();
	__STM_Init();

	usleep(10000); // the answer of IOS, if any
	bool leftRequest = (oldLineMem[0] == 0); // the answer: 4 zero bytes (fix233)
	for(int i = 0; i < 8; i++)
		oldLineMem[i] = oldLineSaved[i];
	SYS_SetPowerCallback(ShutdownCB);
	SYS_SetResetCallback(ResetCB);
	
	__exception_setreload(30); // keep a crash report on screen long enough to photograph it
	HeapCheckInit(); // diagnostics (debug 4): heap_log.txt tells where the heap got damaged

	// path sent by the plugin's argument
	if(argc > 1 && (argv[1][0] == 'u' || argv[1][0] == 's' || argv[1][0] == 'h'))
	{
		snprintf(loadedFile, sizeof(loadedFile), "%s", argv[1]);
		AutobootExit = true;
		//VIDEO_SetBlack(FALSE);
	} else {
		int i;
		for(i=1; i<argc; ++i){
			if(argv[i][0] == 0)
				continue; // empty: handleConfigPair would read past its end
			handleConfigPair(argv[i]);
		}
	}

	// for the log: the WiiMC+ channel passes "channel=WMCP" (fix257)
	bool startedFromChannel = false;
	for(int i = 1; i < argc; i++)
		if(strcmp(argv[i], "channel=WMCP") == 0)
			startedFromChannel = true;
	printf("started by %s%s\n", startedFromChannel ? "the WiiMC+ channel" : "a loader (Homebrew Channel or other)",
		leftRequest ? ", power/reset request left by the Wii Menu answered (bytes put back)" : "");

	// My usb drive fails to mount if I use 202, only on Wii boot
	BootStep(isReload ? "reloading IOS" : "no IOS reload");
	handleIOSreload();
	BootStep("IOS ready");

	// WiiMC+'s folder on the SD card first: the diary opens there now, before
	// the DVD drive, the Wii Remotes and the USB storage start (a hang in
	// those steps left no trace before, docs/DEVICES.md)
	SetStartPath(argc > 0 ? argv[0] : NULL);
	FindAppPathSD();
	BootLogOpen(appPath);

	DI_Init();
	BootStep("DVD drive ready");
	WPAD_Init();
	BootStep("Wii Remotes ready");
	USBStorage_Initialize(); // to set aside MEM2 area
	BootStep("USB storage ready");

	FindAppPath(); // the USB drive if needed (started from it, or no folder on the SD)
	BootLogOpen(appPath); // if not open yet: the steps so far, and the next ones
	{
		char t[96];
		snprintf(t, sizeof(t), "app folder: %s", appPath[0] ? appPath : "(none found)");
		BootStep(t);
	}
	
	NetStartupBegin(); // the network manager: its thread (net heap aside MEM2), started after the start-up
	BootStep("network thread made (the network starts after the start-up)");
	usleep(100); //force network thread execution
	
	AllocMPlayerBuffer();

	u32 size = ( (1024*MAX_HEIGHT)+((MAX_WIDTH-1024)*MAX_HEIGHT) + (1024*(MAX_HEIGHT/2)*2) ) + // textures
                (vmode->fbWidth * vmode->efbHeight * 4) + //videoScreenshot
                (32*1024); // padding
	AddMem2Area (size, MEM2_VIDEO); 
	AddMem2Area (2*1024*1024, MEM2_BROWSER);
	AddMem2Area (7.5*1024*1024, MEM2_GUI);
	AddMem2Area (5*1024*1024, MEM2_OTHER); // vars + ttf
	AddMem2Area (.125*1024*1024, MEM2_DESC); // desc test

	GX_AllocTextureMemory();

	BrowserInit(&browser);
	BrowserInit(&browserSubs);
	BrowserInit(&browserVideos);
	BrowserInit(&browserMusic);
	BrowserInit(&browserOnlineMedia);

	InitVideo2();
	BootStep("video ready");
	SetupPads();
	BootStep("remote input ready");
	WPAD_SetPowerButtonCallback(RemotePowerCB);

	DefaultSettings(); // set defaults
	srand (time (0)); // random seed

	if(!InitFreeType((u8*)font_ttf, font_ttf_size)) // Initialize font system
		return 0;
	BootStep("fonts ready");

	StartCacheThread();
	BootStep("cache thread started, opening the menu");

	usleep(200);

	// create GUI thread
 	while(1)
	{
		ResetVideo_Menu();
 		WiiMenu();

 		if(ExitRequested)
 			break;
 
		MPlayerMenu();
	}
 	
 	// application exiting
	ExitLog("main: menu closed");
	// the last messages into wiimc_error_log.txt also on a normal exit (debug
	// on): a glitch seen on screen is found by its time (17/11)
	SaveDebugLog("exit (diagnostics): the last messages", "");
	PlayerHelpersPause(HELPER_ALL, "exit");
	ExitLog("main: device/parse threads suspended");
	StopGX();
	CloseNetworkForExit(); // close connections cleanly, nothing left pending in IOS
	ExitLog("main: network closed");

	AUDIO_StopDMA();
	AUDIO_RegisterDMACallback(NULL);
	ExitLog("main: audio stopped");

	{
		char t[96];
		snprintf(t, sizeof(t), "main: exit action %d (0 auto, 1 wii menu, 2 off, 3 loader), shutdown %d",
			WiiSettings.exitAction, ShutdownRequested ? 1 : 0);
		ExitLog(t);
	}
	// Don't unmount the SD/USB here. With libogc2's FatFs-based libfat every
	// file is written out completely when it is closed (settings included, see
	// "settings saved" above), so the unmount only frees memory, and after a
	// video it crashed right there (heap damaged earlier), leaving the card
	// marked as not cleanly closed. Nothing is open for writing at this point.
	ExitLog("main: unmount skipped, files already closed; resetting now");
	exitLogUnmounted = true;

	// (no more writes to the SD after the unmount: remounting it at this point
	// can leave the FAT dirty if anything goes wrong)
	SaveLogToSD();

	if(ShutdownRequested || WiiSettings.exitAction == EXIT_POWEROFF)
		SYS_ResetSystem(SYS_POWEROFF, 0, 0);
	else if(WiiSettings.exitAction == EXIT_WIIMENU)
		SYS_ResetSystem(SYS_RETURNTOMENU, 0, 0);
}
