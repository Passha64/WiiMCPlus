/****************************************************************************
 * WiiMC
 * Tantric 2009-2012
 *
 * input.cpp
 * Wii/GameCube controller management
 ***************************************************************************/

#include <gccore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ogcsys.h>
#include <unistd.h>
#include <wiiuse/wpad.h>
#include <ogc/lwp_watchdog.h>
#include <ogc/machine/processor.h>

#include "wiimc.h"
#include "menu.h"
#include "video.h"
#include "input.h"
#include "settings.h"
#include "libwiigui/gui.h"
#include "mplayer/input/input.h"
#include "mplayer/osdep/gx_supp.h"
#include "utils/3ds.h"
#include "menu/menu_trackpanel.h"
#include "menu/menu_choicepanel.h"
#include "player.h"
#include "testmode.h"
#include "keys.h"
#include "pointer.h"
#include "threads.h" // ThreadStart, ThreadJoin (docs/THREADS.md)
#include "menu/menu_screenarea.h"
#include "devices/netmanager.h" // NetOnStarted: the 3DS controller
#include "look/look.h" // volumePopup
#include "look/look_infopopup.h" // infoPopup

bool videoGuiVolumeOnly = false; // menu.cpp DoMPlayerGuiDraw

extern "C" void SaveDebugLog(const char *reason, const char *file); // wiimc.cpp

#define RUMBLE_MAX				60000
#define RUMBLE_COOLOFF			10000000
#define VOL_DELAY				30000
#define VOLDISP_MAX				2100000 // a bit more than the volume window (look.h, 2 s)

#define RESIZE_INITIAL_DELAY	500000 // to allow more precise adjustment
#define RESIZE_DELAY			5000

static bool rumbleDisabled = false;
static int rumbleOn[4] = {0,0,0,0};
static u64 timeprev[4];
static u64 now[4];
static int osdLevel = 0;
static int volprev = 0, volnow = 0;
// "+" / "-" in a video: a step at once, then one every 30 ms while held
// (the keys manager, keys.h)
static KeyRepeat volRepeat = KEY_REPEAT_STRICT(VOL_DELAY / 1000, VOL_DELAY / 1000);

extern bool want3DS;

GuiTrigger userInput[4];

/****************************************************************************
 * UpdatePads
 *
 * Scans wpad
 ***************************************************************************/
// The remote is read by more than one thread (the GUI thread in the menu,
// MPlayer while a video plays, the loading animation between two videos).
// WPAD is not made for that: reading it from two threads at once can mix up
// its button state. Only one thread at a time reads it now.
static mutex_t padMutex = LWP_MUTEX_NULL;
static volatile int padReaders = 0;   // threads inside UpdatePads right now
static u32 padOverlaps = 0;           // times a second thread came in (diagnostics)

// last readings of the remote (diagnostics: printed when Home is pressed
// during a video, to see if it came from a real press)
#define PAD_HISTORY 32
static struct { u32 ms; lwp_t thread; u32 held; s32 err; u8 ir; } padHistory[PAD_HISTORY];
static int padHistoryPos = 0;

void PrintPadHistory()
{
	printf("input: last remote readings (ms thread held err ir), overlaps %u\n", (unsigned)padOverlaps);
	for(int i = 0; i < PAD_HISTORY; i++)
	{
		int k = (padHistoryPos + i) % PAD_HISTORY;
		if(padHistory[k].ms == 0)
			continue;
		printf("  %u %08x %08x %d %d\n", (unsigned)padHistory[k].ms, (unsigned)padHistory[k].thread,
			(unsigned)padHistory[k].held, (int)padHistory[k].err, padHistory[k].ir);
	}
}

volatile u32 remoteHeld = 0;
volatile bool remotePowerOff = false;

