/****************************************************************************
 * WiiMC+
 *
 * testmode.cpp
 * Test build only (WIIMC_TEST, see testmode.h): reads the scenario of
 * tools/test from <app folder>/test/scenario.txt and plays it, one step at a
 * time, as if somebody held the remote. Each step is written to the log as a
 * "[TEST] ..." line: tools/test/prova.py reads them through Dolphin's USB
 * Gecko and takes the pictures, switches the test servers on and off, and
 * stops Dolphin at the end.
 *
 * The steps run inside UpdatePads, so time is the console's time: a slow
 * emulator only makes the run longer, the scenario stays the same. Waiting
 * for a log line ("aspetta-log") is preferred to fixed pauses for the same
 * reason.
 ***************************************************************************/

#ifdef WIIMC_TEST

#include <gccore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <ogc/lwp_watchdog.h>

#include "wiimc.h"
#include "testmode.h"
#include "utils/safesave.h"
#include "pointer.h"         // ListRowY
#include "menu/menu.h"       // MENU_* (punta-area)
#include "menu/menu_settings_grid.h" // punta-sezione
#include "menu/menu_topbar.h" // TopBarTabCentre

#define MAX_STEPS     512
#define MAX_TEXT      96
#define PRESS_MS      150  // a press without a length: held this long...
#define RELEASE_MS    150  // ...then let go this long before the next step
#define PHOTO_MS      1000 // after "foto": the picture is taken meanwhile

enum StepKind { STEP_WAIT, STEP_WAIT_LOG, STEP_PRESS, STEP_POINT, STEP_POINTER_OFF, STEP_NOTE, STEP_SHAKE, STEP_DIP, STEP_MEASURE, STEP_NET_LOST, STEP_DEV_NET_LOST, STEP_NET_STUCK, STEP_SAVE_CUT, STEP_READ_SAVED, STEP_POINT_ROW, STEP_NET_GONE, STEP_INTERNET_GONE, STEP_INTERNET_REF, STEP_NET_WAIT, STEP_PLAYER_HANG, STEP_REMOTE_OFF, STEP_POINT_AREA, STEP_POINT_TILE, STEP_POINT_BUTTON };

struct Step
{
	StepKind kind;
	u32 buttons;          // STEP_PRESS
	u32 ms;               // how long (wait, press) or the most (wait for a log line)
	int x, y;             // STEP_POINT
	char text[MAX_TEXT];  // log line to wait for, or the note to write
};

struct ButtonName { const char *name; u32 bits; };

static const ButtonName buttonNames[] = {
	{ "A", WPAD_BUTTON_A }, { "B", WPAD_BUTTON_B }, { "1", WPAD_BUTTON_1 }, { "2", WPAD_BUTTON_2 },
	{ "PIU", WPAD_BUTTON_PLUS }, { "MENO", WPAD_BUTTON_MINUS }, { "HOME", WPAD_BUTTON_HOME },
	{ "SU", WPAD_BUTTON_UP }, { "GIU", WPAD_BUTTON_DOWN },
	{ "SINISTRA", WPAD_BUTTON_LEFT }, { "DESTRA", WPAD_BUTTON_RIGHT },
	{ NULL, 0 }
};

static Step *steps = NULL;
static int stepCount = 0;
static int stepNow = 0;
static int stepBegun = -1;   // the step whose BeginStep already ran
static bool loaded = false;  // tried to read the scenario (found or not)
static bool running = false; // a scenario is being played: it owns the remote
static u64 stepStart = 0;    // ms, when the current step began
static int pressPhase = 0;   // STEP_PRESS: 0 held, 1 let go
static int readsInPhase = 0; // remote reads since the phase began
static u32 heldNow = 0, heldBefore = 0;
static bool pointerOn = false;
static int pointerX = 0, pointerY = 0;
// a real hand (pointer.cpp is tested with them): the pointer shakes by up
// to shakePx at every reading, and goes dipPx down while A is pressed
static int shakePx = 0;
static int dipPx = 0;
static u32 shakeSeed = 12345; // the same shaking at every run
// "rete-persa": the next network source fails, NetworkLost() sees no IP
static volatile bool netDown = false, noIP = false, devNetDown = false;
static volatile int stuckLeft = 0; // "rete-bloccata"
static volatile int saveCut = 0;
static volatile u64 netGoneUntil = 0; // "rete-giu"
static volatile u64 internetGoneUntil = 0; // "internet-giu"
static char internetRef[32] = { 0 };       // "internet-prova"
static volatile int netWaitSec = 0;        // "attesa-rete"   // "taglia-salvataggio": the next save stops after this step
// "misura-tremolio": how far the pointer seen by the menus moves
static volatile bool measuring = false;
static int measureMinX, measureMaxX, measureMinY, measureMaxY;

// waiting for a log line: KMP over the stream of messages, so that a line
// split between two writes is still found ("aspetta-log" also looks at what
// was written since the last press, or the step before it, began)
static char waitText[MAX_TEXT];
static int waitLen = 0;
static int waitFail[MAX_TEXT];
static int waitMatched = 0;
static volatile bool waitArmed = false;
static volatile bool waitSeen = false;

// the last messages, so that a wait also finds a line written while the step
// before it ran (a press that connects to a server: the "connected" line may
// come before the wait starts)
#define RING_SIZE 8192
static char ring[RING_SIZE];
static u64 outTotal = 0;            // bytes of messages seen so far
static u64 stepOutStart = 0;        // outTotal when the current step began
static u64 prevStepOutStart = 0;    // ...and when the step before it began
static u64 actionOutStart = 0;      // ...and when the last press or "host" began
static mutex_t ringMutex = LWP_MUTEX_NULL;

static u64 NowMs()
{
	return ticks_to_millisecs(gettime());
}

static u32 ParseButtons(char *word)
{
	u32 bits = 0;
	for(char *name = strtok(word, "+"); name; name = strtok(NULL, "+"))
	{
		for(char *c = name; *c; c++)
			*c = toupper((unsigned char)*c);
		int i;
		for(i = 0; buttonNames[i].name; i++)
			if(strcmp(name, buttonNames[i].name) == 0)
				break;
		if(!buttonNames[i].name)
			return 0; // unknown name: the whole step is dropped
		bits |= buttonNames[i].bits;
	}
	return bits;
}

static char *SkipSpaces(char *s)
{
	while(*s == ' ' || *s == '\t')
		s++;
	return s;
}