// The remote is turned off in a thread of its own (fix280): WPAD_Disconnect
// waits until Bluetooth has done it, and called here, by the thread that
// draws (holding the remote's lock), it stopped the drawing and the music
// player for seconds ("GUI stopped for 5 s", then a broken screen when
// play was pressed again: user's log, music from DLNA)
#define REMOTE_OFF_STACK (16*1024)
static u8 remoteOffStack[REMOTE_OFF_STACK] ATTRIBUTE_ALIGN(32);
static lwp_t remoteOffThread = LWP_THREAD_NULL;
static volatile bool remoteOffBusy = false;

static void *RemoteOffThread(void *)
{
	printf("power button of the remote: remote off\n");
	WPAD_Disconnect(0);
	printf("power button of the remote: done\n");
	remoteOffBusy = false;
	return NULL;
}

void UpdatePads()
{
	if(padMutex == LWP_MUTEX_NULL)
	{
		u32 level;
		_CPU_ISR_Disable(level);
		if(padMutex == LWP_MUTEX_NULL)
			LWP_MutexInit(&padMutex, false);
		_CPU_ISR_Restore(level);
	}
	if(padReaders > 0)
		padOverlaps++;
	padReaders++;
	LWP_MutexLock(padMutex);

	// the power button asked to turn off only the remote (fix188): done here,
	// in a thread, not in the button's callback (Bluetooth context)
	if(remotePowerOff && !remoteOffBusy)
	{
		remotePowerOff = false;
		remoteOffBusy = true;
		if(ThreadStart(&remoteOffThread, "RemoteOffThread", RemoteOffThread, NULL, remoteOffStack, REMOTE_OFF_STACK, 40) != 0)
			remoteOffBusy = false; // not started: the next press tries again
	}

	WPAD_ReadPending(0, NULL); // only wiimote 1
	PAD_ScanPads();
	TestModeApplyPads(WPAD_Data(0)); // test build only (testmode.h)
	// the same press seen twice (user 26/11: one click, two actions): keys.h
	WPAD_Data(0)->btns_d = KeyDropBounces(WPAD_Data(0)->btns_d, WPAD_Data(0)->btns_h);
	PointerFilter(WPAD_Data(0)); // Steady Pointer, Stable Click (pointer.h)
	TestModeSawPointer(WPAD_Data(0)); // test build only
	remoteHeld = WPAD_Data(0)->btns_h; // complete now (see input.h)

	{
		WPADData *wp = WPAD_Data(0);
		padHistory[padHistoryPos].ms = ticks_to_millisecs(gettime());
		padHistory[padHistoryPos].thread = LWP_GetSelf();
		padHistory[padHistoryPos].held = wp->btns_h;
		padHistory[padHistoryPos].err = wp->err;
		padHistory[padHistoryPos].ir = wp->ir.valid;
		padHistoryPos = (padHistoryPos + 1) % PAD_HISTORY;
	}

	for(int i=3; i >= 0; i--)
	{
		userInput[i].pad.btns_d = PAD_ButtonsDown(i);
		userInput[i].pad.btns_h = PAD_ButtonsHeld(i);
		userInput[i].pad.stickX = PAD_StickX(i);
		userInput[i].pad.stickY = PAD_StickY(i);
	}
	
	if(want3DS)
		CTRScanPads();
	userInput[0].cpad.data.down = ctr.data.down;
	userInput[0].cpad.data.held = ctr.data.held;
	userInput[0].cpad.data.stick.x = ctr.data.stick.x;
	userInput[0].cpad.data.stick.y = ctr.data.stick.y;

	LWP_MutexUnlock(padMutex);
	padReaders--;
}

/****************************************************************************
 * RemoteHomePressed
 *
 * Home of the Wii Remote (or of its Classic Controller), counted only when
 * the remote is really connected and the button stays down for 60 ms.
 * A single reading with Home set, from nobody pressing it, sent a video to
 * the menu 3 s after the next episode started (the episode then restarted).
 * True once per press; each caller keeps its own HomeState.
 ***************************************************************************/