// one line of the scenario into a step; false for lines the console does
// not play (comments, and the checks that prova.py makes on the log)
static bool ParseLine(char *line, Step *st)
{
	char *end = line + strlen(line);
	while(end > line && (end[-1] == '\n' || end[-1] == '\r' || end[-1] == ' ' || end[-1] == '\t'))
		*--end = 0;
	line = SkipSpaces(line);
	if(*line == 0 || *line == '#')
		return false;

	char *rest = line;
	while(*rest && *rest != ' ' && *rest != '\t')
		rest++;
	if(*rest)
		*rest++ = 0;
	rest = SkipSpaces(rest);

	memset(st, 0, sizeof(*st));
	if(strcmp(line, "aspetta") == 0)
	{
		st->kind = STEP_WAIT;
		st->ms = strtoul(rest, NULL, 10);
		return true;
	}
	if(strcmp(line, "aspetta-log") == 0)
	{
		char *text;
		st->kind = STEP_WAIT_LOG;
		st->ms = strtoul(rest, &text, 10);
		snprintf(st->text, MAX_TEXT, "%s", SkipSpaces(text));
		return st->text[0] != 0;
	}
	if(strcmp(line, "premi") == 0)
	{
		char *word = rest;
		while(*rest && *rest != ' ')
			rest++;
		if(*rest)
			*rest++ = 0;
		st->kind = STEP_PRESS;
		st->buttons = ParseButtons(word);
		st->ms = strtoul(rest, NULL, 10);
		if(st->ms == 0)
			st->ms = PRESS_MS;
		return st->buttons != 0;
	}
	if(strcmp(line, "punta") == 0)
	{
		st->kind = STEP_POINT;
		return sscanf(rest, "%d %d", &st->x, &st->y) == 2;
	}
	if(strcmp(line, "punta-riga") == 0)
	{
		// punta-riga <row, 0 = first shown> [x]: the middle of that row of
		// the list on screen, whatever the Row Size
		st->kind = STEP_POINT_ROW;
		st->x = 150;
		int n = sscanf(rest, "%d %d", &st->y, &st->x);
		return n >= 1 && st->y >= 0;
	}
	if(strcmp(line, "punta-pulsante") == 0)
	{
		// punta-pulsante <1|2>: the middle of that button of the message shown
		st->kind = STEP_POINT_BUTTON;
		return sscanf(rest, "%d", &st->x) == 1 && st->x >= 1 && st->x <= 2;
	}
	if(strcmp(line, "punta-sezione") == 0)
	{
		// punta-sezione <n, 0 = first>: the middle of that tile of the first
		// settings screen (the sections, menu_settings_grid.cpp)
		st->kind = STEP_POINT_TILE;
		return sscanf(rest, "%d", &st->x) == 1 && st->x >= 0;
	}
	if(strcmp(line, "punta-area") == 0)
	{
		// punta-area video|musica|dvd|online|impostazioni: the middle of the
		// tab of that area, wherever it is now (the tab shown is wider)
		static const struct { const char *name; int menu; } areas[] = {
			{ "video", MENU_BROWSE_VIDEOS }, { "musica", MENU_BROWSE_MUSIC }, { "dvd", MENU_DVD },
			{ "online", MENU_BROWSE_ONLINEMEDIA }, { "impostazioni", MENU_SETTINGS } };
		st->kind = STEP_POINT_AREA;
		for(unsigned i = 0; i < sizeof(areas) / sizeof(areas[0]); i++)
			if(strcmp(rest, areas[i].name) == 0)
			{
				st->x = areas[i].menu;
				return true;
			}
		return false;
	}
	if(strcmp(line, "trema") == 0)
	{
		st->kind = STEP_SHAKE;
		st->x = atoi(rest);
		return true;
	}
	if(strcmp(line, "scendi-al-clic") == 0)
	{
		st->kind = STEP_DIP;
		st->y = atoi(rest);
		return true;
	}
	if(strcmp(line, "misura-tremolio") == 0)
	{
		// misura-tremolio <ms> [most pixels allowed]
		st->kind = STEP_MEASURE;
		st->x = 0;
		return sscanf(rest, "%u %d", &st->ms, &st->x) >= 1;
	}
	if(strcmp(line, "video-bloccato-sempre") == 0)
	{
		// stuck for good: the supervisor's kick does not free it (fix551)
		st->kind = STEP_PLAYER_HANG;
		st->x = 2;
		return true;
	}
	if(strcmp(line, "video-bloccato") == 0)
	{
		// MPlayer stops drawing as if stuck in a read (mplayer.c, wii_test_hang)
		st->kind = STEP_PLAYER_HANG;
		return true;
	}
	if(strcmp(line, "rete-giu") == 0)
	{
		// rete-giu <s>: the Wii has no IP for s seconds (cable out)
		st->kind = STEP_NET_GONE;
		st->x = atoi(rest);
		return st->x > 0;
	}
	if(strcmp(line, "internet-giu") == 0)
	{
		// internet-giu <s>: the internet does not answer for s seconds
		st->kind = STEP_INTERNET_GONE;
		st->x = atoi(rest);
		return st->x > 0;
	}
	if(strcmp(line, "attesa-rete") == 0)
	{
		// attesa-rete <s>: a lost network is waited for s seconds, not 10 minutes
		st->kind = STEP_NET_WAIT;
		st->x = atoi(rest);
		return st->x > 0;
	}
	if(strcmp(line, "internet-prova") == 0)
	{
		// internet-prova <ip>: the test servers count as the internet
		st->kind = STEP_INTERNET_REF;
		snprintf(st->text, MAX_TEXT, "%s", rest);
		return st->text[0] != 0;
	}
	if(strcmp(line, "rete-bloccata") == 0)
	{
		st->kind = STEP_NET_STUCK;
		return true;
	}
	if(strcmp(line, "rete-persa-dispositivo") == 0)
	{
		st->kind = STEP_DEV_NET_LOST;
		return true;
	}
	if(strcmp(line, "rete-persa") == 0)
	{
		st->kind = STEP_NET_LOST;
		return true;
	}
	if(strcmp(line, "taglia-salvataggio") == 0)
	{
		// taglia-salvataggio <step 1-4>: docs/SAFE-SAVING.md
		st->kind = STEP_SAVE_CUT;
		st->x = atoi(rest);
		return st->x >= 1 && st->x <= 4;
	}
	if(strcmp(line, "leggi-salvato") == 0)
	{
		// leggi-salvato <file in the app folder> [text it should hold]
		st->kind = STEP_READ_SAVED;
		snprintf(st->text, MAX_TEXT, "%s", rest);
		return st->text[0] != 0;
	}
	// the remote switched off (as the user's, listening to a radio): no
	// data at all, so the screensaver can start; the next press or point
	// switches it on again
	if(strcmp(line, "telecomando-spento") == 0)
	{
		st->kind = STEP_REMOTE_OFF;
		return true;
	}
	if(strcmp(line, "puntatore-via") == 0)
	{
		st->kind = STEP_POINTER_OFF;
		return true;
	}
	// notes for prova.py: a picture, a command for the test servers, a mark
	// in the log, the end
	if(strcmp(line, "foto") == 0 || strcmp(line, "host") == 0 ||
		strcmp(line, "segna") == 0 || strcmp(line, "fine") == 0 ||
		strcmp(line, "registra") == 0) // registra <seconds> <name>: every frame into a video
	{
		st->kind = STEP_NOTE;
		snprintf(st->text, MAX_TEXT, "%s %s", line, rest);
		st->ms = strcmp(line, "foto") == 0 ? PHOTO_MS : 0;
		return true;
	}
	return false; // a check of prova.py (atteso, vietato...) or unknown
}

#define LOAD_TRIES_MS 15000 // the card may still be busy right after the app folder is found

static void LoadScenario()
{
	static u64 firstTry = 0, lastTry = 0;
	u64 now = NowMs();
	if(firstTry && now - lastTry < 500)
		return;
	if(!firstTry)
		firstTry = now;
	lastTry = now;

	char path[1100];
	snprintf(path, sizeof(path), "%s/test/scenario.txt", appPath);
	FILE *fp = fopen(path, "rb");
	if(!fp)
	{
		if(now - firstTry < LOAD_TRIES_MS)
			return; // again in half a second
		loaded = true;
		printf("[TEST] no scenario (%s, errno %d)\n", path, errno);
		return;
	}
	loaded = true;
	if(now != firstTry)
		printf("[TEST] scenario found after %u ms\n", (unsigned)(now - firstTry));
	steps = (Step *)calloc(MAX_STEPS, sizeof(Step));
	if(!steps)
	{
		fclose(fp);
		printf("[TEST] no memory for the scenario\n");
		return;
	}
	char line[256];
	while(stepCount < MAX_STEPS && fgets(line, sizeof(line), fp))
		if(ParseLine(line, &steps[stepCount]))
			stepCount++;
	fclose(fp);
	LWP_MutexInit(&ringMutex, false);
	printf("[TEST] scenario: %d steps\n", stepCount);
	running = true;
	stepNow = 0;
	stepStart = NowMs();
}