bool RemoteHomePressed(HomeState *s)
{
	WPADData *wp = userInput[0].wpad;
	u32 bits = WPAD_BUTTON_HOME | WPAD_CLASSIC_BUTTON_HOME;
	bool valid = wp && wp->err == WPAD_ERR_NONE && wp->data_present;
	bool down = valid && (wp->btns_h & bits);

	if(wp && (wp->btns_d & bits) && !KeyHoldIsDown(s))
		printf("input: home seen (err %d, data %u, held %08x)\n", (int)wp->err,
			(unsigned)wp->data_present, (unsigned)wp->btns_h);

	s->ms = 60; // the HomeState of the callers starts at zero
	s->gap = 0;
	s->name = NULL; // its own line below
	if(KeyHoldUpdate(s, down) != KEY_LONG)
		return false;
	printf("input: home pressed\n");
	return true;
}

/****************************************************************************
 * SeekScrubUpdate (fix178, see input.h)
 ***************************************************************************/
volatile double seekPreview = -1;

#define SCRUB_PRESS_S  5    // one press moves this much
// held 400 ms, the point starts moving, one step every 100 ms (the KeyRepeat
// of SEEK_SCRUB_INIT, input.h)

double SeekScrubUpdate(SeekScrub *s, int dir, double pos, double len)
{
	u64 now = gettime();
	// not called for a while (the video ended, the screen was left) while a
	// key was held: that move belonged to the file before, drop it
	bool stale = s->dir != 0 && diff_usec(s->call, now) > 300000;
	s->call = now;
	if(stale)
	{
		s->dir = 0;
		KeyRepeatReset(&s->rep);
		seekPreview = -1;
		if(dir == 0)
			return -1;
	}

	if(dir == 0)
	{
		KeyRepeatReset(&s->rep);
		if(s->dir == 0)
			return -1;
		s->dir = 0; // the key went up: jump there
		seekPreview = -1;
		return s->target;
	}

	u32 heldMs = KeyRepeatHeldMs(&s->rep); // before this step
	if(KeyRepeatUpdate(&s->rep, dir))
	{
		if(s->dir == 0) // just pressed
			s->target = pos + dir * SCRUB_PRESS_S;
		else if(dir != s->dir) // the other arrow, without letting go: on from here
			s->target += dir * SCRUB_PRESS_S;
		else // held: 10 s for every second held, after 2 s 30, after 4 s 100
			s->target += dir * (heldMs < 2400 ? 1 : heldMs < 4400 ? 3 : 10);
	}
	s->dir = dir;
	if(len > 0 && s->target > len - 1)
		s->target = len - 1;
	if(s->target < 0)
		s->target = 0;
	seekPreview = s->target;
	return -1;
}

/****************************************************************************
 * SetupPads
 *
 * Sets up userInput triggers for use
 ***************************************************************************/
// the network was started: the 3DS controller talks over it (networkop.cpp
// tells, in the network thread)
static void InputNetStarted()
{
	if(want3DS)
		CTRInit();
}

void SetupPads()
{
	NetOnStarted(InputNetStarted);
	PAD_Init();

	WPAD_SetIdleTimeout(60);

	// read wiimote accelerometer and IR data
	WPAD_SetDataFormat(WPAD_CHAN_ALL, WPAD_FMT_BTNS_ACC_IR);
	WPAD_SetVRes(WPAD_CHAN_ALL, screenwidth, screenheight);

	for(int i=0; i < 4; i++)
	{
		userInput[i].chan = i;
		userInput[i].wpad = WPAD_Data(i);
	}
}

/****************************************************************************
 * ShutoffRumble
 ***************************************************************************/

static void ShutoffRumble(int i, int cooloff)
{
	if(CONF_GetPadMotorMode() == 0)
		return;

	timeprev[i] = gettime() + cooloff;
	WPAD_Rumble(i, 0); // rumble off
	rumbleOn[i] = 0;
}

void ShutoffRumble()
{
	ShutoffRumble(0, RUMBLE_COOLOFF*3);
}

void DisableRumble()
{
	rumbleDisabled = true;
	ShutoffRumble();
}

void EnableRumble()
{
	rumbleDisabled = false;
}