static void MatchChar(char c)
{
	while(waitMatched > 0 && c != waitText[waitMatched])
		waitMatched = waitFail[waitMatched - 1];
	if(c == waitText[waitMatched])
		waitMatched++;
	if(waitMatched == waitLen)
		waitSeen = true;
}

// from: outTotal from which the messages already seen count too
static void ArmWait(const char *text, u64 from)
{
	LWP_MutexLock(ringMutex);
	waitArmed = false;
	snprintf(waitText, MAX_TEXT, "%s", text);
	waitLen = strlen(waitText);
	// KMP failure table
	waitFail[0] = 0;
	for(int i = 1, k = 0; i < waitLen; i++)
	{
		while(k > 0 && waitText[i] != waitText[k])
			k = waitFail[k - 1];
		if(waitText[i] == waitText[k])
			k++;
		waitFail[i] = k;
	}
	waitMatched = 0;
	waitSeen = false;
	if(from + RING_SIZE < outTotal)
		from = outTotal - RING_SIZE; // older ones are gone
	for(u64 i = from; i < outTotal && !waitSeen; i++)
		MatchChar(ring[i % RING_SIZE]);
	waitArmed = true;
	LWP_MutexUnlock(ringMutex);
}

void TestModeSawOutput(const char *text, size_t len)
{
	if(ringMutex == LWP_MUTEX_NULL)
		return; // no scenario
	if(len >= 7 && memcmp(text, "[TEST] ", 7) == 0)
		return; // our own lines (they repeat the text waited for)
	LWP_MutexLock(ringMutex);
	for(size_t i = 0; i < len; i++)
	{
		ring[outTotal % RING_SIZE] = text[i];
		outTotal++;
		if(waitArmed && !waitSeen)
			MatchChar(text[i]);
	}
	LWP_MutexUnlock(ringMutex);
}

static void NextStep(u64 now)
{
	stepNow++;
	stepStart = now;
	pressPhase = 0;
	readsInPhase = 0;
	waitArmed = false;
	if(stepNow >= stepCount)
	{
		running = false;
		printf("[TEST] scenario over\n");
	}
}

// "leggi-salvato <file> [text]": the file read as a start would read it
// (SafeLoadFile), which copy was used and whether it holds the text
static void ReadSaved(const char *arg)
{
	char name[MAX_TEXT], path[1024];
	const char *text = strchr(arg, ' ');
	size_t len = text ? (size_t)(text - arg) : strlen(arg);
	if(len >= sizeof(name))
		len = sizeof(name) - 1;
	memcpy(name, arg, len);
	name[len] = 0;
	if(text)
		text = SkipSpaces((char *)text);

	snprintf(path, sizeof(path), "%s/%s", appPath, name);
	const size_t max = 256*1024;
	char *buf = (char *)malloc(max);
	if(!buf)
	{
		printf("[TEST] FAIL no memory to read %s\n", name);
		return;
	}
	SafeFrom from;
	size_t size = SafeLoadFile(buf, max, path, &from);
	printf("safesave-test: %s from %s, %u bytes%s%s%s\n", name, SafeFromName(from), (unsigned)size,
		text ? ", \"" : "", text ? text : "",
		text ? (strstr(buf, text) ? "\" found" : "\" missing") : "");
	free(buf);
}

// the step just started: what it does once
static bool remoteOff = false; // telecomando-spento

static void BeginStep(const Step *st, int n)
{
	if(st->kind == STEP_PRESS || st->kind == STEP_POINT || st->kind == STEP_POINT_ROW || st->kind == STEP_POINT_AREA || st->kind == STEP_POINT_TILE || st->kind == STEP_POINT_BUTTON || st->kind == STEP_SHAKE)
		remoteOff = false; // the remote is used again
	switch(st->kind)
	{
		case STEP_REMOTE_OFF:
			remoteOff = true;
			pointerOn = false;
			printf("[TEST] step %d: remote off\n", n);
			break;
		case STEP_WAIT:
			printf("[TEST] step %d: wait %u ms\n", n, (unsigned)st->ms);
			break;
		case STEP_WAIT_LOG:
			printf("[TEST] step %d: wait up to %u ms for \"%s\"\n", n, (unsigned)st->ms, st->text);
			// what the last press (or server change) caused counts too, even
			// with other steps (pointer, short waits) between them
			ArmWait(st->text, actionOutStart < prevStepOutStart ? actionOutStart : prevStepOutStart);
			break;
		case STEP_PRESS:
			actionOutStart = stepOutStart;
			printf("[TEST] step %d: press %08x for %u ms\n", n, (unsigned)st->buttons, (unsigned)st->ms);
			break;
		case STEP_POINT:
			pointerOn = true;
			pointerX = st->x;
			pointerY = st->y;
			printf("[TEST] step %d: pointer at %d,%d\n", n, st->x, st->y);
			for(int r = 0; ListRowY(r) >= 0; r++)
			{
				int c = ListRowY(r), h = ListRowY(1) > 0 ? ListRowY(1) - ListRowY(0) : 32;
				if(st->y >= c - h/2 && st->y < c - h/2 + h)
				{
					printf("[TEST] (row %d of the list)\n", r);
					break;
				}
			}
			break;
		case STEP_POINT_ROW:
		{
			int y = ListRowY(st->y);
			if(y < 0)
			{
				printf("[TEST] FAIL step %d: no row %d in the list on screen\n", n, st->y);
				break;
			}
			pointerOn = true;
			pointerX = st->x;
			pointerY = y;
			printf("[TEST] step %d: pointer on row %d, at %d,%d\n", n, st->y, st->x, y);
			break;
		}
		case STEP_POINT_BUTTON:
		{
			int x, y;
			if(!PromptButtonCentre(st->x - 1, &x, &y))
			{
				printf("[TEST] FAIL step %d: no button %d of a message on screen\n", n, st->x);
				break;
			}
			pointerOn = true;
			pointerX = x;
			pointerY = y;
			printf("[TEST] step %d: pointer on message button %d, at %d,%d\n", n, st->x, x, y);
			break;
		}
		case STEP_POINT_TILE:
		{
			int x, y;
			if(!SettingsGridTileCentre(st->x, &x, &y))
			{
				printf("[TEST] FAIL step %d: no tile %d of the settings on screen\n", n, st->x);
				break;
			}
			pointerOn = true;
			pointerX = x;
			pointerY = y;
			printf("[TEST] step %d: pointer on settings tile %d, at %d,%d\n", n, st->x, x, y);
			break;
		}
		case STEP_POINT_AREA:
		{
			int x, y;
			if(!TopBarTabCentre(st->x, &x, &y))
			{
				printf("[TEST] FAIL step %d: no tab of that area on screen\n", n);
				break;
			}
			pointerOn = true;
			pointerX = x;
			pointerY = y;
			printf("[TEST] step %d: pointer on the area tab, at %d,%d\n", n, x, y);
			break;
		}
		case STEP_POINTER_OFF:
			pointerOn = false;
			printf("[TEST] step %d: pointer off\n", n);
			break;
		case STEP_SHAKE:
			shakePx = st->x;
			printf("[TEST] step %d: hand shaking by %d px\n", n, st->x);
			break;
		case STEP_MEASURE:
			measureMinX = measureMinY = 100000;
			measureMaxX = measureMaxY = -100000;
			measuring = true;
			printf("[TEST] step %d: measure the pointer for %u ms\n", n, (unsigned)st->ms);
			break;
		case STEP_NET_LOST:
			netDown = noIP = true;
			printf("[TEST] step %d: the next network source finds no network\n", n);
			break;
		case STEP_NET_STUCK:
			stuckLeft = 3;
			printf("[TEST] step %d: the next 3 device connections get no answer\n", n);
			break;
		case STEP_DEV_NET_LOST:
			devNetDown = noIP = true;
			printf("[TEST] step %d: the next device connection finds no network\n", n);
			break;
		case STEP_PLAYER_HANG:
		{
			extern volatile int wii_test_hang;
			wii_test_hang = st->x == 2 ? 2 : 1;
			printf("[TEST] step %d: MPlayer made to hang%s\n", n, st->x == 2 ? " for good" : "");
			break;
		}
		case STEP_NET_GONE:
			netGoneUntil = gettime() + secs_to_ticks(st->x);
			printf("[TEST] step %d: no IP for %d s\n", n, st->x);
			break;
		case STEP_INTERNET_GONE:
			internetGoneUntil = gettime() + secs_to_ticks(st->x);
			printf("[TEST] step %d: the internet does not answer for %d s\n", n, st->x);
			break;
		case STEP_NET_WAIT:
			netWaitSec = st->x;
			printf("[TEST] step %d: a lost network is waited for %d s\n", n, st->x);
			break;
		case STEP_INTERNET_REF:
			snprintf(internetRef, sizeof(internetRef), "%s", st->text);
			printf("[TEST] step %d: the test servers count as the internet (look at %s)\n", n, internetRef);
			break;
		case STEP_SAVE_CUT:
			saveCut = st->x;
			printf("[TEST] step %d: the next save stops after step %d\n", n, st->x);
			break;
		case STEP_READ_SAVED:
			ReadSaved(st->text);
			break;
		case STEP_DIP:
			dipPx = st->y;
			printf("[TEST] step %d: pointer %d px down while A is pressed\n", n, st->y);
			break;
		case STEP_NOTE:
			if(strncmp(st->text, "host ", 5) == 0)
				actionOutStart = stepOutStart;
			// prova.py acts on these lines: keep "[TEST] <note>" exactly
			printf("[TEST] %s\n", st->text);
			break;
	}
}