void RequestRumble(int i)
{
	if(CONF_GetPadMotorMode() == 0 || !WiiSettings.rumble || rumbleDisabled || i < 0)
		return;

	now[i] = gettime();

	if(timeprev[i] > now[i])
		return;

	if(diff_usec(timeprev[i], now[i]) > RUMBLE_MAX)
	{
		rumbleOn[i] = 1;
		WPAD_Rumble(i, 1); // rumble on
		timeprev[i] = now[i];
	}
}

/****************************************************************************
 * DoRumble
 ***************************************************************************/

void DoRumble(int i)
{
	if(rumbleOn[i])
	{
		now[i] = gettime();

		if(diff_usec(timeprev[i], now[i]) > RUMBLE_MAX)
			ShutoffRumble(i, RUMBLE_COOLOFF);
	}
}

/****************************************************************************
 * MPlayerInput
 ***************************************************************************/

void MPlayerResize(float fZoomHorIncr, float fZoomVertIncr)
{
	WiiSettings.videoZoomHor += fZoomHorIncr;
	WiiSettings.videoZoomVert += fZoomVertIncr;
	ScreenAreaVideo(); // the visible area, then Screen Zoom / Position (menu_screenarea.cpp)
}

bool point_on;

// GC rumble, cool idea to use subtitles to add rumble to movies
#if 0
bool timerRumbleEnable = false;
bool rumbleRandEnable = false;
unsigned timerRumble = 0;
#endif

u8 cur_chan = 0;

/****************************************************************************
 * ResizeKeys: B (Z on the GameCube pad) held with an arrow resizes the
 * picture. As before: a press makes two steps, then after half a second one
 * step every turn (the KeyRepeat of the keys manager, keys.h)
 ***************************************************************************/
static void ResizeKeys(u16 held)
{
	static KeyRepeat rep = KEY_REPEAT_STRICT(RESIZE_INITIAL_DELAY / 1000, RESIZE_DELAY / 1000);
	static u64 lastCall = 0;
	u64 now = gettime();
	if(diff_usec(lastCall, now) > 200000)
		KeyRepeatReset(&rep); // B was let go meanwhile: a new press
	lastCall = now;

	u32 h = userInput[0].wpad->btns_h;
	float x = 0, y = 0;
	int key = 0;
	if(h & (WPAD_BUTTON_RIGHT | WPAD_CLASSIC_BUTTON_RIGHT) || held & PAD_BUTTON_RIGHT)
		{ key = 1; x = +0.003F; }
	else if(h & (WPAD_BUTTON_LEFT | WPAD_CLASSIC_BUTTON_LEFT) || held & PAD_BUTTON_LEFT)
		{ key = 2; x = -0.003F; }
	else if(h & (WPAD_BUTTON_UP | WPAD_CLASSIC_BUTTON_UP) || held & PAD_BUTTON_UP)
		{ key = 3; y = +0.003F; }
	else if(h & (WPAD_BUTTON_DOWN | WPAD_CLASSIC_BUTTON_DOWN) || held & PAD_BUTTON_DOWN)
		{ key = 4; y = -0.003F; }

	// B + A: the zoom back to 100% x 100% (user 07/12: there was no way back)
	if(userInput[0].wpad->btns_d & (WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A))
	{
		MPlayerResize(1.0f - WiiSettings.videoZoomHor, 1.0f - WiiSettings.videoZoomVert);
		if(infoPopup) infoPopup->ShowTrack(PLAYER_INFO_ZOOM);
		return;
	}

	bool pressed = key != 0 && key != rep.key;
	if(!KeyRepeatUpdate(&rep, key))
		return;
	MPlayerResize(x, y);
	if(pressed)
		MPlayerResize(x, y); // the second step of a press (as before)
	// the zoom now, for 2 s (user 07/12: one did not know how much)
	if(infoPopup) infoPopup->ShowTrack(PLAYER_INFO_ZOOM);
}