// true when the step is over
static bool StepDone(const Step *st, u64 now)
{
	u64 elapsed = now - stepStart;
	switch(st->kind)
	{
		case STEP_WAIT:
		case STEP_NOTE:
			return elapsed >= st->ms;
		case STEP_MEASURE:
			if(elapsed < st->ms)
				return false;
			measuring = false;
			{
				int spread = measureMaxX - measureMinX;
				if(measureMaxY - measureMinY > spread)
					spread = measureMaxY - measureMinY;
				printf("[TEST] pointer spread %d px (x %d-%d, y %d-%d)\n", spread,
					measureMinX, measureMaxX, measureMinY, measureMaxY);
				if(st->x > 0 && spread > st->x)
					printf("[TEST] FAIL pointer spread %d px, at most %d\n", spread, st->x);
			}
			return true;
		case STEP_WAIT_LOG:
			if(waitSeen)
			{
				printf("[TEST] seen \"%s\" after %u ms\n", st->text, (unsigned)elapsed);
				return true;
			}
			if(elapsed >= st->ms)
			{
				printf("[TEST] TIMEOUT waiting for \"%s\"\n", st->text);
				return true;
			}
			return false;
		case STEP_PRESS:
			// each phase lasts its time and at least one reading of the remote,
			// so a slow frame cannot swallow a press
			if(pressPhase == 0)
			{
				heldNow = st->buttons;
				if(elapsed >= st->ms && readsInPhase > 0)
				{
					pressPhase = 1;
					readsInPhase = 0;
					stepStart = now;
					heldNow = 0;
				}
				return false;
			}
			heldNow = 0;
			return elapsed >= RELEASE_MS && readsInPhase > 0;
		default:
			return true;
	}
}