void MPlayerInput()
{
	// fix183: every Wii Remote key here also comes from the Classic Controller
	// plugged into it (as in the menu): R is 1 and L is 2 (fix184; X and Y
	// in fix183). Before, during a video only Home of the Classic worked.
	bool ir = false;
	bool inDVDMenu = Player_InDVDMenu();
	static bool volumeUpdated = false;

	if(userInput[0].wpad->ir.valid) {
		ir = true;
		point_on = true;
		//printf("test pointer: %d", point_on);
	} else
		point_on = false;

	// a button of a DVD's menu chosen: the pointer was on the screen, and the
	// bar came up over the short pieces before the film (user 07/12). For 5 s
	// after the menu the pointer alone does not show it; a key does
	static bool wasDVDMenu = false;
	static u64 leftDVDMenu = 0;
	if(wasDVDMenu && !inDVDMenu)
		leftDVDMenu = gettime();
	wasDVDMenu = inDVDMenu;
	if(leftDVDMenu)
	{
		if(userInput[0].wpad->btns_d || diff_usec(leftDVDMenu, gettime()) > 5000000)
			leftDVDMenu = 0;
		else
			ir = false;
	}

	// The A button is used to switch between port 1 and 2, menu enables all
	u16 down = PAD_ButtonsDown(cur_chan);
	u16 held = PAD_ButtonsHeld(cur_chan);
	if(cur_chan == 0 && userInput[1].pad.btns_d == PAD_BUTTON_A) {
		cur_chan = 1;
		down = PAD_ButtonsDown(cur_chan);
		held = PAD_ButtonsDown(cur_chan);
	} else if(cur_chan == 1 && userInput[0].pad.btns_d == PAD_BUTTON_A) {
		cur_chan = 0;
		down = PAD_ButtonsDown(cur_chan);
		held = PAD_ButtonsDown(cur_chan);
	}

	static HomeState home; // called every turn, so the 60 ms can be measured
	bool homePressed = RemoteHomePressed(&home);

	// B + 1 (B on the GameCube pad): the bar stays on the screen. fix177:
	// it was 1 alone, now 1 / 2 are next / previous video (few people keep
	// the bar on, and in the menu 1 / 2 move to the next / previous area)
	bool remoteB = (userInput[0].wpad->btns_h & (WPAD_BUTTON_B | WPAD_CLASSIC_BUTTON_B)) != 0;

	// B alone, pressed and let go with no other key meanwhile: back to the
	// list, as B in the menu (fix185, user's request). B held with the
	// arrows (zoom) or with 1 / R (bar) is a combination and does not count,
	// so the decision is taken when B goes up. Wii Remote and Classic only:
	// B of the GameCube pad keeps the bar on.
	static bool bWasDown = false, bWithOther = false;
	bool backTap = false;
	if(remoteB)
	{
		if(!bWasDown)
		{
			bWasDown = true;
			bWithOther = false;
		}
		if(userInput[0].wpad->btns_h & ~(u32)(WPAD_BUTTON_B | WPAD_CLASSIC_BUTTON_B))
			bWithOther = true;
	}
	else if(bWasDown)
	{
		bWasDown = false;
		// as for Home (RemoteHomePressed): only from a remote really connected
		backTap = !bWithOther && userInput[0].wpad->err == WPAD_ERR_NONE &&
			userInput[0].wpad->data_present;
	}
	// the panel "Audio and subtitles" open: it takes the arrows, A and B
	// itself (menu_trackpanel.cpp, GUI thread). Here only Home goes on, to
	// the menu; a B let go after the panel closed is not "back to the list"
	// the same for a panel of choices over the video ("Save to a list" of the
	// star of a TV channel, 25/11): it runs in the menu thread and reads the
	// keys itself; Home makes it close (guiShutdown)
	if(TrackPanelIsOpen() || ChoicePanelIsOpen())
	{
		bWithOther = true;
		if(!(homePressed || ExitRequested))
		{
			drawGui = true;
			return;
		}
		if(TrackPanelIsOpen())
			TrackPanelClose();
	}

	if((remoteB && (userInput[0].wpad->btns_d & (WPAD_BUTTON_1 | WPAD_CLASSIC_BUTTON_FULL_R))) || down & PAD_BUTTON_B ||
		userInput[0].cpad.data.down & CTR_BUTTON_B) {
		osdLevel ^= 1;
	} else if(AutobootExit && (homePressed || down & PAD_BUTTON_START ||
			userInput[0].cpad.data.down & CTR_BUTTON_START)) {
		VIDEO_SetBlack (TRUE);
		ExitRequested = true;
	} else if(ExitRequested || homePressed || backTap || down & PAD_BUTTON_START ||
			userInput[0].cpad.data.down & CTR_BUTTON_START) {
		// diagnostics: which key asked for the menu (a menu request nobody
		// made stopped the next episode after a few seconds)
		PrintPadHistory();
		// held, not down: down is already 0 when Home is accepted after 60 ms
		printf("input: go to menu (wpad held %08x, gc %04x, 3ds %08x, exit %d)\n",
			(unsigned)userInput[0].wpad->btns_h, (unsigned)down,
			(unsigned)userInput[0].cpad.data.down, ExitRequested ? 1 : 0);
		static u64 lastMenuLog = 0; // once, not every frame while exiting
		if(WiiSettings.debug == 4 && (lastMenuLog == 0 || diff_usec(lastMenuLog, gettime()) > 2000000))
		{
			lastMenuLog = gettime();
			SaveDebugLog("menu requested during a video (diagnostics)", loadedFile);
		}
		Player_SetPaused(false);
		Player_GotoGui();
	}

	if(!inDVDMenu)
	{
		// left / right move in the video (fix178, see SeekScrubUpdate); not
		// with B / Z held, that resize the picture with the arrows
		static SeekScrub scrub = SEEK_SCRUB_INIT;
		int arrow = 0;
		if(!(userInput[0].wpad->btns_h & (WPAD_BUTTON_B | WPAD_CLASSIC_BUTTON_B)) && !(held & PAD_TRIGGER_Z))
		{
			if(userInput[0].wpad->btns_h & (WPAD_BUTTON_RIGHT | WPAD_CLASSIC_BUTTON_RIGHT) || held & PAD_BUTTON_RIGHT ||
				userInput[0].cpad.data.held & CTR_BUTTON_RIGHT)
				arrow = 1;
			else if(userInput[0].wpad->btns_h & (WPAD_BUTTON_LEFT | WPAD_CLASSIC_BUTTON_LEFT) || held & PAD_BUTTON_LEFT ||
				userInput[0].cpad.data.held & CTR_BUTTON_LEFT)
				arrow = -1;
		}
		double seekTo = SeekScrubUpdate(&scrub, arrow, Player_GetPosition(), Player_GetDuration());
		if(seekTo >= 0)
		{
			ShutoffRumble();
			Player_SeekTo((int)seekTo);
		}
		if(scrub.dir != 0)
			ir = true; // the bar stays on the screen and shows where it goes

		if((!remoteB && userInput[0].wpad->btns_d & (WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A)) || // B + A: the zoom back to 100% (ResizeKeys)
			down & PAD_BUTTON_A || userInput[0].cpad.data.down & CTR_BUTTON_A)
		{
			// Hack to allow people to unpause while the OSD GUI is visible by
			// pointing above the button bar and pressing A
			int y = userInput[0].wpad->ir.y;

			if(!drawGui || y < 300) // above the bar of the drafts (top at 308)
			{
				Player_TogglePause();
			}
		}
		// 1 / 2 (R / L on the GameCube pad): next / previous video of the
		// folder, as the buttons of the bar (fix177). Not with B held (B + 1
		// keeps the bar on) and not on a DVD (2 opens its menu, below)
		else if(!remoteB && !Player_IsPlayingDVD() &&
			(userInput[0].wpad->btns_d & (WPAD_BUTTON_1 | WPAD_CLASSIC_BUTTON_FULL_R) || down & PAD_TRIGGER_R))
		{
			ShutoffRumble();
			PlayAdjacentVideo(1);
		}
		else if(!remoteB && !Player_IsPlayingDVD() &&
			(userInput[0].wpad->btns_d & (WPAD_BUTTON_2 | WPAD_CLASSIC_BUTTON_FULL_L) || down & PAD_TRIGGER_L))
		{
			ShutoffRumble();
			PlayAdjacentVideo(-1);
		}
		else if(userInput[0].wpad->btns_h & (WPAD_BUTTON_PLUS | WPAD_CLASSIC_BUTTON_PLUS) || held & PAD_BUTTON_Y ||
			userInput[0].cpad.data.down & CTR_BUTTON_Y)
		{
			if(KeyRepeatUpdate(&volRepeat, 1))
			{
				volprev = gettime();
				WiiSettings.volume++;
				if(WiiSettings.volume > 100) WiiSettings.volume = 100;
				Player_SetVolume(WiiSettings.volume);
				volumeUpdated = true;
				volumePopup->Show(WiiSettings.volume); // the window in the middle (look.h)
			}
		}
		else if(userInput[0].wpad->btns_h & (WPAD_BUTTON_MINUS | WPAD_CLASSIC_BUTTON_MINUS) || held & PAD_BUTTON_X ||
			userInput[0].cpad.data.down & CTR_BUTTON_X)
		{
			if(KeyRepeatUpdate(&volRepeat, -1))
			{
				volprev = gettime();
				WiiSettings.volume--;
				if(WiiSettings.volume < 0) WiiSettings.volume = 0;
				Player_SetVolume(WiiSettings.volume);
				volumeUpdated = true;
				volumePopup->Show(WiiSettings.volume); // the window in the middle (look.h)
			}
		}
		else if (userInput[0].wpad->btns_h & (WPAD_BUTTON_B | WPAD_CLASSIC_BUTTON_B) || held & PAD_TRIGGER_Z)
		{
			ResizeKeys(held);
		}
		else if(userInput[0].wpad->btns_d & (WPAD_BUTTON_UP | WPAD_CLASSIC_BUTTON_UP) || down & PAD_BUTTON_UP ||
			userInput[0].cpad.data.down & CTR_BUTTON_UP)
		{
			if(!Player_IsPaused())
			{
				Player_NextTrack(PLAYER_TRACK_SUBS); // none -> 1 -> 2 ... -> none
				// what the key did: the subtitles now (user 21/11)
				infoPopup->ShowTrack(PLAYER_TRACK_SUBS);
				volprev = gettime();
				volumeUpdated = true; // drawn over the video as the volume's window
			}
		}
		else if(userInput[0].wpad->btns_d & (WPAD_BUTTON_DOWN | WPAD_CLASSIC_BUTTON_DOWN) || down & PAD_BUTTON_DOWN ||
			userInput[0].cpad.data.down & CTR_BUTTON_DOWN)
		{
			if(!Player_IsPaused()) {
				// the next language, never "no sound"; one track: nothing to
				// change, only the window says so (user 24/11, player_tracks.cpp)
				Player_NextTrack(PLAYER_TRACK_AUDIO);
				// what the key did: the audio track now (user 21/11)
				infoPopup->ShowTrack(PLAYER_TRACK_AUDIO);
				volprev = gettime();
				volumeUpdated = true; // drawn over the video as the volume's window
			}
		}
#if 0
		else if(down & PAD_TRIGGER_R)
		{
			// DVD Angle support, removed because of no practical use.
		//	if(!Player_IsPaused()) {
		//		wiiSetProperty(MP_CMD_SWITCH_ANGLE, 0);
		//	}

			timerRumbleEnable ^= 1;
			if(rumbleRandEnable != 0)
				timerRumbleEnable = false;
		}
		else if(down & PAD_TRIGGER_L)
		{
			rumbleRandEnable ^= 1;
			if(timerRumbleEnable != 0)
				rumbleRandEnable = false;
		}
#endif
		else if(userInput[0].wpad->btns_d & (WPAD_BUTTON_2 | WPAD_CLASSIC_BUTTON_FULL_L))// || down & PAD_TRIGGER_L)
		{
			Player_DVDNav(MP_CMD_DVDNAV_MENU);
		}
	}
	else
	{
		if(userInput[0].wpad->ir.valid)
			Player_DVDPointer((int)userInput[0].wpad->ir.x, (int)userInput[0].wpad->ir.y);

		if(userInput[0].wpad->btns_d & (WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_A) || down & PAD_BUTTON_A)
		{
			if(userInput[0].wpad->ir.valid)
				Player_DVDNav(MP_CMD_DVDNAV_MOUSECLICK);
			else
				Player_DVDNav(MP_CMD_DVDNAV_SELECT);
		}
		else if (userInput[0].wpad->btns_h & (WPAD_BUTTON_B | WPAD_CLASSIC_BUTTON_B) || held & PAD_TRIGGER_Z)
		{
			ResizeKeys(held);
		}
		else if(userInput[0].wpad->btns_d & (WPAD_BUTTON_UP | WPAD_CLASSIC_BUTTON_UP) || down & PAD_BUTTON_UP)
		{
			Player_DVDNav(MP_CMD_DVDNAV_UP);
		}
		else if(userInput[0].wpad->btns_d & (WPAD_BUTTON_DOWN | WPAD_CLASSIC_BUTTON_DOWN) || down & PAD_BUTTON_DOWN)
		{
			Player_DVDNav(MP_CMD_DVDNAV_DOWN);
		}
		else if(userInput[0].wpad->btns_d & (WPAD_BUTTON_RIGHT | WPAD_CLASSIC_BUTTON_RIGHT) || down & PAD_BUTTON_RIGHT)
		{
			Player_DVDNav(MP_CMD_DVDNAV_RIGHT);
		}
		else if(userInput[0].wpad->btns_d & (WPAD_BUTTON_LEFT | WPAD_CLASSIC_BUTTON_LEFT) || down & PAD_BUTTON_LEFT)
		{
			Player_DVDNav(MP_CMD_DVDNAV_LEFT);
		}
	}

	// + / -: only the volume window is drawn over the video, not the bar,
	// unless the bar is on screen for another reason (pointer, OSD, buffering)
	videoGuiVolumeOnly = false;
	if(volumeUpdated)
	{
		volnow = gettime();

		if(volnow > volprev && diff_usec(volprev, volnow) > VOLDISP_MAX)
			volumeUpdated = false;
		else
		{
			videoGuiVolumeOnly = !ir && !BufferingStatusSet() && !osdLevel;
			ir = true; // trigger display
		}
	}

	if(ir || BufferingStatusSet() || osdLevel)
	{
		drawGui = true;
	}
	else if(drawGui)
	{
		drawGui = false;
		ShutoffRumble();
		
	//	rumbleRandEnable = false;
	//	timerRumbleEnable = false;
		
		PAD_ControlMotor(0, PAD_MOTOR_STOP);
	}
	
	//rumble in video
#if 0
	if(rumbleRandEnable) {
		if(timerRumble == 0)
			timerRumble = rand() % (70 + 1 - 1) + 1;
		
		--timerRumble;
		if(timerRumble < 8) {
			PAD_ControlMotor(0, PAD_MOTOR_RUMBLE);
			PAD_ControlMotor(1, PAD_MOTOR_RUMBLE);
		} else {
			PAD_ControlMotor(0, PAD_MOTOR_STOP);
			PAD_ControlMotor(1, PAD_MOTOR_STOP);
		}
	}
	else if(timerRumbleEnable) {
		if(timerRumble == 0)
			timerRumble = 12;
		
		--timerRumble;
		if(timerRumble < 4) {
			PAD_ControlMotor(0, PAD_MOTOR_RUMBLE);
			PAD_ControlMotor(1, PAD_MOTOR_RUMBLE);
		} else {
			PAD_ControlMotor(0, PAD_MOTOR_STOP);
			PAD_ControlMotor(1, PAD_MOTOR_STOP);
		}
	}
#endif
}