void TestModeApplyPads(WPADData *wp)
{
	if(!loaded)
	{
		if(appPath[0] == 0)
			return; // the app folder is not known yet
		LoadScenario();
		if(!loaded)
			return;
	}
	if(!steps)
		return; // no scenario: the remote works as usual

	u64 now = NowMs();
	if(running)
	{
		const Step *st = &steps[stepNow];
		if(stepBegun != stepNow)
		{
			stepBegun = stepNow;
			prevStepOutStart = stepOutStart;
			stepOutStart = outTotal;
			BeginStep(st, stepNow + 1);
		}
		if(StepDone(st, now))
		{
			NextStep(now);
			heldNow = 0;
		}
	}

	// the scenario owns the remote, also once it is over (nothing held)
	if(remoteOff)
	{
		wp->err = WPAD_ERR_NO_CONTROLLER;
		wp->data_present = 0;
		wp->btns_h = wp->btns_d = wp->btns_u = wp->btns_l = 0;
		wp->ir.valid = wp->ir.raw_valid = wp->ir.smooth_valid = 0;
		heldBefore = 0;
		return;
	}
	wp->err = WPAD_ERR_NONE;
	wp->data_present |= WPAD_DATA_BUTTONS;
	wp->btns_h = heldNow;
	wp->btns_d = heldNow & ~heldBefore;
	wp->btns_u = heldBefore & ~heldNow;
	wp->btns_l = heldBefore;
	heldBefore = heldNow;
	wp->ir.valid = pointerOn ? 1 : 0;
	wp->ir.raw_valid = wp->ir.valid;
	wp->ir.smooth_valid = wp->ir.valid;
	if(pointerOn)
	{
		int x = pointerX, y = pointerY;
		if(shakePx > 0)
		{
			// a new offset every 10 ms, as often as the remote sends
			static u64 shakeAt = 0;
			static int shakeX = 0, shakeY = 0;
			if(now - shakeAt >= 10)
			{
				shakeAt = now;
				shakeSeed = shakeSeed * 1103515245 + 12345;
				shakeX = (int)((shakeSeed >> 16) % (2 * shakePx + 1)) - shakePx;
				shakeSeed = shakeSeed * 1103515245 + 12345;
				shakeY = (int)((shakeSeed >> 16) % (2 * shakePx + 1)) - shakePx;
			}
			x += shakeX;
			y += shakeY;
		}
		if(dipPx && (heldNow & WPAD_BUTTON_A))
			y += dipPx; // the thumb tilts the remote as the button goes down
		wp->ir.x = wp->ir.sx = x;
		wp->ir.y = wp->ir.sy = y;
		wp->ir.angle = 0;
	}
	readsInPhase++;
}

#endif

#ifdef WIIMC_TEST
void TestModeSawPointer(const WPADData *wp)
{
	if(!measuring || !wp->ir.valid)
		return;
	int x = (int)wp->ir.x, y = (int)wp->ir.y;
	if(x < measureMinX) measureMinX = x;
	if(x > measureMaxX) measureMaxX = x;
	if(y < measureMinY) measureMinY = y;
	if(y > measureMaxY) measureMaxY = y;
}

bool TestModeNetworkDown()
{
	if(!netDown)
		return false;
	netDown = false;
	printf("[TEST] network source attempt failed on purpose\n");
	return true;
}

bool TestModeNetGone()
{
	return netGoneUntil && gettime() < netGoneUntil;
}

bool TestModeInternetGone()
{
	return internetGoneUntil && gettime() < internetGoneUntil;
}

int TestModeNetWaitSec()
{
	return netWaitSec;
}

bool TestModeInternetRef(char *ref, int len)
{
	if(!internetRef[0])
		return false;
	if(ref && len > 0)
		snprintf(ref, len, "%s", internetRef);
	return true;
}

bool TestModeNoIP()
{
	if(!noIP)
		return false;
	noIP = false;
	return true;
}

bool TestModeDeviceNetworkDown()
{
	if(!devNetDown)
		return false;
	devNetDown = false;
	printf("[TEST] device connection failed on purpose\n");
	return true;
}

int TestModeSaveCut()
{
	int n = saveCut;
	saveCut = 0;
	return n;
}

bool TestModeDeviceStuck()
{
	if(stuckLeft <= 0)
		return false;
	stuckLeft--;
	printf("[TEST] device connection got no answer on purpose\n");
	return true;
}
#endif
